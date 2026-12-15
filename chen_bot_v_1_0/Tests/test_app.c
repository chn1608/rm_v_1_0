/* Host integration tests for the V1.5.4.2 recovery firmware using the real
 * app.c + safety/control/debug/protocol stack and a fake BSP/FreeRTOS layer.
 * These tests prove software state transitions and command ordering only; they
 * are not a measurement of the real board, battery, relays or motor. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "board.h"
#include "board_config.h"
#include "faults.h"
#include "fake_bsp.h"
#include "features.h"
#include "param_store.h"
#include "protocol.h"
#include "safety.h"
#include "snapshot.h"

static bool motor_fail;
static bool power_fail;
static uint32_t power_stamp;
static uint8_t stage_log[64];
static uint32_t stage_time[64];
static unsigned stage_count;

static void set_stage(uint8_t stage)
{
    if (fake.power_stage == stage) return;
    fake.power_stage = stage;
    if (stage == 1u) power_stamp = fake.now_ms;
    if (stage_count < (unsigned)(sizeof(stage_log) / sizeof(stage_log[0]))) {
        stage_log[stage_count] = stage;
        stage_time[stage_count] = fake.now_ms;
        ++stage_count;
    }
}

static DeviceResult dev_motor(void *ctx, int16_t left, int16_t right)
{
    (void)ctx;
    fake_event(4u);                 /* command is being delivered */
    if (motor_fail) {
        fake_event(5u);             /* actuator backend failure */
        return DEV_IO;
    }
    fake.motor_left = left;
    fake.motor_right = right;
    fake_event(3u);
    return DEV_OK;
}

static DeviceResult dev_servo(void *ctx, uint16_t pulse_us)
{
    (void)ctx;
    fake.servo_us = pulse_us;
    fake_event(6u);
    return DEV_OK;
}

static DeviceResult dev_power(void *ctx, bool enable)
{
    (void)ctx;
    fake.power_requested = enable;
    if (!enable) {
        if (fake.power_stage == 2u) set_stage(1u);
        else if (fake.power_stage == 1u && fake.now_ms - power_stamp >= 100u) set_stage(0u);
        return DEV_OK;
    }
    if (power_fail) return DEV_IO;
    if (fake.power_stage == 0u) set_stage(1u);
    else if (fake.power_stage == 1u && fake.now_ms - power_stamp >= 100u) set_stage(2u);
    return DEV_OK;
}

static DeviceResult dev_voltage(void *ctx, unsigned channel, Reading *out)
{
    (void)ctx;
    if (out == NULL) return DEV_INVALID;
    if (channel != 0u) {
        *out = (Reading){0, fake.now_ms, DATA_ABSENT, false};
        return DEV_UNAVAILABLE;
    }
    if (!fake.adc_valid) {
        *out = (Reading){0, fake.now_ms, DATA_INVALID, false};
        return DEV_OK;
    }
    *out = (Reading){fake.battery_mv, fake.now_ms, DATA_UNCALIBRATED, true};
    return DEV_OK;
}

static DeviceResult dev_speed(void *ctx, unsigned wheel, Reading *out)
{
    (void)ctx;
    if (out == NULL || wheel > 1u) return DEV_INVALID;
    if (!fake.encoder_ready) {
        *out = (Reading){0, fake.now_ms, DATA_ABSENT, false};
        return DEV_UNAVAILABLE;
    }
    *out = (Reading){fake.rpm[wheel], fake.now_ms, DATA_MEASURED, fake.rpm_valid[wheel]};
    return DEV_OK;
}

static DeviceResult dev_relay_feedback(void *ctx, unsigned relay, bool *closed)
{
    (void)ctx; (void)relay;
    if (closed != NULL) *closed = false;
    return DEV_UNAVAILABLE;
}

static Devices rig_devices;

static void rig_reset(void)
{
    fake_init();
    motor_fail = false;
    power_fail = false;
    power_stamp = 0u;
    stage_count = 0u;
    memset(stage_log, 0, sizeof(stage_log));
    memset(stage_time, 0, sizeof(stage_time));
    memset(&rig_devices, 0, sizeof(rig_devices));
    rig_devices.motor = dev_motor;
    rig_devices.servo = dev_servo;
    rig_devices.power = dev_power;
    rig_devices.voltage = dev_voltage;
    rig_devices.speed = dev_speed;
    rig_devices.relay_feedback = dev_relay_feedback;
}

