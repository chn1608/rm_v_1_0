#include "chassis.h"
#include "board_config.h"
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

static uint16_t guard_threshold(const Chassis *c)
{
    uint16_t threshold = c->stall_threshold;
    /* A stall threshold above the configured motor limit could never be
     * reached. Use the limit in that case instead of silently disabling the
     * protection. */
    if (c->limit > 0 && threshold > (uint16_t)c->limit) threshold = (uint16_t)c->limit;
    return threshold;
}

void chassis_init(Chassis *c, int16_t limit, uint16_t ramp_step, uint16_t reversal_ticks)
{
    if (c == NULL) return;
    c->wheel[0] = (WheelRamp){0};
    c->wheel[1] = (WheelRamp){0};
    c->limit = limit;
    c->ramp_step = ramp_step;
    c->reversal_ticks = reversal_ticks;
    c->guard[0] = (WheelGuard){0};
    c->guard[1] = (WheelGuard){0};
    c->shared_window_ms = 0u;
    c->shared_window_start = 0u;
    c->stall_threshold = BOARD_STALL_PWM_PERMILLE;
    c->stall_limit_ms = BOARD_STALL_MS;
    c->window_ms = BOARD_STALL_WINDOW_MS;
    c->budget_ms = BOARD_STALL_BUDGET_MS;
    c->last_ms = 0u;
    c->feedback_last_ms = 0u;
    chassis_configure_stall(c, 0u, 0u, 0u, 0u);
}

void chassis_configure(Chassis *c, int16_t limit, uint16_t ramp_step, uint16_t reversal_ticks)
{
    if (c == NULL) return;
    if (limit >= 100 && limit <= 1000) c->limit = limit;
    if (ramp_step > 0u && ramp_step <= 1000u) c->ramp_step = ramp_step;
    if (reversal_ticks <= 1000u) c->reversal_ticks = reversal_ticks;
}

void chassis_configure_stall(Chassis *c, uint16_t threshold, uint16_t limit_ms,
                             uint16_t window_ms, uint16_t budget_ms)
{
    if (c == NULL) return;
    c->stall_threshold = threshold != 0u ? threshold : BOARD_STALL_PWM_PERMILLE;
    c->stall_limit_ms = limit_ms != 0u ? limit_ms : BOARD_STALL_MS;
    c->window_ms = window_ms != 0u ? window_ms : BOARD_STALL_WINDOW_MS;
    c->budget_ms = budget_ms != 0u ? budget_ms : BOARD_STALL_BUDGET_MS;
    if (c->window_ms == 0u) c->window_ms = BOARD_STALL_WINDOW_MS;
    if (c->budget_ms >= c->window_ms) c->budget_ms = (uint16_t)(c->window_ms - 1u);
}

