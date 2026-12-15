#include "safety.h"
#include "board_config.h"
#include "features.h"
#include "profile.h"
#include <stddef.h>

/* Fault domains:
 *   global hard (PE3 after cause removed): watchdog/boot, 10 s link loss,
 *                                           interlock, device, self-test, NVM
 *   live conditions (auto-clear when cause gone): PE2 e-stop, bus voltage
 *   global soft (new ARM): motion timeout, control overrun
 *   motor-local (session/servo stay alive): stall, feedback encoder, motor
 */
static bool faulty_state(SafetyState state)
{
    return state == FAULT || state == ESTOP;
}

static bool hard_requires_pe3(uint32_t faults)
{
    return (faults & (uint32_t)(FAULT_HARD_MASK & ~(FAULT_ESTOP | FAULT_POWER))) != 0u;
}

/* Drop motion authority. `keep_servo` leaves the steering pulse where it is so
 * a brief link hiccup does not swing the wheels to centre; an explicit stop
 * resets it. */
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
    s->reenable_ok = false;
}

static void sat_inc(uint32_t *counter)
{
    if (*counter < 0xFFFFu) ++(*counter);
}

static void record_first(Safety *s, uint32_t faults, uint32_t now)
{
    if (faults == 0u) return;
    if (!s->first_fault_valid) {
        s->first_fault = faults;
        s->first_fault_ms = now;
        s->first_fault_valid = true;
    }
}

void safety_begin(Safety *s)
{
    const Safety initial = {.state = BOOT};
    *s = initial;
    s->state = SELF_TEST;
    /* V1.5.4.2: boot/reset no longer requires PE3. PE2 and bus validity are
     * live conditions handled on every tick. */
    s->reenable_required = false;
}

void safety_note_boot_faults(Safety *s, uint32_t faults)
{
    if (faults == 0u) return;
    record_first(s, faults, 0u);
    s->faults |= faults;
    s->state = FAULT;
    s->reenable_required = hard_requires_pe3(s->faults);
    sat_inc(&s->trip_count);
}

void safety_trip_at(Safety *s, uint32_t faults, uint32_t now)
{
    if (faults == 0u) return;
    const bool new_bits = (s->faults & faults) != faults;
    const bool entering = !faulty_state(s->state);
    if (new_bits || entering) {
        record_first(s, faults, now);
        sat_inc(&s->trip_count);
    }
    disarm_motion(s, false);
    s->faults |= faults;
    s->state = (s->faults & (uint32_t)FAULT_ESTOP) != 0u ? ESTOP : FAULT;
    s->reenable_required = hard_requires_pe3(s->faults);
    force_safe(s);
}

void safety_trip(Safety *s, uint32_t faults)
{
    safety_trip_at(s, faults, 0u);
}

void safety_soft_fault_at(Safety *s, uint32_t faults, uint32_t now)
{
    const uint32_t bits = faults & (uint32_t)FAULT_SOFT_MASK;
    if (bits == 0u) return;
    const bool new_bits = (s->faults & bits) != bits;
    if (new_bits) {
        record_first(s, bits, now);
        sat_inc(&s->trip_count);
    }
    s->faults |= bits;
    if (!faulty_state(s->state)) disarm_motion(s, true);
    if (s->state == LOCAL_ACTIVE || s->state == REMOTE_ACTIVE) s->state = STANDBY;
}

void safety_soft_fault(Safety *s, uint32_t faults)
{
    safety_soft_fault_at(s, faults, 0u);
}

void safety_motor_fault_at(Safety *s, uint32_t faults, uint32_t now)
{
    const uint32_t bits = faults & (uint32_t)(FAULT_STALL | FAULT_ENCODER | FAULT_MOTOR);
    if (bits == 0u) return;
    const bool new_bits = (s->faults & bits) != bits;
    if (new_bits) {
        record_first(s, bits, now);
        sat_inc(&s->trip_count);
    }
    s->faults |= bits;
    s->motor_faults |= bits;
    /* Motor-local: stop motor commands immediately, keep owner/session/state
     * and steering authority so a healthy servo chain is not taken down. */
    s->left = 0;
    s->right = 0;
    s->motion_permitted = false;
    s->motion_timeout_armed = false;
    s->have_seq = false;
}

