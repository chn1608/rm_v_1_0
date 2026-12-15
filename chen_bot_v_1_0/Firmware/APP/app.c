/* chen_bot_v_1_0 application core, V1.5.4.2 recovery.
 *
 * Task layout (see docs/FREERTOS_TASKS.md):
 *   control    5 ms   request apply, safety step, motion shaping, output, snapshot
 *   comm       5 ms   PC and BLE receive, read-only replies, reply transmit
 *   hmi       20 ms   five-way key scan, local authority, one display band per tick
 *   telemetry 50 ms   periodic status frame to the PC link
 *   diag       1 s    stack watermarks, health mask, boot bookkeeping
 *
 * Ownership rules that V1.5.0 enforces (and V1.4.2 did not):
 *   - the control task is the only writer of the safety state, the actuator
 *     outputs and the shared snapshot
 *   - the communication task never mutates motion state; it forwards requests
 *     through a ring and answers read-only commands from the snapshot
 *   - the HMI posts local requests through the same ring, so key presses and
 *     BLE frames obey one authority model
 */
#include "app.h"
#include "board.h"
#include "board_config.h"
#include "chassis.h"
#include "debug_service.h"
#include "features.h"
#include "faults.h"
#include "hmi.h"
#include "imu.h"
#include "keys.h"
#include "lcd.h"
#include "param_store.h"
#include "power_monitor.h"
#include "profile.h"
#include "protocol.h"
#include "servo_ctrl.h"
#include "speed_loop.h"
#include "version.h"

#include "stm32h7xx_hal.h"
#include "FreeRTOS.h"
#include "task.h"

#include <string.h>

#define REQ_RING CHEN_REQUEST_RING
#define REP_RING CHEN_REPLY_RING

#define HEALTH_ALL (SNAP_HEALTH_CONTROL | SNAP_HEALTH_COMM | SNAP_HEALTH_HMI | \
                    SNAP_HEALTH_TELEMETRY | SNAP_HEALTH_DIAG)

/* Payload of every request that mutates state. Motion needs 4 bytes, a servo
 * command 2, a parameter write 5; 8 covers all of them without a variable size
 * queue. */
#define REQ_PAYLOAD 8u

typedef struct {
    uint8_t source;          /* Owner */
    uint8_t type;
    uint8_t length;
    uint16_t sequence;
    uint32_t session;        /* authority session captured at enqueue */
    uint32_t epoch;          /* invalidated by STOP/fault/state loss */
    uint32_t rx_ms;          /* enqueue time for stale-request rejection */
    uint8_t payload[REQ_PAYLOAD];
} Request;

typedef struct {
    uint8_t target;          /* 0 = PC link, 1 = BLE link */
    uint8_t length;
    uint8_t wire[PROTOCOL_FRAME_MAX];
} ReplySlot;

enum { LINK_PC = 0, LINK_BLE = 1 };

static struct {
    Devices devices;
    Params params;
    Safety safety;
    Snapshot snapshot;
    DebugService debug;

    Chassis chassis;
    SpeedLoop speed[2];
    ServoCtrl servo;
    PowerMonitor power;
    Hmi hmi;
    KeyFilter keys;
    /* Debounced key events travel from the control task to the HMI task
     * through this tiny ring, so rendering jitter cannot change debounce timing. */
    volatile uint8_t key_events[4];
    volatile uint8_t key_head, key_tail;
    bool panel_ready;
    bool backlight;

    Transport pc;
    Transport ble;
    Parser pc_parser;
    Parser ble_parser;
    uint32_t last_pc_rx_ms;
    uint32_t last_ble_rx_ms;
    bool pc_ready;
    bool ble_ready;

    /* Request ring: producers are comm and hmi, consumer is control. */
    Request requests[REQ_RING];
    volatile unsigned req_head, req_tail;
    /* Reply ring: producer is control, consumer is comm. */
    ReplySlot replies[REP_RING];
    volatile unsigned rep_head, rep_tail;

    /* STOP/DISARM arrive out of band: the comm task latches them here and the
     * control task consumes the latch before anything else in its tick. */
    volatile bool stop_latch;
    volatile uint32_t epoch;      /* increments when queued commands become stale */

    /* Task heartbeats, milliseconds. */
    volatile uint32_t beat[5];
    volatile uint8_t health_mask;
    volatile uint16_t stack_min_free;

    /* Encoder accumulation over the telemetry window. */
    int32_t enc_counts[2];
    uint32_t enc_stamp_ms;
    int32_t rpm[2];
    bool rpm_valid[2];
    int32_t enc_last_total[2];
    int16_t enc_delta[2];
    bool enc_seeded;
    uint32_t last_deny;           /* last NAK/deny code, 0xFF none */
    uint32_t last_revision;       /* last applied parameter revision */
    uint32_t link_window_ms;      /* clamped link supervision window */

    /* BMI088 raw counts, refreshed at the telemetry rate. */
    int16_t imu_accel[3];
    int16_t imu_gyro[3];
    int16_t imu_temp_centi;
    bool imu_ok;
    uint32_t imu_stamp_ms;
    uint32_t enc_still_ms[2];
    bool speed_loop_on;
    uint8_t nvm_load_status;
    bool nvm_calibration_ignored;

    /* Physical re-enable edge detection. */
    bool reen_level;
    uint32_t reen_since_ms;
    bool reen_ready;

    /* Local (LCD) jog state. */
    uint16_t local_seq;
    int16_t local_left, local_right;
    uint16_t local_pulse;

    StaticTask_t control_tcb, comm_tcb, hmi_tcb, telemetry_tcb, diag_tcb;
    StackType_t control_stack[CHEN_STACK_CONTROL];
    StackType_t comm_stack[CHEN_STACK_COMM];
    StackType_t hmi_stack[CHEN_STACK_HMI];
    StackType_t telemetry_stack[CHEN_STACK_TELEMETRY];
    StackType_t diag_stack[CHEN_STACK_DIAG];
    TaskHandle_t handle_control, handle_comm, handle_hmi, handle_telemetry, handle_diag;
    volatile uint32_t loop_max_us;
    uint32_t boot_healthy_ms;
} app;

/* ------------------------------------------------------------- snapshot IO */

void app_snapshot(Snapshot *out)
{
    taskENTER_CRITICAL();
    *out = app.snapshot;
    taskEXIT_CRITICAL();
}

Safety *app_safety(void) { return &app.safety; }
Params *app_params(void) { return &app.params; }

static void publish(const Snapshot *s)
{
    taskENTER_CRITICAL();
    app.snapshot = *s;
    taskEXIT_CRITICAL();
}

static void heartbeat(unsigned index, uint32_t now)
{
    app.beat[index] = now;
}

/* A link is considered healthy when a frame arrived inside the configured
 * window; unplugged or silent peers must not hold authority forever. */
static bool link_recent(uint32_t last_ms, uint32_t now, uint32_t window_ms)
{
    return last_ms != 0u && now - last_ms < window_ms;
}

/* ----------------------------------------------------------- request rings */

static bool push_request(uint8_t source, uint8_t type, uint16_t sequence,
                         const uint8_t *payload, uint8_t length)
{
    if (length > REQ_PAYLOAD) return false;
    bool ok = false;
    taskENTER_CRITICAL();
    const unsigned next = (app.req_head + 1u) % REQ_RING;
    if (next != app.req_tail) {
        Request *slot = &app.requests[app.req_head];
        slot->source = source;
        slot->type = type;
        slot->length = length;
        slot->sequence = sequence;
        slot->session = app.safety.session;
        slot->epoch = app.epoch;
        slot->rx_ms = HAL_GetTick();
        if (length != 0u) memcpy(slot->payload, payload, length);
        app.req_head = next;
        ok = true;
    }
    taskEXIT_CRITICAL();
    return ok;
}

