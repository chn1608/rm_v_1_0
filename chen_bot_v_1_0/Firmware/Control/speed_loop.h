#ifndef CHEN_CONTROL_SPEED_LOOP_H
#define CHEN_CONTROL_SPEED_LOOP_H
#include <stdbool.h>
#include <stdint.h>
#include "pid.h"

/* Wheel speed closed loop, V1.5.0.
 *
 * The encoders are now enabled, so the loop can exist. It stays *off* by
 * default (PARAM_SPEED_LOOP = 0): V3.0 has no measured wheel diameter, no
 * measured top speed and no verified counts-per-revolution on the vehicle, and
 * a closed loop tuned on guesses is worse than an open loop that behaves.
 * docs/DEBUG_GUIDE.md gives the two-point calibration that turns it on.
 *
 * Without a valid measurement the module degrades to open loop instead of
 * pretending it is controlling something.
 */
typedef struct {
    Pid pid;
    int32_t max_rpm;      /* speed that corresponds to 1000 permille */
    int16_t limit;        /* output clamp, permille */
    bool enabled;
    bool engaged;         /* a valid measurement has been seen */
    bool invalid;         /* closed loop requested but feedback is invalid */
} SpeedLoop;

void speed_loop_init(SpeedLoop *loop, bool enabled, int32_t max_rpm, int16_t limit,
                     int32_t kp, int32_t ki, int32_t kd);
void speed_loop_configure(SpeedLoop *loop, bool enabled, int32_t max_rpm,
                          int32_t kp, int32_t ki, int32_t kd);
/* target_permille in, permille out. `valid` is the encoder measurement quality:
 * false falls back to the open loop command. */
int16_t speed_loop_step(SpeedLoop *loop, int16_t target_permille, int32_t measured_rpm,
                        bool valid, uint32_t dt_ms);
bool speed_loop_enabled(const SpeedLoop *loop);
bool speed_loop_invalid(const SpeedLoop *loop);
void speed_loop_abort(SpeedLoop *loop);

#endif