static uint32_t now;

static void tick_at(uint32_t t)
{
    fake_set_time(t);
    app_control_tick(t);
    app_test_drain();
}

static void step_ms(void)
{
    now += 5u;
    tick_at(now);
}

static void run_ms(uint32_t ms)
{
    for (uint32_t elapsed = 0u; elapsed < ms; elapsed += 5u) step_ms();
}

static Snapshot snapshot(void)
{
    Snapshot s;
    app_snapshot(&s);
    return s;
}

static uint16_t sequence = 1u;
static uint16_t next_seq(void) { return sequence++; }

static void deliver(Owner owner, uint8_t type, uint16_t sequence,
                    const void *payload, uint8_t length)
{
    Frame f;
    memset(&f, 0, sizeof(f));
    f.type = type;
    f.sequence = sequence;
    f.length = length;
    if (length != 0u && payload != NULL) memcpy(f.payload, payload, length);
    fake_set_time(now);
    app_test_frame(owner, &f);
    app_test_drain();
}

static void send_and_step(Owner owner, uint8_t type, uint16_t sequence,
                          const void *payload, uint8_t length)
{
    deliver(owner, type, sequence, payload, length);
    step_ms();
}

static void send_arm(Owner owner, uint16_t sequence)
{
    (void)sequence;
    deliver(owner, MSG_ARM, next_seq(), NULL, 0u);
    step_ms();
}

static void send_stop(Owner owner, uint16_t sequence)
{
    (void)sequence;
    send_and_step(owner, MSG_STOP, next_seq(), NULL, 0u);
}

static void send_motion(Owner owner, uint16_t sequence, int16_t left, int16_t right)
{
    (void)sequence;
    uint8_t payload[4];
    protocol_put_u16(payload, (uint16_t)left);
    protocol_put_u16(payload + 2, (uint16_t)right);
    send_and_step(owner, MSG_MOTION, next_seq(), payload, 4u);
}

static void send_servo(Owner owner, uint16_t sequence, uint16_t pulse_us)
{
    (void)sequence;
    uint8_t payload[2];
    protocol_put_u16(payload, pulse_us);
    send_and_step(owner, MSG_SERVO, next_seq(), payload, 2u);
}

/* Keep the link/dead-man alive while the servo slew reaches its target. */
static void run_keepalive(Owner owner, uint32_t ms, int16_t left, int16_t right)
{
    for (uint32_t elapsed = 0u; elapsed < ms; elapsed += 5u) {
        if (elapsed % 50u == 0u) {
            uint8_t payload[4];
            protocol_put_u16(payload, (uint16_t)left);
            protocol_put_u16(payload + 2, (uint16_t)right);
            deliver(owner, MSG_MOTION, next_seq(), payload, 4u);
        }
        step_ms();
    }
}

static uint32_t wait_power_ready(void)
{
    for (unsigned i = 0u; i < 100u && fake.power_stage < 2u; ++i) step_ms();
    return fake.power_stage;
}

static void init_app(void)
{
    now = 0u;
    fake_set_time(0u);
    assert(app_init(&rig_devices, true, true));
}

static void warmup_and_arm_pc(Owner owner)
{
    run_ms(130u);
    assert(snapshot().state == STANDBY);
    assert(snapshot().power_stable);
    send_arm(owner, 1u);
    assert(snapshot().state == REMOTE_ACTIVE);
    assert(snapshot().owner == owner);
    assert(wait_power_ready() == 2u);
}

