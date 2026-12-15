#ifndef CHEN_CONTROL_SPEED_LOOP_H
#define CHEN_CONTROL_SPEED_LOOP_H
#include <stdbool.h>
#include <stdint.h>
#include "pid.h"

/* Wheel speed closed loop, V1.5.4.
 *
 * The encoders are enabled, so the loop can exist. It stays *off* by default
 * (PARAM_SPEED_LOOP = 0): V3.2 has no measured wheel diameter, no measured top
 * speed and no verified counts-per-revolution on the vehicle, and a closed
 * loop tuned on guesses is worse than an open loop that behaves.
 * docs/DEBUG_GUIDE.md gives the calibration path that must be completed before
 * turning it on.
 *
 * V1.5.4 deliberately removed the silent open-loop fallback. When the loop is
 * disabled the open-loop target is passed through explicitly (the normal
 * V1.5.4 mode). Once enabled, a missing/invalid measurement or missing encoder
 * readiness stops the loop output (0 permille) and raises `invalid`; the
 * application turns that into a soft encoder fault instead of pretending the
 * closed loop is still controlling the wheel.
 */
typedef struct {
    Pid pid;
    int32_t max_rpm;      /* speed that corresponds to 1000 permille */
    int16_t limit;        /* output clamp, permille */
    bool enabled;
    bool engaged;         /* a valid measurement has been seen */
    bool feedback_ready;  /* encoder driver/calibration is available */
    bool invalid;         /* enabled but measurement unavailable this tick */
    int32_t last_setpoint_rpm;
    int16_t last_output;
} SpeedLoop;

void speed_loop_init(SpeedLoop *loop, bool enabled, int32_t max_rpm, int16_t limit,
                     int32_t kp, int32_t ki, int32_t kd);
void speed_loop_configure(SpeedLoop *loop, bool enabled, int32_t max_rpm,
                          int32_t kp, int32_t ki, int32_t kd);
void speed_loop_set_feedback_ready(SpeedLoop *loop, bool ready);
void speed_loop_abort(SpeedLoop *loop);
/* target_permille in, permille out. `valid` is the encoder measurement quality:
 * false stops a closed loop (returns 0); when the loop is disabled the
 * open-loop target is passed through explicitly. */
int16_t speed_loop_step(SpeedLoop *loop, int16_t target_permille, int32_t measured_rpm,
                        bool valid, uint32_t dt_ms);
bool speed_loop_enabled(const SpeedLoop *loop);
bool speed_loop_engaged(const SpeedLoop *loop);
bool speed_loop_invalid(const SpeedLoop *loop);

#endif
