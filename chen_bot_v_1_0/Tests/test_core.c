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
#include "power_monitor.h"
#include "profile.h"
#include "protocol.h"
#include "safety.h"
#include "servo_ctrl.h"
#include "snapshot.h"
#include "speed_loop.h"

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
    assert(!params_set(&p, PARAM_MOTOR_LIMIT, 500, false));
    assert(params_set(&p, PARAM_MOTOR_LIMIT, 500, true));
    assert(!params_set(&p, PARAM_MOTOR_LIMIT, 5000, true));
    /* V1.5.4: reversal protection may not be disabled through a parameter and
     * the high-duty stall window may not be stretched beyond V3.2's 2 s. */
    assert(!params_set(&p, PARAM_REVERSAL_TICKS, 0, true));
    assert(params_set(&p, PARAM_REVERSAL_TICKS, 1, true));
    assert(!params_set(&p, PARAM_STALL_MS, 2001, true));
    assert(params_set(&p, PARAM_STALL_MS, 2000, true));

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
    assert(PARAM_STORE_VERSION == 3u);   /* V1.5.4.2 legacy-safe schema */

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

    /* Version 1 (V1.5.0) and version 2 (V1.5.1..V1.5.4) records are valid data
     * on flash but are NOT auto-applied by V1.5.4.2. The scan reports them as
     * LEGACY and preserves them. */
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
    protocol_put_u32(record + 4, 2u);
    hash = 2166136261u;
    for (unsigned i = 0; i < crc_offset; ++i) {
        hash ^= record[i];
        hash *= 16777619u;
    }
    protocol_put_u32(record + crc_offset, hash);
    assert(!param_store_parse(record, &loaded));

    /* Without flash the driver reports failure instead of pretending. */
    assert(!param_store_save(&p));
    assert(param_store_load_status() == (uint8_t)PARAM_LOAD_NO_FLASH);
}

/* T05: blank / legacy / CRC-bad / out-of-range / dirty / full flash images.
 * param_store_scan is pure: it must never modify the image, never pick a
 * legacy v2 calibration, and never erase a full sector. */
static void test_param_scan(void)
{
    enum { SLOTS = 6 };
    uint8_t image[SLOTS * PARAM_STORE_BYTES];
    memset(image, 0xFF, sizeof(image));
    Params p;
    params_defaults(&p);
    assert(params_set(&p, PARAM_MOTOR_LIMIT, 650, true));
    uint8_t record[PARAM_STORE_BYTES];
    assert(param_store_build(&p, record) == PARAM_STORE_BYTES);

    Params out;
    params_defaults(&out);
    uint8_t status = 0u;
    uint32_t next = 99u;
    assert(!param_store_scan(image, SLOTS, &out, &status, &next));
    assert(status == (uint8_t)PARAM_LOAD_BLANK && next == 0u);
    assert(out.value[PARAM_MOTOR_LIMIT] == BOARD_MOTOR_LIMIT_PERMILLE);

    /* Valid v3 record at slot 1: applied, next slot is the first empty. */
    memcpy(image + PARAM_STORE_BYTES, record, sizeof(record));
    assert(param_store_scan(image, SLOTS, &out, &status, &next));
    assert(status == (uint8_t)PARAM_LOAD_OK);
    assert(out.value[PARAM_MOTOR_LIMIT] == 650);
    assert(next == 0u);

    /* A v2 record with a valid CRC is legacy: not applied and reported. */
    memset(image, 0xFF, sizeof(image));
    memcpy(image, record, sizeof(record));
    protocol_put_u32(image + 4, 2u);
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < PARAM_STORE_BYTES - 8u; ++i) {
        hash ^= image[i];
        hash *= 16777619u;
    }
    protocol_put_u32(image + PARAM_STORE_BYTES - 8u, hash);
    params_defaults(&out);
    assert(!param_store_scan(image, SLOTS, &out, &status, &next));
    assert(status == (uint8_t)PARAM_LOAD_LEGACY && next == 1u);
    assert(out.value[PARAM_MOTOR_LIMIT] == BOARD_MOTOR_LIMIT_PERMILLE);
    /* The legacy bytes are untouched. */
    assert(protocol_u32(image + 4) == 2u);

    /* CRC-bad record: reported invalid, defaults kept, no erase. */
    protocol_put_u32(image + 4, PARAM_STORE_VERSION);  /* v3 + stale CRC */
    image[40] ^= 0xFFu;
    params_defaults(&out);
    assert(!param_store_scan(image, SLOTS, &out, &status, &next));
    assert(status == (uint8_t)PARAM_LOAD_INVALID);
    assert(out.value[PARAM_MOTOR_LIMIT] == BOARD_MOTOR_LIMIT_PERMILLE);

    /* Out-of-range record with a good CRC is rejected. */
    memset(image, 0xFF, sizeof(image));
    memcpy(image, record, sizeof(record));
    protocol_put_u32(image + 16 + (unsigned)PARAM_MOTOR_LIMIT * 4u, 0xFFFFFFFFu);
    hash = 2166136261u;
    for (unsigned i = 0; i < PARAM_STORE_BYTES - 8u; ++i) {
        hash ^= image[i];
        hash *= 16777619u;
    }
    protocol_put_u32(image + PARAM_STORE_BYTES - 8u, hash);
    params_defaults(&out);
    assert(!param_store_scan(image, SLOTS, &out, &status, &next));
    assert(status == (uint8_t)PARAM_LOAD_INVALID);

    /* Dirty slot at 0 followed by a valid v3 at 1: still found. */
    memset(image, 0xFF, sizeof(image));
    image[0] = 0x11u;
    memcpy(image + PARAM_STORE_BYTES, record, sizeof(record));
    assert(param_store_scan(image, SLOTS, &out, &status, &next));
    /* The dirty slot is never overwritten; append goes to the first empty slot. */
    assert(status == (uint8_t)PARAM_LOAD_OK && next == 2u);
    assert(out.value[PARAM_MOTOR_LIMIT] == 650);

    /* Full image: record still applied, save target is SLOTS (refused), no
     * erase/compaction in scan. */
    uint8_t full[2 * PARAM_STORE_BYTES];
    memset(full, 0xFF, sizeof(full));
    memcpy(full, record, sizeof(record));
    memcpy(full + PARAM_STORE_BYTES, record, sizeof(record));
    assert(param_store_scan(full, 2u, &out, &status, &next));
    assert(status == (uint8_t)PARAM_LOAD_FULL && next == 2u);
    assert(out.value[PARAM_MOTOR_LIMIT] == 650);
}

