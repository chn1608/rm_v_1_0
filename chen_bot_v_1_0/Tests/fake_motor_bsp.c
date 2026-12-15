#include "fake_motor_bsp.h"
#include "board.h"
#include "hmi.h"
#include "imu.h"
#include "lcd.h"
#include "stm32h7xx_hal.h"
#include <string.h>

FakeMotorBoard fake;

void fake_event(uint16_t code)
{
    if (fake.event_count < (unsigned)(sizeof(fake.events) / sizeof(fake.events[0]))) {
        fake.events[fake.event_count++] = code;
    }
}

void fake_motor_init(void)
{
    memset(&fake, 0, sizeof(fake));
    fake.pwm_ready = true;
    fake.encoder_ready = true;
    fake.analog_ready = true;
    fake.adc_valid = true;
    fake.battery_mv = 14800;
    fake.estop_healthy = true;
    fake.rpm[0] = 800;
    fake.rpm[1] = 800;
    fake.rpm_valid[0] = true;
    fake.rpm_valid[1] = true;
    fake.pc_ready = true;
    fake.ble_ready = true;
    fake.ble_linked = true;
}

void fake_motor_set_time(uint32_t now_ms) { fake.now_ms = now_ms; }
uint32_t HAL_GetTick(void) { return fake.now_ms; }
void HAL_Delay(uint32_t ms) { fake.now_ms += ms; }

/* -------------------------------------------------------------- input/ADC */
void board_analog_refresh(void) { }
bool board_analog_key(uint16_t *counts)
{
    if (counts == NULL) return false;
    if (!fake.adc_valid) return false;
    *counts = 4000u;                 /* released key ladder */
    return true;
}
bool board_analog_battery(Reading *out)
{
    if (out == NULL) return false;
    if (!fake.adc_valid) {
        *out = (Reading){0, fake.now_ms, DATA_INVALID, false};
        return false;
    }
    *out = (Reading){fake.battery_mv, fake.now_ms, DATA_UNCALIBRATED, true};
    return true;
}
bool board_analog_k1(Reading *out)
{ if (out) *out = (Reading){0, fake.now_ms, DATA_ABSENT, false}; return false; }
bool board_analog_k2(Reading *out)
{ if (out) *out = (Reading){0, fake.now_ms, DATA_ABSENT, false}; return false; }
bool board_analog_ready(void) { return fake.analog_ready; }
bool board_analog_set_cal(unsigned channel, int32_t gain_milli, int32_t offset_mv)
{ (void)channel; (void)gain_milli; (void)offset_mv; return false; }
bool board_analog_init(void) { return true; }

bool board_encoder_ready(void) { return fake.encoder_ready; }
int16_t board_encoder_delta(unsigned wheel)
{
    (void)wheel;
    return 0;
}
int32_t board_encoder_total(unsigned wheel)
{
    (void)wheel;
    return 0;
}
void board_encoder_reset_total(void) { }
bool board_encoder_init(void) { return fake.encoder_ready; }

bool board_imu_ready(void) { return fake.imu_ready; }
bool board_imu_read(BoardImu *out) { (void)out; return false; }
bool board_imu_init(void) { return fake.imu_ready; }

/* --------------------------------------------------------------- safety IO */
bool board_estop_healthy(void) { return fake.estop_healthy; }
bool board_reenable_pressed(void) { return fake.reenable_pressed; }

/* ----------------------------------------------------------------- output */
bool board_pwm_ready(void) { return fake.pwm_ready; }
bool board_motor_enable(bool enable)
{
    if (!fake.pwm_ready) return false;
    fake_event(enable ? 3u : 1u);    /* 1=STBY low, 3=STBY high */
    fake.motor_enabled = enable;
    return true;
}
bool board_motor_enabled(void) { return fake.motor_enabled; }
bool board_motor_set(int16_t left, int16_t right)
{
    if (!fake.pwm_ready) return false;
    if (left < -1000 || left > 1000 || right < -1000 || right > 1000) return false;
    fake_event(2u);                   /* 2=CCR/direction write */
    fake.motor_left = left;
    fake.motor_right = right;
    fake.motor_left_ccr = board_motor_permille_to_ccr(left);
    fake.motor_right_ccr = board_motor_permille_to_ccr(right);
    fake.motor_left_dir = board_motor_direction(left);
    fake.motor_right_dir = board_motor_direction(right);
    return true;
}
void board_motor_off(void)
{
    fake.motor_enabled = false;
    fake.motor_left = 0;
    fake.motor_right = 0;
    fake.motor_left_ccr = 0u;
    fake.motor_right_ccr = 0u;
    fake.motor_left_dir = 0;
    fake.motor_right_dir = 0;
}
void board_motor_get_state(BoardMotorState *out)
{
    if (out == NULL) return;
    out->pwm_ready = fake.pwm_ready;
    out->enabled = fake.motor_enabled;
    out->left_cmd = fake.motor_left;
    out->right_cmd = fake.motor_right;
    out->left_ccr = fake.motor_left_ccr;
    out->right_ccr = fake.motor_right_ccr;
    out->left_dir = fake.motor_left_dir;
    out->right_dir = fake.motor_right_dir;
}
void board_servo_set(uint16_t pulse_us) { fake.servo_us = pulse_us; }

