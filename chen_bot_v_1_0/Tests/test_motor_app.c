/* Host motor-contract harness for V1.5.4.3. Unlike the V1.5.4.2 fake BSP it
 * tests only the successful V1.5.3 app path, local motor latches and output
 * ordering. It is not a measurement of the real relay/PWM/encoder hardware. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "board.h"
#include "fake_motor_bsp.h"
#include "protocol.h"
#include "safety.h"
#include "snapshot.h"

static Devices devices;
static bool motor_fail;
static uint32_t power_stamp;

static DeviceResult dev_motor(void *ctx, int16_t left, int16_t right)
{
    (void)ctx;
    if (motor_fail) return DEV_IO;
    return board_motor_set(left, right) ? DEV_OK : DEV_IO;
}

static DeviceResult dev_servo(void *ctx, uint16_t pulse_us)
{
    (void)ctx;
    fake.servo_us = pulse_us;
    return DEV_OK;
}

static DeviceResult dev_power(void *ctx, bool enable)
{
    (void)ctx;
    fake.power_requested = enable;
    if (!enable) {
        if (fake.power_stage == 2u) {
            fake.power_stage = 1u;
            power_stamp = fake.now_ms;
        } else if (fake.power_stage == 1u &&
                   fake.now_ms - power_stamp >= 100u) {
            fake.power_stage = 0u;
        }
        return DEV_OK;
    }
    if (fake.power_stage == 0u) {
        fake.power_stage = 1u;
        power_stamp = fake.now_ms;
    } else if (fake.power_stage == 1u &&
               fake.now_ms - power_stamp >= 100u) {
        fake.power_stage = 2u;
    }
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
    *out = (Reading){fake.rpm[wheel], fake.now_ms, DATA_MEASURED,
                     fake.rpm_valid[wheel]};
    return DEV_OK;
}

static DeviceResult dev_relay(void *ctx, unsigned relay, bool *closed)
{
    (void)ctx; (void)relay;
    if (closed != NULL) *closed = false;
    return DEV_UNAVAILABLE;
}

static uint32_t now;

static void tick_at(uint32_t t)
{
    fake_motor_set_time(t);
    app_control_tick(t);
}

static void advance(uint32_t ms)
{
    for (uint32_t elapsed = 0u; elapsed < ms; elapsed += 5u) {
        now += 5u;
        tick_at(now);
    }
}

static Snapshot snapshot(void)
{
    Snapshot s;
    app_snapshot(&s);
    return s;
}

static void deliver(Owner owner, uint8_t type, uint16_t sequence,
                    const void *payload, uint8_t length)
{
    Frame f;
    memset(&f, 0, sizeof(f));
    f.type = type;
    f.sequence = sequence;
    f.length = length;
    if (length != 0u && payload != NULL) memcpy(f.payload, payload, length);
    fake_motor_set_time(now);
    app_test_frame(owner, &f);
}

static void send_and_tick(Owner owner, uint8_t type, uint16_t seq,
                          const void *payload, uint8_t len)
{
    deliver(owner, type, seq, payload, len);
    advance(5u);
}

static void send_motion(Owner owner, uint16_t seq, int16_t left, int16_t right)
{
    uint8_t p[4];
    protocol_put_u16(p, (uint16_t)left);
    protocol_put_u16(p + 2, (uint16_t)right);
    send_and_tick(owner, MSG_MOTION, seq, p, 4u);
}

static void send_servo(Owner owner, uint16_t seq, uint16_t pulse)
{
    uint8_t p[2];
    protocol_put_u16(p, pulse);
    send_and_tick(owner, MSG_SERVO, seq, p, 2u);
}

static void send_arm(Owner owner, uint16_t seq)
{
    send_and_tick(owner, MSG_ARM, seq, NULL, 0u);
}

static void wait_power(void)
{
    for (unsigned i = 0u; i < 60u && fake.power_stage < 2u; ++i) advance(5u);
    assert(fake.power_stage == 2u);
}

static void init_rig(void)
{
    fake_motor_init();
    motor_fail = false;
    power_stamp = 0u;
    memset(&devices, 0, sizeof(devices));
    devices.motor = dev_motor;
    devices.servo = dev_servo;
    devices.power = dev_power;
    devices.voltage = dev_voltage;
    devices.speed = dev_speed;
    devices.relay_feedback = dev_relay;
    now = 0u;
    fake_motor_set_time(0u);
    assert(app_init(&devices, true, false));
    advance(10u);                     /* publish one valid battery sample */
}

