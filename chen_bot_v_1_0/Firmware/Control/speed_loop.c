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
    loop->invalid = false;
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
    (void)pid_configure(&loop->pid, kp, ki, kd, -(int32_t)loop->limit, loop->limit);
}

bool speed_loop_enabled(const SpeedLoop *loop)
{
    return loop != NULL && loop->enabled;
}

bool speed_loop_invalid(const SpeedLoop *loop)
{
    return loop != NULL && loop->invalid;
}

void speed_loop_abort(SpeedLoop *loop)
{
    if (loop == NULL) return;
    loop->engaged = false;
    loop->invalid = false;
    pid_reset(&loop->pid);
}

int16_t speed_loop_step(SpeedLoop *loop, int16_t target_permille, int32_t measured_rpm,
                        bool valid, uint32_t dt_ms)
{
    if (loop == NULL) return target_permille;
    if (!loop->enabled) {
        /* Explicit open-loop mode: pass the target through and clear the
         * integrator so a later engagement does not kick. */
        loop->engaged = false;
        loop->invalid = false;
        pid_reset(&loop->pid);
        return target_permille;
    }
    if (!valid) {
        /* Closed loop requested with no trustworthy measurement: stop this
         * motor; never silently continue with a non-zero open-loop command. */
        loop->engaged = false;
        loop->invalid = true;
        pid_reset(&loop->pid);
        return 0;
    }
    loop->invalid = false;
    if (target_permille == 0) {
        loop->engaged = false;
        pid_reset(&loop->pid);
        return 0;
    }
    loop->engaged = true;
    const int32_t setpoint = (int32_t)target_permille * loop->max_rpm / 1000;
    const int32_t output = pid_update(&loop->pid, setpoint, measured_rpm, dt_ms);
    return (int16_t)clamp32(output, -(int32_t)loop->limit, loop->limit);
}
