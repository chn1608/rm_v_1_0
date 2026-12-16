#include "safety.h"
#include "board_config.h"
#include "features.h"
#include "profile.h"
#include <stddef.h>

/* Drop motion authority. `keep_servo` leaves the steering pulse where it is so
 * a brief link hiccup does not swing the wheels to centre (V3.0 §6.7 item 5);
 * an explicit stop does reset it. */
static void disarm_motion(Safety *s, bool keep_servo)
{
    s->owner = OWNER_NONE;
    s->left = 0;
    s->right = 0;
    s->have_seq = false;
    s->motion_permitted = false;
    s->motion_timeout_armed = false;
    if (!keep_servo) {
        s->servo_us = 0u;
        s->servo_valid = false;
    }
}

static void force_safe(Safety *s)
{
    s->want_power = false;
    s->link_watch = false;
    s->link_owner = OWNER_NONE;
    /* link_stage is left as it is: it is the diagnostic record of what happened
     * (OK / degraded / lost) and the next successful arm resets it. */
    s->reenable_ok = false;
}

void safety_begin(Safety *s)
{
    const Safety initial = {.state = BOOT};
    *s = initial;
    s->state = SELF_TEST;
    s->reenable_required = true;
}

void safety_note_boot_faults(Safety *s, uint32_t faults)
{
    if (faults == 0u) return;
    s->faults |= faults;
    s->state = FAULT;
    s->reenable_required = true;
}

void safety_trip(Safety *s, uint32_t faults)
{
    if (faults == 0u) return;
    ++s->trip_count;
    disarm_motion(s, false);
    s->faults |= faults;
    s->state = (s->faults & FAULT_ESTOP) != 0u ? ESTOP : FAULT;
    s->reenable_required = true;
    force_safe(s);
}

void safety_soft_fault(Safety *s, uint32_t faults)
{
    if (faults == 0u) return;
    /* Soft faults keep the power stage request untouched: this is what makes a
     * 200 ms command gap recoverable without a relay cycle. */
    s->faults |= (faults & (uint32_t)FAULT_SOFT_MASK);
    disarm_motion(s, true);
    if (s->state == LOCAL_ACTIVE || s->state == REMOTE_ACTIVE) s->state = STANDBY;
}

void safety_self_test(Safety *s, bool passed)
{
    if (s->state != SELF_TEST) return;
    if (passed) s->state = STANDBY;
    else safety_trip(s, FAULT_SELF_TEST);
}

void safety_stop(Safety *s)
{
    disarm_motion(s, false);
    /* An explicit stop only leaves an active state; a latched fault stays
     * visible until the physical re-enable clears it. */
    if (s->state == LOCAL_ACTIVE || s->state == REMOTE_ACTIVE) s->state = STANDBY;
    /* An operator stop always drops the power stage and asks for a fresh
     * physical re-enable before the next move. */
    s->reenable_required = true;
    force_safe(s);
}

void safety_disarm(Safety *s)
{
    disarm_motion(s, false);
    safety_stop(s);
}

bool safety_reenable(Safety *s, bool estop_ok, bool interlocks_ok, uint32_t now)
{
    /* PE3 is a maintenance/hard-fault clear, not a second stop button. It may
     * be pressed while idle, or to clear a latched hard fault/e-stop, but an
     * active session must be stopped normally so no queued/old motion target
     * can survive into a new session. */
    if (s->state == BOOT || s->state == SELF_TEST ||
        s->state == LOCAL_ACTIVE || s->state == REMOTE_ACTIVE) return false;
    if (!estop_ok || !interlocks_ok) return false;
    disarm_motion(s, false);
    s->faults &= ~(uint32_t)FAULT_HARD_MASK;
    s->state = STANDBY;
    s->reenable_ok = true;
    s->reenable_ms = now;
    s->reenable_required = true;
    force_safe(s);
    s->reenable_ok = true;
    s->reenable_ms = now;
    return true;
}

bool safety_clear(Safety *s, SafetyInputs in, bool local_ack, uint32_t now)
{
    if (!local_ack) return false;
    if (!in.interlocks_valid) return false;
    if (in.reported_faults != 0u) return false;
    if (s->state != ESTOP && s->state != FAULT) return false;
    return safety_reenable(s, true, true, now);
}

