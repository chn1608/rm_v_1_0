/* chen_bot_v_1_0 application core, V1.5.2.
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
    uint32_t session;        /* safety session captured at enqueue */
    uint32_t epoch;          /* invalidated by STOP/state loss */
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
    volatile uint32_t epoch;
    /* Reply ring: producer is control, consumer is comm. */
    ReplySlot replies[REP_RING];
    volatile unsigned rep_head, rep_tail;

    /* STOP/DISARM arrive out of band: the comm task latches them here and the
     * control task consumes the latch before anything else in its tick. */
    volatile bool stop_latch;

    /* Task heartbeats, milliseconds. */
    volatile uint32_t beat[5];
    volatile bool beat_seen[5];
    volatile uint8_t health_mask;
    volatile uint16_t stack_min_free;

    /* Encoder accumulation over the telemetry window. */
    int32_t enc_counts[2];
    uint32_t enc_stamp_ms;
    int32_t rpm[2];
    bool rpm_valid[2];

    /* BMI088 raw counts, refreshed at the telemetry rate. */
    int16_t imu_accel[3];
    int16_t imu_gyro[3];
    int16_t imu_temp_centi;
    bool imu_ok;
    uint32_t imu_stamp_ms;
    uint32_t enc_still_ms[2];
    bool speed_loop_on;
    uint32_t motor_faults;   /* local motor-only latch (stall/encoder/driver) */
    bool estop_configured;   /* RUN: NC2/PE2 has been observed healthy */
    bool estop_startup_open; /* PE2 was open before it was ever healthy */
    /* First-cause diagnostic for the most recent non-zero motion event. It is
     * preserved across STOP and cleared only by a new ARM/session. */
    bool diag_valid;
    bool diag_pending;
    uint8_t diag_cause;
    uint8_t diag_detail;
    uint8_t diag_wheel;
    uint8_t diag_owner;
    uint16_t diag_seq;
    int16_t diag_left_req;
    int16_t diag_right_req;
    uint32_t diag_ms;
    bool diag_req_pending;
    uint8_t diag_req_source;
    uint16_t diag_req_seq;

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

void app_request_stop(void)
{
    taskENTER_CRITICAL();
    app.stop_latch = true;
    taskEXIT_CRITICAL();
}

static void publish(const Snapshot *s)
{
    taskENTER_CRITICAL();
    app.snapshot = *s;
    taskEXIT_CRITICAL();
}

static void heartbeat(unsigned index, uint32_t now)
{
    app.beat[index] = now;
    app.beat_seen[index] = true;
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
        if (length != 0u) memcpy(slot->payload, payload, length);
        app.req_head = next;
        ok = true;
    }
    taskEXIT_CRITICAL();
    return ok;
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

/* Drop everything already queued and advance the epoch. A STOP or a loss of
 * authority must never be followed by replayed motion/servo commands. */
static void invalidate_requests(void)
{
    taskENTER_CRITICAL();
    app.req_tail = app.req_head;
    ++app.epoch;
    taskEXIT_CRITICAL();
}

/* Motor-local latch: the servo session/owner stays alive, but motors stop.
 * STOP/DISARM, a new ARM, or PE3 recovery clears it. This deliberately does
 * not call safety_soft_fault(), which would disarm the whole steering session. */
static void motor_fault_set(uint32_t bits)
{
    bits &= (uint32_t)(FAULT_STALL | FAULT_ENCODER);
    if (bits == 0u) return;
    app.motor_faults |= bits;
    app.safety.faults |= bits;
    app.safety.motion_permitted = false;
    app.safety.motion_timeout_armed = false;
    app.safety.left = 0;
    app.safety.right = 0;
}

static void motor_fault_clear(uint32_t now)
{
    app.motor_faults = 0u;
    app.safety.faults &= ~(uint32_t)(FAULT_STALL | FAULT_ENCODER);
    app.enc_still_ms[0] = 0u;
    app.enc_still_ms[1] = 0u;
    chassis_stall_release(&app.chassis, now);
    board_encoder_reset_total();
    speed_loop_abort(&app.speed[0]);
    speed_loop_abort(&app.speed[1]);
}

static void motor_diag_clear(void)
{
    app.diag_valid = false;
    app.diag_pending = false;
    app.diag_cause = MOTOR_CAUSE_NONE;
    app.diag_detail = 0u;
    app.diag_wheel = 0xFFu;
    app.diag_owner = (uint8_t)OWNER_NONE;
    app.diag_seq = 0u;
    app.diag_left_req = 0;
    app.diag_right_req = 0;
    app.diag_ms = 0u;
}