static void wheel_stop(WheelRamp *w)
{
    /* Preserve last_direction: a stop/fault followed by a quick reverse must
     * still wait out the reversal guard; only the output value is cleared. */
    w->value = 0;
    w->zero_ticks = 0u;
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

bool chassis_guard_step(Chassis *c, int16_t left, int16_t right, uint32_t now_ms)
{
    if (c == NULL) return false;
    uint32_t dt = now_ms - c->last_ms;
    c->last_ms = now_ms;
    if (dt > 100u) dt = 100u;
    const uint16_t threshold = guard_threshold(c);

    if (c->shared_window_start == 0u) c->shared_window_start = now_ms;
    if (now_ms - c->shared_window_start >= (uint32_t)c->window_ms) {
        c->shared_window_start = now_ms;
        c->shared_window_ms = 0u;
    }

    const int16_t values[2] = {left, right};
    unsigned high_wheels = 0u;
    for (unsigned wheel = 0u; wheel < 2u; ++wheel) {
        WheelGuard *g = &c->guard[wheel];
        if (g->window_start == 0u) g->window_start = now_ms;
        if (now_ms - g->window_start >= (uint32_t)c->window_ms) {
            g->window_start = now_ms;
            g->window_ms = 0u;
        }
        const unsigned duty = (unsigned)magnitude(values[wheel]);
        if (duty >= (unsigned)threshold) {
            g->high_ms = add_saturated(g->high_ms, dt);
            g->window_ms = add_saturated(g->window_ms, dt);
            ++high_wheels;
        } else {
            g->high_ms = g->high_ms > dt ? (uint16_t)(g->high_ms - dt) : 0u;
        }
        if (g->high_ms >= c->stall_limit_ms || g->window_ms >= c->budget_ms) {
            if (!g->budget_tripped) g->trip_ms = now_ms;
            g->budget_tripped = true;
        }
        if (g->budget_tripped || g->stall_tripped) {
            if (!g->tripped) g->trip_ms = now_ms;
            g->tripped = true;
        }
    }
    /* Shared 5 V budget: count both wheels' high-duty time, so two motors at
     * high duty use up the budget twice as fast as one. */
    c->shared_window_ms = add_saturated(c->shared_window_ms, dt * high_wheels);
    if (c->shared_window_ms >= c->budget_ms) {
        for (unsigned wheel = 0u; wheel < 2u; ++wheel) {
            WheelGuard *g = &c->guard[wheel];
            if (!g->budget_tripped) g->trip_ms = now_ms;
            g->budget_tripped = true;
            if (!g->tripped) g->trip_ms = now_ms;
            g->tripped = true;
        }
    }
    return !(c->guard[0].tripped || c->guard[1].tripped);
}

uint8_t chassis_feedback_step(Chassis *c, bool feedback_ready,
                              bool left_valid, int32_t left_rpm,
                              bool right_valid, int32_t right_rpm,
                              uint32_t now_ms)
{
    if (c == NULL) return CHASSIS_FEEDBACK_OK;
    uint32_t dt = now_ms - c->feedback_last_ms;
    c->feedback_last_ms = now_ms;
    if (dt > 100u) dt = 100u;

    const bool valid[2] = {left_valid, right_valid};
    const int32_t rpm[2] = {left_rpm, right_rpm};
    uint8_t result = CHASSIS_FEEDBACK_OK;

    for (unsigned wheel = 0u; wheel < 2u; ++wheel) {
        WheelGuard *g = &c->guard[wheel];
        const int16_t out = c->wheel[wheel].value;
        const int direction = sign_of(out);
        const unsigned magnitude_permille = (unsigned)magnitude(out);
        if (direction == 0 || magnitude_permille < BOARD_STALL_FEEDBACK_MIN_PERMILLE) {
            g->still_ms = 0u;
            g->grace_until_ms = 0u;
            g->last_dir = 0;
            g->encoder_invalid = false;
            continue;
        }
        if (direction != g->last_dir) {
            g->last_dir = (int8_t)direction;
            g->grace_until_ms = now_ms + BOARD_STALL_FEEDBACK_GRACE_MS;
            g->still_ms = 0u;
            g->encoder_invalid = false;
        }
        if (!feedback_ready) {
            g->still_ms = 0u;
            continue;
        }
        if (now_ms < g->grace_until_ms) {
            g->still_ms = 0u;
            continue;
        }

        const bool moving = valid[wheel] && rpm[wheel] > BOARD_STALL_RPM_EPSILON;
        const bool reverse_moving = valid[wheel] && rpm[wheel] < -BOARD_STALL_RPM_EPSILON;
        if (moving || reverse_moving) {
            g->still_ms = 0u;
            g->encoder_invalid = false;
            continue;
        }
        if (!valid[wheel]) g->encoder_invalid = true;
        g->still_ms = add_saturated((uint16_t)g->still_ms, dt);
        if (g->still_ms >= c->stall_limit_ms) {
            if (!g->stall_tripped) g->trip_ms = now_ms;
            g->stall_tripped = true;
            g->tripped = true;
            if (!valid[wheel]) {
                result |= CHASSIS_FEEDBACK_ENCODER;
            } else {
                result |= CHASSIS_FEEDBACK_STALL;
            }
        }
    }
    return result;
}

bool chassis_update(Chassis *c, int16_t throttle, int16_t steer, bool permit)
{
    return chassis_update_at(c, throttle, steer, permit, 0u);
}

bool chassis_update_at(Chassis *c, int16_t throttle, int16_t steer, bool permit, uint32_t now_ms)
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

    wheel_update(&c->wheel[0], (int16_t)left, c->ramp_step, c->reversal_ticks);
    wheel_update(&c->wheel[1], (int16_t)right, c->ramp_step, c->reversal_ticks);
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
    if (c == NULL) return 0u;
    return c->guard[0].high_ms > c->guard[1].high_ms ? c->guard[0].high_ms : c->guard[1].high_ms;
}

uint16_t chassis_wheel_stall_ms(const Chassis *c, unsigned wheel)
{
    return (c == NULL || wheel > 1u) ? 0u : c->guard[wheel].high_ms;
}

uint16_t chassis_stall_window_ms(const Chassis *c)
{
    return c == NULL ? 0u : c->shared_window_ms;
}

bool chassis_stall_tripped(const Chassis *c)
{
    return c != NULL && (c->guard[0].tripped || c->guard[1].tripped);
}

bool chassis_wheel_stall_tripped(const Chassis *c, unsigned wheel)
{
    return c != NULL && wheel < 2u && c->guard[wheel].stall_tripped;
}

bool chassis_wheel_budget_tripped(const Chassis *c, unsigned wheel)
{
    return c != NULL && wheel < 2u && c->guard[wheel].budget_tripped;
}

bool chassis_wheel_encoder_invalid(const Chassis *c, unsigned wheel)
{
    return c != NULL && wheel < 2u && c->guard[wheel].encoder_invalid;
}

void chassis_stall_release(Chassis *c, uint32_t now_ms)
{
    if (c == NULL) return;
    for (unsigned wheel = 0u; wheel < 2u; ++wheel) {
        WheelGuard *g = &c->guard[wheel];
        g->tripped = false;
        g->budget_tripped = false;
        g->stall_tripped = false;
        g->encoder_invalid = false;
        g->high_ms = 0u;
        g->still_ms = 0u;
        g->grace_until_ms = 0u;
        g->last_dir = 0;
        g->trip_ms = 0u;
        /* window_start/window_ms are preserved: the rolling duty budget may
         * not be reset by re-arming. */
    }
    c->last_ms = now_ms;
    c->feedback_last_ms = now_ms;
}

void chassis_abort(Chassis *c)
{
    if (c == NULL) return;
    wheel_stop(&c->wheel[0]);
    wheel_stop(&c->wheel[1]);
}

bool chassis_set_wheels(Chassis *c, int16_t left, int16_t right, bool permit)
{
    return chassis_set_wheels_at(c, left, right, permit, 0u);
}

bool chassis_set_wheels_at(Chassis *c, int16_t left, int16_t right, bool permit, uint32_t now_ms)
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
    wheel_update(&c->wheel[0], (int16_t)l, c->ramp_step, c->reversal_ticks);
    wheel_update(&c->wheel[1], (int16_t)r, c->ramp_step, c->reversal_ticks);
    if (!chassis_guard_step(c, c->wheel[0].value, c->wheel[1].value, now_ms)) {
        wheel_stop(&c->wheel[0]);
        wheel_stop(&c->wheel[1]);
    }
    return true;
}