static void arm_pc(void)
{
    send_arm(OWNER_PC, 1u);
    assert(snapshot().state == REMOTE_ACTIVE);
    assert(snapshot().owner == OWNER_PC);
    assert(fake.power_stage >= 1u);   /* K2 closes first (fake board order) */
    wait_power();
}

static void test_normal_and_stop_order(void)
{
    init_rig();
    arm_pc();
    send_motion(OWNER_PC, 2u, 500, 500);
    advance(80u);
    Snapshot s = snapshot();
    assert(s.state == REMOTE_ACTIVE);
    assert(s.motion_permitted);
    assert(fake.motor_enabled);
    assert(fake.motor_left > 0 && fake.motor_right > 0);
    assert(s.motor_enabled && s.left_out > 0);
    assert((s.faults & (FAULT_STALL | FAULT_ENCODER)) == 0u);

    fake.event_count = 0u;
    send_and_tick(OWNER_PC, MSG_STOP, 3u, NULL, 0u);
    s = snapshot();
    assert(s.state == STANDBY);
    assert(!s.motion_permitted);
    assert(!fake.motor_enabled);
    assert(fake.motor_left == 0 && fake.motor_right == 0);
    assert(s.left_out == 0 && s.right_out == 0);
    assert(fake.power_stage == 1u);   /* K1 opens first; K2 follows after 100 ms */
    advance(120u);
    assert(fake.power_stage == 0u);
    /* STBY must go low before the zero command is written. */
    assert(fake.event_count >= 2u && fake.events[0] == 1u && fake.events[1] == 2u);
}

static void test_supply_and_estop_latch_motor_only(void)
{
    init_rig();
    arm_pc();
    send_servo(OWNER_PC, 2u, 1700u);
    send_motion(OWNER_PC, 3u, 500, 500);
    advance(60u);
    assert(fake.motor_enabled);

    /* A missing bus sample stops and latches only the motors; the steering
     * session and servo device remain alive. */
    fake.adc_valid = false;
    advance(15u);
    Snapshot s = snapshot();
    assert(s.state == REMOTE_ACTIVE);
    assert((s.faults & FAULT_STALL) != 0u);
    assert(!s.motion_permitted);
    assert(!fake.motor_enabled);
    assert(s.left_out == 0 && s.right_out == 0);
    const uint16_t servo_before = fake.servo_us;

    fake.adc_valid = true;
    advance(30u);
    s = snapshot();
    assert(s.state == REMOTE_ACTIVE);         /* local latch, not global disarm */
    assert(!fake.motor_enabled);              /* no automatic old-command resume */
    assert(s.left_out == 0 && s.right_out == 0);
    assert(fake.servo_us > 0u && servo_before > 0u); /* servo path not zeroed */

    /* Send a fresh SERVO while the motor latch is active; it must be accepted. */
    send_servo(OWNER_PC, 4u, 1600u);
    advance(60u);
    assert(snapshot().state == REMOTE_ACTIVE);
    assert(fake.servo_us > 0u);
    /* A motion command is rejected by safety while the local latch is set. */
    send_motion(OWNER_PC, 5u, 300, 300);
    assert(!snapshot().motion_permitted);
    assert(!fake.motor_enabled);
    send_and_tick(OWNER_PC, MSG_STOP, 6u, NULL, 0u);
    assert(snapshot().state == STANDBY);
    assert((snapshot().faults & FAULT_STALL) == 0u);

    /* The same e-stop condition is latched for the motors, not the servo. */
    fake.adc_valid = true;
    arm_pc();
    send_motion(OWNER_PC, 7u, 400, 400);
    advance(40u);
    fake.estop_healthy = false;
    advance(10u);
    s = snapshot();
    assert(s.state == REMOTE_ACTIVE);
    assert((s.faults & FAULT_STALL) != 0u);
    assert(!fake.motor_enabled);
    fake.estop_healthy = true;
    advance(30u);
    assert(snapshot().state == REMOTE_ACTIVE);
    assert(!fake.motor_enabled);
    assert(!snapshot().motion_permitted);
}

