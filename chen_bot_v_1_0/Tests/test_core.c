#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "board_config.h"
#include "board.h"
#include "chassis.h"
#include "debug_service.h"
#include "features.h"
#include "keys.h"
#include "param_store.h"
#include "params.h"
#include "pid.h"
#include "profile.h"
#include "protocol.h"
#include "safety.h"
#include "servo_ctrl.h"
#include "snapshot.h"
#include "speed_loop.h"
#include "version.h"

/* ------------------------------------------------------------------ frames */

static Frame captured;
static unsigned frames;
static void on_frame(void *context, const Frame *frame)
{
    (void)context;
    captured = *frame;
    ++frames;
}

static void test_protocol(void)
{
    Frame f = {.type = MSG_STATUS, .sequence = 0x1234u, .length = 3u,
               .payload = {0x11u, 0x22u, 0x33u}};
    uint8_t wire[PROTOCOL_FRAME_MAX];
    const size_t size = protocol_encode(&f, wire, sizeof(wire));
    assert(size == 12u);
    assert(wire[0] == 0xA5u && wire[1] == 0x5Au && wire[2] == PROTOCOL_VERSION);
    assert(protocol_crc(wire + 2, size - 4u) == protocol_u16(wire + size - 2u));

    /* Byte-at-a-time feed must reassemble exactly one frame. */
    Parser parser = {0};
    frames = 0;
    for (size_t i = 0; i < size; ++i) protocol_feed(&parser, wire[i], 10u + (uint32_t)i, on_frame, NULL);
    assert(frames == 1u);
    assert(captured.type == MSG_STATUS && captured.length == 3u && captured.sequence == 0x1234u);
    assert(memcmp(captured.payload, f.payload, 3u) == 0);
    assert(parser.good == 1u);

    /* Leading noise is skipped without being counted as a damaged frame. */
    parser = (Parser){0};
    frames = 0;
    const uint8_t noise[] = {0x00u, 0xA5u, 0x11u, 0xFFu};
    for (size_t i = 0; i < sizeof(noise); ++i) protocol_feed(&parser, noise[i], 100u, on_frame, NULL);
    for (size_t i = 0; i < size; ++i) protocol_feed(&parser, wire[i], 200u + (uint32_t)i, on_frame, NULL);
    assert(frames == 1u && parser.good == 1u && parser.bad == 0u);

    /* Corrupted CRC must be rejected, not delivered. */
    parser = (Parser){0};
    frames = 0;
    uint8_t broken[sizeof(wire)];
    memcpy(broken, wire, size);
    broken[size - 1u] ^= 0xFFu;
    for (size_t i = 0; i < size; ++i) protocol_feed(&parser, broken[i], 300u + (uint32_t)i, on_frame, NULL);
    assert(frames == 0u && parser.bad > 0u);

    /* Two frames back to back, plus a truncated one that must expire. */
    parser = (Parser){0};
    frames = 0;
    for (size_t i = 0; i < size; ++i) protocol_feed(&parser, wire[i], 400u, on_frame, NULL);
    for (size_t i = 0; i < size; ++i) protocol_feed(&parser, wire[i], 400u, on_frame, NULL);
    assert(frames == 2u);
    protocol_feed(&parser, wire[0], 500u, on_frame, NULL);
    protocol_feed(&parser, wire[1], 500u + CHEN_FRAME_TIMEOUT_MS + 1u, on_frame, NULL);
    assert(parser.expired == 1u);
}

/* ------------------------------------------------------------------ params */

static void test_params(void)
{
    Params p;
    params_defaults(&p);
    assert(params_self_check(&p));
    assert((unsigned)PARAM_COUNT == 22u);

    int32_t value = 0;
    assert(params_get(&p, PARAM_TELEMETRY_MS, &value) && value == (int32_t)CHEN_TELEMETRY_PERIOD_MS);
    assert(!params_get(&p, PARAM_COUNT, &value));

    /* Runtime values may change while moving, safety values may not. */
    assert(params_set(&p, PARAM_TELEMETRY_MS, 100, false));
    assert(!params_set(&p, PARAM_TELEMETRY_MS, 251, false));
    assert(!params_set(&p, PARAM_MOTOR_LIMIT, 500, false));
    assert(params_set(&p, PARAM_MOTOR_LIMIT, 500, true));
    assert(!params_set(&p, PARAM_MOTOR_LIMIT, 5000, true));

    /* Coupled servo limits are rejected when they would invert the travel. */
    assert(!params_set(&p, PARAM_SERVO_MIN_US, 1600, true));
    assert(params_set(&p, PARAM_SERVO_MIN_US, 600, true));
    assert(params_self_check(&p));

    /* Calibration entries exist and are bounded. */
    assert(params_set(&p, PARAM_VBUS_GAIN_MILLI, 9000, true));
    assert(!params_set(&p, PARAM_VBUS_GAIN_MILLI, 100, true));
    assert(params_index("k1_gain_milli") == -1);   /* V3.2 C01: channel removed */
    assert(params_index("vbus_gain_milli") == (int)PARAM_VBUS_GAIN_MILLI);
    assert(params_index("nope") == -1);

    /* Corruption in the block is detected by the CRC. */
    Params bad = p;
    bad.value[PARAM_TELEMETRY_MS] = 999;
    assert(!params_self_check(&bad));

    params_reset(&p);
    assert(p.revision == 0u);
    assert(p.value[PARAM_MOTOR_LIMIT] == BOARD_MOTOR_LIMIT_PERMILLE);
    assert(p.value[PARAM_VBUS_GAIN_MILLI] == BOARD_ADC_GAIN_MILLI);
}

/* ------------------------------------------------------------- param store */

