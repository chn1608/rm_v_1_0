#include "chassis.h"
#include "board_config.h"
#include "profile.h"
#include <stddef.h>

static int sign_of(int32_t value)
{
    return (value > 0) - (value < 0);
}

static int16_t approach(int16_t value, int16_t target, uint16_t step)
{
    const int32_t delta = (int32_t)target - value;
    if (delta > (int32_t)step) return (int16_t)(value + (int16_t)step);
    if (delta < -(int32_t)step) return (int16_t)(value - (int16_t)step);
    return target;
}

static bool ramp_valid(int16_t limit, uint16_t step, uint16_t reversal)
{
    return limit >= 100 && limit <= 1000 && step > 0u && step <= 1000u && reversal <= 1000u;
}

static uint16_t add_saturated(uint16_t value, uint32_t delta)
{
    const uint32_t sum = (uint32_t)value + delta;
    return (uint16_t)(sum > 0xFFFFu ? 0xFFFFu : sum);
}

static int16_t magnitude(int16_t value)
{
    return (int16_t)(value < 0 ? -value : value);
}

void chassis_init(Chassis *c, int16_t limit, uint16_t ramp_step, uint16_t reversal_ticks)
{
    if (c == NULL) return;
    c->wheel[0] = (WheelRamp){0};
    c->wheel[1] = (WheelRamp){0};
    c->limit = limit;
    c->ramp_step = ramp_step;
    c->reversal_ticks = reversal_ticks;
    c->reversal_ms = (uint16_t)((uint32_t)reversal_ticks * CHEN_CONTROL_PERIOD_MS);
    c->guard = (StallGuard){0};
    chassis_configure_stall(c, 0u, 0u, 0u, 0u);
    c->last_ms = 0u;
}

void chassis_configure_stall(Chassis *c, uint16_t threshold, uint16_t limit_ms,
                             uint16_t window_ms, uint16_t budget_ms)
{
    if (c == NULL) return;
    c->stall_threshold = threshold != 0u ? threshold : BOARD_STALL_PWM_PERMILLE;
    c->stall_limit_ms = limit_ms != 0u ? limit_ms : BOARD_STALL_MS;
    c->window_ms = window_ms != 0u ? window_ms : BOARD_STALL_WINDOW_MS;
    c->budget_ms = budget_ms != 0u ? budget_ms : BOARD_STALL_BUDGET_MS;
    if (c->budget_ms >= c->window_ms) c->budget_ms = (uint16_t)(c->window_ms - 1u);
}

static void wheel_stop(WheelRamp *w)
{
    *w = (WheelRamp){0};
}

/* Ramp one wheel towards `target`. Direction changes always pass through zero
 * and rest there for `reversal_ticks`, which protects the H bridge and the
 * gearbox from a plugging reversal. */
static void wheel_update(WheelRamp *w, int16_t target, uint16_t step, uint16_t reversal_ticks)
{
    const int direction = sign_of(target);
    const bool reversing = direction != 0 && w->last_direction != 0 &&
                           direction != w->last_direction;
    if (reversing && (w->value != 0 || w->zero_ticks < reversal_ticks)) target = 0;

    const bool was_zero = w->value == 0;
    w->value = approach(w->value, target, step);
    if (w->value != 0) {
        w->last_direction = (int8_t)sign_of(w->value);
        w->zero_ticks = 0u;
    } else if (was_zero && w->zero_ticks < UINT16_MAX) {
        ++w->zero_ticks;
    }
}

/* Real-time variant used by the timestamped API. The old tick-count entry
 * points stay for pure legacy tests, but the control task now measures the
 * zero-output interval with HAL_GetTick so jitter cannot shorten a reversal. */
static void wheel_update_timed(WheelRamp *w, int16_t target, uint16_t step,
                               uint16_t reversal_ms, uint32_t now_ms)
{
    const int direction = sign_of(target);
    const bool reversing = direction != 0 && w->last_direction != 0 &&
                           direction != w->last_direction;
    if (reversing) {
        if (w->value != 0) {
            target = 0;
        } else {
            if (!w->zero_since_valid) {
                w->zero_since_ms = now_ms;
                w->zero_since_valid = true;
            }
            if ((uint32_t)(now_ms - w->zero_since_ms) < (uint32_t)reversal_ms) {
                target = 0;
            }
        }
    }

    const bool was_zero = w->value == 0;
    w->value = approach(w->value, target, step);
    if (w->value != 0) {
        w->last_direction = (int8_t)sign_of(w->value);
        w->zero_ticks = 0u;
        w->zero_since_valid = false;
    } else {
        if (!w->zero_since_valid) {
            w->zero_since_ms = now_ms;
            w->zero_since_valid = true;
        }
        if (was_zero && w->zero_ticks < UINT16_MAX) ++w->zero_ticks;
    }
}

bool chassis_guard_step(Chassis *c, int16_t left, int16_t right, uint32_t now_ms)
{
    if (c == NULL) return false;
    uint32_t dt = now_ms - c->last_ms;
    c->last_ms = now_ms;
    if (dt > 100u) dt = 100u;          /* a long gap counts as one tick */

    StallGuard *g = &c->guard;
    const unsigned duty = (unsigned)magnitude(left) > (unsigned)magnitude(right)
                              ? (unsigned)magnitude(left) : (unsigned)magnitude(right);

    if (g->window_start == 0u) g->window_start = now_ms;
    if (now_ms - g->window_start >= (uint32_t)c->window_ms) {
        g->window_start = now_ms;
        g->window_ms = 0u;
    }

    if (duty >= (unsigned)c->stall_threshold) {
        g->high_ms = add_saturated(g->high_ms, dt);
        g->window_ms = add_saturated(g->window_ms, dt);
    } else {
        g->high_ms = g->high_ms > dt ? (uint16_t)(g->high_ms - dt) : 0u;
    }

    if (g->high_ms >= c->stall_limit_ms || g->window_ms >= c->budget_ms) {
        if (!g->tripped) g->trip_ms = now_ms;
        g->tripped = true;
    }
    return !g->tripped;
}