/* ------------------------------------------------------------------ safety */

static SafetyInputs healthy(void)
{
    SafetyInputs in = {0};
    in.interlocks_valid = true;
    in.power_ok = true;
    in.voltage_valid = true;
    in.power_stable = true;
    in.power_bad = false;
    in.power_wait = false;
    in.outputs_ready = true;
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

    /* V1.5.4.2: boot/STOP do not require PE3; PE2 and bus validity are live. */
    SafetyInputs in = healthy();
    assert(safety_arm(&s, in, OWNER_PC, false, 100u));
    assert(s.state == REMOTE_ACTIVE && s.owner == OWNER_PC);
    assert(s.link_watch && s.link_owner == OWNER_PC);
    safety_stop(&s);
    assert(!s.reenable_required);       /* normal STOP does not require PE3 */
    /* An explicit STOP still allows the next ARM without PE3. */
    assert(safety_arm(&s, in, OWNER_BLE, true, 130u));
    assert(s.state == REMOTE_ACTIVE && s.owner == OWNER_BLE);
    assert(s.want_power);
    const uint32_t session = s.session;

    /* A second arm from a different owner while active is refused. */
    assert(!safety_arm(&s, in, OWNER_LOCAL, true, 140u));

    assert(safety_motion(&s, in, OWNER_BLE, session, 1u, 300, -300, 140u));
    assert(s.left == 300 && s.right == -300);
    /* Duplicate and stale sequence numbers are dropped. */
    assert(!safety_motion(&s, in, OWNER_BLE, session, 1u, 400, 400, 150u));
    assert(s.left == 300);
    /* Out of range commands are refused. */
    assert(!safety_motion(&s, in, OWNER_BLE, session, 2u, 2000, 0, 160u));
    /* A wrong session cannot steer the robot. */
    assert(!safety_motion(&s, in, OWNER_BLE, session + 1u, 3u, 100, 100, 170u));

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

    /* An explicit stop drops the power request; re-arm without PE3. */
    safety_stop(&s);
    assert(s.state == STANDBY && !s.want_power && !s.reenable_required);
    assert(safety_arm(&s, in, OWNER_BLE, true, 700u));
    assert(s.state == REMOTE_ACTIVE);

    /* A hard fault requires PE3 before the next ARM. */
    safety_trip(&s, FAULT_DEVICE);
    assert(s.state == FAULT && s.reenable_required);
    assert(!safety_arm(&s, in, OWNER_BLE, true, 800u));
    SafetyInputs re = healthy();
    assert(safety_reenable_checked(&s, true, true,
                                   re.voltage_valid && re.power_ok && re.power_stable, 810u));
    assert(safety_arm(&s, in, OWNER_BLE, true, 820u));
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
    SafetyInputs re = healthy();
    assert(safety_reenable_checked(&s, true, true,
                                   re.voltage_valid && re.power_ok && re.power_stable, 21000u));
    assert(safety_arm(&s, healthy(), OWNER_BLE, true, 21010u));
    assert(s.session == session + 1u);

    /* Short loss + recovery: motion is disarmed, but a normal ARM returns
     * without PE3 (V1.5.4.2 removes the repeated confirmation). */
    Safety q = armed_remote();
    SafetyInputs qlost = healthy();
    qlost.ble_link = false;
    safety_step(&q, qlost, 700u);
    assert(safety_link_stage(&q) == LINK_DEGRADED);
    assert(!safety_active(&q));
    safety_step(&q, healthy(), 800u);
    assert(safety_link_stage(&q) == LINK_OK);
    assert(!q.reenable_required);
    assert(safety_arm(&q, healthy(), OWNER_BLE, true, 810u));
    assert(safety_active(&q));
}