static void test_param_store(void)
{
    Params p;
    params_defaults(&p);
    assert(params_set(&p, PARAM_MOTOR_LIMIT, 700, true));

    uint8_t record[PARAM_STORE_BYTES];
    assert(param_store_build(&p, record) == PARAM_STORE_BYTES);
    assert(protocol_u32(record) == PARAM_STORE_MAGIC);
    assert(protocol_u32(record + 4) == PARAM_STORE_VERSION);
    assert(PARAM_STORE_VERSION == 2u);   /* K1/K2 records removed in V1.5.1 */

    Params loaded;
    assert(param_store_parse(record, &loaded));
    assert(loaded.value[PARAM_MOTOR_LIMIT] == 700);
    assert(loaded.revision == p.revision);
    assert(params_block_crc(&loaded) == params_block_crc(&p));

    /* A single flipped bit must be refused. */
    record[40] ^= 0x01u;
    assert(!param_store_parse(record, &loaded));

    /* A record that passes the CRC but holds an out of range value must also be
     * refused: that is what stops a block from another firmware build being
     * loaded into this one. */
    params_defaults(&p);
    (void)param_store_build(&p, record);
    record[16 + (unsigned)PARAM_MOTOR_LIMIT * 4u] = 0xFFu;
    record[16 + (unsigned)PARAM_MOTOR_LIMIT * 4u + 1u] = 0xFFu;
    const uint32_t crc_offset = PARAM_STORE_BYTES - 8u;
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < crc_offset; ++i) {
        hash ^= record[i];
        hash *= 16777619u;
    }
    protocol_put_u32(record + crc_offset, hash);
    assert(!param_store_parse(record, &loaded));

    /* A version 1 record (written by V1.5.0, with K1/K2 entries) must be
     * rejected by V1.5.1 instead of being read into the wrong fields. */
    params_defaults(&p);
    (void)param_store_build(&p, record);
    protocol_put_u32(record + 4, 1u);
    hash = 2166136261u;
    for (unsigned i = 0; i < crc_offset; ++i) {
        hash ^= record[i];
        hash *= 16777619u;
    }
    protocol_put_u32(record + crc_offset, hash);
    assert(!param_store_parse(record, &loaded));

    /* Without flash the driver reports failure instead of pretending. */
    assert(!param_store_save(&p));
}

/* ------------------------------------------------------------------ safety */

static SafetyInputs healthy(void)
{
    SafetyInputs in = {0};
    in.interlocks_valid = true;
    in.power_ok = true;
    in.voltage_valid = true;
    in.ble_link = true;
    in.ble_connected = true;
    in.pc_link = true;
    in.estop = false;
    in.estop_monitored = true;
    return in;
}

static Safety armed_remote(void)
{
    Safety s;
    safety_begin(&s);
    safety_self_test(&s, true);
    assert(safety_reenable(&s, true, true, 50u));
    assert(safety_arm(&s, healthy(), OWNER_BLE, true, 100u));
    return s;
}

static void test_safety_arm(void)
{
    Safety s;
    safety_begin(&s);
    assert(s.state == SELF_TEST);
    safety_self_test(&s, true);
    assert(s.state == STANDBY);

    /* V1.5.2: a fresh boot no longer needs the physical re-enable to arm. */
    SafetyInputs in = healthy();
    assert(safety_arm(&s, in, OWNER_PC, false, 100u));
    assert(s.state == REMOTE_ACTIVE && s.owner == OWNER_PC);
    assert(s.link_watch && s.link_owner == OWNER_PC);
    safety_stop(&s);
    assert(s.reenable_required);        /* flag remains for diagnostics */
    /* V1.5.2: an explicit stop no longer gates the next arm on PE3. */
    assert(safety_arm(&s, in, OWNER_BLE, true, 116u));
    assert(s.state == REMOTE_ACTIVE && s.owner == OWNER_BLE);
    assert(s.want_power);
    const uint32_t session = s.session;

    /* A second arm from a different owner while active is refused. */
    assert(!safety_arm(&s, in, OWNER_LOCAL, true, 130u));

    assert(safety_motion(&s, in, OWNER_BLE, session, 1u, 300, -300, 140u));
    assert(s.left == 300 && s.right == -300);
    /* Duplicate and stale sequence numbers are dropped. */
    assert(!safety_motion(&s, in, OWNER_BLE, session, 1u, 400, 400, 150u));
    assert(s.left == 300);
    /* Out of range commands are refused. */
    assert(!safety_motion(&s, in, OWNER_BLE, session, 2u, 2000, 0, 160u));
    /* A wrong session cannot steer the robot. */
    assert(!safety_motion(&s, in, OWNER_BLE, session + 1u, 3u, 100, 100, 170u));
    /* R01: PE3 is not a second stop button; it cannot tear down an active
     * session or let a new owner inherit the old target. */
    assert(!safety_reenable(&s, true, true, 175u));
    assert(safety_active(&s) && s.owner == OWNER_BLE && s.left == 300);

    /* Command expiry is a soft fault: motion stops, power is kept, and the next
     * arm does not need the physical button again. */
    safety_step(&s, in, 140u + CHEN_MOTION_TIMEOUT_MS + 1u);
    assert((s.faults & FAULT_TIMEOUT) != 0u);
    assert(!safety_active(&s));
    assert(s.state == STANDBY);
    assert(s.want_power);                 /* link_watch keeps the relays closed */
    assert(safety_arm(&s, in, OWNER_BLE, true, 600u));
    assert((s.faults & FAULT_TIMEOUT) == 0u);
    assert(s.session == session + 1u);
    assert(s.state == REMOTE_ACTIVE);

    /* An explicit stop drops the power request; V1.5.2 can re-arm without PE3. */
    safety_stop(&s);
    assert(s.state == STANDBY && !s.want_power && s.reenable_required);
    assert(safety_arm(&s, in, OWNER_BLE, true, 700u));
    assert(s.state == REMOTE_ACTIVE);
}