/* Drop every queued command and advance the epoch so a command that was
 * accepted before a STOP/fault can never be applied afterwards. New commands
 * are stamped with the new epoch at enqueue time. */
static void invalidate_queued_requests(void)
{
    taskENTER_CRITICAL();
    app.req_tail = app.req_head;
    ++app.epoch;
    taskEXIT_CRITICAL();
}

static bool pop_request(Request *out)
{
    bool ok = false;
    taskENTER_CRITICAL();
    if (app.req_tail != app.req_head) {
        *out = app.requests[app.req_tail];
        app.req_tail = (app.req_tail + 1u) % REQ_RING;
        ok = true;
    }
    taskEXIT_CRITICAL();
    return ok;
}

static void push_reply(uint8_t target, const Frame *reply)
{
    uint8_t wire[PROTOCOL_FRAME_MAX];
    const size_t size = protocol_encode(reply, wire, sizeof(wire));
    if (size == 0u) return;
    taskENTER_CRITICAL();
    const unsigned next = (app.rep_head + 1u) % REP_RING;
    if (next != app.rep_tail) {
        ReplySlot *slot = &app.replies[app.rep_head];
        slot->target = target;
        slot->length = (uint8_t)size;
        memcpy(slot->wire, wire, size);
        app.rep_head = next;
    } else {
        ++app.snapshot.dropped_tx;
    }
    taskEXIT_CRITICAL();
}

static void drain_replies(void)
{
    for (;;) {
        ReplySlot slot;
        bool have = false;
        taskENTER_CRITICAL();
        if (app.rep_tail != app.rep_head) {
            slot = app.replies[app.rep_tail];
            app.rep_tail = (app.rep_tail + 1u) % REP_RING;
            have = true;
        }
        taskEXIT_CRITICAL();
        if (!have) return;

        Transport *link = slot.target == LINK_PC ? &app.pc : &app.ble;
        if (link->write == NULL) continue;
        if (link->write(link->context, slot.wire, slot.length) != DEV_OK) {
            taskENTER_CRITICAL();
            ++app.snapshot.dropped_tx;
            taskEXIT_CRITICAL();
        }
    }
}

/* ---------------------------------------------------------------- dispatch */

/* Called from the communication task for every CRC-valid frame. Read-only
 * commands are answered here; everything that could move the robot is handed to
 * the control task. */
static void on_frame(void *context, const Frame *request)
{
    const Owner source = (Owner)(uintptr_t)context;
    const uint32_t now = HAL_GetTick();

    /* A frame only reaches this callback after the parser accepted its header,
     * length and CRC, so this is the authoritative link-activity timestamp. */
    if (source == OWNER_PC) app.last_pc_rx_ms = now;
    else if (source == OWNER_BLE) app.last_ble_rx_ms = now;

    /* STOP/DISARM never take a slot in the request ring and never depend on
     * the current owner: stopping must work when the ring is full or when the
     * other port holds authority. The control task applies the latch in its
     * next 5 ms tick. */
    if (request->type == MSG_STOP || request->type == MSG_DISARM) {
        app.stop_latch = true;
        Frame ack;
        memset(&ack, 0, sizeof(ack));
        ack.type = MSG_ACK;
        ack.sequence = request->sequence;
        ack.length = 5u;
        ack.payload[0] = (uint8_t)ACK_OK;
        protocol_put_u32(ack.payload + 1, 0u);
        push_reply(source == OWNER_PC ? LINK_PC : LINK_BLE, &ack);
        return;
    }

    if (debug_is_inline(request->type)) {
        Frame reply;
        debug_inline(&app.debug, source, request, &reply);
        push_reply(source == OWNER_PC ? LINK_PC : LINK_BLE, &reply);
        return;
    }

    if (request->length > REQ_PAYLOAD) {
        Frame reply;
        debug_nak(&reply, request->sequence, ACK_LENGTH);
        push_reply(source == OWNER_PC ? LINK_PC : LINK_BLE, &reply);
        return;
    }
    if (!push_request((uint8_t)source, request->type, request->sequence,
                      request->payload, request->length)) {
        Frame reply;
        debug_nak(&reply, request->sequence, ACK_STATE);
        push_reply(source == OWNER_PC ? LINK_PC : LINK_BLE, &reply);
    }
}

static void pump(Transport *link, Parser *parser, Owner source, uint32_t now)
{
    if (link->read == NULL) return;
    uint8_t buffer[64];
    unsigned used = 0u;
    const DeviceResult result = link->read(link->context, buffer, sizeof(buffer), &used);
    if (result == DEV_IO) {
        protocol_parser_reset(parser);
        ++app.snapshot.crc_errors;
        return;
    }
    if (result != DEV_OK || used == 0u) return;

    void *context = (void *)(uintptr_t)source;
    for (unsigned i = 0; i < used; ++i) protocol_feed(parser, buffer[i], now, on_frame, context);
}

/* ----------------------------------------------------------------- control */

/* Debounced physical re-enable: PE3 is a normally open push button. A press is
 * accepted once it has been held for BOARD_REENABLE_DEBOUNCE_MS, fires exactly
 * once, and cannot fire again until the button is released. */
static bool reenable_press(uint32_t now)
{
    const bool level = board_reenable_pressed();
    if (!level) {
        app.reen_level = false;
        app.reen_ready = false;
        app.reen_since_ms = 0u;
        return false;
    }
    if (!app.reen_level) {
        app.reen_level = true;
        app.reen_ready = false;
        app.reen_since_ms = now;
    }
    if (!app.reen_ready && now - app.reen_since_ms >= BOARD_REENABLE_DEBOUNCE_MS) {
        app.reen_ready = true;
        return true;
    }
    return false;
}

static uint32_t effective_link_window(void)
{
    uint32_t window = (uint32_t)app.params.value[PARAM_LINK_TIMEOUT_MS];
    if (window < CHEN_LINK_DEGRADE_MS) window = CHEN_LINK_DEGRADE_MS;
    return window;
}

static SafetyInputs gather_inputs(uint32_t now, Reading battery)
{
    SafetyInputs in = {0};
    in.interlocks_valid = true;

    /* BLE liveness: transport ready plus a recent application frame. The LINK
     * pin is reported as a diagnostic only, because its polarity is confirmed
     * while STA's is not (V3.0 §12.2 B-01). */
    const uint32_t link_window = effective_link_window();
    in.ble_connected = app.ble_ready;
    in.ble_link = app.ble_ready && link_recent(app.last_ble_rx_ms, now, link_window);
    /* V1.5.1: the wired PC link is a remote controller too. It is only healthy
     * while application frames actually arrive, so pulling the cable has the
     * same 500 ms / 10 s supervision as BLE. */
    in.pc_link = app.pc_ready && link_recent(app.last_pc_rx_ms, now, link_window);

    /* V1.5.4.2: PowerMonitor owns the qualification policy (bounded start-up
     * wait, invalid grace, severe out-of-range, stable recovery). This function
     * only copies the live results; it never invents a valid voltage. */
    (void)battery;
    in.voltage_valid = app.power.sample_valid;
    in.power_ok = app.power.sample_good;
    in.power_stable = app.power.power_stable;
    in.power_bad = app.power.power_bad;
    in.power_wait = app.power.startup_waiting;
    in.outputs_ready = board_pwm_ready();
    in.motion_timeout_ms = (uint32_t)app.params.value[PARAM_MOTION_TIMEOUT_MS];

#if CHEN_FEATURE_ESTOP_INPUT
    /* V1.5.4 / V3.2: RUN and BENCH treat the LA38 NC2 contact as the physical
     * emergency-stop evidence. SIM does not monitor real inputs. */
    if (CHEN_PROFILE == CHEN_RUN || CHEN_PROFILE == CHEN_BENCH) {
        in.estop_monitored = true;
        in.estop = !board_estop_healthy();
        in.interlocks_valid = !in.estop;
    }
#endif
    return in;
}