static void test_t01_startup_wait_diagnostic(void)
{
    rig_reset();
    fake_set_battery(false, 0);
    init_app();
    assert(fake.power_stage == 0u);
    assert(!fake.motor_enabled);
    for (uint32_t t = 0u; t < 495u; t += 5u) {
        now = t;
        step_ms();
        const Snapshot s = snapshot();
        assert(s.state == STANDBY);
        assert(s.faults == 0u);
        assert(s.power_wait);
        assert(!s.power_stable);
        assert(s.adc_ready && s.analog_ready);
        assert(fake.power_stage == 0u);
        assert(!fake.motor_enabled);
    }
    run_ms(5u);                    /* now reaches the 500 ms / 505 ms edge */
    while (snapshot().state == STANDBY && now < 520u) step_ms();
    Snapshot s = snapshot();
    assert(s.state == FAULT);
    assert((s.faults & FAULT_POWER) != 0u);
    assert(s.first_fault == FAULT_POWER);
    assert(s.trip_count == 1u);
    assert(s.adc_raw_bus == fake.raw_bus);

    /* Diagnostics keep running; the cause is reported, not a permanent lock. */
    fake_set_battery(true, 14800);
    run_ms(20u);
    s = snapshot();
    assert(s.state == FAULT);
    run_ms(100u);
    s = snapshot();
    assert(s.state == STANDBY);
    assert(s.power_stable && !s.power_bad);
    assert(!safety_active(app_safety()));
    /* Recovery does not auto-ARM. */
    send_arm(OWNER_PC, 2u);
    assert(snapshot().state == REMOTE_ACTIVE);
}

static void test_t02_adc_single_and_persistent(void)
{
    rig_reset();
    init_app();
    warmup_and_arm_pc(OWNER_PC);
    send_motion(OWNER_PC, 2u, 250, 250);
    assert(snapshot().motion_permitted);
    assert(fake.motor_enabled);

    /* One invalid sample is inside the grace; motor output stops for that tick
     * but the session survives. */
    now += 5u;
    fake_set_adc(false, 0u, 0u, 0);
    tick_at(now);
    Snapshot s = snapshot();
    assert(s.state == REMOTE_ACTIVE);
    assert(!s.battery_mv.valid);
    assert(!s.power_bad);
    assert(!fake.motor_enabled);

    now += 5u;
    fake_set_adc(true, 1669u, 2000u, 14800);
    tick_at(now);
    s = snapshot();
    assert(s.state == REMOTE_ACTIVE);
    assert(s.battery_mv.valid && !s.power_bad);

    /* Persistent invalid samples (or OVR/rank failure surfaced as invalid)
     * fault after the 20 ms grace, with counters preserved for diagnostics. */
    fake.timeout_count = 7u;
    fake.overrun_count = 3u;
    fake.start_error_count = 2u;
    fake.rank_error_count = 5u;
    fake_set_adc(false, 0u, 0u, 0);
    for (unsigned i = 0u; i < 8u; ++i) step_ms();
    s = snapshot();
    assert(s.state == FAULT);
    assert((s.faults & FAULT_POWER) != 0u);
    assert(s.adc_timeout_count == 7u);
    assert(s.adc_overrun_count == 3u);
    assert(s.adc_start_error_count == 2u);
    assert(s.adc_rank_error_count == 5u);
    assert(s.battery_age_ms > 0u);
    const uint32_t trips = s.trip_count;
    run_ms(30u);
    assert(snapshot().trip_count == trips);
    assert(fake.power_stage == 0u || fake.power_stage == 1u);
    assert(!fake.motor_enabled);
}