static void motor_diag_begin(int16_t left, int16_t right, uint16_t sequence,
                             Owner owner, uint32_t now)
{
    if (app.diag_valid || app.diag_pending) return;
    app.diag_pending = true;
    app.diag_wheel = (uint8_t)((left != 0 && right != 0) ? 2u : (right != 0 ? 1u : 0u));
    app.diag_owner = (uint8_t)owner;
    app.diag_seq = sequence;
    app.diag_left_req = left;
    app.diag_right_req = right;
    app.diag_ms = now;
}

static void motor_diag_set(uint8_t cause, uint8_t detail, uint32_t now)
{
    if (app.diag_valid) return;
    app.diag_valid = true;
    app.diag_pending = false;
    app.diag_cause = cause;
    app.diag_detail = detail;
    app.diag_ms = now;
}

static void motor_diag_output_ok(uint32_t now)
{
    if (!app.diag_valid) {
        motor_diag_set(MOTOR_CAUSE_OK, 0u, now);
    } else if (app.diag_cause == MOTOR_CAUSE_POWER_WAIT) {
        /* Normal K2->K1 wait is not a failure once a non-zero output appears. */
        app.diag_cause = MOTOR_CAUSE_OK;
        app.diag_ms = now;
    }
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
        app_request_stop();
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

static SafetyInputs gather_inputs(uint32_t now, const Reading *battery)
{
    SafetyInputs in = {0};
    /* If the independent watchdog could not be started, keep telemetry/LCD
     * alive for diagnosis but refuse to arm/drive. Do not call board_fatal()
     * before the scheduler: the first field build did that and produced a
     * completely silent board. */
    in.interlocks_valid = board_iwdg_running() || !CHEN_FEATURE_IWDG;

    /* BLE liveness: transport ready plus a recent application frame. The LINK
     * pin is reported as a diagnostic only, because its polarity is confirmed
     * while STA's is not (V3.0 §12.2 B-01). */
    uint32_t link_window = (uint32_t)app.params.value[PARAM_LINK_TIMEOUT_MS];
    if (link_window < CHEN_LINK_DEGRADE_MS) link_window = CHEN_LINK_DEGRADE_MS;
    in.ble_connected = app.ble_ready;
    in.ble_link = app.ble_ready && link_recent(app.last_ble_rx_ms, now, link_window);
    /* V1.5.1: the wired PC link is a remote controller too. It is only healthy
     * while application frames actually arrive, so pulling the cable has the
     * same 500 ms / 10 s supervision as BLE. */
    in.pc_link = app.pc_ready && link_recent(app.last_pc_rx_ms, now, link_window);

    /* Use the reading acquired in this control tick, not the previous
     * published snapshot. The ADC path itself remains the successful frozen
     * implementation; only the safety/consumer sample age is corrected. */
    in.voltage_valid = battery != NULL && battery->valid &&
                       (uint32_t)(now - battery->time_ms) <= CHEN_BUS_SAMPLE_MAX_AGE_MS;
    in.power_ok = true;
    if (in.voltage_valid) {
        const int32_t mv = battery->value;
        in.power_ok = mv >= app.params.value[PARAM_VBAT_MIN_MV] &&
                      mv <= BOARD_VBAT_OVERVOLT_MV &&
                      mv <= app.params.value[PARAM_VBAT_MAX_MV];
    }

#if CHEN_FEATURE_ESTOP_INPUT
    /* Every real-output profile reads the LA38 NC2 contact on PE2. SIM reports
     * "not monitored" instead of guessing. Arming remains gated by the app's
     * NC2 policy (configured contact => global e-stop; unconfigured => fallback
     * with hardware NC1) so a bench cannot silently bypass a wired e-stop. */
    if (CHEN_REAL_OUTPUTS) {
        in.estop_monitored = true;
        in.estop = !board_estop_healthy();
    }
#endif
    return in;
}

/* RUN e-stop policy with a defined not-fitted fallback.
 *
 * V1.5.4.3 put PE2 only in the motor path, so an open/unwired NC2 could block
 * the motors while leaving the servo alive and could also let the relay request
 * reappear after an e-stop. V1.5.4.4 observes the NC2 contact first:
 *   - once healthy, it is a real e-stop (global fault + power off);
 *   - if it has never been healthy, it is reported but not used as a hidden
 *     arming interlock (hardware NC1 remains the primary cut);
 *   - if it was open at boot and later closes, treat that as a release and
 *     require a fresh ARM (no auto power/motion).
 * A missing NC2 cannot be software-invented; the diagnostic exposes the flag. */
static void estop_policy(SafetyInputs *in, uint32_t now)
{
#if CHEN_FEATURE_ESTOP_INPUT
    if (!in->estop_monitored) return;
    if (!in->estop) {
        if (!app.estop_configured) {
            app.estop_configured = true;
            if (app.estop_startup_open) {
                app.estop_startup_open = false;
                if (app.diag_pending) motor_diag_set(MOTOR_CAUSE_ESTOP, 0u, now);
                safety_stop(&app.safety);
                invalidate_requests();
                motor_fault_clear(now);
            }
        }
        return;
    }
    if (!app.estop_configured) {
        app.estop_startup_open = true;
        return;
    }
    if (app.safety.state != ESTOP) {
        if (app.diag_pending) motor_diag_set(MOTOR_CAUSE_ESTOP, 0u, now);
        safety_trip(&app.safety, FAULT_ESTOP);
        invalidate_requests();
        motor_fault_clear(now);
    }
#else
    (void)in;
    (void)now;
#endif
}

static void encoder_update(uint32_t now)
{
    (void)now;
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
    }
}