/* Two stage link supervision (V3.0 §6.7). */
static void link_supervise(Safety *s, SafetyInputs in, uint32_t now)
{
    if (!s->link_watch) return;

    /* The session is supervised on the link that granted it: a BLE session
     * must not be kept alive by PC status polling, and a wired session must not
     * be judged by the BLE link. */
    const bool alive = (s->link_owner == OWNER_PC) ? in.pc_link : in.ble_link;
    if (alive) {
        if (s->link_stage != LINK_OK) {
            /* Recovered: motion stays disarmed, the operator must re-enable and
             * arm again. Power stays closed so no relay cycle is needed. */
            s->link_stage = LINK_OK;
            s->link_lost_ms = 0u;
            s->reenable_required = true;
        }
        return;
    }

    if (s->link_stage == LINK_OK) {
        s->link_stage = LINK_DEGRADED;
        s->link_lost_ms = now;
        /* Motion stops immediately, power stays closed for the long window. */
        disarm_motion(s, true);
        if (s->state == LOCAL_ACTIVE || s->state == REMOTE_ACTIVE) s->state = STANDBY;
    } else if (s->link_stage == LINK_DEGRADED &&
               now - s->link_lost_ms >= CHEN_LINK_LOST_MS) {
        s->link_stage = LINK_LOST;
        safety_trip(s, FAULT_LINK);
    }
}

void safety_step(Safety *s, SafetyInputs in, uint32_t now)
{
    if (s->state == BOOT) return;

    /* 1. V1.5.2: the e-stop contact is reported to HMI/PC as a diagnostic, but
     *    it is no longer an interlock. Opening PE2 does not latch ESTOP and
     *    does not change the software power request. */

    /* 2. Interlock chain and supply window. */
    if (!in.interlocks_valid) {
        safety_trip(s, FAULT_INTERLOCK);
        return;
    }
    if (in.voltage_valid && !in.power_ok) {
        safety_trip(s, FAULT_POWER);
        return;
    }
    if (in.reported_faults != 0u) safety_trip(s, in.reported_faults);

    /* 3. Link supervision runs even while disarmed so the 10 s cut-off still
     *    happens after a degradation. */
    link_supervise(s, in, now);

    /* 4. Command expiry. The dead-man timer runs only while a non-zero
     *    motion command is active; a (0,0) command clears it. An armed idle
     *    session therefore does not time out, while a lost drive stream still
     *    stops at 200 ms. */
    if (safety_active(s) && s->motion_timeout_armed &&
        now - s->last_motion_ms >= (uint32_t)CHEN_MOTION_TIMEOUT_MS) {
        safety_soft_fault(s, FAULT_TIMEOUT);
    }
    if (s->servo_valid && now - s->last_servo_ms >= (uint32_t)CHEN_SERVO_TIMEOUT_MS) {
        s->servo_valid = false;    /* hold the last pulse, never a chassis fault */
    }

    /* 5. The single-use re-enable confirmation lapses if it is not used. */
    if (s->reenable_ok && now - s->reenable_ms > (uint32_t)CHEN_REENABLE_WINDOW_MS) {
        s->reenable_ok = false;
    }

    /* 6. Power policy: on while armed, and kept on for as long as a remote
     *    session is being supervised so a 200 ms command gap or a short link
     *    loss does not cost a relay cycle (V3.0 §6.7). An explicit stop, a hard
     *    fault or the 10 s link cut-off clears link_watch and opens the relays. */
    s->want_power = safety_active(s) || s->link_watch;
}