/* V1.5.3: the dead-man runs only while a non-zero motion command is active.
 * A (0,0) command clears it, so an ARM that has not commanded motion - or has
 * explicitly released - must not time out. */
static void test_safety_idle_arm(void)
{
    Safety s;
    safety_begin(&s);
    safety_self_test(&s, true);
    SafetyInputs in = healthy();
    assert(safety_arm(&s, in, OWNER_PC, false, 100u));
    safety_step(&s, in, 100u + CHEN_MOTION_TIMEOUT_MS + 1u);
    assert(safety_active(&s));
    assert((s.faults & FAULT_TIMEOUT) == 0u);

    assert(safety_motion(&s, in, OWNER_PC, s.session, 1u, 100, 100, 600u));
    safety_step(&s, in, 600u + CHEN_MOTION_TIMEOUT_MS + 1u);
    assert(!safety_active(&s));
    assert((s.faults & FAULT_TIMEOUT) != 0u);
    assert(s.state == STANDBY);

    /* V1.5.3: a zero command clears the dead-man even after motion. */
    Safety z;
    safety_begin(&z);
    safety_self_test(&z, true);
    SafetyInputs zin = healthy();
    assert(safety_arm(&z, zin, OWNER_PC, false, 100u));
    assert(safety_motion(&z, zin, OWNER_PC, z.session, 1u, 300, 300, 110u));
    assert(safety_motion(&z, zin, OWNER_PC, z.session, 2u, 0, 0, 120u));
    safety_step(&z, zin, 120u + CHEN_MOTION_TIMEOUT_MS + 1u);
    assert(safety_active(&z));
    assert((z.faults & FAULT_TIMEOUT) == 0u);

    /* R21: every real-output profile requires a valid bus sample to arm;
     * this host build (BENCH) still satisfies the same safety baseline. */
    Safety v;
    safety_begin(&v);
    safety_self_test(&v, true);
    SafetyInputs no_bus = healthy();
    no_bus.voltage_valid = false;
    assert(!safety_arm(&v, no_bus, OWNER_PC, false, 100u));
}

static void test_safety_link(void)
{
    Safety s = armed_remote();
    SafetyInputs in = healthy();
    const uint32_t session = s.session;
    assert(safety_motion(&s, in, OWNER_BLE, session, 1u, 200, 200, 120u));
    assert(s.want_power);

    /* Short loss: motion stops at once, the relays stay closed. */
    SafetyInputs lost = healthy();
    lost.ble_link = false;
    safety_step(&s, lost, 700u);
    assert(safety_link_stage(&s) == LINK_DEGRADED);
    assert(!safety_active(&s));
    assert(s.want_power);
    assert((s.faults & FAULT_LINK) == 0u);

    /* Still down just before the long window: no power cut yet. */
    safety_step(&s, lost, 700u + CHEN_LINK_LOST_MS - 1u);
    assert(safety_link_stage(&s) == LINK_DEGRADED);
    assert(s.want_power);

    /* Long loss: hard fault, power cut, re-enable required. */
    safety_step(&s, lost, 700u + CHEN_LINK_LOST_MS);
    assert(safety_link_stage(&s) == LINK_LOST);
    assert(s.state == FAULT);
    assert((s.faults & FAULT_LINK) != 0u);
    assert(!s.want_power);
    assert(s.reenable_required);
    assert(!safety_arm(&s, healthy(), OWNER_BLE, true, 20000u));

    /* Re-enable clears the hard fault and the next arm gets a new session. */
    assert(safety_reenable(&s, true, true, 21000u));
    assert(safety_arm(&s, healthy(), OWNER_BLE, true, 21010u));
    assert(s.session == session + 1u);
}

/* V1.5.1: a PC-owned session is supervised on the PC link, not on BLE. */
static void test_safety_pc_link(void)
{
    Safety s;
    safety_begin(&s);
    safety_self_test(&s, true);
    assert(safety_reenable(&s, true, true, 50u));
    SafetyInputs in = healthy();
    assert(safety_arm(&s, in, OWNER_PC, false, 100u));
    assert(s.link_owner == OWNER_PC);

    SafetyInputs lost = healthy();
    lost.pc_link = false;                    /* cable pulled while BLE is idle */
    safety_step(&s, lost, 600u);
    assert(safety_link_stage(&s) == LINK_DEGRADED);
    assert(!safety_active(&s));
    assert(s.want_power);

    safety_step(&s, lost, 600u + CHEN_LINK_LOST_MS);
    assert(safety_link_stage(&s) == LINK_LOST);
    assert(s.state == FAULT && (s.faults & FAULT_LINK) != 0u);
    assert(!s.want_power);

    /* A healthy PC link but a dead BLE link must not degrade a PC session. */
    assert(safety_reenable(&s, true, true, 20000u));
    SafetyInputs pc_only = healthy();
    pc_only.ble_link = false;
    assert(safety_arm(&s, pc_only, OWNER_PC, false, 20010u));
    assert(safety_motion(&s, pc_only, OWNER_PC, s.session, 1u, 0, 0, 20010u));
    safety_step(&s, pc_only, 20100u);
    assert(safety_link_stage(&s) == LINK_OK);
    assert(safety_active(&s));
}

static void test_safety_estop(void)
{
    Safety s;
    safety_begin(&s);
    safety_self_test(&s, true);
    SafetyInputs in = healthy();
    in.estop = true;

    /* V1.5.2: PE2 stays a displayed diagnostic; it is not an interlock. */
    safety_step(&s, in, 100u);
    assert(s.state == STANDBY);
    assert((s.faults & FAULT_ESTOP) == 0u);
    assert(safety_arm(&s, in, OWNER_BLE, true, 110u));
    assert(s.state == REMOTE_ACTIVE && s.owner == OWNER_BLE);
    assert(s.want_power);
    safety_step(&s, in, 120u);
    assert(s.state == REMOTE_ACTIVE);
    assert((s.faults & FAULT_ESTOP) == 0u);
}