static bool chassis_apply_update(Chassis *c, int16_t throttle, int16_t steer,
                                  bool permit, uint32_t now_ms, bool timed)
{
    if (c == NULL) return false;
    const bool valid = ramp_valid(c->limit, c->ramp_step, c->reversal_ticks);
    if (!permit || !valid) {
        wheel_stop(&c->wheel[0]);
        wheel_stop(&c->wheel[1]);
        (void)chassis_guard_step(c, 0, 0, now_ms);
        return valid;
    }

    if (throttle > 1000) throttle = 1000;
    if (throttle < -1000) throttle = -1000;
    if (steer > 1000) steer = 1000;
    if (steer < -1000) steer = -1000;

    /* steer > 0 turns right: left wheel keeps more throttle. */
    int32_t left = (int32_t)throttle + steer;
    int32_t right = (int32_t)throttle - steer;

    /* Scale the pair instead of clipping each wheel so a full-throttle turn
     * keeps its curvature rather than turning into a straight line. */
    int32_t peak = left < 0 ? -left : left;
    const int32_t right_peak = right < 0 ? -right : right;
    if (right_peak > peak) peak = right_peak;
    if (peak > (int32_t)c->limit && peak > 0) {
        left = left * (int32_t)c->limit / peak;
        right = right * (int32_t)c->limit / peak;
    }

    if (timed) {
        wheel_update_timed(&c->wheel[0], (int16_t)left, c->ramp_step,
                           c->reversal_ms, now_ms);
        wheel_update_timed(&c->wheel[1], (int16_t)right, c->ramp_step,
                           c->reversal_ms, now_ms);
    } else {
        wheel_update(&c->wheel[0], (int16_t)left, c->ramp_step, c->reversal_ticks);
        wheel_update(&c->wheel[1], (int16_t)right, c->ramp_step, c->reversal_ticks);
    }
    if (!chassis_guard_step(c, c->wheel[0].value, c->wheel[1].value, now_ms)) {
        wheel_stop(&c->wheel[0]);
        wheel_stop(&c->wheel[1]);
    }
    return true;
}

int16_t chassis_wheel(const Chassis *c, unsigned index)
{
    if (c == NULL || index > 1u) return 0;
    return c->wheel[index].value;
}

uint16_t chassis_stall_ms(const Chassis *c)
{
    return c == NULL ? 0u : c->guard.high_ms;
}

bool chassis_stall_tripped(const Chassis *c)
{
    return c != NULL && c->guard.tripped;
}

void chassis_stall_release(Chassis *c, uint32_t now_ms)
{
    if (c == NULL) return;
    c->guard.tripped = false;
    c->guard.high_ms = 0u;
    c->guard.trip_ms = 0u;
    c->last_ms = now_ms;
}

bool chassis_update(Chassis *c, int16_t throttle, int16_t steer, bool permit)
{
    return chassis_apply_update(c, throttle, steer, permit, 0u, false);
}

bool chassis_update_at(Chassis *c, int16_t throttle, int16_t steer, bool permit, uint32_t now_ms)
{
    return chassis_apply_update(c, throttle, steer, permit, now_ms, true);
}

static bool chassis_apply_wheels(Chassis *c, int16_t left, int16_t right,
                                  bool permit, uint32_t now_ms, bool timed)
{
    if (c == NULL) return false;
    const bool valid = ramp_valid(c->limit, c->ramp_step, c->reversal_ticks);
    if (!permit || !valid) {
        wheel_stop(&c->wheel[0]);
        wheel_stop(&c->wheel[1]);
        (void)chassis_guard_step(c, 0, 0, now_ms);
        return valid;
    }
    const int32_t limit = c->limit;
    int32_t l = left;
    int32_t r = right;
    if (l > limit) l = limit;
    if (l < -limit) l = -limit;
    if (r > limit) r = limit;
    if (r < -limit) r = -limit;
    if (timed) {
        wheel_update_timed(&c->wheel[0], (int16_t)l, c->ramp_step,
                           c->reversal_ms, now_ms);
        wheel_update_timed(&c->wheel[1], (int16_t)r, c->ramp_step,
                           c->reversal_ms, now_ms);
    } else {
        wheel_update(&c->wheel[0], (int16_t)l, c->ramp_step, c->reversal_ticks);
        wheel_update(&c->wheel[1], (int16_t)r, c->ramp_step, c->reversal_ticks);
    }
    if (!chassis_guard_step(c, c->wheel[0].value, c->wheel[1].value, now_ms)) {
        wheel_stop(&c->wheel[0]);
        wheel_stop(&c->wheel[1]);
    }
    return true;
}

bool chassis_set_wheels(Chassis *c, int16_t left, int16_t right, bool permit)
{
    return chassis_apply_wheels(c, left, right, permit, 0u, false);
}

bool chassis_set_wheels_at(Chassis *c, int16_t left, int16_t right, bool permit, uint32_t now_ms)
{
    return chassis_apply_wheels(c, left, right, permit, now_ms, true);
}

bool chassis_motor_permit(bool armed, bool power_ready, bool voltage_valid,
                          bool power_ok, bool estop_monitored, bool estop,
                          bool motor_fault)
{
    return armed && power_ready && voltage_valid && power_ok &&
           !(estop_monitored && estop) && !motor_fault;
}