void safety_motor_fault(Safety *s, uint32_t faults)
{
    safety_motor_fault_at(s, faults, 0u);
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
    if (s->state == LOCAL_ACTIVE || s->state == REMOTE_ACTIVE) s->state = STANDBY;
    /* An explicit operator STOP clears soft/motor-local latches; hard global
     * faults remain visible until their cause is gone and (if needed) PE3. */
    s->faults &= ~(uint32_t)FAULT_SOFT_MASK;
    s->motor_faults = 0u;
    s->reenable_required = hard_requires_pe3(s->faults);
    force_safe(s);
}

void safety_disarm(Safety *s)
{
    safety_stop(s);
}

bool safety_reenable_checked(Safety *s, bool estop_ok, bool interlocks_ok,
                             bool power_ok, uint32_t now)
{
    if (s->state == BOOT) return false;
    if (safety_active(s)) return false;
    if (!estop_ok || !interlocks_ok || !power_ok) return false;
    /* PE3 is only a maintenance/recovery clear for latched faults. It never
     * turns into an ARM and never starts output. */
    s->faults &= ~(uint32_t)(FAULT_HARD_MASK | FAULT_SOFT_MASK);
    s->motor_faults = 0u;
    disarm_motion(s, false);
    s->state = STANDBY;
    s->reenable_ok = true;
    s->reenable_ms = now;
    s->reenable_required = false;
    force_safe(s);
    s->reenable_ok = true;
    s->reenable_ms = now;
    return true;
}

bool safety_reenable(Safety *s, bool estop_ok, bool interlocks_ok, uint32_t now)
{
    return safety_reenable_checked(s, estop_ok, interlocks_ok, true, now);
}

bool safety_clear(Safety *s, SafetyInputs in, bool local_ack, uint32_t now)
{
    if (!local_ack) return false;
    if (!in.interlocks_valid) return false;
    if (in.reported_faults != 0u) return false;
    if (s->state != ESTOP && s->state != FAULT) return false;
    return safety_reenable_checked(s, !(in.estop_monitored && in.estop), true,
                                   in.voltage_valid && in.power_ok && in.power_stable, now);
}

/* Two stage link supervision (V3.0 §6.7). */
static void link_supervise(Safety *s, SafetyInputs in, uint32_t now)
{
    if (!s->link_watch) return;

    const bool alive = (s->link_owner == OWNER_PC) ? in.pc_link : in.ble_link;
    if (alive) {
        if (s->link_stage != LINK_OK) {
            /* Short recovery: motion stays disarmed; a normal re-ARM is enough
             * (no PE3, no extra confirmation that the successful path did not
             * have). Power stays closed so there is no relay cycle. */
            s->link_stage = LINK_OK;
            s->link_lost_ms = 0u;
            s->reenable_required = false;
        }
        return;
    }

    if (s->link_stage == LINK_OK) {
        s->link_stage = LINK_DEGRADED;
        s->link_lost_ms = now;
        disarm_motion(s, true);
        if (s->state == LOCAL_ACTIVE || s->state == REMOTE_ACTIVE) s->state = STANDBY;
    } else if (s->link_stage == LINK_DEGRADED &&
               now - s->link_lost_ms >= CHEN_LINK_LOST_MS) {
        s->link_stage = LINK_LOST;
        safety_trip_at(s, FAULT_LINK, now);
    }
}