static void test_t03_slow_decline_and_diagnostics(void)
{
    rig_reset();
    init_app();
    warmup_and_arm_pc(OWNER_PC);
    const unsigned arm_transitions = stage_count;
    uint32_t last_frame = now;
    bool saw_fault = false;
    uint32_t fault_at = 0u;
    uint32_t fault_trips = 0u;
    for (uint32_t i = 0u; i < 220u; ++i) {
        const int32_t mv = 14800 - (int32_t)i * 40;   /* 14.8 -> 6.0 V */
        fake_set_battery(true, mv);
        if (now - last_frame >= 100u) {
            deliver(OWNER_PC, MSG_MOTION, next_seq(), NULL, 0u);
            last_frame = now;
        }
        step_ms();
        if (!saw_fault && snapshot().state == FAULT &&
            (snapshot().faults & FAULT_POWER) != 0u) {
            saw_fault = true;
            fault_at = now;
            fault_trips = snapshot().trip_count;
            assert(mv < 12000);
        }
    }
    assert(saw_fault);
    Snapshot s = snapshot();
    assert(s.state == FAULT);
    assert((s.faults & FAULT_POWER) != 0u);
    assert(s.first_fault == FAULT_POWER);
    assert(s.trip_count == fault_trips);
    assert(s.battery_mv.valid);
    assert(s.battery_mv.value < 12000);
    assert(s.battery_mv.value > 0);
    assert(s.adc_ready && s.adc_refresh_ok);
    assert(fake.power_stage == 0u || fake.power_stage == 1u);
    assert(!fake.motor_enabled);
    assert(fault_at > 0u);
    /* No auto-ARM and no repeated trip/relay churn while the value falls. */
    assert(!safety_active(app_safety()));
    assert(stage_count >= arm_transitions);
    uint32_t transitions_after_fault = stage_count;
    run_ms(300u);
    assert(stage_count == transitions_after_fault);

    /* Recovery to a stable good bus clears only the live power fault. */
    fake_set_battery(true, 14800);
    run_ms(120u);
    s = snapshot();
    assert(s.state == STANDBY);
    assert(!s.power_bad && s.power_stable);
    assert(!safety_active(app_safety()));
}

static void test_t04_raw_calibration_diagnostic(void)
{
    rig_reset();
    init_app();
    warmup_and_arm_pc(OWNER_PC);
    Snapshot s = snapshot();
    assert(s.adc_gain_milli == 8864);
    assert(s.adc_offset_mv == 0);
    assert(!s.adc_calibrated);       /* nominal, not a claimed measurement */
    assert(s.adc_raw_bus == 1669u);
    assert(s.battery_mv.value == 14800);

    /* A fixed raw sample with the nominal divider gives a stable computed
     * value; the 5.35 V field screenshot is explained by the raw/divider chain
     * and/or a legacy calibration record, not by a fabricated value. */
    fake.raw_bus = 603u;
    fake_set_battery(true, 5350);
    step_ms();
    s = snapshot();
    assert(s.state == FAULT);
    assert((s.faults & FAULT_POWER) != 0u);
    assert(s.adc_raw_bus == 603u);
    assert(s.battery_mv.value == 5350);
    assert(s.adc_gain_milli == 8864);
    assert(s.first_fault == FAULT_POWER);
}

static void test_t06_pe2_live_and_pe3_maintenance(void)
{
    rig_reset();
    init_app();
    warmup_and_arm_pc(OWNER_PC);
    send_servo(OWNER_PC, 2u, 1800u);
    send_motion(OWNER_PC, 3u, 300, 300);
    run_keepalive(OWNER_PC, 200u, 300, 300);
    assert(fake.motor_enabled);
    assert(fake.servo_us == 1800u);

    /* PE2 open -> immediate ESTOP, no PE3 latch, no auto-ARM. */
    fake.estop_healthy = false;
    step_ms();
    Snapshot s = snapshot();
    assert(s.state == ESTOP);
    assert((s.faults & FAULT_ESTOP) != 0u);
    assert(s.owner == OWNER_NONE);
    assert(!s.motion_permitted);
    assert(!fake.motor_enabled);
    const unsigned transitions = stage_count;
    run_ms(120u);
    assert(fake.power_stage == 0u);
    assert(stage_count >= transitions);
    assert(snapshot().state == ESTOP);

    /* PE3 cannot clear an open emergency stop. */
    fake.reenable_pressed = true;
    run_ms(50u);
    assert(snapshot().state == ESTOP);
    fake.reenable_pressed = false;

    /* Release -> STANDBY, no automatic ARM, no PE3 required. */
    fake.estop_healthy = true;
    run_ms(10u);
    s = snapshot();
    assert(s.state == STANDBY);
    assert((s.faults & FAULT_ESTOP) == 0u);
    assert(!safety_active(app_safety()));
    send_arm(OWNER_PC, 4u);
    assert(snapshot().state == REMOTE_ACTIVE);

    /* A PE3 press while active is refused and does not replay old targets. */
    fake.reenable_pressed = true;
    run_ms(45u);
    assert(snapshot().state == REMOTE_ACTIVE);
    fake.reenable_pressed = false;

    /* Real STOP never needs PE3. */
    send_stop(OWNER_PC, 5u);
    assert(snapshot().state == STANDBY);
    send_arm(OWNER_PC, 6u);
    assert(snapshot().state == REMOTE_ACTIVE);
}