bool safety_arm(Safety *s, SafetyInputs in, Owner owner, bool local_ack, uint32_t now)
{
    safety_step(s, in, now);
#if !CHEN_REAL_OUTPUTS
    /* Actuation is compiled out for this profile: arming is impossible by
     * construction, not merely refused at run time. */
    (void)owner;
    (void)local_ack;
    return false;
#else
    if (s->state != STANDBY) return false;
    if (!in.interlocks_valid) return false;
    if (in.reported_faults != 0u) return false;
    /* V1.5.2: PE2 is display-only; arming no longer requires PE3. */
    if ((s->faults & (uint32_t)FAULT_HARD_MASK) != 0u) return false;
    /* Every profile that can really energise the outputs refuses to arm on an
     * unknown supply: a missing ADC reading is not the same as a good one.
     * The SIM profile never reaches this block (CHEN_REAL_OUTPUTS == 0). */
    if (!in.voltage_valid || !in.power_ok) return false;
    if (owner == OWNER_LOCAL && !local_ack) return false;
    if (owner == OWNER_BLE && !in.ble_link) return false;
    if (owner == OWNER_PC && !in.pc_link) return false;
    if (owner != OWNER_LOCAL && owner != OWNER_BLE && owner != OWNER_PC) return false;
    if (s->session == UINT32_MAX) return false;

    /* V1.5.2: an ARM from STANDBY no longer needs the physical PE3 latch. The
     * single-use flag is still consumed for diagnostics only. */

    s->faults &= ~(uint32_t)FAULT_SOFT_MASK;
    ++s->session;
    s->owner = owner;
    s->state = owner == OWNER_LOCAL ? LOCAL_ACTIVE : REMOTE_ACTIVE;
    s->left = 0;
    s->right = 0;
    s->last_motion_ms = now;
    s->last_arm_ms = now;
    s->have_seq = false;
    s->motion_timeout_armed = false;
    s->motion_permitted = true;
    s->reenable_ok = false;          /* single use */
    s->reenable_required = false;
    s->link_watch = owner == OWNER_BLE || owner == OWNER_PC;
    s->link_owner = owner;
    s->link_stage = LINK_OK;
    s->link_lost_ms = 0u;
    s->want_power = true;
    ++s->arm_count;
    return true;
#endif
}

static bool authority_ok(const Safety *s, Owner owner, uint32_t session)
{
    return s->owner != OWNER_NONE && s->owner == owner && s->session == session &&
           (s->state == LOCAL_ACTIVE || s->state == REMOTE_ACTIVE);
}

bool safety_motion(Safety *s, SafetyInputs in, Owner owner, uint32_t session,
                   uint16_t seq, int16_t left, int16_t right, uint32_t now)
{
    const uint16_t advance = (uint16_t)(seq - s->seq);
    safety_step(s, in, now);
    if (!authority_ok(s, owner, session)) return false;
    /* Local motor faults keep the owner/session alive for steering, but a new
     * non-zero motion must not bypass the latched motor stop. A (0,0) request is
     * always accepted so a client/heartbeat can stop cleanly without being
     * pushed into a NAK/retry loop; it never clears the fault. */
    const bool zero_target = left == 0 && right == 0;
    if (!zero_target &&
        (s->faults & (uint32_t)(FAULT_STALL | FAULT_ENCODER)) != 0u) return false;
    if (left < -1000 || left > 1000 || right < -1000 || right > 1000) return false;
    /* Sequence must strictly advance: replays and duplicates are dropped, and
     * wraparound is handled by comparing half-range. */
    if (s->have_seq && (advance == 0u || advance >= 0x8000u)) return false;

    s->left = left;
    s->right = right;
    s->seq = seq;
    s->have_seq = true;
    s->motion_permitted = true;
    s->last_motion_ms = now;
    s->motion_timeout_armed = !zero_target;
    return true;
}

bool safety_servo(Safety *s, SafetyInputs in, Owner owner, uint32_t session,
                  uint16_t pulse_us, uint32_t now)
{
    safety_step(s, in, now);
    if (!authority_ok(s, owner, session)) return false;
    if (pulse_us < BOARD_SERVO_MIN_US || pulse_us > BOARD_SERVO_MAX_US) return false;
    s->servo_us = pulse_us;
    s->last_servo_ms = now;   /* NOT last_motion_ms: steering is not a heartbeat */
    s->servo_valid = true;
    return true;
}

bool safety_active(const Safety *s)
{
    return s->state == LOCAL_ACTIVE || s->state == REMOTE_ACTIVE;
}

bool safety_want_power(const Safety *s)
{
    return s->want_power;
}

uint8_t safety_link_stage(const Safety *s)
{
    return s->link_stage;
}

const char *safety_state_name(SafetyState state)
{
    switch (state) {
    case BOOT: return "boot";
    case SELF_TEST: return "self-test";
    case STANDBY: return "standby";
    case LOCAL_ACTIVE: return "local";
    case REMOTE_ACTIVE: return "remote";
    case FAULT: return "fault";
    case ESTOP: return "estop";
    }
    return "?";
}

const char *owner_name(Owner owner)
{
    switch (owner) {
    case OWNER_NONE: return "none";
    case OWNER_LOCAL: return "local";
    case OWNER_BLE: return "ble";
    case OWNER_PC: return "pc";
    }
    return "?";
}