static void encoder_update(uint32_t now)
{
    (void)now;
    const bool first = !app.enc_seeded;
    for (unsigned wheel = 0; wheel < 2u; ++wheel) {
        Reading rpm = {0, 0, DATA_ABSENT, false};
        if (app.devices.speed != NULL &&
            app.devices.speed(app.devices.context, wheel, &rpm) == DEV_OK) {
            app.rpm[wheel] = rpm.value;
            app.rpm_valid[wheel] = rpm.valid;
        } else {
            app.rpm[wheel] = 0;
            app.rpm_valid[wheel] = false;
        }
        int32_t total = 0;
#if CHEN_FEATURE_ENCODER
        total = board_encoder_total(wheel);
#endif
        int32_t delta = 0;
        if (!first) {
            delta = total - app.enc_last_total[wheel];
            if (delta > 32767) delta = 32767;
            if (delta < -32768) delta = -32768;
        }
        app.enc_delta[wheel] = (int16_t)delta;
        app.enc_last_total[wheel] = total;
    }
    app.enc_seeded = true;
}

static void apply_calibration(const Params *params);

/* Runtime-class parameters take effect without a reboot. Safety/calibration
 * parameters are only accepted while stopped and are applied by
 * apply_stopped_params(); servo calibration itself still takes effect at the
 * next ARM/boot (the runtime slew limit is applied live). */
static void apply_runtime_params(void)
{
    chassis_configure(&app.chassis, (int16_t)app.params.value[PARAM_MOTOR_LIMIT],
                      (uint16_t)app.params.value[PARAM_MOTOR_RAMP],
                      (uint16_t)app.params.value[PARAM_REVERSAL_TICKS]);
    (void)servo_set_slew(&app.servo, (uint16_t)app.params.value[PARAM_SERVO_SLEW_US]);
}

static void apply_stopped_params(void)
{
    apply_calibration(&app.params);
    chassis_configure(&app.chassis, (int16_t)app.params.value[PARAM_MOTOR_LIMIT],
                      (uint16_t)app.params.value[PARAM_MOTOR_RAMP],
                      (uint16_t)app.params.value[PARAM_REVERSAL_TICKS]);
    chassis_configure_stall(&app.chassis, (uint16_t)app.params.value[PARAM_STALL_PWM],
                            (uint16_t)app.params.value[PARAM_STALL_MS], 0u, 0u);
    app.speed_loop_on = app.params.value[PARAM_SPEED_LOOP] != 0;
    for (unsigned wheel = 0u; wheel < 2u; ++wheel) {
        speed_loop_configure(&app.speed[wheel], app.speed_loop_on,
                             app.params.value[PARAM_MOTOR_MAX_RPM],
                             app.params.value[PARAM_PID_KP],
                             app.params.value[PARAM_PID_KI],
                             app.params.value[PARAM_PID_KD]);
        speed_loop_set_feedback_ready(&app.speed[wheel], board_encoder_ready());
    }
}

static bool faulty_state(SafetyState state)
{
    return state == FAULT || state == ESTOP;
}

static void reset_motion_pipeline(uint32_t now)
{
    chassis_abort(&app.chassis);
    chassis_stall_release(&app.chassis, now);
    speed_loop_abort(&app.speed[0]);
    speed_loop_abort(&app.speed[1]);
}