static void enter_estop(Safety *s, uint32_t now)
{
    const bool was_estop = (s->state == ESTOP) && ((s->faults & (uint32_t)FAULT_ESTOP) != 0u);
    if (!was_estop) {
        record_first(s, FAULT_ESTOP, now);
        sat_inc(&s->trip_count);
    }
    disarm_motion(s, false);
    s->faults |= (uint32_t)FAULT_ESTOP;
    s->state = ESTOP;
    s->reenable_required = false;   /* live condition: release clears it */
    force_safe(s);
}

void safety_step(Safety *s, SafetyInputs in, uint32_t now)
{
    if (s->state == BOOT) return;

    /* 1. PE2 is a live emergency-stop interlock. While open, outputs and
     *    authority are removed. Releasing PE2 returns to STANDBY (or FAULT if
     *    another hard fault remains), without a PE3 press and without auto-ARM. */
    if (in.estop_monitored && in.estop) {
        enter_estop(s, now);
        return;
    }
    if (s->state == ESTOP && (s->faults & (uint32_t)FAULT_ESTOP) != 0u) {
        s->faults &= ~(uint32_t)FAULT_ESTOP;
        s->reenable_required = hard_requires_pe3(s->faults);
        if ((s->faults & (uint32_t)FAULT_HARD_MASK) == 0u) s->state = STANDBY;
        else s->state = FAULT;
        force_safe(s);
    }

    /* 2. Bounded start-up measurement wait. No output, no fault loop; keeps
     *    diagnostics/LCD/PC/BLE alive. A severe out-of-range sample clears the
     *    wait and is treated as a real fault below. */
    if (in.power_wait && !safety_active(s) && s->state == STANDBY) {
        s->want_power = false;
        return;
    }

    /* 3. Interlock chain. */
    if (!in.interlocks_valid) {
        safety_trip_at(s, FAULT_INTERLOCK, now);
        return;
    }

    /* 4. Bus power: fail closed, but do not re-trip every tick. The power
     *    monitor has already applied the short invalid grace and immediate
     *    severe out-of-range rule. Recovery is automatic after a stable good
     *    window and never returns to ARMED. */
    if (in.power_bad) {
        safety_trip_at(s, FAULT_POWER, now);
        return;
    }
    if (s->state == FAULT && (s->faults & (uint32_t)FAULT_POWER) != 0u &&
        in.power_stable && in.voltage_valid && in.power_ok &&
        (s->faults & (uint32_t)(FAULT_HARD_MASK & ~FAULT_POWER)) == 0u) {
        s->faults &= ~(uint32_t)FAULT_POWER;
        s->state = STANDBY;
        s->reenable_required = false;
    }

    if (in.reported_faults != 0u) safety_trip_at(s, in.reported_faults, now);

    /* 5. Link supervision runs even while disarmed so the 10 s cut-off still
     *    happens after a degradation. */
    link_supervise(s, in, now);

    /* 6. Command expiry. Only a non-zero MOTION arms the dead-man; a (0,0)
     *    clears it and an armed idle session does not time out. */
    uint32_t motion_timeout = in.motion_timeout_ms;
    if (motion_timeout == 0u) motion_timeout = (uint32_t)CHEN_MOTION_TIMEOUT_MS;
    if (motion_timeout < 50u) motion_timeout = 50u;
    if (safety_active(s) && s->motion_timeout_armed &&
        now - s->last_motion_ms >= motion_timeout) {
        safety_soft_fault_at(s, FAULT_TIMEOUT, now);
    }
    if (s->servo_valid && now - s->last_servo_ms >= (uint32_t)CHEN_SERVO_TIMEOUT_MS) {
        s->servo_valid = false;    /* hold the last pulse, never a chassis fault */
    }

    /* 7. The single-use diagnostic re-enable confirmation lapses. */
    if (s->reenable_ok && now - s->reenable_ms > (uint32_t)CHEN_REENABLE_WINDOW_MS) {
        s->reenable_ok = false;
    }

    /* 8. Power policy. */
    s->want_power = safety_active(s) || s->link_watch;
}