/* Per-wheel encoder supervision. Only the wheel whose own output is significant
 * is judged; a zero/under-threshold wheel must never be labelled stalled just
 * because the other wheel is driven. A valid zero RPM while driving is a real
 * stall signal; an invalid/never-sampled feedback is a separate local fault.
 * The motor latch leaves the steering session and servo authority alive. */
static void encoder_watch(uint32_t now)
{
    /* First-round open-loop bench has no encoder wires (F16). Feedback
     * supervision is a closed-loop feature; open-loop must not be blocked by
     * an unconnected counter simply reporting zero. Closed-loop still stops
     * the motor on invalid/missing feedback via speed_loop_step. */
    if (!app.speed_loop_on) {
        app.enc_still_ms[0] = 0u;
        app.enc_still_ms[1] = 0u;
        return;
    }
    if (!board_encoder_ready()) {
        app.enc_still_ms[0] = 0u;
        app.enc_still_ms[1] = 0u;
        return;
    }
    if (!safety_active(&app.safety)) {
        app.enc_still_ms[0] = 0u;
        app.enc_still_ms[1] = 0u;
        return;
    }
    for (unsigned wheel = 0; wheel < 2u; ++wheel) {
        const int16_t out = chassis_wheel(&app.chassis, wheel);
        const int16_t magnitude = (int16_t)(out < 0 ? -out : out);
        const bool driving = magnitude >= 500;
        const bool no_feedback = !app.rpm_valid[wheel] || app.rpm[wheel] == 0;
        if (driving && no_feedback && app.motor_faults == 0u) {
            if (app.enc_still_ms[wheel] == 0u) app.enc_still_ms[wheel] = now;
        } else {
            app.enc_still_ms[wheel] = 0u;
        }
    }
    for (unsigned wheel = 0; wheel < 2u; ++wheel) {
        if (app.enc_still_ms[wheel] != 0u && now - app.enc_still_ms[wheel] >= 1000u) {
            if (app.diag_pending) motor_diag_set(MOTOR_CAUSE_FEEDBACK, 2u, now);
            motor_fault_set(FAULT_ENCODER);
            app.enc_still_ms[wheel] = 0u;
        }
    }
}

static void build_motor_diag(Frame *reply, uint16_t sequence,
                             const Snapshot *snap, const SafetyInputs *in,
                             uint32_t now);