static void control_step(uint32_t now)
{
    heartbeat(0u, now);
    board_analog_refresh();

    Snapshot snap = app.snapshot;
    snap.now_ms = now;
    snap.uptime_s = now / 1000u;
    snap.battery_mv = (Reading){0, now, DATA_ABSENT, false};
    snap.k1_mv = (Reading){0, now, DATA_ABSENT, false};
    snap.k2_mv = (Reading){0, now, DATA_ABSENT, false};
    if (app.devices.voltage != NULL) {
        (void)app.devices.voltage(app.devices.context, 0u, &snap.battery_mv);
        (void)app.devices.voltage(app.devices.context, 1u, &snap.k1_mv);
        (void)app.devices.voltage(app.devices.context, 2u, &snap.k2_mv);
    }
    const Reading battery = snap.battery_mv;
    const int32_t vbat_min = app.params.value[PARAM_VBAT_MIN_MV];
    const int32_t vbat_max = app.params.value[PARAM_VBAT_MAX_MV];
    const int32_t vbat_eff_max = vbat_max < (int32_t)BOARD_VBAT_OVERVOLT_MV
                                     ? vbat_max : (int32_t)BOARD_VBAT_OVERVOLT_MV;
    const bool adc_sample_valid = battery.valid &&
        battery.source != DATA_INVALID && battery.source != DATA_STALE;
    power_monitor_step(&app.power, adc_sample_valid, battery.value, now,
                       vbat_min, vbat_eff_max);

    /* This task owns the ADC. Sampling the key ladder here (and publishing it)
     * keeps the converter single-owner. */
    uint16_t key_raw = 0u;
    snap.key_valid = board_analog_key(&key_raw);
    snap.key_raw = key_raw;
    if (snap.key_valid) {
        Key event = KEY_NONE;
        if (key_update(&app.keys, key_classify_raw(key_raw), now, &event) &&
            event >= KEY_CENTER && event <= KEY_DOWN) {
            const uint8_t next = (uint8_t)((app.key_head + 1u) % 4u);
            taskENTER_CRITICAL();
            if (next != app.key_tail) {
                app.key_events[app.key_head] = (uint8_t)event;
                app.key_head = next;
            }
            taskEXIT_CRITICAL();
        }
    }

    encoder_update(now);

    /* IMU: raw counts only. A failed transfer invalidates the sample instead
     * of republishing stale counts as valid (V1.5.4 P1-07). */
    if (now - app.imu_stamp_ms >= CHEN_TELEMETRY_PERIOD_MS) {
        BoardImu imu;
        app.imu_stamp_ms = now;
        app.imu_ok = board_imu_ready();
        if (app.imu_ok) {
            if (board_imu_read(&imu) && imu.valid) {
                for (unsigned axis = 0; axis < 3u; ++axis) {
                    app.imu_accel[axis] = imu.accel[axis];
                    app.imu_gyro[axis] = imu.gyro[axis];
                }
                app.imu_temp_centi = imu.temp_centi;
            } else {
                app.imu_ok = false;
            }
        }
    }

    for (unsigned wheel = 0; wheel < 2u; ++wheel) {
        snap.wheel_rpm[wheel] = (Reading){app.rpm[wheel], now, DATA_MEASURED,
                                          app.rpm_valid[wheel]};
    }

    /* PE3: maintenance clear for latched hard faults. It is NOT required for
     * boot, STOP or a PE2/voltage live condition, and it never arms or replays
     * old targets. If PE2 is open or the bus is not good/stable it does nothing. */
    if (reenable_press(now)) {
        const SafetyInputs probe = gather_inputs(now, battery);
        if (!safety_active(&app.safety) &&
            safety_reenable_checked(&app.safety, !probe.estop, probe.interlocks_valid,
                                    probe.voltage_valid && probe.power_ok && probe.power_stable,
                                    now)) {
            reset_motion_pipeline(now);
        }
    }

    SafetyInputs in = gather_inputs(now, battery);
    const SafetyState prev_state = app.safety.state;
    const bool was_active = safety_active(&app.safety);

    if (app.stop_latch) {
        app.stop_latch = false;
        safety_stop(&app.safety);
        invalidate_queued_requests();
        reset_motion_pipeline(now);
    }
    safety_step(&app.safety, in, now);
    if ((was_active && !safety_active(&app.safety)) ||
        (!faulty_state(prev_state) && faulty_state(app.safety.state))) {
        invalidate_queued_requests();
        reset_motion_pipeline(now);
    }

    /* Requests from the links and from the panel are applied by this task and
     * only by this task. Old epoch/session/expired motion and servo requests
     * are rejected; at most 8 are handled per tick so STOP and control keep
     * their deadline even under a burst. */
    const bool active_before_requests = safety_active(&app.safety);
    Request req;
    unsigned processed = 0u;
    while (processed < 8u && pop_request(&req)) {
        ++processed;
        Frame reply;
        bool stale = (req.epoch != app.epoch);
        if (req.type == MSG_MOTION || req.type == MSG_SERVO) {
            if (req.session != app.safety.session) stale = true;
            uint32_t timeout = (req.type == MSG_MOTION) ? in.motion_timeout_ms
                                                         : CHEN_SERVO_TIMEOUT_MS;
            if (timeout < 50u) timeout = 50u;
            if (now - req.rx_ms > timeout) stale = true;
        }
        if (stale) {
            debug_nak(&reply, req.sequence, ACK_STATE);
            app.last_deny = reply.payload[0];
        } else {
            /* PARAM_SAVE must not cut power before its permission/stopped-state
             * checks. If the machine is already stopped, drop the power request
             * through the normal safety path and let the handler validate and
             * write; an active request is rejected by the handler with no
             * output side effect. */
            if (req.type == MSG_PARAM_SAVE && !safety_active(&app.safety)) {
                safety_stop(&app.safety);
            }
            Frame frame = {0};
            frame.type = req.type;
            frame.length = req.length;
            frame.sequence = req.sequence;
            memcpy(frame.payload, req.payload, req.length);
            debug_apply(&app.debug, (Owner)req.source, &frame, &in, now, &reply);
            if (reply.type == MSG_NAK) app.last_deny = reply.payload[0];
        }
        if (req.source == (uint8_t)OWNER_PC) {
            push_reply(LINK_PC, &reply);
        } else if (req.source == (uint8_t)OWNER_BLE) {
            push_reply(LINK_BLE, &reply);
        }
        /* Local key actions have no wire reply; never leak local seq/ACK/NAK
         * frames into the BLE stream. */
        safety_step(&app.safety, in, now);
    }
    if (active_before_requests && !safety_active(&app.safety)) {
        invalidate_queued_requests();
        reset_motion_pipeline(now);
    } else if (!active_before_requests && safety_active(&app.safety)) {
        /* Fresh ARM: start from zero, clear latched trips, keep window budget. */
        reset_motion_pipeline(now);
        app.last_deny = 0xFFu;
    }

    /* Parameter changes take effect on the control task that owns the state. */
    if (app.params.revision != app.last_revision) {
        apply_runtime_params();
        if (!safety_active(&app.safety)) apply_stopped_params();
        app.last_revision = app.params.revision;
    }

    const bool power_closed = board_power_ready();

    /* Steering: hold the centre pulse until the servo rail is actually up, so
     * closing K2 never makes the wheels twitch (V3.0 §6.6 step 1). The frozen
     * V1.5.3 steering path is intentionally unchanged. */
    int32_t servo_mdeg = BOARD_SERVO_CENTER_MDEG;
    if (power_closed && app.safety.servo_us != 0u) {
        const int32_t offset = (int32_t)app.safety.servo_us - (int32_t)BOARD_SERVO_CENTER_US;
        servo_mdeg = offset * 180000 / (int32_t)(BOARD_SERVO_MAX_US - BOARD_SERVO_MIN_US);
    }
    (void)servo_target(&app.servo, servo_mdeg);
    servo_step(&app.servo);
    const uint16_t pulse = servo_output_us(&app.servo);

    /* Power stage: the request comes only from the safety machine. */
    const bool want_power = safety_want_power(&app.safety);
    if (app.devices.power != NULL) {
        if (app.devices.power(app.devices.context, want_power) != DEV_OK && want_power) {
            safety_trip_at(&app.safety, FAULT_DEVICE, now);
        }
    }
    const bool power_ready = board_power_ready();
    const bool bus_ok = in.voltage_valid && in.power_ok;
    const bool drive_allowed = safety_active(&app.safety) && CHEN_REAL_OUTPUTS &&
        power_ready && bus_ok && !in.power_bad && !safety_motor_faulted(&app.safety) &&
        !(in.estop_monitored && in.estop);

    /* Closed loop only when enabled; an invalid measurement stops the loop
     * instead of silently reverting to open loop. Open-loop remains the
     * default and is passed through explicitly. */
    for (unsigned wheel = 0u; wheel < 2u; ++wheel) {
        speed_loop_set_feedback_ready(&app.speed[wheel], board_encoder_ready());
    }
    int16_t target_left = drive_allowed ? app.safety.left : 0;
    int16_t target_right = drive_allowed ? app.safety.right : 0;
    const int16_t requested_left = target_left;
    const int16_t requested_right = target_right;
    const uint32_t dt_ms = CHEN_CONTROL_PERIOD_MS;
    target_left = speed_loop_step(&app.speed[0], target_left, app.rpm[0],
                                  app.rpm_valid[0], dt_ms);
    target_right = speed_loop_step(&app.speed[1], target_right, app.rpm[1],
                                   app.rpm_valid[1], dt_ms);
    if (app.speed_loop_on &&
        ((requested_left != 0 && (speed_loop_invalid(&app.speed[0]) || !app.rpm_valid[0])) ||
         (requested_right != 0 && (speed_loop_invalid(&app.speed[1]) || !app.rpm_valid[1])))) {
        safety_motor_fault_at(&app.safety, FAULT_ENCODER, now);
    }

    bool permit = safety_active(&app.safety) && CHEN_REAL_OUTPUTS && power_ready &&
        bus_ok && !in.power_bad && !safety_motor_faulted(&app.safety) &&
        !(in.estop_monitored && in.estop);
    if (!permit) {
        target_left = 0;
        target_right = 0;
    }

    /* The chassis shapes both wheels independently. A non-zero ramp is allowed
     * only after the power sequence is ready, so STBY never enables a ramp that
     * advanced while K1/K2 were still open. */
    (void)chassis_set_wheels_at(&app.chassis, target_left, target_right, permit, now);
    if (chassis_stall_tripped(&app.chassis)) {
        safety_motor_fault_at(&app.safety, FAULT_STALL, now);
    }
    const uint8_t feedback = chassis_feedback_step(&app.chassis, board_encoder_ready(),
                                                   app.rpm_valid[0], app.rpm[0],
                                                   app.rpm_valid[1], app.rpm[1], now);
    if (feedback != 0u) {
        safety_motor_fault_at(&app.safety,
                              (feedback & CHASSIS_FEEDBACK_ENCODER) ? FAULT_ENCODER : FAULT_STALL,
                              now);
    }

    /* Final output arbitration is based on the latest safety state after every
     * guard above. On any stop/fault the bridge is disabled before the command
     * is cleared; on a healthy drive the command is applied before STBY. */
    bool final_permit = safety_active(&app.safety) && CHEN_REAL_OUTPUTS &&
        board_power_ready() && bus_ok && !in.power_bad &&
        !safety_motor_faulted(&app.safety) && !(in.estop_monitored && in.estop);
    int16_t left = final_permit ? chassis_wheel(&app.chassis, 0u) : 0;
    int16_t right = final_permit ? chassis_wheel(&app.chassis, 1u) : 0;
    bool output_ok = final_permit;
    if (output_ok) {
        DeviceResult motor_result = DEV_UNAVAILABLE;
        if (app.devices.motor != NULL) {
            motor_result = app.devices.motor(app.devices.context, left, right);
        }
        bool enabled_ok = (motor_result == DEV_OK) && CHEN_REAL_OUTPUTS &&
                          board_motor_enable(true);
        if (!enabled_ok) {
            if (CHEN_REAL_OUTPUTS) (void)board_motor_enable(false);
            if (app.devices.motor != NULL) {
                (void)app.devices.motor(app.devices.context, 0, 0);
            }
            chassis_abort(&app.chassis);
            safety_motor_fault_at(&app.safety, FAULT_MOTOR, now);
            output_ok = false;
            left = 0;
            right = 0;
        }
    }
    if (!output_ok) {
        if (CHEN_REAL_OUTPUTS) (void)board_motor_enable(false);
        if (app.devices.motor != NULL) (void)app.devices.motor(app.devices.context, 0, 0);
        chassis_abort(&app.chassis);
        speed_loop_abort(&app.speed[0]);
        speed_loop_abort(&app.speed[1]);
        left = 0;
        right = 0;
    }
    if (app.devices.servo != NULL && CHEN_REAL_OUTPUTS) {
        (void)app.devices.servo(app.devices.context, pulse);
    }

    /* Relay contact inference: V3.2 C01 has no K1/K2 sense channels. */
    for (unsigned relay = 0; relay < 2u; ++relay) {
        bool closed = false;
        if (app.devices.relay_feedback != NULL &&
            app.devices.relay_feedback(app.devices.context, relay, &closed) == DEV_OK) {
            snap.relay_closed[relay] = closed;
        } else {
            snap.relay_closed[relay] = false;
        }
    }

    BoardMotorState motor_state;
    board_motor_get_state(&motor_state);
    BoardPowerState power_state;
    board_power_get_state(&power_state);
    BoardAdcDiag adc_state;
    board_analog_get_diag(&adc_state);

    snap.state = app.safety.state;
    snap.owner = app.safety.owner;
    snap.faults = app.safety.faults;
    snap.motor_faults = app.safety.motor_faults;
    snap.first_fault = app.safety.first_fault;
    snap.first_fault_ms = app.safety.first_fault_ms;
    snap.trip_count = app.safety.trip_count;
    snap.session = app.safety.session;
    snap.arm_count = app.safety.arm_count;
    snap.params_revision = app.params.revision;
    snap.motion_permitted = output_ok;
    snap.left_cmd = app.safety.left;
    snap.right_cmd = app.safety.right;
    snap.left_out = left;
    snap.right_out = right;
    snap.servo_us = pulse;
    snap.servo_mdeg = servo_command_mdeg(&app.servo);
    snap.power_enabled = power_state.stage != 0u;
    snap.power_stage = power_state.stage;
    snap.k1_cmd = power_state.k1_cmd;
    snap.k2_cmd = power_state.k2_cmd;
    snap.motor_enabled = motor_state.enabled;
    snap.left_dir = motor_state.left_dir;
    snap.right_dir = motor_state.right_dir;
    snap.left_pwm_ccr = motor_state.left_ccr;
    snap.right_pwm_ccr = motor_state.right_ccr;
    snap.ble_link = in.ble_link;
    snap.ble_pins = (uint8_t)((board_ble_linked() ? 0x01u : 0u) |
                              (board_ble_sta() ? 0x02u : 0u));
    snap.estop_active = in.estop_monitored ? in.estop : false;
    snap.estop_monitored = in.estop_monitored;
    snap.reenable_ok = app.safety.reenable_ok;
    snap.encoder_ok = board_encoder_ready();
    snap.imu_ok = app.imu_ok;
    snap.imu_temp_centi = app.imu_temp_centi;
    for (unsigned axis = 0; axis < 3u; ++axis) {
        snap.imu_accel[axis] = app.imu_accel[axis];
        snap.imu_gyro[axis] = app.imu_gyro[axis];
    }
    snap.speed_loop = app.speed_loop_on;
    snap.speed_loop_engaged = speed_loop_engaged(&app.speed[0]) ||
                              speed_loop_engaged(&app.speed[1]);
    snap.speed_loop_invalid = speed_loop_invalid(&app.speed[0]) ||
                              speed_loop_invalid(&app.speed[1]);
    snap.nvm_ok = param_store_ok();
    snap.nvm_load_status = app.nvm_load_status;
    snap.nvm_calibration_ignored = app.nvm_calibration_ignored;
    snap.outputs_ready = board_pwm_ready();
    snap.pwm_ready = board_pwm_ready();
    snap.analog_ready = board_analog_ready();
    snap.power_wait = in.power_wait;
    snap.power_ok = in.power_ok;
    snap.power_stable = in.power_stable;
    snap.power_bad = in.power_bad;
    snap.power_overvoltage = in.voltage_valid && battery.value > vbat_eff_max;
    snap.power_undervoltage = in.voltage_valid && battery.value < vbat_min;
    snap.vbat_min_mv = (uint16_t)(vbat_min < 0 ? 0 : (vbat_min > 0xFFFF ? 0xFFFF : vbat_min));
    snap.vbat_max_mv = (uint16_t)(vbat_max < 0 ? 0 : (vbat_max > 0xFFFF ? 0xFFFF : vbat_max));
    snap.vbat_effective_max_mv = (uint16_t)(vbat_eff_max < 0 ? 0 :
                                            (vbat_eff_max > 0xFFFF ? 0xFFFF : vbat_eff_max));
    snap.adc_raw_bus = adc_state.raw_bus;
    snap.adc_raw_key = adc_state.raw_key;
    snap.adc_timeout_count = adc_state.timeout_count;
    snap.adc_overrun_count = adc_state.overrun_count;
    snap.adc_start_error_count = adc_state.start_error_count;
    snap.adc_rank_error_count = adc_state.rank_error_count;
    snap.adc_gain_milli = adc_state.gain_milli;
    snap.adc_offset_mv = adc_state.offset_mv;
    snap.adc_ready = adc_state.ready;
    snap.adc_refresh_ok = adc_state.refresh_ok;
    snap.adc_calibrated = adc_state.calibrated;
    snap.battery_filtered_mv = app.power.filtered_mv;
    snap.battery_filtered_valid = app.power.filter_valid;
    snap.battery_age_ms = power_monitor_age_ms(&app.power, now);
    snap.consecutive_valid = app.power.good_count;
    snap.consecutive_invalid = app.power.invalid_count;
    snap.stall_ms = chassis_stall_ms(&app.chassis);
    snap.left_stall_ms = chassis_wheel_stall_ms(&app.chassis, 0u);
    snap.right_stall_ms = chassis_wheel_stall_ms(&app.chassis, 1u);
    snap.shared_budget_ms = chassis_stall_window_ms(&app.chassis);
    snap.guard_tripped = chassis_stall_tripped(&app.chassis);
    snap.left_stall = chassis_wheel_stall_tripped(&app.chassis, 0u);
    snap.right_stall = chassis_wheel_stall_tripped(&app.chassis, 1u);
    snap.left_budget = chassis_wheel_budget_tripped(&app.chassis, 0u);
    snap.right_budget = chassis_wheel_budget_tripped(&app.chassis, 1u);
    snap.left_encoder_invalid = chassis_wheel_encoder_invalid(&app.chassis, 0u);
    snap.right_encoder_invalid = chassis_wheel_encoder_invalid(&app.chassis, 1u);
    snap.left_enc_delta = app.enc_delta[0];
    snap.right_enc_delta = app.enc_delta[1];
    snap.left_enc_total = app.enc_last_total[0];
    snap.right_enc_total = app.enc_last_total[1];
    snap.left_rpm_valid = app.rpm_valid[0];
    snap.right_rpm_valid = app.rpm_valid[1];
    snap.loop_max_rpm = (uint16_t)(app.speed[0].max_rpm > 0 ? app.speed[0].max_rpm : 0);
    snap.left_loop_setpoint_rpm = app.speed[0].last_setpoint_rpm;
    snap.right_loop_setpoint_rpm = app.speed[1].last_setpoint_rpm;
    snap.left_loop_out = app.speed[0].last_output;
    snap.right_loop_out = app.speed[1].last_output;
    snap.left_loop_integral = app.speed[0].pid.integral;
    snap.right_loop_integral = app.speed[1].pid.integral;
    snap.last_deny = (uint8_t)(app.last_deny > 0xFFu ? 0xFFu : app.last_deny);
    snap.link_stage = safety_link_stage(&app.safety);
    snap.pc_link = app.pc_ready && link_recent(app.last_pc_rx_ms, now, effective_link_window());
    snap.good_frames = app.pc_parser.good + app.ble_parser.good;
    snap.bad_frames = app.pc_parser.bad + app.ble_parser.bad;
    snap.timeouts = app.pc_parser.expired + app.ble_parser.expired;
    snap.loop_max_us = app.loop_max_us;
    snap.health_mask = app.health_mask;
    snap.stack_min_free = app.stack_min_free;
    snap.reset_cause = (uint8_t)board_reset_cause();
    snap.boot_count = (uint16_t)board_boot_count();
    publish(&snap);
}

