#ifndef CHEN_CONTROL_CHASSIS_H
#define CHEN_CONTROL_CHASSIS_H
#include <stdbool.h>
#include <stdint.h>

/* Differential chassis shaping, V1.5.4.
 *
 * Units: all commands are permille of full scale (-1000..1000).
 *
 * V1.5.4 separates two protections that were previously one shared guard:
 *   - duty-cycle budget: per-wheel continuous high-duty time and a shared
 *     high-duty budget inside a rolling window (protects the 5 V / 4 A buck
 *     and the TB6612 thermal margin, regardless of wheel speed);
 *   - feedback stall: per-wheel "commanded output is significant, after a
 *     start/reversal grace period, but the wheel reports no valid speed"
 *     (protects a jammed or disconnected wheel). The pure math lives here and
 *     is host tested; the application supplies the measured RPM and validity.
 *
 * Both use the existing thresholds/windows and never raise them to make a
 * motor spin. The physical meaning of the thresholds still needs bench
 * confirmation (V3.2 §9.1/§10.4).
 */
typedef struct {
    int16_t value;            /* ramped command, permille */
    int8_t last_direction;    /* last nonzero direction; kept across stops */
    uint16_t zero_ticks;      /* ticks spent at zero since last motion */
} WheelRamp;

typedef struct {
    uint16_t high_ms;         /* continuous high-duty time */
    uint16_t window_ms;       /* accumulated high-duty time in current window */
    uint32_t window_start;
    uint32_t trip_ms;
    bool tripped;             /* any guard condition latched */
    bool budget_tripped;      /* duty budget/continuous time exceeded */
    bool stall_tripped;       /* feedback stall */
    bool encoder_invalid;     /* invalid/absent RPM was sampled while driving */
    uint32_t still_ms;        /* feedback-stall accumulation */
    uint32_t grace_until_ms;  /* end of start/reversal grace */
    int8_t last_dir;          /* last output direction seen by feedback guard */
} WheelGuard;

typedef struct {
    WheelRamp wheel[2];       /* 0 = left, 1 = right */
    int16_t limit;            /* symmetric magnitude limit, 100..1000 */
    uint16_t ramp_step;       /* permille per control tick */
    uint16_t reversal_ticks;  /* ticks held at zero before a direction change */

    WheelGuard guard[2];      /* per-wheel duty/stall state */
    uint16_t shared_window_ms;  /* both-wheel sum of high-duty time in window */
    uint32_t shared_window_start;
    uint16_t stall_threshold; /* permille at which the duty timer runs */
    uint16_t stall_limit_ms;  /* continuous high duty that counts as a stall */
    uint16_t window_ms;       /* duty-cycle budget window */
    uint16_t budget_ms;       /* high duty allowed inside the window */
    uint32_t last_ms;
    uint32_t feedback_last_ms;
} Chassis;

void chassis_init(Chassis *c, int16_t limit, uint16_t ramp_step, uint16_t reversal_ticks);
/* Apply changed limits/ramp/reversal while preserving wheel values and guard
 * state (used when a stopped operator changes parameters). */
void chassis_configure(Chassis *c, int16_t limit, uint16_t ramp_step, uint16_t reversal_ticks);
/* Override the stall guard limits; zero keeps the compiled defaults. */
void chassis_configure_stall(Chassis *c, uint16_t threshold, uint16_t limit_ms,
                             uint16_t window_ms, uint16_t budget_ms);
/* Returns false when the configuration is invalid; outputs are forced to zero.
 * The plain forms advance the stall guard by one 5 ms tick. The _at forms take
 * the current millisecond clock so the guard uses real elapsed time. */
bool chassis_update(Chassis *c, int16_t throttle, int16_t steer, bool permit);
bool chassis_update_at(Chassis *c, int16_t throttle, int16_t steer, bool permit, uint32_t now_ms);
/* Direct per-wheel targets, used when the command already carries left/right
 * differential values (BLE/PC). Same ramp, reversal and duty guards. */
bool chassis_set_wheels(Chassis *c, int16_t left, int16_t right, bool permit);
bool chassis_set_wheels_at(Chassis *c, int16_t left, int16_t right, bool permit, uint32_t now_ms);
/* Feedback stall check, called after the outputs for this tick are known.
 * `feedback_ready` is false when no encoder driver is available (open-loop
 * bench mode); then feedback stall is not attempted and only the duty budget
 * protects the bridge. Returns a mask of CHASSIS_FEEDBACK_* flags. */
#define CHASSIS_FEEDBACK_OK 0u
#define CHASSIS_FEEDBACK_STALL 1u
#define CHASSIS_FEEDBACK_ENCODER 2u
uint8_t chassis_feedback_step(Chassis *c, bool feedback_ready,
                              bool left_valid, int32_t left_rpm,
                              bool right_valid, int32_t right_rpm,
                              uint32_t now_ms);
int16_t chassis_wheel(const Chassis *c, unsigned index);
/* Time the output has been at or above the stall threshold (max of wheels). */
uint16_t chassis_stall_ms(const Chassis *c);
uint16_t chassis_wheel_stall_ms(const Chassis *c, unsigned wheel);
uint16_t chassis_stall_window_ms(const Chassis *c);
bool chassis_stall_tripped(const Chassis *c);
bool chassis_wheel_stall_tripped(const Chassis *c, unsigned wheel);
bool chassis_wheel_budget_tripped(const Chassis *c, unsigned wheel);
bool chassis_wheel_encoder_invalid(const Chassis *c, unsigned wheel);
/* Called on a new ARM: clears latched trip/high timers so a re-arm can retry,
 * but keeps the rolling duty-window budget so re-arming cannot defeat it. */
void chassis_stall_release(Chassis *c, uint32_t now_ms);
/* Immediately clear the ramp values while preserving last_direction so a
 * stop/fault followed by a quick reverse still respects the reversal guard. */
void chassis_abort(Chassis *c);
/* Advances the duty-budget guard; returns false once it has tripped. */
bool chassis_guard_step(Chassis *c, int16_t left, int16_t right, uint32_t now_ms);

#endif