/* ------------------------------------------------------------------ power */
bool board_power_ready(void) { return fake.power_stage >= 2u; }
bool board_power_closed(void) { return fake.power_stage != 0u; }
bool board_power_set(bool enable)
{
    fake.power_requested = enable;
    if (!enable) fake.power_stage = 0u;
    else if (fake.power_stage < 2u) fake.power_stage = 2u;
    return true;
}
void board_power_cut_now(void)
{
    fake.power_stage = 0u;
    fake.power_requested = false;
    fake.motor_enabled = false;
    fake.motor_left = 0;
    fake.motor_right = 0;
    fake.motor_left_ccr = 0u;
    fake.motor_right_ccr = 0u;
    fake.servo_us = 0u;
}
bool board_relay_state(unsigned relay, bool *closed)
{
    (void)relay;
    if (closed != NULL) *closed = false;
    return false;
}
bool board_pwm_init(void) { return fake.pwm_ready; }
bool board_links_init(void) { return true; }
void board_safe_defaults(void) { }
void board_clock_init(void) { }
void board_cycles_init(void) { }
uint32_t board_cycles(void) { return 0u; }
uint32_t board_cycles_to_us(uint32_t cycles) { (void)cycles; return 0u; }
uint32_t board_reset_cause(void) { return 0u; }
uint32_t board_boot_count(void) { return 1u; }
void board_boot_mark_healthy(void) { }
void board_persist(uint32_t slot, uint32_t value) { (void)slot; (void)value; }
uint32_t board_recall(uint32_t slot) { (void)slot; return 0u; }
void board_iwdg_start(uint32_t timeout_ms) { (void)timeout_ms; }
void board_iwdg_feed(void) { }
bool board_iwdg_running(void) { return true; }
void board_iwdg_hold(uint32_t max_ms) { (void)max_ms; }
bool board_iwdg_held(void) { return false; }
void board_iwdg_tick(void) { }
void board_fatal(void) __attribute__((noreturn));
void board_fatal(void) { for (;;) { } }
void board_panic(uint32_t reason) __attribute__((noreturn));
void board_panic(uint32_t reason) { (void)reason; for (;;) { } }

/* -------------------------------------------------------------- transport */
static DeviceResult no_read(void *context, uint8_t *data, unsigned capacity, unsigned *used)
{ (void)context; (void)data; (void)capacity; if (used) *used = 0u; return DEV_OK; }
static DeviceResult no_write(void *context, const uint8_t *data, unsigned length)
{ (void)context; (void)data; (void)length; return DEV_OK; }
Transport board_pc_transport(void)
{ Transport t = {NULL, no_read, no_write}; return t; }
Transport board_ble_transport(void)
{ Transport t = {NULL, no_read, no_write}; return t; }
bool board_pc_ready(void) { return fake.pc_ready; }
bool board_ble_ready(void) { return fake.ble_ready; }
bool board_ble_linked(void) { return fake.ble_linked; }
bool board_ble_sta(void) { return fake.ble_sta; }

/* --------------------------------------------------------------- UI stubs */
void hmi_init(Hmi *hmi) { if (hmi) memset(hmi, 0, sizeof(*hmi)); }
void hmi_handle_key(Hmi *hmi, Key key) { (void)hmi; (void)key; }
bool hmi_render(Hmi *hmi, const HmiDisplay *display, const HmiSnapshot *snapshot)
{ (void)hmi; (void)display; (void)snapshot; return false; }
bool hmi_has_pending(const Hmi *hmi) { (void)hmi; return false; }
bool smoke_panel_init(void) { return true; }
void smoke_panel_set_backlight(bool enabled) { (void)enabled; }
bool smoke_panel_blit565(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                         const uint8_t *pixels)
{ (void)x; (void)y; (void)w; (void)h; (void)pixels; return true; }