/* Test seam: execute exactly one control tick without FreeRTOS/HAL clocks.
 * Only the host fake-BSP integration tests call this; production always uses
 * control_task(). */
void app_control_tick(uint32_t now)
{
    control_step(now);
}

void app_test_frame(Owner source, const Frame *request)
{
    on_frame((void *)(uintptr_t)source, request);
}

void app_test_drain(void)
{
    drain_replies();
}

/* -------------------------------------------------------------------- tasks */

static void control_task(void *argument)
{
    (void)argument;
    TickType_t tick = xTaskGetTickCount();
    for (;;) {
        const uint32_t start_cycles = board_cycles();
        const uint32_t start = HAL_GetTick();
        app_control_tick(start);
        const uint32_t elapsed_us = board_cycles_to_us(board_cycles() - start_cycles);
        if (elapsed_us > app.loop_max_us) app.loop_max_us = elapsed_us;

        /* Health mask and watchdog: feed only when every task has checked in
         * inside its own window (V1.5.0 §7.1). */
        const uint32_t now = HAL_GetTick();
        uint8_t mask = 0u;
        if (now - app.beat[0] < CHEN_HEALTH_CONTROL_MS) mask |= SNAP_HEALTH_CONTROL;
        if (now - app.beat[1] < CHEN_HEALTH_COMM_MS) mask |= SNAP_HEALTH_COMM;
        if (now - app.beat[2] < CHEN_HEALTH_HMI_MS) mask |= SNAP_HEALTH_HMI;
        uint32_t telemetry_window = (uint32_t)app.params.value[PARAM_TELEMETRY_MS] + 100u;
        if (telemetry_window < CHEN_HEALTH_TELEMETRY_MS) telemetry_window = CHEN_HEALTH_TELEMETRY_MS;
        if (now - app.beat[3] < telemetry_window) mask |= SNAP_HEALTH_TELEMETRY;
        if (now - app.beat[4] < CHEN_HEALTH_DIAG_MS) mask |= SNAP_HEALTH_DIAG;
        app.health_mask = mask;
        if (mask == HEALTH_ALL) {
            board_iwdg_feed();
        }
        if (elapsed_us > CHEN_TASK_DEADLINE_MS * 1000u) {
            safety_soft_fault_at(&app.safety, FAULT_OVERRUN, HAL_GetTick());
        }
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(CHEN_CONTROL_PERIOD_MS));
    }
}