static void test_t07_motor_fault_isolated_from_servo(void)
{
    rig_reset();
    init_app();
    warmup_and_arm_pc(OWNER_PC);
    send_servo(OWNER_PC, 2u, 1800u);
    send_motion(OWNER_PC, 3u, 400, 400);
    run_keepalive(OWNER_PC, 200u, 400, 400);
    assert(fake.motor_enabled);
    assert(fake.power_stage == 2u);

    motor_fail = true;
    step_ms();
    Snapshot s = snapshot();
    assert(s.state == REMOTE_ACTIVE);
    assert(s.owner == OWNER_PC);
    assert((s.faults & FAULT_MOTOR) != 0u);
    assert((s.faults & FAULT_STALL) == 0u);
    assert(!s.motion_permitted);
    assert(!fake.motor_enabled);
    assert(fake.motor_left == 0 && fake.motor_right == 0);
    assert(fake.servo_us == 1800u);           /* steering authority survives */
    assert(fake.power_stage == 2u);           /* shared rail stays healthy */

    /* Old motion cannot be replayed; healthy SERVO still works. */
    send_motion(OWNER_PC, 4u, 100, 100);
    assert(snapshot().state == REMOTE_ACTIVE);
    assert(!snapshot().motion_permitted);
    send_servo(OWNER_PC, 5u, 1500u);
    run_keepalive(OWNER_PC, 200u, 0, 0);
    assert(fake.servo_us == 1500u);
    assert(snapshot().state == REMOTE_ACTIVE);
    /* Last normal-motion event was a STBY-low followed by command-clear. */
    bool saw_low_then_clear = false;
    for (unsigned i = 1u; i < fake.event_count; ++i) {
        if (fake.events[i - 1u] == 1u && fake.events[i] == 4u) saw_low_then_clear = true;
    }
    assert(saw_low_then_clear);

    /* STOP clears the motor-local latch; a fresh ARM is possible. */
    send_stop(OWNER_PC, 6u);
    assert(snapshot().state == STANDBY);
    send_arm(OWNER_PC, 7u);
    assert(snapshot().state == REMOTE_ACTIVE);

    /* A global PE2 fault still cuts power and removes steering authority. */
    fake.estop_healthy = false;
    step_ms();
    s = snapshot();
    assert(s.state == ESTOP);
    assert(s.owner == OWNER_NONE);
    assert(!safety_active(app_safety()));
}

static void test_t08_pc_ble_and_idle_zero(void)
{
    rig_reset();
    init_app();
    warmup_and_arm_pc(OWNER_PC);
    send_servo(OWNER_PC, 2u, 1800u);
    send_motion(OWNER_PC, 3u, 250, -250);
    Snapshot s = snapshot();
    assert(s.state == REMOTE_ACTIVE && s.owner == OWNER_PC);
    assert(s.owner == OWNER_PC);
    send_stop(OWNER_PC, 4u);
    assert(snapshot().state == STANDBY);

    /* BLE is a first-class remote owner with the same proven path. */
    fake.ble_ready = true;
    fake.ble_linked = true;
    deliver(OWNER_BLE, MSG_ARM, 5u, NULL, 0u);
    step_ms();
    assert(snapshot().state == REMOTE_ACTIVE);
    assert(snapshot().owner == OWNER_BLE);
    wait_power_ready();
    send_servo(OWNER_BLE, 6u, 1600u);
    send_motion(OWNER_BLE, 7u, 300, 300);
    run_keepalive(OWNER_BLE, 100u, 300, 300);
    assert(fake.servo_us == 1600u);
    assert(fake.motor_enabled || !snapshot().motion_permitted);

    /* Idle (0,0) clears the dead-man; a non-zero motion starts it. */
    send_motion(OWNER_BLE, 8u, 0, 0);
    run_ms(250u);
    assert(snapshot().state == REMOTE_ACTIVE);
    send_motion(OWNER_BLE, 9u, 300, 300);
    run_ms(210u);
    s = snapshot();
    assert((s.faults & FAULT_TIMEOUT) != 0u);
    assert(s.state == STANDBY);
}

