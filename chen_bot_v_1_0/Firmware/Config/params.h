#ifndef CHEN_CONFIG_PARAMS_H
#define CHEN_CONFIG_PARAMS_H
#include <stdbool.h>
#include <stdint.h>

/* Central parameter block, V1.5.0.
 *
 * Three classes (see docs/ARCHITECTURE.md):
 *   PARAM_RUNTIME  may be changed while running
 *   PARAM_SAFETY   only with motion stopped and local maintenance authority
 *   PARAM_CAL      calibration values, require a stopped, unpowered machine
 *
 * Values are integers with explicit units so no float ABI crosses the protocol.
 * The ADC gains are "millivolts per raw count, times 1000" so an 11:1 divider on
 * a 3.3 V reference is 8864 - an integer that survives a round trip through the
 * wire format and the flash block without rounding drift.
 */
typedef enum {
    PARAM_TELEMETRY_MS = 0,
    PARAM_MOTOR_LIMIT,
    PARAM_MOTOR_RAMP,
    PARAM_REVERSAL_TICKS,
    PARAM_SERVO_CENTER_US,
    PARAM_SERVO_MIN_US,
    PARAM_SERVO_MAX_US,
    PARAM_SERVO_SLEW_US,
    PARAM_VBAT_MIN_MV,
    PARAM_VBAT_MAX_MV,
    PARAM_MOTION_TIMEOUT_MS,
    PARAM_LINK_TIMEOUT_MS,
    PARAM_ARM_REQUIRE_LOCAL,
    PARAM_VBUS_GAIN_MILLI,
    PARAM_VBUS_OFFSET_MV,
    PARAM_K1_GAIN_MILLI,
    PARAM_K1_OFFSET_MV,
    PARAM_K2_GAIN_MILLI,
    PARAM_K2_OFFSET_MV,
    PARAM_SPEED_LOOP,
    PARAM_MOTOR_MAX_RPM,
    PARAM_PID_KP,
    PARAM_PID_KI,
    PARAM_PID_KD,
    PARAM_STALL_PWM,
    PARAM_STALL_MS,
    PARAM_COUNT
} ParamId;

typedef enum { PARAM_RUNTIME, PARAM_SAFETY, PARAM_CAL } ParamClass;

typedef struct {
    const char *name;
    int32_t minimum;
    int32_t maximum;
    int32_t fallback;
    ParamClass klass;
    const char *unit;
} ParamInfo;

typedef struct {
    int32_t value[PARAM_COUNT];
    uint32_t revision;   /* incremented on every accepted write */
    uint32_t crc;        /* over the value array, for NVM integrity */
} Params;

/* Parameter metadata, for the debug service and the PC tool. */
const ParamInfo *params_info(ParamId id);

void params_defaults(Params *params);
bool params_range_ok(ParamId id, int32_t value);
bool params_get(const Params *params, ParamId id, int32_t *value);
/* Returns false on unknown id, out-of-range value or a class that requires the
 * machine to be stopped (caller passes `stopped`). */
bool params_set(Params *params, ParamId id, int32_t value, bool stopped);
uint32_t params_block_crc(const Params *params);
bool params_self_check(const Params *params);
void params_reset(Params *params);

/* Named lookup used by the PC tool and by the documentation tests. */
int params_index(const char *name);

#endif