/* ----------------------------------------------------------------- chassis */

static void test_chassis(void)
{
    Chassis c;
    chassis_init(&c, 1000, 100, 5u);
    assert(chassis_update(&c, 0, 0, true));
    assert(chassis_wheel(&c, 0) == 0 && chassis_wheel(&c, 1) == 0);

    /* Straight line ramps towards the command. */
    for (unsigned i = 0; i < 20u; ++i) assert(chassis_update(&c, 500, 0, true));
    assert(chassis_wheel(&c, 0) == 500 && chassis_wheel(&c, 1) == 500);

    /* Right turn: left wheel above right wheel, never above the limit. */
    for (unsigned i = 0; i < 20u; ++i) assert(chassis_update(&c, 800, 400, true));
    assert(chassis_wheel(&c, 0) <= 1000 && chassis_wheel(&c, 1) >= -1000);
    assert(chassis_wheel(&c, 0) > chassis_wheel(&c, 1));

    /* Reversal must pass through zero and wait before changing direction. */
    chassis_init(&c, 1000, 200, 3u);
    for (unsigned i = 0; i < 10u; ++i) chassis_update(&c, 600, 0, true);
    assert(chassis_wheel(&c, 0) > 0);
    chassis_update(&c, -600, 0, true);          /* commanded reversal */
    assert(chassis_wheel(&c, 0) >= 0);          /* still stopping */
    for (unsigned i = 0; i < 4u; ++i) chassis_update(&c, -600, 0, true);
    assert(chassis_wheel(&c, 0) == 0);          /* holding at zero */
    for (unsigned i = 0; i < 10u; ++i) chassis_update(&c, -600, 0, true);
    assert(chassis_wheel(&c, 0) < 0);

    /* Timestamped path used by the control task: reverse only after a real
     * 100 ms at zero (99 ms must still be blocked). */
    chassis_init(&c, 1000, 200, 20u);
    uint32_t t = 0u;
    for (unsigned i = 0; i < 10u; ++i) {
        t += 5u;
        (void)chassis_set_wheels_at(&c, 600, 0, true, t);
    }
    assert(chassis_wheel(&c, 0) == 600);
    (void)chassis_set_wheels_at(&c, -600, 0, true, t + 5u);
    t += 5u;
    while (chassis_wheel(&c, 0) > 0) {
        t += 5u;
        (void)chassis_set_wheels_at(&c, -600, 0, true, t);
    }
    assert(chassis_wheel(&c, 0) == 0);
    const uint32_t zero_at = t;
    for (unsigned i = 0; i < 19u; ++i) {
        t += 5u;
        (void)chassis_set_wheels_at(&c, -600, 0, true, t);
        assert(chassis_wheel(&c, 0) == 0);          /* 95 ms */
    }
    t = zero_at + 99u;
    (void)chassis_set_wheels_at(&c, -600, 0, true, t);
    assert(chassis_wheel(&c, 0) == 0);              /* 99 ms still blocked */
    t = zero_at + 100u;
    (void)chassis_set_wheels_at(&c, -600, 0, true, t);
    assert(chassis_wheel(&c, 0) < 0);               /* 100 ms allowed */

    /* Without permission the wheels are forced to zero. */
    assert(chassis_update(&c, 500, 0, false));
    assert(chassis_wheel(&c, 0) == 0 && chassis_wheel(&c, 1) == 0);
}

static void test_stall_guard(void)
{
    Chassis c;
    chassis_init(&c, 1000, 100, 0u);
    chassis_configure_stall(&c, 700u, 500u, 10000u, 5000u);

    /* Full duty for 500 ms trips the guard and forces the output to zero. */
    uint32_t now = 0u;
    for (unsigned i = 0; i < 120u && !chassis_stall_tripped(&c); ++i) {
        now += 5u;
        (void)chassis_set_wheels_at(&c, 1000, 1000, true, now);
    }
    assert(chassis_stall_tripped(&c));
    assert(chassis_wheel(&c, 0) == 0 && chassis_wheel(&c, 1) == 0);
    assert(chassis_stall_ms(&c) >= 500u);

    /* Release clears the latch but the guard still runs. */
    chassis_stall_release(&c, now);
    assert(!chassis_stall_tripped(&c));
    assert(chassis_stall_ms(&c) == 0u);

    /* Low duty never trips, however long it runs. */
    for (unsigned i = 0; i < 4000u; ++i) {
        now += 5u;
        (void)chassis_set_wheels_at(&c, 300, 300, true, now);
    }
    assert(!chassis_stall_tripped(&c));
}

/* -------------------------------------------------------------------- servo */

static void test_servo(void)
{
    ServoCal cal = {.min_mdeg = -90000, .center_mdeg = 0, .max_mdeg = 90000,
                    .min_us = 500, .center_us = 1500, .max_us = 2500};
    assert(servo_cal_valid(&cal));
    ServoCtrl s;
    assert(servo_init(&s, &cal, 8u));
    assert(servo_output_us(&s) == 1500u);

    assert(servo_target(&s, 45000));
    assert(servo_command_mdeg(&s) == 45000);
    /* Slew limited: one step moves at most 8 us. */
    servo_step(&s);
    assert(servo_output_us(&s) == 1508u);
    for (unsigned i = 0; i < 200u; ++i) servo_step(&s);
    assert(servo_output_us(&s) == 2000u);

    /* An expired steering command keeps the last pulse and does not move the
     * chassis: the safety machine owns that rule, tested in test_safety_servo. */
    assert(servo_target(&s, 999999));
    assert(servo_command_mdeg(&s) == 90000);
    assert(servo_target(&s, -999999));
    assert(servo_command_mdeg(&s) == -90000);

    ServoCal inverted = cal;
    inverted.center_us = 400u;
    assert(!servo_cal_valid(&inverted));
    assert(!servo_init(&s, &inverted, 8u));
    assert(servo_output_us(&s) == 0u);
}