static void control_step(uint32_t now)
{
    heartbeat(0u, now);

    /* STOP/DISARM is out-of-band and must win before any acquisition that can
     * block (ADC, SPI/IMU, key filtering). The power-stage sequence is still
     * advanced later in this tick, preserving the normal K1/K2 order. */
    if (app.stop_latch) {
        taskENTER_CRITICAL();
        app.stop_latch = false;
        taskEXIT_CRITICAL();
        safety_stop(&app.safety);
        invalidate_requests();
        motor_fault_clear(now);
        (void)board_motor_enable(false);
    }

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

    /* IMU: raw counts only. A part that does not answer WHO_AM_I stays
     * "absent" (imu_ok false) instead of producing plausible zeros. */
    if (now - app.imu_stamp_ms >= CHEN_TELEMETRY_PERIOD_MS) {
        BoardImu imu;
        app.imu_stamp_ms = now;
        app.imu_ok = board_imu_ready();
        if (board_imu_read(&imu) && imu.valid) {
            for (unsigned axis = 0; axis < 3u; ++axis) {
                app.imu_accel[axis] = imu.accel[axis];
                app.imu_gyro[axis] = imu.gyro[axis];
            }
            app.imu_temp_centi = imu.temp_centi;
        }
    }

    for (unsigned wheel = 0; wheel < 2u; ++wheel) {
        snap.wheel_rpm[wheel] = (Reading){app.rpm[wheel], now, DATA_MEASURED,
                                          app.rpm_valid[wheel]};
    }

    SafetyInputs in = gather_inputs(now, &snap.battery_mv);
    estop_policy(&in, now);

    /* A STOP that arrived while ADC/IMU was running must win before requests
     * and before any power/output write in this tick. */
    if (app.stop_latch) {
        taskENTER_CRITICAL();
        app.stop_latch = false;
        taskEXIT_CRITICAL();
        safety_stop(&app.safety);
        invalidate_requests();
        motor_fault_clear(now);
        (void)board_motor_enable(false);
    }

    /* PE3 clears a latched hard fault. It is rejected while active; if NC2 has
     * been observed healthy, PE3 cannot clear an e-stop while the contact is
     * still open. */
    if (reenable_press(now)) {
        const bool estop_ok = !(in.estop_monitored && app.estop_configured && in.estop);
        if (safety_reenable(&app.safety, estop_ok, in.interlocks_valid, now)) {
            motor_fault_clear(now);
            invalidate_requests();
        }
    }

    const bool active_before_step = safety_active(&app.safety);
    safety_step(&app.safety, in, now);
    if (active_before_step && !safety_active(&app.safety)) {
        if (app.safety.state == STANDBY) {
            /* Soft disarm/link loss keeps the power stage for the long window;
             * hold the present servo pulse instead of continuing an old target
             * or snapping to centre. A new explicit SERVO is still required. */
            const uint16_t held = servo_output_us(&app.servo);
            app.safety.servo_us = held;
            app.safety.servo_valid = held != 0u;
        }
        motor_fault_clear(now);
        invalidate_requests();
    }

    /* Requests from the links and from the panel are applied by this task and
     * only by this task. At most 8 are handled per tick so STOP/control keep
     * their deadline; queued commands from a previous session/epoch are stale. */
    const bool active_before_requests = safety_active(&app.safety);
    Request req;
    unsigned processed = 0u;
    while (processed < 8u && pop_request(&req)) {
        ++processed;
        if (req.type == MSG_MOTOR_DIAG) {
            /* Answer from the completed control tick so inputs, gates and the
             * delivered outputs/CCR belong to the same sample. */
            app.diag_req_source = req.source;
            app.diag_req_seq = req.sequence;
            app.diag_req_pending = true;
            continue;
        }
        if (req.epoch != app.epoch ||
            ((req.type == MSG_MOTION || req.type == MSG_SERVO) &&
             req.session != app.safety.session)) {
            Frame stale;
            debug_nak(&stale, req.sequence, ACK_STATE);
            push_reply(req.source == (uint8_t)OWNER_PC ? LINK_PC : LINK_BLE, &stale);
            continue;
        }
        Frame frame = {0};
        frame.type = req.type;
        frame.length = req.length;
        frame.sequence = req.sequence;
        memcpy(frame.payload, req.payload, req.length);
        Frame reply;
        debug_apply(&app.debug, (Owner)req.source, &frame, &in, now, &reply);
        push_reply(req.source == (uint8_t)OWNER_PC ? LINK_PC : LINK_BLE, &reply);
        if (req.type == MSG_MOTION && req.length == 4u) {
            const int16_t dl = (int16_t)protocol_u16(req.payload);
            const int16_t dr = (int16_t)protocol_u16(req.payload + 2);
            if (dl != 0 || dr != 0) {
                motor_diag_begin(dl, dr, req.sequence, (Owner)req.source, now);
                if (reply.type == MSG_NAK) {
                    const uint8_t reason = reply.payload[0];
                    if (req.source == (uint8_t)OWNER_BLE &&
                        reason == (uint8_t)ACK_DENIED) {
                        motor_diag_set(MOTOR_CAUSE_BLE_ISOLATED, reason, now);
                    } else {
                        motor_diag_set(MOTOR_CAUSE_REJECTED, reason, now);
                    }
                }
            }
        }
        safety_step(&app.safety, in, now);
    }
    if (!active_before_requests && safety_active(&app.safety)) {
        motor_fault_clear(now);       /* fresh ARM: clear local latch */
        motor_diag_clear();           /* first cause belongs to the previous session */
    } else if (active_before_requests && !safety_active(&app.safety)) {
        if (app.safety.state == STANDBY) {
            const uint16_t held = servo_output_us(&app.servo);
            app.safety.servo_us = held;
            app.safety.servo_valid = held != 0u;
        }
        motor_fault_clear(now);
        invalidate_requests();
    }

    const bool armed = safety_active(&app.safety) && CHEN_REAL_OUTPUTS;
    const bool power_closed = board_power_ready();

    /* Steering: hold the centre pulse until the servo rail is actually up, so
     * closing K2 never makes the wheels twitch (V3.0 §6.6 step 1). */
    int32_t servo_mdeg = BOARD_SERVO_CENTER_MDEG;
    if (power_closed && app.safety.servo_us != 0u) {
        const int32_t offset = (int32_t)app.safety.servo_us - (int32_t)BOARD_SERVO_CENTER_US;
        servo_mdeg = offset * 180000 / (int32_t)(BOARD_SERVO_MAX_US - BOARD_SERVO_MIN_US);
    }
    (void)servo_target(&app.servo, servo_mdeg);
    servo_step(&app.servo);
    const uint16_t pulse = servo_output_us(&app.servo);

    /* Motor drive. Supply/e-stop are direct per-tick permits here; only a
     * genuine driver/encoder failure is latched. Invalid voltage clears the
     * target so a returning ADC sample cannot resurrect an old command. */
    if (safety_active(&app.safety) && !in.voltage_valid) {
        app.safety.left = 0;
        app.safety.right = 0;
        app.safety.motion_timeout_armed = false;
    }
    bool motor_permit = chassis_motor_permit(
        armed, power_closed, in.voltage_valid, in.power_ok,
        in.estop_monitored && app.estop_configured, in.estop,
        app.motor_faults != 0u);
    int16_t target_left = motor_permit ? app.safety.left : 0;
    int16_t target_right = motor_permit ? app.safety.right : 0;
    const int16_t requested_left = target_left;
    const int16_t requested_right = target_right;
    const uint32_t dt_ms = CHEN_CONTROL_PERIOD_MS;
    target_left = speed_loop_step(&app.speed[0], target_left, app.rpm[0],
                                  app.rpm_valid[0], dt_ms);
    target_right = speed_loop_step(&app.speed[1], target_right, app.rpm[1],
                                   app.rpm_valid[1], dt_ms);
    if (app.speed_loop_on &&
        ((requested_left != 0 && speed_loop_invalid(&app.speed[0])) ||
         (requested_right != 0 && speed_loop_invalid(&app.speed[1])))) {
        if (app.diag_pending) motor_diag_set(MOTOR_CAUSE_FEEDBACK, 3u, now);
        motor_fault_set(FAULT_ENCODER);
        motor_permit = false;
    }
    if (!motor_permit) {
        target_left = 0;
        target_right = 0;
    }

    /* The chassis ramps while permitted; STOP/fault/not-ready immediately
     * zeros it. */
    (void)chassis_set_wheels_at(&app.chassis, target_left, target_right,
                                motor_permit, now);
    if (chassis_stall_tripped(&app.chassis)) {
        if (app.diag_pending) motor_diag_set(MOTOR_CAUSE_OUTPUT_BUDGET, 0u, now);
        motor_fault_set(FAULT_STALL);
    }
    encoder_watch(now);

    /* Power stage: the request comes from the safety machine, never from a
     * command frame. */
    if (app.stop_latch) {
        taskENTER_CRITICAL();
        app.stop_latch = false;
        taskEXIT_CRITICAL();
        safety_stop(&app.safety);
        invalidate_requests();
        motor_fault_clear(now);
        (void)board_motor_enable(false);
    }
    const bool want_power = safety_want_power(&app.safety);
    if (app.devices.power != NULL) {
        if (app.devices.power(app.devices.context, want_power) != DEV_OK && want_power) {
            safety_trip(&app.safety, FAULT_DEVICE);
        }
    }
    const bool power_ready = board_power_ready();
    if (app.stop_latch) {
        taskENTER_CRITICAL();
        app.stop_latch = false;
        taskEXIT_CRITICAL();
        safety_stop(&app.safety);
        invalidate_requests();
        motor_fault_clear(now);
        (void)board_motor_enable(false);
    }
    const bool final_armed = safety_active(&app.safety) && CHEN_REAL_OUTPUTS;
    const bool final_permit = chassis_motor_permit(
        final_armed, power_ready, in.voltage_valid, in.power_ok,
        in.estop_monitored && app.estop_configured, in.estop,
        app.motor_faults != 0u);
    int16_t left = final_permit ? chassis_wheel(&app.chassis, 0u) : 0;
    int16_t right = final_permit ? chassis_wheel(&app.chassis, 1u) : 0;
    bool motor_output_ok = false;
    if (final_permit) {
        DeviceResult motor_result = DEV_UNAVAILABLE;
        if (app.devices.motor != NULL) {
            motor_result = app.devices.motor(app.devices.context, left, right);
        }
        if (motor_result == DEV_OK && board_motor_enable(true)) {
            motor_output_ok = true;
        } else {
            (void)board_motor_enable(false);
            if (app.devices.motor != NULL) {
                (void)app.devices.motor(app.devices.context, 0, 0);
            }
            motor_fault_set(FAULT_STALL);
            if (app.diag_pending) motor_diag_set(MOTOR_CAUSE_DRIVER_FAIL, 0u, now);
            left = 0;
            right = 0;
        }
    }
    if (!motor_output_ok) {
        (void)board_motor_enable(false);
        if (app.devices.motor != NULL) {
            (void)app.devices.motor(app.devices.context, 0, 0);
        }
        left = 0;
        right = 0;
    }
    if (motor_output_ok && (left != 0 || right != 0)) {
        motor_diag_output_ok(now);
    } else if (app.diag_pending && !app.diag_valid) {
        if (!safety_active(&app.safety)) {
            motor_diag_set(MOTOR_CAUSE_NOT_ARMED, 0u, now);
        } else if (!in.voltage_valid) {
            motor_diag_set(MOTOR_CAUSE_VOLTAGE_INVALID, 0u, now);
        } else if (!in.power_ok) {
            motor_diag_set(MOTOR_CAUSE_VOLTAGE_RANGE, 0u, now);
        } else if ((app.motor_faults & FAULT_ENCODER) != 0u) {
            motor_diag_set(MOTOR_CAUSE_FEEDBACK, 1u, now);
        } else if ((app.motor_faults & FAULT_STALL) != 0u) {
            motor_diag_set(MOTOR_CAUSE_MOTOR_LATCH, 1u, now);
        } else if (!power_ready) {
            motor_diag_set(MOTOR_CAUSE_POWER_WAIT, 0u, now);
        } else if (!board_pwm_ready()) {
            motor_diag_set(MOTOR_CAUSE_PWM_NOT_READY, 0u, now);
        } else if (left == 0 && right == 0 &&
                   app.safety.left == 0 && app.safety.right == 0) {
            motor_diag_set(MOTOR_CAUSE_MOTION_TIMEOUT, 0u, now);
        } else if (!motor_output_ok) {
            motor_diag_set(MOTOR_CAUSE_DRIVER_FAIL, 0u, now);
        }
    }
    if (app.devices.servo != NULL && CHEN_REAL_OUTPUTS) {
        (void)app.devices.servo(app.devices.context, pulse);
    }

    /* Relay contact inference from the two sense channels. */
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

    snap.state = app.safety.state;
    snap.owner = app.safety.owner;
    snap.faults = app.safety.faults;
    snap.session = app.safety.session;
    snap.arm_count = app.safety.arm_count;
    snap.motion_permitted = safety_active(&app.safety) && motor_output_ok;
    snap.left_cmd = app.safety.left;
    snap.right_cmd = app.safety.right;
    snap.left_out = left;
    snap.right_out = right;
    snap.motor_enabled = motor_state.enabled;
    snap.left_pwm_ccr = motor_state.left_ccr;
    snap.right_pwm_ccr = motor_state.right_ccr;
    snap.left_dir = motor_state.left_dir;
    snap.right_dir = motor_state.right_dir;
    snap.servo_us = pulse;
    snap.servo_mdeg = servo_command_mdeg(&app.servo);
    snap.power_enabled = power_ready || board_power_closed();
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
    snap.nvm_ok = param_store_ok();
    snap.stall_ms = chassis_stall_ms(&app.chassis);
    snap.link_stage = safety_link_stage(&app.safety);
    snap.pc_link = app.pc_ready && link_recent(app.last_pc_rx_ms, now,
                                               (uint32_t)app.params.value[PARAM_LINK_TIMEOUT_MS]);
    snap.good_frames = app.pc_parser.good + app.ble_parser.good;
    snap.bad_frames = app.pc_parser.bad + app.ble_parser.bad;
    snap.timeouts = app.pc_parser.expired + app.ble_parser.expired;
    snap.loop_max_us = app.loop_max_us;
    snap.health_mask = app.health_mask;
    snap.stack_min_free = app.stack_min_free;
    snap.reset_cause = (uint8_t)board_reset_cause();
    snap.boot_count = (uint16_t)board_boot_count();
    publish(&snap);
    if (app.diag_req_pending) {
        Frame reply;
        build_motor_diag(&reply, app.diag_req_seq, &snap, &in, now);
        push_reply(app.diag_req_source == (uint8_t)OWNER_PC ? LINK_PC : LINK_BLE, &reply);
        app.diag_req_pending = false;
    }
}