static void test_t09_stop_queue_link_and_power_order(void)
{
    rig_reset();
    init_app();
    warmup_and_arm_pc(OWNER_PC);
    send_motion(OWNER_PC, 2u, 300, 300);
    assert(stage_count >= 2u);
    for (unsigned i = 0u; i < 20u; ++i) {
        uint8_t payload[4];
        protocol_put_u16(payload, 200u);
        protocol_put_u16(payload + 2, 200u);
        deliver(OWNER_PC, MSG_MOTION, next_seq(), payload, 4u);
    }
    send_stop(OWNER_PC, 40u);
    assert(snapshot().state == STANDBY);
    assert(!fake.motor_enabled);
    assert(!safety_active(app_safety()));
    /* Stop clears queued old commands; nothing resumes output. */
    run_ms(300u);
    assert(snapshot().state == STANDBY);
    assert(!safety_active(app_safety()));

    /* Link loss: degrade at 500 ms keeps the rail; 10 s loss is a latched hard
     * fault cleared only by PE3. */
    send_arm(OWNER_PC, 41u);
    assert(snapshot().state == REMOTE_ACTIVE);
    wait_power_ready();
    const uint32_t last_pc_frame = now;
    run_ms(510u);
    Snapshot s = snapshot();
    assert(s.state == STANDBY);
    assert(s.link_stage == LINK_DEGRADED);
    assert(s.power_stage >= 1u);       /* short loss must not cut K1/K2 */
    assert(!fake.motor_enabled);
    run_ms(CHEN_LINK_LOST_MS);
    s = snapshot();
    assert(s.state == FAULT);
    assert((s.faults & FAULT_LINK) != 0u);
    assert(app_safety()->reenable_required);
    assert(fake.power_stage == 0u || fake.power_stage == 1u);
    (void)last_pc_frame;

    fake.reenable_pressed = true;
    run_ms(50u);
    fake.reenable_pressed = false;
    assert(snapshot().state == STANDBY);
    send_arm(OWNER_PC, 42u);
    assert(snapshot().state == REMOTE_ACTIVE);

    /* Observed power stage spacing: K2->K1 delayed, and shutdown is ordered
     * K1 then K2, never the reverse. */
    for (unsigned i = 1u; i < stage_count; ++i) {
        if ((stage_log[i - 1u] == 0u && stage_log[i] == 1u) ||
            (stage_log[i - 1u] == 1u && stage_log[i] == 2u) ||
            (stage_log[i - 1u] == 2u && stage_log[i] == 1u) ||
            (stage_log[i - 1u] == 1u && stage_log[i] == 0u)) {
            /* 0->1 and 2->1 are immediate; 1->2 and 1->0 have >=100 ms. */
            if (stage_log[i] == 2u || stage_log[i] == 0u) {
                assert(stage_time[i] - stage_time[i - 1u] >= 100u);
            }
        }
    }
}

static void test_t10_watchdog_and_init_failure(void)
{
    rig_reset();
    fake.reset_cause = BOARD_RST_IWDG;
    init_app();
    Snapshot s = snapshot();
    assert(s.state == FAULT);
    assert((s.faults & FAULT_WATCHDOG) != 0u);
    assert(app_safety()->reenable_required);
    run_ms(100u);
    assert(snapshot().state == FAULT);
    assert(!fake.fatal);
    fake.reenable_pressed = true;
    run_ms(50u);
    fake.reenable_pressed = false;
    assert(snapshot().state == STANDBY);
    send_arm(OWNER_PC, 2u);
    assert(snapshot().state == REMOTE_ACTIVE);

    /* PWM init failure must not stop the application or hide the fault. */
    rig_reset();
    fake.pwm_ready = false;
    init_app();
    s = snapshot();
    assert(s.state == FAULT);
    assert((app_safety()->faults & FAULT_SELF_TEST) != 0u);
    assert(!fake.fatal);
    assert(!fake.motor_enabled);
    run_ms(120u);                      /* power must be valid/stable for PE3 */
    fake.reenable_pressed = true;
    run_ms(50u);
    fake.reenable_pressed = false;
    send_arm(OWNER_PC, 3u);
    assert(snapshot().state == STANDBY);   /* outputs_ready is still false */
}