static void test_safety_servo(void)
{
    Safety s = armed_remote();
    SafetyInputs in = healthy();
    assert(safety_servo(&s, in, OWNER_BLE, s.session, 1800u, 120u));
    assert(s.servo_us == 1800u && s.servo_valid);
    /* Out of range pulses are refused. */
    assert(!safety_servo(&s, in, OWNER_BLE, s.session, 4000u, 130u));

    /* Keep the chassis session alive with regular motion frames, then let only
     * the steering command age out. */
    uint16_t seq = 0u;
    for (uint32_t t = 150u; t <= 590u; t += 100u) {
        assert(safety_motion(&s, in, OWNER_BLE, s.session, ++seq, 50, 50, t));
    }
    safety_step(&s, in, 600u);
    assert(!s.servo_valid);
    assert(s.servo_us == 1800u);            /* holds the last pulse */
    assert(safety_active(&s));              /* chassis session untouched */
    assert((s.faults & (FAULT_TIMEOUT | FAULT_LINK)) == 0u);
}

/* ---------------------------------------------------------------------- pid */

static void test_pid(void)
{
    Pid pid;
    assert(pid_configure(&pid, 1000, 0, 0, -1000, 1000));
    assert(pid_update(&pid, 100, 0, 10u) == 100);
    assert(pid_update(&pid, 0, 0, 10u) == 0);

    /* Output saturation clamps and the integral does not wind up beyond it. */
    assert(pid_configure(&pid, 5000, 5000, 0, -100, 100));
    for (unsigned i = 0; i < 100u; ++i) assert(pid_update(&pid, 1000, 0, 10u) == 100);
    assert(pid_update(&pid, 0, 0, 10u) >= -100);

    /* Bad configuration is refused. */
    assert(!pid_configure(&pid, 1, 1, 1, 10, 10));
    assert(!pid_configure(&pid, -1, 0, 0, -10, 10));
}

static void test_speed_loop(void)
{
    SpeedLoop loop;
    speed_loop_init(&loop, false, 150, 1000, 1200, 400, 0);
    assert(!speed_loop_enabled(&loop));
    /* Disabled: the open loop command passes through untouched. */
    assert(speed_loop_step(&loop, 400, 0, true, 20u) == 400);
    assert(speed_loop_step(&loop, -400, 0, true, 20u) == -400);
    /* Open-loop is explicit even with missing feedback; closed loop is not
     * allowed to hide missing feedback in non-zero open loop. */
    assert(speed_loop_step(&loop, 300, 0, false, 20u) == 300);
    assert(!speed_loop_invalid(&loop));

    speed_loop_init(&loop, true, 150, 1000, 1000, 0, 0);
    assert(speed_loop_enabled(&loop));
    /* Closed loop with no valid measurement must stop, not fall back to a
     * non-zero open-loop command. */
    assert(speed_loop_step(&loop, 500, 0, false, 20u) == 0);
    assert(speed_loop_invalid(&loop));
    /* Valid measurement: 500 permille asks for 75 rpm; standing still with a
     * unity gain gives 75 permille of correction. */
    assert(speed_loop_step(&loop, 500, 0, true, 20u) == 75);
    /* At the setpoint the output is zero. */
    assert(speed_loop_step(&loop, 500, 75, true, 20u) == 0);
    /* Zero command resets the loop. */
    assert(speed_loop_step(&loop, 0, 0, true, 20u) == 0);
    speed_loop_abort(&loop);
    assert(!speed_loop_invalid(&loop));
}

/* T02/T03/T07/T08/T10/T12: pure motor contracts plus a minimal model of the
 * actual STM32H7 HAL ADC poll semantics. The HAL function clears EOC|EOS after
 * every successful poll when AUTDLY=0 (the frozen board.c does not enable
 * LowPowerAutoWait), so a post-poll EOS check would reject two valid ranks. */
enum { ADC_MODEL_EOC = 0x1u, ADC_MODEL_EOS = 0x2u };

static bool adc_poll_contract_model(bool postcheck_eos)
{
    uint32_t isr = ADC_MODEL_EOC | ADC_MODEL_EOS;
    bool ok = true;
    for (unsigned rank = 0u; rank < 2u; ++rank) {
        if ((isr & ADC_MODEL_EOC) == 0u) {
            ok = false;
            break;
        }
        /* actual HAL: __HAL_ADC_CLEAR_FLAG(hadc, ADC_FLAG_EOC|ADC_FLAG_EOS)
         * when LowPowerAutoWait/AUTDLY is disabled. */
        isr &= ~(ADC_MODEL_EOC | ADC_MODEL_EOS);
        if (rank == 0u) isr |= ADC_MODEL_EOC;  /* rank 2 conversion starts */
    }
    if (postcheck_eos && ok && (isr & ADC_MODEL_EOS) == 0u) ok = false;
    return ok;
}