static void comm_task(void *argument)
{
    (void)argument;
    TickType_t tick = xTaskGetTickCount();
    for (;;) {
        const uint32_t now = HAL_GetTick();
        heartbeat(1u, now);
        pump(&app.pc, &app.pc_parser, OWNER_PC, now);
        pump(&app.ble, &app.ble_parser, OWNER_BLE, now);
        drain_replies();
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(CHEN_COMM_PERIOD_MS));
    }
}

static HmiValue value_of(int32_t value, bool valid)
{
    const HmiValue v = {value, valid};
    return v;
}

static void fill_hmi(HmiSnapshot *out)
{
    Snapshot snap;
    app_snapshot(&snap);
    memset(out, 0, sizeof(*out));
    out->fields[HMI_BUS_MV] = value_of(snap.battery_mv.value, snap.battery_mv.valid);
    out->fields[HMI_BLE_CONNECTED] = value_of(snap.ble_link ? 1 : 0, true);
    out->fields[HMI_SYSTEM_STATE] = value_of((int32_t)snap.state, true);
    out->fields[HMI_CONTROL_MODE] = value_of((int32_t)snap.owner, true);
    out->fields[HMI_POWER_ENABLED] = value_of(snap.power_stage >= 2u ? 1 : 0, true);
    /* On BENCH/SIM the contact is not wired: the value is unknown, not "clear". */
    out->fields[HMI_ESTOP] = value_of(snap.estop_active ? 1 : 0, snap.estop_monitored);
    out->fields[HMI_FAULT_CODE] = value_of((int32_t)snap.faults, true);
    out->fields[HMI_MOTOR_CMD_L] = value_of(snap.left_cmd, true);
    out->fields[HMI_MOTOR_CMD_R] = value_of(snap.right_cmd, true);
    out->fields[HMI_MOTOR_PWM_L] = value_of(snap.left_out, true);
    out->fields[HMI_MOTOR_PWM_R] = value_of(snap.right_out, true);
    out->fields[HMI_MOTOR_DIRECTION_L] = value_of(snap.left_dir, true);
    out->fields[HMI_MOTOR_DIRECTION_R] = value_of(snap.right_dir, true);
    out->fields[HMI_MOTOR_ENABLED] = value_of(snap.motor_enabled ? 1 : 0, true);
    out->fields[HMI_MOTOR_RPM_L] = value_of(snap.wheel_rpm[0].value, snap.wheel_rpm[0].valid);
    out->fields[HMI_MOTOR_RPM_R] = value_of(snap.wheel_rpm[1].value, snap.wheel_rpm[1].valid);
    out->fields[HMI_SERVO_TARGET_MDEG] = value_of(snap.servo_mdeg, true);
    out->fields[HMI_SERVO_PULSE_US] = value_of(snap.servo_us, true);
    out->fields[HMI_PC_CONNECTED] = value_of(snap.pc_link ? 1 : 0, true);
    out->fields[HMI_VALID_FRAMES] = value_of((int32_t)snap.good_frames, true);
    out->fields[HMI_CRC_ERRORS] = value_of((int32_t)snap.bad_frames, true);
    out->fields[HMI_COMM_TIMEOUTS] = value_of((int32_t)snap.timeouts, true);
    out->fields[HMI_POWER_COMMAND] = value_of(snap.power_enabled ? 1 : 0, true);
    out->fields[HMI_CURRENT_MA] = value_of(0, true);        /* FMT_ABSENT: no sensor */
    /* V3.2 C01: no K1/K2 sense channels. The rows show N/A; never "closed". */
    out->fields[HMI_RELAY_FEEDBACK] = value_of(0, true);    /* FMT_ABSENT */
    out->fields[HMI_K1_MV] = value_of(0, false);
    out->fields[HMI_K2_MV] = value_of(0, false);
    out->fields[HMI_SYSTEM_ERROR] = value_of((int32_t)snap.faults, true);
    out->fields[HMI_IMU] = value_of(snap.imu_ok ? 1 : 0, true);
    out->fields[HMI_VERSION] = value_of(CHEN_FW_VERSION_CODE, true);
    out->fields[HMI_UPTIME_S] = value_of((int32_t)snap.uptime_s, true);
    out->fields[HMI_TASK_HEALTH] = value_of(snap.loop_max_us < CHEN_TASK_DEADLINE_MS * 1000u,
                                            true);
    out->fields[HMI_WATCHDOG] = value_of(board_iwdg_running() ? 1 : 0, true);
    out->fields[HMI_RESET_CAUSE] = value_of((int32_t)snap.reset_cause, true);
}

