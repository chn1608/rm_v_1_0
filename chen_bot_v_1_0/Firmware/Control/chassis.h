#ifndef CHEN_CONTROL_CHASSIS_H
#define CHEN_CONTROL_CHASSIS_H
#include <stdbool.h>
#include <stdint.h>

/* Differential chassis shaping: per-wheel ramp, a direction reversal guard and
 * the stall guard. Pure arithmetic, no HAL, host tested.
 *
 * Units: all commands are permille of full scale (-1000..1000).
 *
 * The stall guard exists because the TB6612FNG carrier has no current sense
 * (V3.0 §9.4): a jammed wheel looks exactly like a rolling wheel as far as the
 * software can tell. Holding full duty is therefore bounded in time, which is
 * also what protects the 4 A 5 V buck (V3.0 §9.1).
 */
typedef struct {
    int16_t value;
    int8_t last_direction;
    uint16_t zero_ticks;
    uint32_t zero_since_ms;
    bool zero_since_valid;
} WheelRamp;

typedef struct {
    uint16_t high_ms;        /* continuous time at or above the threshold */
    uint16_t window_ms;      /* accumulated high time inside the budget window */
    uint32_t window_start;
    uint32_t trip_ms;
    bool tripped;
} StallGuard;

typedef struct {
    WheelRamp wheel[2];       /* 0 = left, 1 = right */
    int16_t limit;            /* symmetric magnitude limit, 100..1000 */
    uint16_t ramp_step;       /* permille per control tick */
    uint16_t reversal_ticks;  /* ticks held at zero before a direction change */
    uint16_t reversal_ms;     /* real-time hold at zero before a direction change */

    StallGuard guard;
    uint16_t stall_threshold; /* permille at which the timer runs */
    uint16_t stall_limit_ms;  /* continuous high duty that counts as a stall */
    uint16_t window_ms;       /* duty-cycle budget window */
    uint16_t budget_ms;       /* high duty allowed inside the window */
    uint32_t last_ms;
} Chassis;

void chassis_init(Chassis *c, int16_t limit, uint16_t ramp_step, uint16_t reversal_ticks);
/* Override the stall guard limits; zero keeps the compiled defaults. */
void chassis_configure_stall(Chassis *c, uint16_t threshold, uint16_t limit_ms,
                             uint16_t window_ms, uint16_t budget_ms);
/* Returns false when the configuration is invalid; outputs are forced to zero.
 * The plain forms advance the stall guard by one 5 ms tick. The _at forms take
 * the current millisecond clock so the guard uses real elapsed time. */
bool chassis_update(Chassis *c, int16_t throttle, int16_t steer, bool permit);
bool chassis_update_at(Chassis *c, int16_t throttle, int16_t steer, bool permit, uint32_t now_ms);
/* Direct per-wheel targets, used when the command already carries left/right
 * differential values (BLE/PC). Same ramp, reversal and stall guards. */
bool chassis_set_wheels(Chassis *c, int16_t left, int16_t right, bool permit);
bool chassis_set_wheels_at(Chassis *c, int16_t left, int16_t right, bool permit, uint32_t now_ms);
int16_t chassis_wheel(const Chassis *c, unsigned index);
/* Time the output has been at or above the stall threshold. */
uint16_t chassis_stall_ms(const Chassis *c);
bool chassis_stall_tripped(const Chassis *c);
/* Called when the operator re-arms: clears the latch but keeps the window
 * budget, so a re-arm cannot be used to defeat the duty cycle limit. */
void chassis_stall_release(Chassis *c, uint32_t now_ms);
/* Advances the guard; returns false once it has tripped. */
bool chassis_guard_step(Chassis *c, int16_t left, int16_t right, uint32_t now_ms);

/* Final motor gate for the successful V1.5.3 control path. Supply validity,
 * voltage window, monitored e-stop and the local motor latch are independent
 * of the servo/relay session; an unsafe or unknown condition fails closed for
 * the motors only. The physical NC1/NC2 chain remains the primary stop. */
bool chassis_motor_permit(bool armed, bool power_ready, bool voltage_valid,
                          bool power_ok, bool estop_monitored, bool estop,
                          bool motor_fault);

#endif