static void test_motor_contract(void)
{
    /* Normal supply/relay/e-stop state permits motors; every independent
     * unknown/danger condition blocks them without disarming the servo path. */
    assert(chassis_motor_permit(true, true, true, true, true, false, false));
    assert(!chassis_motor_permit(false, true, true, true, true, false, false));
    assert(!chassis_motor_permit(true, false, true, true, true, false, false));
    assert(!chassis_motor_permit(true, true, false, true, true, false, false));
    assert(!chassis_motor_permit(true, true, true, false, true, false, false));
    assert(!chassis_motor_permit(true, true, true, true, true, true, false));
    assert(!chassis_motor_permit(true, true, true, true, true, false, true));
    /* SIM/BENCH unwired contact: not treated as a measured estop. */
    assert(chassis_motor_permit(true, true, true, true, false, true, false));

    /* ±1000/0/±500 mapping, clamp and sign; zero is safe. */
    assert(board_motor_permille_to_ccr(1000) == 1000u);
    assert(board_motor_permille_to_ccr(-1000) == 1000u);
    assert(board_motor_permille_to_ccr(500) == 500u);
    assert(board_motor_permille_to_ccr(-500) == 500u);
    assert(board_motor_permille_to_ccr(0) == 0u);
    assert(board_motor_permille_to_ccr(2000) == 1000u);
    assert(board_motor_direction(1) == 1 && board_motor_direction(-1) == -1);
    assert(board_motor_direction(0) == 0);

    /* Free-running 16-bit encoder difference handles wrap and direction. */
    assert(board_encoder_wrap_delta(0xFFFEu, 0x0002u) == 4);
    assert(board_encoder_wrap_delta(0x0001u, 0xFFFFu) == -2);
    assert(board_encoder_wrap_delta(0x8000u, 0x8000u) == 0);

    /* T02/HAL contract: two successful polls with EOS cleared must be accepted
     * by the frozen path; the V1.5.4.2 post-check would reject them. */
    assert(adc_poll_contract_model(false));
    assert(!adc_poll_contract_model(true));

    /* T12: a local STALL latch stops only motion; an existing steering session
     * remains usable until STOP/ARM clears the local latch. */
    Safety s;
    safety_begin(&s);
    safety_self_test(&s, true);
    SafetyInputs in = (SafetyInputs){0};
    in.interlocks_valid = true;
    in.voltage_valid = true;
    in.power_ok = true;
    in.ble_link = true;
    in.ble_connected = true;
    in.pc_link = true;
    assert(safety_arm(&s, in, OWNER_BLE, true, 10u));
    assert(safety_servo(&s, in, OWNER_BLE, s.session, 1700u, 20u));
    s.faults |= FAULT_STALL;
    s.motion_permitted = false;
    assert(safety_active(&s));
    assert(!safety_motion(&s, in, OWNER_BLE, s.session, 1u, 300, 300, 30u));
    /* A zero target/heartbeat is accepted while the local latch remains set,
     * so clients can stop cleanly without a NAK/retry loop. */
    assert(safety_motion(&s, in, OWNER_BLE, s.session, 2u, 0, 0, 31u));
    assert(s.left == 0 && s.right == 0);
    assert((s.faults & FAULT_STALL) != 0u);
    assert(!safety_motion(&s, in, OWNER_BLE, s.session, 3u, 1, 1, 32u));
    assert(safety_servo(&s, in, OWNER_BLE, s.session, 1600u, 40u));
    assert(s.servo_us == 1600u);
    safety_stop(&s);
    assert(safety_arm(&s, in, OWNER_BLE, true, 50u));
    assert((s.faults & (FAULT_STALL | FAULT_ENCODER)) == 0u);
}

/* --------------------------------------------------------------------- keys */

static void test_keys(void)
{
    /* Official DM-MC02 windows (raw 12-bit counts). */
    assert(key_classify_raw(0) == KEY_CENTER);
    assert(key_classify_raw(100) == KEY_CENTER);
    assert(key_classify_raw(816) == KEY_RIGHT);
    assert(key_classify_raw(1635) == KEY_LEFT);
    assert(key_classify_raw(2457) == KEY_UP);
    assert(key_classify_raw(3279) == KEY_DOWN);
    assert(key_classify_raw(3300) == KEY_DOWN);   /* inside the down window */
    assert(key_classify_raw(4000) == KEY_NONE);    /* released is full scale */
    /* Values in the gaps between windows are released, never a stray key. */
    assert(key_classify_raw(400) == KEY_NONE);
    assert(key_classify_raw(1200) == KEY_NONE);
    assert(key_classify_raw(2000) == KEY_NONE);
    assert(key_classify_raw(2650) == KEY_NONE);

    /* Time based debounce: a level must hold CHEN_KEY_STABLE_MS before it is
     * accepted, and the RC ramp after release must not create extra keys. */
    KeyFilter f = {0};
    Key event = KEY_NONE;
    assert(!key_update(&f, KEY_UP, 0u, &event));
    assert(!key_update(&f, KEY_UP, 10u, &event));
    assert(!key_update(&f, KEY_UP, 20u, &event));
    assert(key_update(&f, KEY_UP, 50u, &event) && event == KEY_UP);
    assert(!key_update(&f, KEY_UP, 200u, &event));          /* held: no repeat */

    /* Release ramp through the down rung must not be reported. */
    assert(!key_update(&f, KEY_DOWN, 205u, &event));
    assert(!key_update(&f, KEY_DOWN, 210u, &event));
    assert(!key_update(&f, KEY_DOWN, 215u, &event));
    assert(!key_update(&f, KEY_NONE, 220u, &event));
    assert(!key_update(&f, KEY_NONE, 230u, &event));
    assert(key_update(&f, KEY_NONE, 300u, &event) && event == KEY_NONE);
}

/* ---------------------------------------------------------------- snapshot */