bool safety_arm(Safety *s, SafetyInputs in, Owner owner, bool local_ack, uint32_t now)
{
    safety_step(s, in, now);
#if !CHEN_REAL_OUTPUTS
    (void)owner;
    (void)local_ack;
    return false;
#else
    if (s->state != STANDBY) return false;
    if (!in.outputs_ready) return false;
    if (!in.interlocks_valid) return false;
    if (in.reported_faults != 0u) return false;
    if (in.estop_monitored && in.estop) return false;
    if ((s->faults & (uint32_t)FAULT_HARD_MASK) != 0u) return false;
    /* Bus must be valid AND stable; a single sample or the boot wait is not
     * enough to authorise power. No PE3 requirement at boot/STOP. */
    if (!in.voltage_valid || !in.power_ok || !in.power_stable) return false;
    if (owner == OWNER_LOCAL && !local_ack) return false;
    if (owner == OWNER_BLE && !in.ble_link) return false;
    if (owner == OWNER_PC && !in.pc_link) return false;
    if (owner != OWNER_LOCAL && owner != OWNER_BLE && owner != OWNER_PC) return false;
    if (s->session == UINT32_MAX) return false;

    s->faults &= ~(uint32_t)FAULT_SOFT_MASK;
    s->motor_faults = 0u;
    ++s->session;
    s->owner = owner;
    s->state = owner == OWNER_LOCAL ? LOCAL_ACTIVE : REMOTE_ACTIVE;
    s->left = 0;
    s->right = 0;
    s->servo_us = 0u;
    s->servo_valid = false;
    s->last_motion_ms = now;
    s->last_arm_ms = now;
    s->have_seq = false;
    s->motion_timeout_armed = false;
    s->motion_permitted = true;
    s->reenable_ok = false;
    s->reenable_required = false;
    s->link_watch = owner == OWNER_BLE || owner == OWNER_PC;
    s->link_owner = owner;
    s->link_stage = LINK_OK;
    s->link_lost_ms = 0u;
    s->want_power = true;
    sat_inc(&s->arm_count);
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
    if (s->motor_faults != 0u) return false;   /* stop motor, keep steering */
    if (left < -1000 || left > 1000 || right < -1000 || right > 1000) return false;
    if (s->have_seq && (advance == 0u || advance >= 0x8000u)) return false;

    s->left = left;
    s->right = right;
    s->seq = seq;
    s->have_seq = true;
    s->motion_permitted = true;
    s->last_motion_ms = now;
    s->motion_timeout_armed = (left != 0 || right != 0);
    return true;
}

bool safety_servo(Safety *s, SafetyInputs in, Owner owner, uint32_t session,
                  uint16_t pulse_us, uint32_t now)
{
    safety_step(s, in, now);
    if (!authority_ok(s, owner, session)) return false;
    if (pulse_us < BOARD_SERVO_MIN_US || pulse_us > BOARD_SERVO_MAX_US) return false;
    s->servo_us = pulse_us;
    s->last_servo_ms = now;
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

bool safety_motor_faulted(const Safety *s)
{
    return s != NULL && s->motor_faults != 0u;
}

uint8_t safety_link_stage(const Safety *s)
{
    return s == NULL ? LINK_LOST : s->link_stage;
}

const char *safety_state_name(SafetyState state)
{
    switch (state) {
    case BOOT: return "BOOT";
    case SELF_TEST: return "SELF_TEST";
    case STANDBY: return "STANDBY";
    case LOCAL_ACTIVE: return "LOCAL_ACTIVE";
    case REMOTE_ACTIVE: return "REMOTE_ACTIVE";
    case FAULT: return "FAULT";
    case ESTOP: return "ESTOP";
    default: return "?";
    }
}

const char *owner_name(Owner owner)
{
    switch (owner) {
    case OWNER_NONE: return "NONE";
    case OWNER_LOCAL: return "LOCAL";
    case OWNER_BLE: return "BLE";
    case OWNER_PC: return "PC";
    default: return "?";
    }
}
