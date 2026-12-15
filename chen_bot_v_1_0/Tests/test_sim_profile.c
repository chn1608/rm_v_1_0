/* SIM profile contract (V1.5.0 §5 "SIM 禁止真实动力输出").
 *
 * This file is compiled with -DCHEN_PROFILE=1. It proves by execution, not by
 * comment, that the simulated build cannot arm or energise anything: if a future
 * change makes arming possible because "the safety chain looks fine", this test
 * fails.
 */
#include <assert.h>
#include <stdio.h>

#include "features.h"
#include "profile.h"
#include "safety.h"

#if CHEN_PROFILE != CHEN_SIM
#error "test_sim_profile.c must be built with CHEN_PROFILE=1"
#endif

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

int main(void)
{
    /* 1. Real output is compiled out in the simulated build. */
    assert(CHEN_REAL_OUTPUTS == 0);

    /* 2. Even a fully healthy chain plus a fresh re-enable cannot arm. */
    Safety s;
    safety_begin(&s);
    safety_self_test(&s, true);
    assert(s.state == STANDBY);
    assert(safety_reenable(&s, true, true, 10u));
    assert(!safety_arm(&s, healthy(), OWNER_BLE, true, 20u));
    assert(!safety_arm(&s, healthy(), OWNER_PC, false, 25u));
    assert(!safety_arm(&s, healthy(), OWNER_LOCAL, true, 30u));
    assert(s.owner == OWNER_NONE);
    assert(!safety_active(&s));
    assert(!safety_want_power(&s));

    /* 3. A motion command cannot be smuggled in either. */
    assert(!safety_motion(&s, healthy(), OWNER_BLE, s.session, 1u, 500, 500, 40u));
    assert(s.left == 0 && s.right == 0);
    assert(!safety_servo(&s, healthy(), OWNER_BLE, s.session, 1800u, 50u));
    assert(s.servo_us == 0u);

    /* 4. The simulation does not pretend the e-stop is wired in a way that
     *    would let it be treated as a measurement. */
    assert(CHEN_FEATURE_ESTOP_INPUT == 1);   /* driver exists ... */
    assert(CHEN_PROFILE == CHEN_SIM);        /* ... but this is the sim build */

    puts("chen_bot_v_1_0 V1.5.4.2: SIM profile cannot arm or energise (checked)");
    return 0;
}