/* V1.5.1: a PC-owned session is supervised on the PC link, not on BLE. */
static void test_safety_pc_link(void)
{
    Safety s;
    safety_begin(&s);
    safety_self_test(&s, true);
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
    SafetyInputs re = healthy();
    assert(safety_reenable_checked(&s, true, true,
                                   re.voltage_valid && re.power_ok && re.power_stable, 20000u));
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

    /* V1.5.4.2: PE2 is a live interlock. Open -> ESTOP/off/no authority; it is
     * not a permanent PE3 lock. */
    safety_step(&s, in, 100u);
    assert(s.state == ESTOP);
    assert((s.faults & FAULT_ESTOP) != 0u);
    assert(!safety_active(&s));
    assert(!s.want_power);
    assert(!s.reenable_required);
    assert(!safety_arm(&s, in, OWNER_BLE, true, 110u));
    /* PE3 cannot bypass an open emergency stop. */
    assert(!safety_reenable(&s, false, true, 120u));
    in.estop = false;
    safety_step(&s, in, 130u);
    assert(s.state == STANDBY);
    assert((s.faults & FAULT_ESTOP) == 0u);
    /* Release returns to STANDBY, never auto-ARM; no PE3 needed. */
    assert(!safety_active(&s));
    assert(safety_arm(&s, in, OWNER_BLE, true, 140u));
    assert(s.state == REMOTE_ACTIVE);

    /* E-stop while active: same tick removes authority/power. */
    SafetyInputs again = healthy();
    again.estop = true;
    safety_step(&s, again, 150u);
    assert(s.state == ESTOP);
    assert((s.faults & FAULT_ESTOP) != 0u);
    assert(s.left == 0 && s.right == 0);
    assert(!s.want_power);
    SafetyInputs released = healthy();
    safety_step(&s, released, 160u);
    assert(s.state == STANDBY);
    assert(!safety_active(&s));

    /* A re-enable while active is denied and must not replay old targets. */
    Safety a;
    safety_begin(&a);
    safety_self_test(&a, true);
    assert(safety_arm(&a, released, OWNER_PC, false, 20u));
    assert(safety_motion(&a, released, OWNER_PC, a.session, 1u, 500, 500, 30u));
    assert(safety_servo(&a, released, OWNER_PC, a.session, 1700u, 30u));
    assert(!safety_reenable(&a, true, true, 40u));
    assert(safety_active(&a));
    assert(a.left == 500 && a.right == 500);
}

static void test_safety_voltage(void)
{
    Safety s;
    safety_begin(&s);
    safety_self_test(&s, true);
    SafetyInputs in = healthy();
    assert(safety_arm(&s, in, OWNER_BLE, true, 20u));
    assert(safety_motion(&s, in, OWNER_BLE, s.session, 1u, 300, 300, 30u));

    /* A live power fault cuts output immediately but is not a PE3 lock. */
    SafetyInputs invalid = healthy();
    invalid.voltage_valid = false;
    invalid.power_ok = false;
    invalid.power_stable = false;
    invalid.power_bad = true;
    safety_step(&s, invalid, 40u);
    assert(s.state == FAULT);
    assert((s.faults & FAULT_POWER) != 0u);
    assert(!safety_active(&s));
    assert(!s.want_power);
    assert(!s.reenable_required);
    assert(!safety_arm(&s, invalid, OWNER_BLE, true, 50u));
    const uint32_t trips = s.trip_count;
    safety_step(&s, invalid, 45u);
    safety_step(&s, invalid, 50u);
    assert(s.trip_count == trips);          /* no 5 ms re-count / re-latch */

    /* One good sample is not enough: wait for the stable window. */
    SafetyInputs recovering = healthy();
    recovering.power_stable = false;
    safety_step(&s, recovering, 60u);
    assert(s.state == FAULT);
    assert(!safety_arm(&s, recovering, OWNER_BLE, true, 70u));
    recovering.power_stable = true;
    safety_step(&s, recovering, 180u);
    assert(s.state == STANDBY);
    assert((s.faults & FAULT_POWER) == 0u);
    assert(safety_arm(&s, recovering, OWNER_BLE, true, 190u));
    assert(safety_active(&s));

    /* Out-of-window sample with valid measurement -> FAULT_POWER, then
     * auto-recovery after a stable good window. */
    SafetyInputs over = healthy();
    over.power_ok = false;
    over.power_bad = true;
    safety_step(&s, over, 200u);
    assert(s.state == FAULT);
    assert((s.faults & FAULT_POWER) != 0u);

    /* Bounded start-up wait: no samples -> no fault loop, no ARM. */
    Safety b;
    safety_begin(&b);
    safety_self_test(&b, true);
    SafetyInputs wait = healthy();
    wait.voltage_valid = false;
    wait.power_ok = false;
    wait.power_stable = false;
    wait.power_wait = true;
    for (uint32_t t = 0u; t < 500u; t += 5u) safety_step(&b, wait, t);
    assert(b.state == STANDBY);
    assert((b.faults & FAULT_POWER) == 0u);
    assert(!safety_arm(&b, wait, OWNER_PC, false, 505u));
    /* Timeout/failure is reported as a live power fault, recoverable later. */
    wait.power_wait = false;
    wait.power_bad = true;
    safety_step(&b, wait, 510u);
    assert(b.state == FAULT && (b.faults & FAULT_POWER) != 0u);
    SafetyInputs back = healthy();
    back.power_stable = true;
    safety_step(&b, back, 620u);
    assert(b.state == STANDBY);
    assert(safety_arm(&b, back, OWNER_PC, false, 630u));

    /* Motion timeout uses the parameter window when supplied. */
    Safety t;
    safety_begin(&t);
    safety_self_test(&t, true);
    SafetyInputs fast = healthy();
    fast.motion_timeout_ms = 100u;
    assert(safety_arm(&t, fast, OWNER_PC, false, 20u));
    assert(safety_motion(&t, fast, OWNER_PC, t.session, 1u, 200, 200, 30u));
    safety_step(&t, fast, 131u);
    assert(!safety_active(&t));
    assert((t.faults & FAULT_TIMEOUT) != 0u);
}