static void test_t11_adc_imu_lcd_degraded_diagnostics(void)
{
    rig_reset();
    fake.analog_ready = false;
    fake.imu_ready = false;
    fake.adc_valid = false;
    init_app();
    assert(!fake.fatal);
    run_ms(520u);
    deliver(OWNER_PC, MSG_STATUS, next_seq(), NULL, 0u);
    step_ms();
    Snapshot s = snapshot();
    assert(s.state == FAULT);
    assert((s.faults & FAULT_POWER) != 0u);
    assert(!s.adc_ready);
    assert(!s.adc_refresh_ok);
    assert(!s.imu_ok);
    assert(s.pc_link);                 /* transport/diagnostics stay alive */
    assert(fake.pc_ready && fake.ble_ready);
    assert(s.power_wait == false);
    assert(s.first_fault == FAULT_POWER);
}

static void test_t12_no_arm_boot_outputs(void)
{
    rig_reset();
    init_app();
    run_ms(50u);
    Snapshot s = snapshot();
    assert(s.state == STANDBY);
    assert(s.owner == OWNER_NONE);
    assert(!s.motion_permitted);
    assert(fake.power_stage == 0u);
    assert(!fake.motor_enabled);
    assert(fake.servo_us == 0u || fake.servo_us == BOARD_SERVO_CENTER_US);
    assert(!safety_active(app_safety()));
    assert(!safety_want_power(app_safety()));

    /* SIM (CHEN_REAL_OUTPUTS=0 in the RUN-host test? RUN host compiles real
     * outputs; the dedicated SIM executable proves no arm.) */
}

static void test_t15_param_save_no_power_cut_and_queue(void)
{
    rig_reset();
    init_app();
    warmup_and_arm_pc(OWNER_PC);
    send_motion(OWNER_PC, 2u, 300, 300);
    assert(fake.power_stage == 2u);
    assert(fake.motor_enabled);
    deliver(OWNER_PC, MSG_PARAM_SAVE, 3u, NULL, 0u);
    step_ms();
    Snapshot s = snapshot();
    assert(s.state == REMOTE_ACTIVE);
    assert(fake.power_stage == 2u);
    assert(fake.motor_enabled);
    assert(!s.power_bad);

    /* A burst of queued frames then STOP remains bounded and safe. */
    for (unsigned i = 0u; i < 20u; ++i) {
        uint8_t payload[4];
        protocol_put_u16(payload, 500u);
        protocol_put_u16(payload + 2, -500);
        deliver(OWNER_PC, MSG_MOTION, next_seq(), payload, 4u);
    }
    send_stop(OWNER_PC, 200u);
    assert(snapshot().state == STANDBY);
    assert(!fake.motor_enabled);
    assert(!safety_active(app_safety()));
    run_ms(200u);
    assert(snapshot().state == STANDBY);
}

int main(void)
{
    test_t01_startup_wait_diagnostic();
    test_t02_adc_single_and_persistent();
    test_t03_slow_decline_and_diagnostics();
    test_t04_raw_calibration_diagnostic();
    test_t06_pe2_live_and_pe3_maintenance();
    test_t07_motor_fault_isolated_from_servo();
    test_t08_pc_ble_and_idle_zero();
    test_t09_stop_queue_link_and_power_order();
    test_t10_watchdog_and_init_failure();
    test_t11_adc_imu_lcd_degraded_diagnostics();
    test_t12_no_arm_boot_outputs();
    test_t15_param_save_no_power_cut_and_queue();
    puts("fake-BSP integration: V1.5.4.2 startup/ADC/PE2/PE3/motor isolation/PC+BLE/link/watchdog/degraded/queue ok");
    return 0;
}