static bool panel_blit(void *context, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                       const uint8_t *pixels)
{
    (void)context;
    return smoke_panel_blit565(x, y, w, h, pixels);
}

/* Local control from the panel. Every action becomes the same request the BLE
 * link would send, so the safety machine sees one code path. */
static void local_action(Key key)
{
    /* The detail overlay owns CENTER/LEFT; it must not also trigger a local
     * arm/stop/jog action. */
    if (app.hmi.detail) return;
    if (app.hmi.page == HMI_PAGE_MOTOR) {
        if (key == KEY_CENTER) {
            if (app.safety.owner != OWNER_NONE) {
                /* Local STOP is out-of-band and works for PC/BLE/local owners,
                 * even when the request ring is full. */
                app.stop_latch = true;
            } else {
                (void)push_request((uint8_t)OWNER_LOCAL, MSG_ARM, 0u, NULL, 0u);
            }
        } else if (key == KEY_UP || key == KEY_DOWN) {
            const int16_t step = (int16_t)(key == KEY_UP ? BOARD_LOCAL_JOG_PERMILLE
                                                         : -BOARD_LOCAL_JOG_PERMILLE);
            uint8_t payload[4];
            ++app.local_seq;
            protocol_put_u16(payload, (uint16_t)step);
            protocol_put_u16(payload + 2, (uint16_t)step);
            (void)push_request((uint8_t)OWNER_LOCAL, MSG_MOTION, app.local_seq, payload, 4u);
        }
    } else if (app.hmi.page == HMI_PAGE_SERVO) {
        int32_t pulse = (int32_t)app.local_pulse;
        if (key == KEY_UP) pulse += BOARD_LOCAL_SERVO_STEP_US;
        else if (key == KEY_DOWN) pulse -= BOARD_LOCAL_SERVO_STEP_US;
        else if (key == KEY_CENTER) pulse = BOARD_SERVO_CENTER_US;
        else return;
        if (pulse < (int32_t)BOARD_SERVO_MIN_US) pulse = BOARD_SERVO_MIN_US;
        if (pulse > (int32_t)BOARD_SERVO_MAX_US) pulse = BOARD_SERVO_MAX_US;
        app.local_pulse = (uint16_t)pulse;
        uint8_t payload[2];
        protocol_put_u16(payload, (uint16_t)pulse);
        (void)push_request((uint8_t)OWNER_LOCAL, MSG_SERVO, 0u, payload, 2u);
    }
}

static void hmi_task(void *argument)
{
    (void)argument;
    TickType_t tick = xTaskGetTickCount();
    static const HmiDisplay display = {NULL, panel_blit};

    for (;;) {
        heartbeat(2u, HAL_GetTick());
        if (!app.panel_ready) {
            app.panel_ready = smoke_panel_init();
            if (app.panel_ready) hmi_init(&app.hmi);
        }
        if (app.panel_ready) {
            /* Drain the debounced key events produced by the control task. */
            while (app.key_tail != app.key_head) {
                Key event;
                taskENTER_CRITICAL();
                event = (Key)app.key_events[app.key_tail];
                app.key_tail = (uint8_t)((app.key_tail + 1u) % 4u);
                taskEXIT_CRITICAL();
                local_action(event);
                hmi_handle_key(&app.hmi, event);
            }

            HmiSnapshot hmi_snapshot;
            fill_hmi(&hmi_snapshot);
            if (!hmi_render(&app.hmi, &display, &hmi_snapshot)) {
                app.panel_ready = false;
                smoke_panel_set_backlight(false);
                app.backlight = false;   /* keep bookkeeping in step */
            } else if (!app.backlight && !hmi_has_pending(&app.hmi)) {
                smoke_panel_set_backlight(true);
                app.backlight = true;
            }
        }
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(CHEN_HMI_PERIOD_MS));
    }
}

static void telemetry_task(void *argument)
{
    (void)argument;
    TickType_t tick = xTaskGetTickCount();
    for (;;) {
        heartbeat(3u, HAL_GetTick());
        /* Always attempt the broadcast: can_write() reports DEV_UNAVAILABLE when
         * the controller is not running, so a not-ready link costs nothing and
         * a ready one starts streaming immediately. */
        if (app.pc.write != NULL) {
            Snapshot snap;
            app_snapshot(&snap);
            Frame frame = {0};
            frame.type = MSG_STATUS_REPLY;
            frame.length = (uint8_t)SNAPSHOT_STATUS_BYTES;
            snapshot_encode_status(&snap, frame.payload);
            uint8_t wire[PROTOCOL_FRAME_MAX];
            const size_t size = protocol_encode(&frame, wire, sizeof(wire));
            if (size != 0u && app.pc.write(app.pc.context, wire, (unsigned)size) != DEV_OK) {
                taskENTER_CRITICAL();
                ++app.snapshot.dropped_tx;
                taskEXIT_CRITICAL();
            }
        }
        vTaskDelayUntil(&tick, pdMS_TO_TICKS((TickType_t)app.params.value[PARAM_TELEMETRY_MS]));
    }
}

static void diag_task(void *argument)
{
    (void)argument;
    TickType_t tick = xTaskGetTickCount();
    for (;;) {
        const uint32_t now = HAL_GetTick();
        heartbeat(4u, now);

        uint16_t lowest = 0xFFFFu;
        const TaskHandle_t handles[5] = {app.handle_control, app.handle_comm, app.handle_hmi,
                                         app.handle_telemetry, app.handle_diag};
        for (unsigned i = 0; i < 5u; ++i) {
            if (handles[i] == NULL) continue;
            const UBaseType_t free_words = uxTaskGetStackHighWaterMark(handles[i]);
            if ((uint16_t)free_words < lowest) lowest = (uint16_t)free_words;
        }
        app.stack_min_free = lowest;

        /* Five seconds of healthy running proves the image is not in a reset
         * loop; only then is the boot counter cleared (board_panic parks after
         * three consecutive panics). */
        if (app.boot_healthy_ms == 0u && now > 5000u && app.health_mask == HEALTH_ALL) {
            board_boot_mark_healthy();
            app.boot_healthy_ms = now;
            if (param_store_ok()) {
                /* Nothing to do: the block was already validated at boot. */
            }
        }
        vTaskDelayUntil(&tick, pdMS_TO_TICKS(CHEN_DIAG_PERIOD_MS));
    }
}

