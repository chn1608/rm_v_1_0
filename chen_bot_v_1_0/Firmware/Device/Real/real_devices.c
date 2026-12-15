#include "real_devices.h"
#include "board.h"
#include "board_config.h"
#include "features.h"
#include "keys.h"
#include "stm32h7xx_hal.h"

static DeviceResult real_motor(void *context, int16_t left, int16_t right)
{
    (void)context;
#if CHEN_FEATURE_ACTUATION
    if (left < -1000 || left > 1000 || right < -1000 || right > 1000) return DEV_INVALID;
    return board_motor_set(left, right) ? DEV_OK : DEV_IO;
#else
    (void)left;
    (void)right;
    return DEV_UNAVAILABLE;
#endif
}

static DeviceResult real_servo(void *context, uint16_t pulse_us)
{
    (void)context;
#if CHEN_FEATURE_ACTUATION
    if (pulse_us < 400u || pulse_us > 2600u) return DEV_INVALID;
    board_servo_set(pulse_us);
    return DEV_OK;
#else
    (void)pulse_us;
    return DEV_UNAVAILABLE;
#endif
}

static DeviceResult real_power(void *context, bool enable)
{
    (void)context;
    return board_power_set(enable) ? DEV_OK : DEV_UNAVAILABLE;
}

static DeviceResult real_display(void *context, const char *text)
{
    (void)context;
    (void)text;
    /* The HMI owns the panel; plain text banners are not used in this build. */
    return DEV_UNAVAILABLE;
}

static DeviceResult real_keys(void *context, Key *key)
{
    (void)context;
    if (key == NULL) return DEV_INVALID;
    uint16_t raw = 0u;
    /* Reads the control task's last scan; the HMI itself consumes the debounced
     * event queue instead of polling this adapter. */
    if (!board_analog_key(&raw)) return DEV_IO;
    *key = key_classify_raw(raw);
    return DEV_OK;
}

static DeviceResult real_voltage(void *context, unsigned channel, Reading *out)
{
    (void)context;
    if (out == NULL) return DEV_INVALID;
    switch (channel) {
    case 0u:
        return board_analog_battery(out) ? DEV_OK : DEV_UNAVAILABLE;
    case 1u:
        return board_analog_k1(out) ? DEV_OK : DEV_UNAVAILABLE;
    case 2u:
        return board_analog_k2(out) ? DEV_OK : DEV_UNAVAILABLE;
    default:
        *out = (Reading){0, HAL_GetTick(), DATA_INVALID, false};
        return DEV_INVALID;
    }
}

static DeviceResult real_current(void *context, Reading *out)
{
    (void)context;
    if (out == NULL) return DEV_INVALID;
    /* No shunt, no INA on the TB6612 carrier (V3.0 §9.4). Reported absent. */
    *out = (Reading){0, HAL_GetTick(), DATA_ABSENT, false};
    return DEV_UNAVAILABLE;
}

/* Speed is derived here, not in the application: the encoder counters are a
 * device, and the conversion needs the same counts-per-revolution constant.
 * The window is bounded so a caller polling faster than 20 ms gets the previous
 * value instead of dividing by a tiny interval. */
static struct {
    int32_t counts;
    uint32_t stamp;
    int32_t rpm;
    bool valid;
} speed_state[2];

static DeviceResult real_speed(void *context, unsigned wheel, Reading *out)
{
    (void)context;
    if (out == NULL || wheel > 1u) return DEV_INVALID;
#if CHEN_FEATURE_ENCODER
    if (!board_encoder_ready()) {
        *out = (Reading){0, HAL_GetTick(), DATA_ABSENT, false};
        return DEV_UNAVAILABLE;
    }
    const uint32_t now = HAL_GetTick();
    if (speed_state[wheel].stamp == 0u) speed_state[wheel].stamp = now;
    speed_state[wheel].counts += board_encoder_delta(wheel);

    const uint32_t elapsed = now - speed_state[wheel].stamp;
    if (elapsed >= 20u) {
        speed_state[wheel].rpm =
            (int32_t)((int64_t)speed_state[wheel].counts * 60000 /
                      ((int64_t)BOARD_ENCODER_COUNTS_PER_REV * (int64_t)elapsed));
        speed_state[wheel].counts = 0;
        speed_state[wheel].stamp = now;
        speed_state[wheel].valid = true;
    }
    *out = (Reading){speed_state[wheel].rpm, now, DATA_MEASURED, speed_state[wheel].valid};
    return DEV_OK;
#else
    (void)wheel;
    *out = (Reading){0, HAL_GetTick(), DATA_ABSENT, false};
    return DEV_UNAVAILABLE;
#endif
}

static DeviceResult real_position(void *context, Reading *out)
{
    (void)context;
    if (out == NULL) return DEV_INVALID;
    /* LD-220MG has no position wire: the commanded angle is all there is. */
    *out = (Reading){0, HAL_GetTick(), DATA_ABSENT, false};
    return DEV_UNAVAILABLE;
}

static DeviceResult real_relay(void *context, unsigned relay, bool *closed)
{
    (void)context;
    if (closed == NULL) return DEV_INVALID;
    return board_relay_state(relay, closed) ? DEV_OK : DEV_UNAVAILABLE;
}

Devices real_devices(void)
{
    Devices d = {0};
    d.context = NULL;
    d.motor = real_motor;
    d.servo = real_servo;
    d.power = real_power;
    d.display = real_display;
    d.keys = real_keys;
    d.voltage = real_voltage;
    d.current = real_current;
    d.speed = real_speed;
    d.position = real_position;
    d.relay_feedback = real_relay;
    return d;
}