static void test_snapshot(void)
{
    Snapshot s;
    snapshot_clear(&s);
    s.state = REMOTE_ACTIVE;
    s.owner = OWNER_BLE;
    s.left_cmd = -250;
    s.right_cmd = 250;
    s.servo_us = 1750u;
    s.servo_mdeg = -45000;
    s.battery_mv = (Reading){15100, 0, DATA_MEASURED, true};
    /* V3.2 C01: no relay sense channels exist on V1.5.1. */
    s.k1_mv = (Reading){0, 0, DATA_ABSENT, false};
    s.k2_mv = (Reading){0, 0, DATA_ABSENT, false};
    s.wheel_rpm[0] = (Reading){-120, 0, DATA_MEASURED, true};
    s.wheel_rpm[1] = (Reading){118, 0, DATA_MEASURED, true};
    s.faults = FAULT_LINK | FAULT_TIMEOUT;
    s.uptime_s = 42u;
    s.good_frames = 7u;
    s.bad_frames = 3u;
    s.ble_link = true;
    s.estop_active = false;
    s.reenable_ok = true;
    s.encoder_ok = true;
    s.stall_ms = 120u;
    s.link_stage = LINK_DEGRADED;
    s.health_mask = 0x1Fu;
    s.reset_cause = 0x04u;

    uint8_t out[SNAPSHOT_STATUS_BYTES];
    snapshot_encode_status(&s, out);
    assert(SNAPSHOT_STATUS_BYTES == 48u);
    assert(out[0] == SNAPSHOT_STATUS_LAYOUT);
    assert(out[1] == (uint8_t)REMOTE_ACTIVE);
    assert(out[2] == (uint8_t)OWNER_BLE);
    assert((out[3] & SNAP_FLAG_BLE) != 0u);
    assert(protocol_u16(out + 12) == 1750u);
    assert(protocol_u16(out + 14) == (uint16_t)(int16_t)(-4500));  /* decidegrees */
    assert(protocol_u16(out + 16) == 15100u);
    assert(protocol_u32(out + 20) == (FAULT_LINK | FAULT_TIMEOUT));
    assert(protocol_u32(out + 24) == 42u);
    assert(protocol_u16(out + 28) == 7u);
    assert(protocol_u16(out + 30) == 3u);
    assert((int16_t)protocol_u16(out + 36) == -120);
    assert((int16_t)protocol_u16(out + 38) == 118);
    assert(protocol_u16(out + 40) == SNAPSHOT_ABSENT_MV);
    assert(protocol_u16(out + 42) == SNAPSHOT_ABSENT_MV);
    assert((out[3] & (SNAP_FLAG_K1 | SNAP_FLAG_K2)) == 0u);
    assert(protocol_u16(out + 44) == 120u);
    assert((out[46] & SNAP_FLAG2_REENABLE) != 0u);
    assert((out[46] & SNAP_FLAG2_ENCODER) != 0u);
    assert((out[46] & SNAP_FLAG2_LINK_DEGRADED) != 0u);
    assert((out[46] & SNAP_FLAG2_IWDG) != 0u);
    assert(out[47] == 0x1Fu);

    uint8_t health[SNAPSHOT_HEALTH_BYTES];
    snapshot_encode_health(&s, health);
    assert(SNAPSHOT_HEALTH_BYTES == 20u);
    assert(protocol_u32(health) == 7u);
    assert(protocol_u32(health + 4) == 3u);
    assert(health[16] == 0x1Fu);
    assert(health[17] == 0x04u);
}

/* ------------------------------------------------------------ debug service */