#ifdef CHEN_HOST_TEST
void app_control_tick(uint32_t now) { control_step(now); }
void app_test_frame(Owner source, const Frame *request)
{
    on_frame((void *)(uintptr_t)source, request);
}
void app_test_motor_diag(Frame *reply)
{
    Snapshot s;
    app_snapshot(&s);
    const uint32_t now = HAL_GetTick();
    SafetyInputs in = gather_inputs(now, &s.battery_mv);
    build_motor_diag(reply, 0u, &s, &in, now);
}
#endif

/* -------------------------------------------------------------------- tasks */

static void control_task(void *argument)
{
    (void)argument;
    TickType_t tick = xTaskGetTickCount();
    for (;;) {
        const uint32_t start_cycles = board_cycles();
        const uint32_t start = HAL_GetTick();
        control_step(start);
        const uint32_t elapsed_us = board_cycles_to_us(board_cycles() - start_cycles);
        if (elapsed_us > app.loop_max_us) app.loop_max_us = elapsed_us;

        /* Health mask and watchdog: feed only when every task has checked in
         * inside its own window (V1.5.0 §7.1). */
        const uint32_t now = HAL_GetTick();
        uint8_t mask = 0u;
        if (app.beat_seen[0] && now - app.beat[0] < CHEN_HEALTH_CONTROL_MS) mask |= SNAP_HEALTH_CONTROL;
        if (app.beat_seen[1] && now - app.beat[1] < CHEN_HEALTH_COMM_MS) mask |= SNAP_HEALTH_COMM;
        if (app.beat_seen[2] && now - app.beat[2] < CHEN_HEALTH_HMI_MS) mask |= SNAP_HEALTH_HMI;
        if (app.beat_seen[3] && now - app.beat[3] < CHEN_HEALTH_TELEMETRY_MS) mask |= SNAP_HEALTH_TELEMETRY;
        if (app.beat_seen[4] && now - app.beat[4] < CHEN_HEALTH_DIAG_MS) mask |= SNAP_HEALTH_DIAG;
        app.health_mask = mask;
        if (mask == HEALTH_ALL) {
            board_iwdg_feed();
        }
        if (elapsed_us > CHEN_TASK_DEADLINE_MS * 1000u) {
            safety_soft_fault(&app.safety, FAULT_OVERRUN);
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
    out->fields[HMI_POWER_ENABLED] = value_of(snap.power_enabled ? 1 : 0, true);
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

/* V1.5.4.4 minimal read-only first-cause snapshot. This is the only added
 * command; it does not refresh motion, clear a latch, or alter STATUS/VERSION. */
static void build_motor_diag(Frame *reply, uint16_t sequence,
                             const Snapshot *snap, const SafetyInputs *in,
                             uint32_t now)
{
    BoardMotorState motor;
    memset(&motor, 0, sizeof(motor));
    board_motor_get_state(&motor);
    const uint8_t power_stage = board_power_ready() ? 2u :
                                (board_power_closed() ? 1u : 0u);

    const bool armed = safety_active(&app.safety) && CHEN_REAL_OUTPUTS;
    const bool gate_now = chassis_motor_permit(
        armed, board_power_ready(), in->voltage_valid, in->power_ok,
        in->estop_monitored && app.estop_configured, in->estop,
        app.motor_faults != 0u);
    uint8_t flags1 = 0u;
    if (armed) flags1 |= 0x01u;
    if (motor.enabled) flags1 |= 0x02u;
    if (board_pwm_ready()) flags1 |= 0x04u;
    if (in->estop_monitored) flags1 |= 0x08u;
    if (in->estop) flags1 |= 0x10u;
    if (app.estop_configured) flags1 |= 0x20u;
    if (app.speed_loop_on) flags1 |= 0x40u;
    if (board_encoder_ready()) flags1 |= 0x80u;

    uint8_t feedback = 0u;
    if (app.rpm_valid[0]) feedback |= 0x01u;
    if (app.rpm_valid[1]) feedback |= 0x02u;
    if (app.speed_loop_on) feedback |= 0x04u;

    uint8_t flags2 = 0u;
    if (gate_now) flags2 |= 0x01u;
    if (board_power_ready()) flags2 |= 0x02u;
    if (chassis_stall_tripped(&app.chassis)) flags2 |= 0x04u;
    if (app.diag_valid) flags2 |= 0x08u;
    if (app.diag_pending) flags2 |= 0x10u;

    uint16_t age = 0xFFFFu;
    if (snap->battery_mv.valid && snap->battery_mv.time_ms <= now) {
        const uint32_t delta = now - snap->battery_mv.time_ms;
        age = delta > 0xFFFFu ? 0xFFFFu : (uint16_t)delta;
    }

    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_MOTOR_DIAG_REPLY;
    reply->sequence = sequence;
    reply->length = (uint8_t)MOTOR_DIAG_BYTES;
    uint8_t *p = reply->payload;
    p[0] = MOTOR_DIAG_VERSION;
    p[1] = (uint8_t)CHEN_PROFILE;
    p[2] = (uint8_t)app.safety.state;
    p[3] = (uint8_t)app.safety.owner;
    protocol_put_u32(p + 4, app.safety.faults);
    p[8] = app.diag_cause;
    p[9] = app.diag_detail;
    p[10] = app.diag_wheel;
    p[11] = app.diag_owner;
    protocol_put_u16(p + 12, app.diag_seq);
    protocol_put_u32(p + 14, app.diag_ms);
    protocol_put_u16(p + 18, (uint16_t)app.diag_left_req);
    protocol_put_u16(p + 20, (uint16_t)app.diag_right_req);
    protocol_put_u16(p + 22, (uint16_t)app.safety.left);
    protocol_put_u16(p + 24, (uint16_t)app.safety.right);
    protocol_put_u16(p + 26, (uint16_t)snap->left_out);
    protocol_put_u16(p + 28, (uint16_t)snap->right_out);
    protocol_put_u16(p + 30, motor.left_ccr);
    protocol_put_u16(p + 32, motor.right_ccr);
    p[34] = (uint8_t)(int8_t)motor.left_dir;
    p[35] = (uint8_t)(int8_t)motor.right_dir;
    p[36] = power_stage;
    p[37] = (uint8_t)(safety_want_power(&app.safety) ? 1u : 0u);
    p[38] = (uint8_t)(in->voltage_valid ? 1u : 0u);
    p[39] = (uint8_t)(in->power_ok ? 1u : 0u);
    protocol_put_u16(p + 40, snap->battery_mv.valid ?
                          (snap->battery_mv.value < 0 ? 0u :
                           (snap->battery_mv.value > 0xFFFF ? 0xFFFFu :
                            (uint16_t)snap->battery_mv.value)) : 0u);
    protocol_put_u16(p + 42, age);
    p[44] = flags1;
    p[45] = feedback;
    protocol_put_u16(p + 46, (uint16_t)(int16_t)app.rpm[0]);
    protocol_put_u16(p + 48, (uint16_t)(int16_t)app.rpm[1]);
    p[50] = flags2;
    protocol_put_u32(p + 52, app.safety.session);
    protocol_put_u32(p + 56, now / 1000u);
    protocol_put_u32(p + 60, CHEN_FW_VERSION_CODE);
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
    if (app.hmi.page == HMI_PAGE_MOTOR) {
        if (key == KEY_CENTER) {
            if (app.safety.owner != OWNER_NONE) {
                /* Local STOP is out-of-band and must work even when the
                 * request ring is full or another owner holds the session. */
                app_request_stop();
            } else {
                (void)push_request((uint8_t)OWNER_LOCAL, MSG_ARM, 0u, NULL, 0u);
            }
        }
        /* Up/down on the motor page are navigation/browse keys only. The
         * implicit ±300‰ jog was removed; motor motion requires the wired
         * debug entry and an explicit session/intent. */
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
    /* V1.5.1 has one voltage channel (PC4 bus). The K1/K2 entries are gone. */
    (void)board_analog_set_cal(0u, params->value[PARAM_VBUS_GAIN_MILLI],
                               params->value[PARAM_VBUS_OFFSET_MV]);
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
    apply_calibration(&app.params);

    safety_begin(&app.safety);
    uint32_t boot_faults = 0u;
    if ((board_reset_cause() & BOARD_RST_IWDG) != 0u ||
        (board_reset_cause() & BOARD_RST_WWDG) != 0u) {
        boot_faults |= FAULT_WATCHDOG;
    }
    if ((board_reset_cause() & BOARD_RST_FAULT) != 0u) boot_faults |= FAULT_DEVICE;
    safety_note_boot_faults(&app.safety, boot_faults);

    snapshot_clear(&app.snapshot);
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
    }

    app.pc = board_pc_transport();
    app.pc_ready = board_pc_ready();
    app.ble = board_ble_transport();
    app.ble_ready = board_ble_ready();
    debug_init(&app.debug, &app.params, &app.safety, &app.snapshot);

    const bool outputs_off = app.devices.power == NULL ||
                             app.devices.power(app.devices.context, false) == DEV_OK;
    /* Self test passes only when the safe output state and the link that the
     * profile needs are both available. */
    safety_self_test(&app.safety, outputs_off && (can_arm || CHEN_PROFILE == CHEN_SIM));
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