/* --------------------------------------------------------------------- init */

static void apply_calibration(const Params *params)
{
    /* V1.5.4.2: stored NVM calibration is NOT applied automatically. The
     * nominal 11:1 divider (gain 8864, offset 0) is the trusted default; a
     * stored calibration is preserved on flash and shown via SYS_DIAG/read
     * tools, but only an explicit, verified maintenance procedure may use it.
     * This prevents a historical calibration record from changing the voltage
     * reading (H03/H05) and restores the V1.5.3 nominal behaviour. */
    (void)params;
    (void)board_analog_set_cal(0u, BOARD_ADC_GAIN_MILLI, 0);
}

bool app_init(const Devices *devices, bool can_arm, bool panel_ready)
{
    memset(&app, 0, sizeof(app));
    app.devices = *devices;
    app.panel_ready = panel_ready;
    if (panel_ready) {
        hmi_init(&app.hmi);
        app.backlight = true;
    }

    /* Parameters: flash copy when valid, defaults otherwise. A blank sector is
     * not a fault - a first boot is normal. */
    params_defaults(&app.params);
    (void)param_store_load(&app.params);
    app.nvm_load_status = param_store_load_status();
    app.nvm_calibration_ignored =
        app.nvm_load_status == (uint8_t)PARAM_LOAD_LEGACY ||
        app.nvm_load_status == (uint8_t)PARAM_LOAD_LEGACY_FULL ||
        app.params.value[PARAM_VBUS_GAIN_MILLI] != BOARD_ADC_GAIN_MILLI ||
        app.params.value[PARAM_VBUS_OFFSET_MV] != 0;
    apply_calibration(&app.params);
    power_monitor_init(&app.power, HAL_GetTick(), POWER_MONITOR_STARTUP_WAIT_MS,
                       POWER_MONITOR_INVALID_GRACE_MS, POWER_MONITOR_RECOVER_MS);

    safety_begin(&app.safety);
    uint32_t boot_faults = 0u;
    if ((board_reset_cause() & BOARD_RST_IWDG) != 0u ||
        (board_reset_cause() & BOARD_RST_WWDG) != 0u) {
        boot_faults |= FAULT_WATCHDOG;
    }
    if ((board_reset_cause() & BOARD_RST_FAULT) != 0u) boot_faults |= FAULT_DEVICE;
    safety_note_boot_faults(&app.safety, boot_faults);

    snapshot_clear(&app.snapshot);
    app.last_deny = 0xFFu;
    app.last_revision = app.params.revision;
    app.snapshot.state = app.safety.state;
    app.snapshot.faults = app.safety.faults;
    app.snapshot.reset_cause = (uint8_t)board_reset_cause();
    app.snapshot.boot_count = (uint16_t)board_boot_count();

    chassis_init(&app.chassis, (int16_t)app.params.value[PARAM_MOTOR_LIMIT],
                 (uint16_t)app.params.value[PARAM_MOTOR_RAMP],
                 (uint16_t)app.params.value[PARAM_REVERSAL_TICKS]);
    chassis_configure_stall(&app.chassis, (uint16_t)app.params.value[PARAM_STALL_PWM],
                            (uint16_t)app.params.value[PARAM_STALL_MS], 0u, 0u);

    const ServoCal cal = {.min_mdeg = BOARD_SERVO_MIN_MDEG, .center_mdeg = BOARD_SERVO_CENTER_MDEG,
                          .max_mdeg = BOARD_SERVO_MAX_MDEG, .min_us = BOARD_SERVO_MIN_US,
                          .center_us = BOARD_SERVO_CENTER_US, .max_us = BOARD_SERVO_MAX_US};
    (void)servo_init(&app.servo, &cal, (uint16_t)app.params.value[PARAM_SERVO_SLEW_US]);
    app.local_pulse = BOARD_SERVO_CENTER_US;

    app.speed_loop_on = app.params.value[PARAM_SPEED_LOOP] != 0;
    for (unsigned wheel = 0; wheel < 2u; ++wheel) {
        speed_loop_init(&app.speed[wheel], app.speed_loop_on,
                        app.params.value[PARAM_MOTOR_MAX_RPM],
                        (int16_t)app.params.value[PARAM_MOTOR_LIMIT],
                        app.params.value[PARAM_PID_KP], app.params.value[PARAM_PID_KI],
                        app.params.value[PARAM_PID_KD]);
        speed_loop_set_feedback_ready(&app.speed[wheel], board_encoder_ready());
    }

    app.pc = board_pc_transport();
    app.pc_ready = board_pc_ready();
    app.ble = board_ble_transport();
    app.ble_ready = board_ble_ready();
    debug_init(&app.debug, &app.params, &app.safety, &app.snapshot, app_snapshot);

    const bool outputs_off = app.devices.power == NULL ||
                             app.devices.power(app.devices.context, false) == DEV_OK;
    /* Self test passes only when the safe output state and the link that the
     * profile needs are both available. */
    /* A failed motor-PWM init must not stop the LCD/PC/BLE/diagnostics, but it
     * must not allow an ARM either. Self-test fails and the app still starts. */
    safety_self_test(&app.safety, outputs_off && board_pwm_ready() &&
                                  (can_arm || CHEN_PROFILE == CHEN_SIM));
    app.snapshot.state = app.safety.state;
    return outputs_off;
}

void app_start(void)
{
    app.handle_control = xTaskCreateStatic(control_task, "control", CHEN_STACK_CONTROL, NULL,
                                           CHEN_PRIO_CONTROL, app.control_stack,
                                           &app.control_tcb);
    app.handle_comm = xTaskCreateStatic(comm_task, "comm", CHEN_STACK_COMM, NULL,
                                        CHEN_PRIO_COMM, app.comm_stack, &app.comm_tcb);
    app.handle_hmi = xTaskCreateStatic(hmi_task, "hmi", CHEN_STACK_HMI, NULL,
                                       CHEN_PRIO_HMI, app.hmi_stack, &app.hmi_tcb);
    app.handle_telemetry = xTaskCreateStatic(telemetry_task, "telemetry",
                                             CHEN_STACK_TELEMETRY, NULL, CHEN_PRIO_TELEMETRY,
                                             app.telemetry_stack, &app.telemetry_tcb);
    app.handle_diag = xTaskCreateStatic(diag_task, "diag", CHEN_STACK_DIAG, NULL,
                                        CHEN_PRIO_DIAG, app.diag_stack, &app.diag_tcb);
    /* A missing task means the stack array or TCB was rejected; starting with a
     * partial system is worse than stopping here. */
    if (app.handle_control == NULL || app.handle_comm == NULL || app.handle_hmi == NULL ||
        app.handle_telemetry == NULL || app.handle_diag == NULL) {
        board_fatal();
    }

#if CHEN_FEATURE_IWDG
    /* Started only once the scheduler is about to run, so the start-up path is
     * not racing the watchdog. */
    board_iwdg_start(CHEN_IWDG_TIMEOUT_MS);
#endif
}