/* T01–T04: bus qualification without touching the hardware. */
static void test_power_monitor(void)
{
    PowerMonitor pm;
    /* T01: bounded startup wait with no ADC samples. */
    power_monitor_init(&pm, 0u, 500u, 20u, 100u);
    for (uint32_t t = 0u; t < 500u; t += 5u) {
        power_monitor_step(&pm, false, 0, t, 12000, 17400);
        assert(pm.startup_waiting);
        assert(!pm.power_bad);
        assert(!pm.power_stable);
    }
    power_monitor_step(&pm, false, 0, 500u, 12000, 17400);
    assert(!pm.startup_waiting);
    assert(pm.power_bad);                       /* explained power fault */
    assert(power_monitor_age_ms(&pm, 500u) == POWER_MONITOR_AGE_UNKNOWN);
    /* Good samples recover after the stable window. */
    for (uint32_t t = 505u; t <= 620u; t += 5u) {
        power_monitor_step(&pm, true, 14800, t, 12000, 17400);
    }
    assert(pm.power_stable && !pm.power_bad);
    assert(power_monitor_age_ms(&pm, 620u) == 0u);

    /* Startup with good samples ends the wait as soon as stable. */
    power_monitor_init(&pm, 0u, 500u, 20u, 100u);
    for (uint32_t t = 0u; t <= 110u; t += 5u) {
        power_monitor_step(&pm, true, 14800, t, 12000, 17400);
    }
    assert(!pm.startup_waiting);
    assert(pm.power_stable && !pm.power_bad);

    /* T02: one invalid sample is tolerated; persistent invalid faults; no
     * fake voltage value is marked good. */
    power_monitor_init(&pm, 0u, 0u, 20u, 100u);
    for (uint32_t t = 0u; t <= 100u; t += 5u) {
        power_monitor_step(&pm, true, 14800, t, 12000, 17400);
    }
    assert(pm.power_stable);
    power_monitor_step(&pm, false, 0, 105u, 12000, 17400);
    assert(!pm.power_bad && !pm.sample_valid);
    power_monitor_step(&pm, true, 14800, 110u, 12000, 17400);
    assert(!pm.power_bad);          /* one good sample resets bad, not stability */
    for (uint32_t t = 200u; t <= 220u; t += 5u) {
        power_monitor_step(&pm, false, 0, t, 12000, 17400);
    }
    assert(pm.power_bad);
    for (uint32_t t = 225u; t <= 340u; t += 5u) {
        power_monitor_step(&pm, true, 14800, t, 12000, 17400);
    }
    assert(!pm.power_bad && pm.power_stable);

    /* T03: a slow 12 -> 4 V decline is a real out-of-range condition as soon
     * as it crosses the 12 V floor (no long averaging hiding it). */
    power_monitor_init(&pm, 0u, 0u, 20u, 100u);
    bool tripped = false;
    for (uint32_t i = 0u; i < 200u; ++i) {
        const int32_t mv = 14800 - (int32_t)i * 20;   /* 14.8 -> 10.8 V */
        power_monitor_step(&pm, true, mv, i * 5u, 12000, 17400);
        if (mv < 12000 && pm.power_bad) tripped = true;
    }
    assert(tripped);
    assert(pm.power_bad);

    /* T04: out-of-range is immediate; invalid vs out-of-range is distinct. */
    power_monitor_init(&pm, 0u, 0u, 20u, 100u);
    power_monitor_step(&pm, true, 17500, 0u, 12000, 17400);
    assert(pm.power_bad);
    assert(pm.sample_valid && !pm.sample_good);
    power_monitor_init(&pm, 0u, 0u, 20u, 100u);
    power_monitor_step(&pm, false, 0, 0u, 12000, 17400);
    assert(!pm.power_bad && !pm.sample_valid);
}