static void test_debug(void)
{
    Params params;
    params_defaults(&params);
    Safety safety;
    safety_begin(&safety);
    safety_self_test(&safety, true);
    Snapshot snap;
    snapshot_clear(&snap);
    snap.now_ms = 1000u;

    DebugService svc;
    debug_init(&svc, &params, &safety, &snap);

    Frame request = {0}, reply = {0};

    /* Read-only commands are answered inline. */
    assert(debug_is_inline(MSG_STATUS));
    assert(debug_is_inline(MSG_VERSION));
    assert(debug_is_inline(MSG_HEALTH));
    assert(debug_is_inline(MSG_PARAM_GET));
    assert(!debug_is_inline(MSG_ARM));
    assert(!debug_is_inline(MSG_MOTION));
    assert(!debug_is_inline(MSG_PARAM_SET));

    request.type = MSG_STATUS;
    request.sequence = 1u;
    debug_inline(&svc, OWNER_PC, &request, &reply);
    assert(reply.type == MSG_STATUS_REPLY && reply.length == SNAPSHOT_STATUS_BYTES);

    /* Version carries the profile, the protocol revision and the feature
     * bitmap; the bitmap is what proves the unlock is really compiled in. */
    request.type = MSG_VERSION;
    debug_inline(&svc, OWNER_PC, &request, &reply);
    assert(reply.type == MSG_VERSION_REPLY && reply.length == 12u);
    assert(reply.payload[0] == 1u && reply.payload[1] == 5u &&
           reply.payload[2] == 4u);
    assert(CHEN_FW_VERSION_CODE == 1050404);
    assert(strcmp(CHEN_FW_FULL_VERSION_STR, "1.5.4.4") == 0);
    assert(reply.payload[4] == PROTOCOL_VERSION);
    assert(reply.payload[3] == (uint8_t)CHEN_PROFILE);
    const uint32_t features = (uint32_t)reply.payload[9] |
                              ((uint32_t)reply.payload[10] << 8) |
                              ((uint32_t)reply.payload[11] << 16);
    assert((features & CHEN_FEATURE_BIT_ACTUATION) != 0u);
    assert((features & CHEN_FEATURE_BIT_ENCODER) != 0u);
    assert((features & CHEN_FEATURE_BIT_ESTOP) != 0u);
    assert((features & CHEN_FEATURE_BIT_RELAY_FB) == 0u);   /* V3.2 C01: no channels */
    assert((features & CHEN_FEATURE_BIT_PARAM_NVM) != 0u);
    assert((features & CHEN_FEATURE_BIT_IWDG) != 0u);
    assert((features & CHEN_FEATURE_BIT_IMU) != 0u);
    assert((features & CHEN_FEATURE_BIT_CURRENT) == 0u);      /* not fitted */
    assert((features & CHEN_FEATURE_BIT_SERVO_FB) == 0u);     /* not fitted */
    assert((features & CHEN_FEATURE_BIT_MOTOR_DIAG) != 0u);

    /* Parameter read works for the PC; runtime writes need no maintenance,
     * safety writes do. */
    request.type = MSG_PARAM_GET;
    request.length = 1u;
    request.payload[0] = (uint8_t)PARAM_TELEMETRY_MS;
    debug_inline(&svc, OWNER_PC, &request, &reply);
    assert(reply.type == MSG_PARAM_REPLY);

    SafetyInputs in = healthy();
    request.type = MSG_PARAM_SET;
    request.length = 5u;
    request.payload[0] = (uint8_t)PARAM_TELEMETRY_MS;
    protocol_put_u32(request.payload + 1, 100u);
    debug_apply(&svc, OWNER_PC, &request, &in, 1000u, &reply);
    assert(reply.type == MSG_ACK);

    request.payload[0] = (uint8_t)PARAM_MOTOR_LIMIT;
    protocol_put_u32(request.payload + 1, 700u);
    debug_apply(&svc, OWNER_PC, &request, &in, 1000u, &reply);
    assert(reply.type == MSG_NAK);                 /* PC: safety class denied */
    svc.maintenance = true;
    debug_apply(&svc, OWNER_BLE, &request, &in, 1000u, &reply);
    assert(reply.type == MSG_ACK);
    assert(params.value[PARAM_MOTOR_LIMIT] == 700);

    /* Before arming, motion from any source is refused. */
    request.type = MSG_MOTION;
    request.length = 4u;
    debug_apply(&svc, OWNER_PC, &request, &in, 1000u, &reply);
    assert(reply.type == MSG_NAK);

    /* V1.5.2: ARM no longer needs the physical re-enable. */
    request.type = MSG_ARM;
    request.length = 0u;
    debug_apply(&svc, OWNER_BLE, &request, &in, 1000u, &reply);
    assert(reply.type == MSG_ACK);
    assert(safety.state == REMOTE_ACTIVE);

    /* V1.5.4.4: BLE non-zero motor control is isolated for the first wired
     * bench round; a zero heartbeat is still accepted and can stop cleanly. */
    request.type = MSG_MOTION;
    request.length = 4u;
    request.sequence = 10u;
    protocol_put_u16(request.payload, 100u);
    protocol_put_u16(request.payload + 2, 100u);
    debug_apply(&svc, OWNER_BLE, &request, &in, 1010u, &reply);
    assert(reply.type == MSG_NAK && reply.payload[0] == ACK_DENIED);
    request.sequence = 10u;
    protocol_put_u16(request.payload, 0u);
    protocol_put_u16(request.payload + 2, 0u);
    debug_apply(&svc, OWNER_BLE, &request, &in, 1011u, &reply);
    assert(reply.type == MSG_MOTION_REPLY && reply.length == 4u);
    assert(safety.left == 0 && safety.right == 0);

    /* Stop is accepted from the owner and drops authority and power. */
    request.type = MSG_STOP;
    request.length = 0u;
    debug_apply(&svc, OWNER_BLE, &request, &in, 1020u, &reply);
    assert(reply.type == MSG_ACK);
    assert(safety.owner == OWNER_NONE && !safety_active(&safety));
    assert(!safety.want_power);

    /* V1.5.1+: the wired PC link can arm and drive. V1.5.2 needs no PE3.
     * STOP from another port is accepted while PC owns. */
    request.type = MSG_ARM;
    request.length = 0u;
    request.sequence = 11u;
    debug_apply(&svc, OWNER_PC, &request, &in, 1026u, &reply);
    assert(reply.type == MSG_ACK);
    assert(safety.state == REMOTE_ACTIVE && safety.owner == OWNER_PC);
    request.type = MSG_MOTION;
    request.length = 4u;
    request.sequence = 12u;
    protocol_put_u16(request.payload, (uint16_t)(int16_t)-100);
    protocol_put_u16(request.payload + 2, 100u);
    debug_apply(&svc, OWNER_PC, &request, &in, 1027u, &reply);
    assert(reply.type == MSG_MOTION_REPLY && reply.length == 4u);
    request.type = MSG_STOP;
    request.length = 0u;
    debug_apply(&svc, OWNER_BLE, &request, &in, 1028u, &reply);
    assert(reply.type == MSG_ACK);
    assert(safety.owner == OWNER_NONE);

    /* Saving parameters while the machine can move is refused. */
    assert(safety_arm(&safety, in, OWNER_LOCAL, true, 1031u));
    request.type = MSG_PARAM_SAVE;
    request.length = 0u;
    debug_apply(&svc, OWNER_BLE, &request, &in, 1032u, &reply);
    assert(reply.type == MSG_NAK);

    /* V1.5.2: PE3 is only a hard-fault clear. A latched hard fault reports
     * ACK_REENABLE; pressing PE3 clears it and the next ARM succeeds. */
    safety_trip(&safety, FAULT_LINK);
    request.type = MSG_ARM;
    request.length = 0u;
    request.sequence = 13u;
    debug_apply(&svc, OWNER_BLE, &request, &in, 1040u, &reply);
    assert(reply.type == MSG_NAK && reply.payload[0] == ACK_REENABLE);
    assert(safety_reenable(&safety, true, true, 1050u));
    debug_apply(&svc, OWNER_BLE, &request, &in, 1051u, &reply);
    assert(reply.type == MSG_ACK);
    assert(safety.state == REMOTE_ACTIVE);
}

int main(void)
{
    test_protocol();
    test_params();
    test_param_store();
    test_safety_arm();
    test_safety_link();
    test_safety_pc_link();
    test_safety_estop();
    test_safety_idle_arm();
    test_safety_servo();
    test_chassis();
    test_stall_guard();
    test_servo();
    test_pid();
    test_speed_loop();
    test_motor_contract();
    test_keys();
    test_snapshot();
    test_debug();
    puts("chen_bot_v_1_0 V1.5.4.4: protocol, params, store, safety, chassis, stall, servo,"
         " pid, speed loop, motor contract, keys, snapshot, debug passed");
    return 0;
}