static void test_driver_failure_and_stale_requests(void)
{
    init_rig();
    arm_pc();
    send_motion(OWNER_PC, 2u, 500, 500);
    advance(80u);
    assert(fake.motor_enabled);
    motor_fail = true;
    advance(10u);
    Snapshot s = snapshot();
    assert(s.state == REMOTE_ACTIVE);
    assert((s.faults & FAULT_STALL) != 0u);
    assert(!fake.motor_enabled);
    assert(s.left_out == 0 && s.right_out == 0);
    /* A fresh servo command is still delivered while the motor is latched. */
    send_servo(OWNER_PC, 3u, 1600u);
    advance(60u);
    assert(fake.servo_us == 1600u);
    assert(snapshot().state == REMOTE_ACTIVE);

    motor_fail = false;
    send_and_tick(OWNER_PC, MSG_STOP, 4u, NULL, 0u);
    assert(snapshot().state == STANDBY);
    send_arm(OWNER_PC, 5u);
    assert(snapshot().state == REMOTE_ACTIVE);

    /* ARM and MOTION in one batch: the motion was stamped with the pre-ARM
     * session and must not be applied. */
    init_rig();
    deliver(OWNER_PC, MSG_ARM, 10u, NULL, 0u);
    {
        uint8_t p[4];
        protocol_put_u16(p, 500u);
        protocol_put_u16(p + 2, 500u);
        deliver(OWNER_PC, MSG_MOTION, 11u, p, 4u);
    }
    advance(5u);
    assert(snapshot().state == REMOTE_ACTIVE);
    assert(app_safety()->left == 0 && app_safety()->right == 0);
    wait_power();
    assert(app_safety()->left == 0 && app_safety()->right == 0);

    /* STOP in the same batch wins over a queued ARM. */
    init_rig();
    deliver(OWNER_PC, MSG_ARM, 20u, NULL, 0u);
    deliver(OWNER_PC, MSG_STOP, 21u, NULL, 0u);
    advance(5u);
    assert(snapshot().state == STANDBY);
    assert(!safety_active(app_safety()));
}

static void test_encoder_watch_per_wheel(void)
{
    init_rig();
    arm_pc();

    /* Only the left wheel is driven; the uncommanded right wheel reports zero.
     * The old shared signed-max logic could watch/flag the wrong wheel. */
    fake.rpm[0] = 800;
    fake.rpm[1] = 0;
    fake.rpm_valid[0] = true;
    fake.rpm_valid[1] = true;
    for (unsigned i = 0u; i < 12u; ++i) {
        send_motion(OWNER_PC, (uint16_t)(20u + i), 500, 0);
        advance(100u);
    }
    Snapshot s = snapshot();
    assert(s.state == REMOTE_ACTIVE);
    assert((s.faults & FAULT_ENCODER) == 0u);
    assert(fake.motor_enabled);
    assert(fake.motor_left > 0 && fake.motor_right == 0);

    /* The driven wheel now has a valid zero/frozen speed for >1 s. */
    fake.rpm[0] = 0;
    fake.rpm_valid[0] = true;
    for (unsigned i = 0u; i < 12u; ++i) {
        send_motion(OWNER_PC, (uint16_t)(40u + i), 500, 0);
        advance(100u);
    }
    s = snapshot();
    assert(s.state == REMOTE_ACTIVE);
    assert((s.faults & FAULT_ENCODER) != 0u);
    assert(!fake.motor_enabled);
    assert(s.left_out == 0 && s.right_out == 0);
}

int main(void)
{
    test_normal_and_stop_order();
    test_supply_and_estop_latch_motor_only();
    test_driver_failure_and_stale_requests();
    test_encoder_watch_per_wheel();
    puts("fake-BSP motor contract: V1.5.4.3 local latch/output ordering/stale session ok");
    return 0;
}