/* H09/T07: motor-local faults stop the chassis but keep the healthy steering
 * session and its servo authority. Global faults still remove power/servo. */
static void test_motor_fault_isolation(void)
{
    Safety s = armed_remote();
    SafetyInputs in = healthy();
    assert(safety_motion(&s, in, OWNER_BLE, s.session, 1u, 400, 400, 120u));
    assert(safety_servo(&s, in, OWNER_BLE, s.session, 1800u, 121u));
    safety_motor_fault_at(&s, FAULT_STALL, 130u);
    assert(s.state == REMOTE_ACTIVE && s.owner == OWNER_BLE);
    assert(safety_active(&s));
    assert(safety_motor_faulted(&s));
    assert(s.left == 0 && s.right == 0);
    assert(!s.motion_permitted);
    assert(s.servo_us == 1800u && s.servo_valid);
    assert(s.want_power || safety_active(&s));
    /* Motion is rejected while the motor fault is latched; steering is not. */
    assert(!safety_motion(&s, in, OWNER_BLE, s.session, 2u, 100, 100, 140u));
    assert(safety_servo(&s, in, OWNER_BLE, s.session, 1600u, 141u));
    assert(s.servo_us == 1600u);
    /* A persistent stall does not re-count or change the first cause. */
    const uint32_t trips = s.trip_count;
    safety_motor_fault_at(&s, FAULT_STALL, 150u);
    assert(s.trip_count == trips);
    assert((s.first_fault & FAULT_STALL) != 0u);
    /* STOP clears the motor-local latch; a global fault still cuts power. */
    safety_stop(&s);
    assert(!safety_motor_faulted(&s));
    assert((s.faults & FAULT_STALL) == 0u);
    assert(s.state == STANDBY);
    assert(safety_arm(&s, in, OWNER_BLE, true, 160u));
    safety_trip_at(&s, FAULT_POWER, 170u);
    assert(!safety_active(&s));
    assert(!s.want_power);
    assert(s.servo_us == 0u);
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

    speed_loop_init(&loop, true, 150, 1000, 1000, 0, 0);
    assert(speed_loop_enabled(&loop));
    /* V1.5.4: closed loop with no valid measurement stops and flags invalid;
     * it must not silently continue as open loop. */
    assert(speed_loop_step(&loop, 500, 0, false, 20u) == 0);
    assert(speed_loop_invalid(&loop));
    /* Missing encoder readiness has the same fail-safe behaviour. */
    speed_loop_set_feedback_ready(&loop, false);
    assert(speed_loop_step(&loop, 500, 0, true, 20u) == 0);
    assert(speed_loop_invalid(&loop));
    speed_loop_set_feedback_ready(&loop, true);
    /* Valid measurement: 500 permille asks for 75 rpm; standing still with a
     * unity gain gives 75 permille of correction. */
    assert(speed_loop_step(&loop, 500, 0, true, 20u) == 75);
    /* At the setpoint the output is zero. */
    assert(speed_loop_step(&loop, 500, 75, true, 20u) == 0);
    /* Zero command resets the loop. */
    assert(speed_loop_step(&loop, 0, 0, true, 20u) == 0);

    /* T13: free-running 16-bit encoder difference handles wrap and direction. */
    assert(board_encoder_wrap_delta(0xFFFEu, 0x0002u) == 4);
    assert(board_encoder_wrap_delta(0x0001u, 0xFFFFu) == -2);
    assert(board_encoder_wrap_delta(0x8000u, 0x8000u) == 0);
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

static void test_chassis_feedback(void)
{
    /* Per-wheel stall detection with a start/reversal grace. The duty guard is
     * deliberately set to an unreachable threshold so this exercises the
     * feedback path only. */
    Chassis c;
    chassis_init(&c, 1000, 200, 0u);
    chassis_configure_stall(&c, 1000u, 200u, 10000u, 5000u);
    uint32_t now = 1000u;
    for (unsigned i = 0u; i < 4u; ++i) {
        now += 10u;
        assert(chassis_set_wheels_at(&c, 700, 0, true, now));
    }
    assert(chassis_wheel(&c, 0u) == 700);
    uint8_t result = 0u;
    for (unsigned i = 0u; i < 30u; ++i) {   /* left moving: no false stall */
        now += 10u;
        result |= chassis_feedback_step(&c, true, true, 100, true, 0, now);
    }
    assert(result == 0u);
    assert(!chassis_stall_tripped(&c));
    for (unsigned i = 0u; i < 25u; ++i) {   /* left stops while driven */
        now += 10u;
        result |= chassis_feedback_step(&c, true, true, 0, true, 0, now);
    }
    assert((result & CHASSIS_FEEDBACK_STALL) != 0u);
    assert(chassis_wheel_stall_tripped(&c, 0u));
    assert(!chassis_wheel_stall_tripped(&c, 1u));  /* right was never driven */

    /* Negative command with no counts is also a stall (sign handling). */
    Chassis n;
    chassis_init(&n, 1000, 200, 0u);
    chassis_configure_stall(&n, 1000u, 200u, 10000u, 5000u);
    for (unsigned i = 0u; i < 4u; ++i) {
        now += 10u;
        assert(chassis_set_wheels_at(&n, -700, 0, true, now));
    }
    result = 0u;
    for (unsigned i = 0u; i < 50u; ++i) {
        now += 10u;
        result |= chassis_feedback_step(&n, true, true, 0, true, 0, now);
    }
    assert((result & CHASSIS_FEEDBACK_STALL) != 0u);

    /* Low duty is still monitored once the wheel is driven. */
    Chassis low;
    chassis_init(&low, 1000, 100, 0u);
    chassis_configure_stall(&low, 1000u, 200u, 10000u, 5000u);
    for (unsigned i = 0u; i < 3u; ++i) {
        now += 10u;
        assert(chassis_set_wheels_at(&low, 300, 0, true, now));
    }
    assert(chassis_wheel(&low, 0u) == 300);
    result = 0u;
    for (unsigned i = 0u; i < 50u; ++i) {
        now += 10u;
        result |= chassis_feedback_step(&low, true, true, 0, true, 0, now);
    }
    assert((result & CHASSIS_FEEDBACK_STALL) != 0u);

    /* Invalid encoder data is reported separately from a valid zero RPM. */
    Chassis e;
    chassis_init(&e, 1000, 200, 0u);
    chassis_configure_stall(&e, 1000u, 200u, 10000u, 5000u);
    for (unsigned i = 0u; i < 4u; ++i) {
        now += 10u;
        assert(chassis_set_wheels_at(&e, 700, 0, true, now));
    }
    result = 0u;
    for (unsigned i = 0u; i < 50u; ++i) {
        now += 10u;
        result |= chassis_feedback_step(&e, true, false, 0, true, 0, now);
    }
    assert((result & CHASSIS_FEEDBACK_ENCODER) != 0u);
    assert(chassis_wheel_encoder_invalid(&e, 0u));

    /* Shared duty budget protects the 5 V rail with both wheels high. */
    Chassis b;
    chassis_init(&b, 1000, 1000, 0u);
    chassis_configure_stall(&b, 700u, 5000u, 10000u, 2000u);
    for (unsigned i = 0u; i < 101u; ++i) {
        now += 10u;
        (void)chassis_set_wheels_at(&b, 1000, 1000, true, now);
    }
    assert(chassis_stall_tripped(&b));
    assert(chassis_wheel_budget_tripped(&b, 0u));
    assert(chassis_wheel_budget_tripped(&b, 1u));

    /* Re-arm clears the latches but not a full rolling budget; a new window
     * expires it. */
    chassis_stall_release(&b, now);
    assert(!chassis_stall_tripped(&b));
    now += 10001u;
    (void)chassis_set_wheels_at(&b, 0, 0, false, now);
    assert(!chassis_stall_tripped(&b));

    /* STOP/fault abort keeps the last direction so a quick reverse still
     * passes through zero for the reversal guard. */
    Chassis r;
    chassis_init(&r, 1000, 500, 2u);
    chassis_set_wheels_at(&r, 500, 500, true, now + 10u);
    chassis_abort(&r);
    assert(chassis_wheel(&r, 0u) == 0);
    chassis_set_wheels_at(&r, -500, -500, true, now + 15u);
    assert(chassis_wheel(&r, 0u) == 0);   /* still in reversal hold */
}

static void test_motor_diag(void)
{
    Snapshot s;
    snapshot_clear(&s);
    s.state = REMOTE_ACTIVE;
    s.owner = OWNER_BLE;
    s.motion_permitted = true;
    s.motor_enabled = true;
    s.k1_cmd = true;
    s.k2_cmd = true;
    s.left_cmd = -700;
    s.right_cmd = 700;
    s.left_out = -700;
    s.right_out = 700;
    s.left_pwm_ccr = 700u;
    s.right_pwm_ccr = 700u;
    s.left_dir = -1;
    s.right_dir = 1;
    s.encoder_ok = true;
    s.left_rpm_valid = true;
    s.wheel_rpm[0] = (Reading){-120, 0, DATA_MEASURED, true};
    s.wheel_rpm[1] = (Reading){120, 0, DATA_MEASURED, true};
    s.left_enc_total = -12345;
    s.right_enc_total = 54321;
    s.left_enc_delta = -12;
    s.right_enc_delta = 12;
    s.left_loop_setpoint_rpm = -100;
    s.right_loop_setpoint_rpm = 100;
    s.left_loop_out = -500;
    s.right_loop_out = 500;
    s.power_stage = 2u;
    s.power_enabled = true;
    uint8_t diag[SNAPSHOT_MOTOR_DIAG_BYTES];
    snapshot_encode_motor_diag(&s, diag);
    assert(diag[0] == SNAPSHOT_MOTOR_DIAG_LAYOUT);
    assert((diag[1] & 0x01u) != 0u);
    assert((diag[1] & 0x02u) != 0u);
    assert((diag[1] & 0x04u) != 0u && (diag[1] & 0x08u) != 0u);
    assert(diag[2] == OWNER_BLE);
    assert(diag[3] == 0xFFu);
    assert((int16_t)protocol_u16(diag + 4) == -700);
    assert((int16_t)protocol_u16(diag + 6) == 700);
    assert((int16_t)protocol_u16(diag + 8) == -700);
    assert(protocol_u16(diag + 12) == 700u);
    assert((int8_t)diag[16] == -1 && (int8_t)diag[17] == 1);
    assert((diag[18] & 0x20u) != 0u);
    assert(diag[19] == LINK_OK);
    assert((int16_t)protocol_u16(diag + 20) == -120);
    assert((int16_t)protocol_u16(diag + 22) == 120);
    assert((int16_t)protocol_u16(diag + 24) == -12);
    assert((int32_t)protocol_u32(diag + 28) == -12345);
    assert((int32_t)protocol_u32(diag + 32) == 54321);
    assert((int16_t)protocol_u16(diag + 42) == -100);
    assert((int16_t)protocol_u16(diag + 44) == 100);
    assert((int16_t)protocol_u16(diag + 46) == -500);
    assert((int16_t)protocol_u16(diag + 48) == 500);
    assert(diag[62] == 2u);

    uint8_t build[SNAPSHOT_BUILD_INFO_BYTES];
    snapshot_encode_build_info(build);
    assert(build[0] == SNAPSHOT_BUILD_INFO_LAYOUT);
    assert(build[1] == 7u);
    assert(memcmp(build + 2, "1.5.4.2", 7u) == 0);
    assert(build[2 + 7] == 0u);

    /* V1.5.4.2 SYS_DIAG: raw ADC, computed/filtered voltage, NVM status and
     * first-fault are independent of STATUS/MOTOR_DIAG. */
    Snapshot d;
    snapshot_clear(&d);
    d.state = FAULT;
    d.adc_ready = true;
    d.adc_refresh_ok = true;
    d.battery_mv = (Reading){5350, 1000u, DATA_UNCALIBRATED, true};
    d.battery_filtered_mv = 5400;
    d.battery_filtered_valid = true;
    d.battery_age_ms = 5u;
    d.adc_raw_bus = 603u;
    d.adc_raw_key = 2000u;
    d.adc_timeout_count = 1u;
    d.adc_overrun_count = 2u;
    d.adc_start_error_count = 3u;
    d.adc_rank_error_count = 4u;
    d.adc_gain_milli = 8864;
    d.adc_offset_mv = 0;
    d.first_fault = FAULT_POWER;
    d.faults = FAULT_POWER;
    d.trip_count = 1u;
    d.params_revision = 7u;
    d.vbat_min_mv = 12000u;
    d.vbat_max_mv = 17400u;
    d.vbat_effective_max_mv = 17400u;
    d.nvm_load_status = (uint8_t)PARAM_LOAD_LEGACY;
    d.nvm_calibration_ignored = true;
    d.power_wait = true;
    d.power_ok = false;
    d.power_stable = false;
    d.power_bad = true;
    uint8_t sys[SNAPSHOT_SYS_DIAG_BYTES];
    snapshot_encode_sys_diag(&d, sys);
    assert(sys[0] == SNAPSHOT_SYS_DIAG_LAYOUT);
    assert((sys[1] & 0x03u) == 0x03u);
    assert((sys[1] & 0x04u) != 0u);   /* valid reading */
    assert((sys[1] & 0x10u) != 0u);   /* startup wait */
    assert((sys[1] & 0x40u) != 0u);   /* power bad */
    assert(sys[4] == (uint8_t)FAULT);
    assert(sys[5] == (uint8_t)PARAM_LOAD_LEGACY);
    assert(protocol_u16(sys + 8) == 603u);
    assert(protocol_u16(sys + 10) == 2000u);
    assert(protocol_u16(sys + 12) == 1u);
    assert(protocol_u16(sys + 14) == 2u);
    assert(protocol_u16(sys + 16) == 3u);
    assert(protocol_u16(sys + 18) == 4u);
    assert((int32_t)protocol_u32(sys + 20) == 8864);
    assert((int32_t)protocol_u32(sys + 28) == 5350);
    assert((int32_t)protocol_u32(sys + 32) == 5400);
    assert(protocol_u32(sys + 36) == 5u);
    assert(protocol_u32(sys + 40) == FAULT_POWER);
    assert(protocol_u32(sys + 44) == FAULT_POWER);
    assert(protocol_u16(sys + 48) == 1u);
    assert(protocol_u32(sys + 50) == 7u);
    assert(protocol_u16(sys + 54) == 12000u);
    assert(protocol_u16(sys + 56) == 17400u);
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
    debug_init(&svc, &params, &safety, &snap, NULL);

    Frame request = {0}, reply = {0};

    /* Read-only commands are answered inline. */
    assert(debug_is_inline(MSG_STATUS));
    assert(debug_is_inline(MSG_VERSION));
    assert(debug_is_inline(MSG_HEALTH));
    assert(debug_is_inline(MSG_PARAM_GET));
    assert(debug_is_inline(MSG_SYS_DIAG));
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
    assert((features & CHEN_FEATURE_BIT_MOTOR_DIAG) != 0u);
    assert((features & CHEN_FEATURE_BIT_BUILD_INFO) != 0u);
    assert((features & CHEN_FEATURE_BIT_SYS_DIAG) != 0u);
    assert((features & CHEN_FEATURE_BIT_CURRENT) == 0u);      /* not fitted */
    assert((features & CHEN_FEATURE_BIT_SERVO_FB) == 0u);     /* not fitted */

    /* Parameter read works for the PC; runtime writes need no maintenance,
     * safety writes do. */
    request.type = MSG_PARAM_GET;
    request.length = 1u;
    request.payload[0] = (uint8_t)PARAM_TELEMETRY_MS;
    debug_inline(&svc, OWNER_PC, &request, &reply);
    assert(reply.type == MSG_PARAM_REPLY);

    /* V1.5.4.2 read-only SYS_DIAG is feature-gated and 64 bytes. */
    request.type = MSG_SYS_DIAG;
    request.length = 0u;
    debug_inline(&svc, OWNER_PC, &request, &reply);
    assert(reply.type == MSG_SYS_DIAG_REPLY && reply.length == SNAPSHOT_SYS_DIAG_BYTES);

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

    /* V1.5.4.2: boot no longer requires PE3; PE2 and bus validity are live. */
    request.type = MSG_ARM;
    request.length = 0u;
    debug_apply(&svc, OWNER_BLE, &request, &in, 1000u, &reply);
    assert(reply.type == MSG_ACK);
    assert(safety.state == REMOTE_ACTIVE);

    /* Motion is accepted from the owner and the reply echoes the applied value. */
    request.type = MSG_MOTION;
    request.length = 4u;
    request.sequence = 10u;
    protocol_put_u16(request.payload, 100u);
    protocol_put_u16(request.payload + 2, 100u);
    debug_apply(&svc, OWNER_BLE, &request, &in, 1010u, &reply);
    assert(reply.type == MSG_MOTION_REPLY && reply.length == 4u);
    assert(protocol_u16(reply.payload) == 100u);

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

    /* PE3 remains the clear for latched hard faults (10 s link loss/device):
     * ARM reports ACK_REENABLE until PE3 clears it. */
    safety_trip(&safety, FAULT_LINK);
    request.type = MSG_ARM;
    request.length = 0u;
    request.sequence = 13u;
    debug_apply(&svc, OWNER_BLE, &request, &in, 1040u, &reply);
    assert(reply.type == MSG_NAK && reply.payload[0] == ACK_REENABLE);
    SafetyInputs re = healthy();
    assert(safety_reenable_checked(&safety, true, true,
                                   re.voltage_valid && re.power_ok && re.power_stable, 1050u));
    debug_apply(&svc, OWNER_BLE, &request, &in, 1051u, &reply);
    assert(reply.type == MSG_ACK);
    assert(safety.state == REMOTE_ACTIVE);
}

int main(void)
{
    test_protocol();
    test_params();
    test_param_store();
    test_param_scan();
    test_safety_arm();
    test_safety_link();
    test_safety_pc_link();
    test_safety_estop();
    test_safety_voltage();
    test_power_monitor();
    test_motor_fault_isolation();
    test_safety_idle_arm();
    test_safety_servo();
    test_chassis();
    test_stall_guard();
    test_chassis_feedback();
    test_servo();
    test_pid();
    test_speed_loop();
    test_keys();
    test_snapshot();
    test_motor_diag();
    test_debug();
    puts("chen_bot_v_1_0 V1.5.4.2: protocol, params, store/scan, safety, power monitor,"
         " motor isolation, chassis, feedback guard, stall, servo, pid, speed loop, keys,"
         " snapshot, motor/sys diag, debug passed");
    return 0;
}
