#include "speed_loop.h"
#include <stddef.h>

static int32_t clamp32(int32_t value, int32_t low, int32_t high)
{
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

void speed_loop_init(SpeedLoop *loop, bool enabled, int32_t max_rpm, int16_t limit,
                     int32_t kp, int32_t ki, int32_t kd)
{
    if (loop == NULL) return;
    loop->max_rpm = max_rpm > 0 ? max_rpm : 1;
    loop->limit = limit > 0 ? limit : 1000;
    loop->enabled = enabled;
    loop->engaged = false;
    loop->feedback_ready = true;
    loop->invalid = false;
    loop->last_setpoint_rpm = 0;
    loop->last_output = 0;
    (void)pid_configure(&loop->pid, kp, ki, kd, -(int32_t)loop->limit, loop->limit);
}

void speed_loop_configure(SpeedLoop *loop, bool enabled, int32_t max_rpm,
                          int32_t kp, int32_t ki, int32_t kd)
{
    if (loop == NULL) return;
    loop->max_rpm = max_rpm > 0 ? max_rpm : 1;
    loop->enabled = enabled;
    if (!enabled) {
        loop->engaged = false;
        loop->invalid = false;
    }
    loop->last_setpoint_rpm = 0;
    loop->last_output = 0;
    (void)pid_configure(&loop->pid, kp, ki, kd, -(int32_t)loop->limit, loop->limit);
}

void speed_loop_set_feedback_ready(SpeedLoop *loop, bool ready)
{
    if (loop != NULL) loop->feedback_ready = ready;
}

void speed_loop_abort(SpeedLoop *loop)
{
    if (loop == NULL) return;
    loop->engaged = false;
    loop->invalid = false;
    loop->last_setpoint_rpm = 0;
    loop->last_output = 0;
    pid_reset(&loop->pid);
}

bool speed_loop_enabled(const SpeedLoop *loop)
{
    return loop != NULL && loop->enabled;
}

bool speed_loop_engaged(const SpeedLoop *loop)
{
    return loop != NULL && loop->engaged;
}

bool speed_loop_invalid(const SpeedLoop *loop)
{
    return loop != NULL && loop->invalid;
}

int16_t speed_loop_step(SpeedLoop *loop, int16_t target_permille, int32_t measured_rpm,
                        bool valid, uint32_t dt_ms)
{
    if (loop == NULL) return target_permille;
    if (!loop->enabled) {
        /* Explicit open-loop mode: pass the target through, clear any PID
         * state so a later engagement does not kick. */
        loop->engaged = false;
        loop->invalid = false;
        loop->last_setpoint_rpm = 0;
        loop->last_output = target_permille;
        pid_reset(&loop->pid);
        return target_permille;
    }
    if (!loop->feedback_ready || !valid) {
        /* Closed loop requested but no trustworthy measurement: stop instead
         * of silently continuing as open loop. */
        loop->engaged = false;
        loop->invalid = true;
        loop->last_setpoint_rpm = 0;
        loop->last_output = 0;
        pid_reset(&loop->pid);
        return 0;
    }
    if (target_permille == 0) {
        loop->engaged = false;
        loop->invalid = false;
        loop->last_setpoint_rpm = 0;
        loop->last_output = 0;
        pid_reset(&loop->pid);
        return 0;
    }
    loop->engaged = true;
    loop->invalid = false;
    const int32_t setpoint = (int32_t)target_permille * loop->max_rpm / 1000;
    const int32_t output = pid_update(&loop->pid, setpoint, measured_rpm, dt_ms);
    loop->last_setpoint_rpm = setpoint;
    loop->last_output = (int16_t)clamp32(output, -(int32_t)loop->limit, (int32_t)loop->limit);
    return loop->last_output;
}
