#include "fake_bsp.h"
#include "board.h"
#include "hmi.h"
#include "imu.h"
#include "lcd.h"
#include "stm32h7xx_hal.h"

#include <stdlib.h>
#include <string.h>

FakeBoard fake;

void fake_init(void)
{
    memset(&fake, 0, sizeof(fake));
    fake.analog_ready = true;
    fake.adc_valid = true;
    fake.battery_mv = 14800;
    fake.raw_bus = 1669u;
    fake.raw_key = 2000u;
    fake.gain_milli = 8864;
    fake.offset_mv = 0;
    fake.estop_healthy = true;
    fake.pwm_ready = true;
    fake.encoder_ready = true;
    fake.rpm_valid[0] = true;
    fake.rpm_valid[1] = true;
    fake.rpm[0] = 800;
    fake.rpm[1] = 800;
    fake.imu_ready = false;
    fake.power_stage = 0u;
    fake.pc_ready = true;
    fake.ble_ready = true;
    fake.ble_linked = true;
    fake.ble_sta = false;
    fake.boot_count = 1u;
}

void fake_set_time(uint32_t now_ms) { fake.now_ms = now_ms; }

void fake_set_battery(bool valid, int32_t mv)
{
    fake.adc_valid = valid;
    fake.battery_mv = mv;
}

void fake_set_adc(bool valid, uint16_t raw_bus, uint16_t raw_key, int32_t mv)
{
    fake.adc_valid = valid;
    fake.raw_bus = raw_bus;
    fake.raw_key = raw_key;
    fake.battery_mv = mv;
}

void fake_event(uint16_t code)
{
    if (fake.event_count < (unsigned)(sizeof(fake.events) / sizeof(fake.events[0]))) {
        fake.events[fake.event_count++] = code;
    }
}

uint32_t HAL_GetTick(void) { return fake.now_ms; }
void HAL_Delay(uint32_t ms) { fake.now_ms += ms; }

/* --------------------------------------------------------------- analog */

bool board_analog_ready(void) { return fake.analog_ready; }
bool board_analog_init(void) { return fake.analog_ready; }
void board_analog_refresh(void) { }
bool board_analog_key(uint16_t *raw_counts)
{
    if (raw_counts == NULL || !fake.analog_ready || !fake.adc_valid) return false;
    *raw_counts = fake.raw_key;
    return true;
}
bool board_analog_battery(Reading *out)
{
    if (out == NULL) return false;
    if (!fake.analog_ready || !fake.adc_valid) {
        *out = (Reading){0, fake.now_ms, DATA_INVALID, false};
        return false;
    }
    *out = (Reading){fake.battery_mv, fake.now_ms,
                     fake.calibrated ? DATA_MEASURED : DATA_UNCALIBRATED, true};
    return true;
}
bool board_analog_k1(Reading *out)
{
    if (out != NULL) *out = (Reading){0, fake.now_ms, DATA_ABSENT, false};
    return false;
}
bool board_analog_k2(Reading *out)
{
    if (out != NULL) *out = (Reading){0, fake.now_ms, DATA_ABSENT, false};
    return false;
}
bool board_analog_set_cal(unsigned channel, int32_t gain_milli, int32_t offset_mv)
{
    if (channel > 0u) return false;
    fake.gain_milli = gain_milli;
    fake.offset_mv = offset_mv;
    fake.calibrated = (gain_milli != 8864) || (offset_mv != 0);
    return true;
}
void board_analog_get_diag(BoardAdcDiag *out)
{
    if (out == NULL) return;
    out->ready = fake.analog_ready;
    out->cache_ok = fake.adc_valid;
    out->refresh_ok = fake.adc_valid;
    out->calibrated = fake.calibrated;
    out->raw_bus = fake.raw_bus;
    out->raw_key = fake.raw_key;
    out->timeout_count = fake.timeout_count;
    out->overrun_count = fake.overrun_count;
    out->start_error_count = fake.start_error_count;
    out->rank_error_count = fake.rank_error_count;
    out->gain_milli = fake.gain_milli;
    out->offset_mv = fake.offset_mv;
    out->last_attempt_ms = fake.now_ms;
    out->last_ok_ms = fake.adc_valid ? fake.now_ms : 0u;
}

/* -------------------------------------------------------------- safety IO */

bool board_estop_healthy(void) { return fake.estop_healthy; }
bool board_reenable_pressed(void) { return fake.reenable_pressed; }

/* --------------------------------------------------------------- outputs */

bool board_pwm_ready(void) { return fake.pwm_ready; }
bool board_encoder_ready(void) { return fake.encoder_ready; }
bool board_imu_ready(void) { return fake.imu_ready; }
bool board_imu_read(BoardImu *out)
{
    (void)out;
    return false;
}

void board_power_cut_now(void)
{
    fake.power_stage = 0u;
    fake.power_requested = false;
    fake.motor_enabled = false;
    fake.motor_left = 0;
    fake.motor_right = 0;
    fake.servo_us = 0u;
}
bool board_power_set(bool enable)
{
    fake.power_requested = enable;
    if (!enable) fake.power_stage = 0u;
    else if (fake.power_stage < 2u) fake.power_stage = 2u;
    return true;
}
bool board_power_ready(void) { return fake.power_stage >= 2u; }
bool board_power_closed(void) { return fake.power_stage != 0u; }
void board_power_get_state(BoardPowerState *out)
{
    if (out == NULL) return;
    out->stage = fake.power_stage;
    out->requested = fake.power_requested;
    out->k2_cmd = fake.power_stage >= 1u;
    out->k1_cmd = fake.power_stage >= 2u;
}
bool board_motor_set(int16_t left, int16_t right)
{
    if (!fake.pwm_ready) return false;
    fake.motor_left = left;
    fake.motor_right = right;
    return true;
}
void board_motor_off(void)
{
    fake.motor_enabled = false;
    fake.motor_left = 0;
    fake.motor_right = 0;
}
bool board_motor_enable(bool enable)
{
    if (!fake.pwm_ready) return false;
    if (!enable) {
        fake_event(1u);             /* STBY low first */
        board_motor_off();
        return true;
    }
    fake_event(2u);                 /* STBY high after the command */
    fake.motor_enabled = true;
    return true;
}
bool board_motor_enabled(void) { return fake.motor_enabled; }
void board_motor_get_state(BoardMotorState *out)
{
    if (out == NULL) return;
    out->pwm_ready = fake.pwm_ready;
    out->enabled = fake.motor_enabled;
    out->left = fake.motor_left;
    out->right = fake.motor_right;
    out->left_ccr = (uint16_t)(fake.motor_left < 0 ? -fake.motor_left : fake.motor_left);
    out->right_ccr = (uint16_t)(fake.motor_right < 0 ? -fake.motor_right : fake.motor_right);
    out->left_dir = (int8_t)((fake.motor_left > 0) - (fake.motor_left < 0));
    out->right_dir = (int8_t)((fake.motor_right > 0) - (fake.motor_right < 0));
}
void board_servo_set(uint16_t pulse_us) { fake.servo_us = pulse_us; }

int16_t board_encoder_delta(unsigned wheel)
{
    (void)wheel;
    return 0;
}
int32_t board_encoder_total(unsigned wheel)
{
    return wheel > 1u ? 0 : fake.enc_total[wheel];
}
uint16_t board_encoder_raw(unsigned wheel)
{
    (void)wheel;
    return 0u;
}
void board_encoder_reset_total(void)
{
    fake.enc_total[0] = 0;
    fake.enc_total[1] = 0;
}

/* ------------------------------------------------------------- transport */

static uint8_t pc_writes[4096];
static unsigned pc_write_count;
static uint8_t ble_writes[4096];
static unsigned ble_write_count;

static DeviceResult fake_write(void *context, const uint8_t *data, unsigned length)
{
    unsigned *count = (unsigned *)context;
    uint8_t *target = (count == &pc_write_count) ? pc_writes : ble_writes;
    for (unsigned i = 0; i < length && *count < 4096u; ++i) target[(*count)++] = data[i];
    return DEV_OK;
}
static DeviceResult fake_read(void *context, uint8_t *data, unsigned capacity, unsigned *used)
{
    (void)context; (void)data; (void)capacity;
    if (used != NULL) *used = 0u;
    return DEV_OK;
}
Transport board_pc_transport(void)
{
    Transport t = {.context = &pc_write_count, .read = fake_read, .write = fake_write};
    return t;
}
Transport board_ble_transport(void)
{
    Transport t = {.context = &ble_write_count, .read = fake_read, .write = fake_write};
    return t;
}
bool board_pc_ready(void) { return fake.pc_ready; }
bool board_ble_ready(void) { return fake.ble_ready; }
bool board_ble_linked(void) { return fake.ble_linked; }
bool board_ble_sta(void) { return fake.ble_sta; }

bool board_relay_state(unsigned relay, bool *closed)
{
    (void)relay;
    if (closed != NULL) *closed = false;
    return false;
}
bool board_power_off_all(void) { board_power_cut_now(); return true; }

/* ---------------------------------------------------------- misc BSP API */

bool board_links_init(void) { return true; }
bool board_imu_init(void) { return fake.imu_ready; }
bool board_encoder_init(void) { return fake.encoder_ready; }
bool board_pwm_init(void) { return fake.pwm_ready; }
void board_safe_defaults(void) { }
void board_clock_init(void) { }
void board_cycles_init(void) { }
uint32_t board_cycles(void) { return 0u; }
uint32_t board_cycles_to_us(uint32_t cycles) { (void)cycles; return 0u; }
uint32_t board_reset_cause(void) { return fake.reset_cause; }
uint32_t board_boot_count(void) { return fake.boot_count; }
void board_boot_mark_healthy(void) { }
void board_persist(uint32_t slot, uint32_t value) { (void)slot; (void)value; }
uint32_t board_recall(uint32_t slot) { (void)slot; return 0u; }
void board_iwdg_start(uint32_t timeout_ms) { (void)timeout_ms; }
void board_iwdg_feed(void) { }
bool board_iwdg_running(void) { return true; }
void board_iwdg_hold(uint32_t max_ms) { (void)max_ms; }
bool board_iwdg_held(void) { return false; }
void board_iwdg_tick(void) { }
void board_fatal(void)
{
    fake.fatal = true;
    for (;;) { }
}
void board_panic(uint32_t reason) { (void)reason; board_fatal(); }
void board_estop_healthy_init(void) { }

/* -------------------------------------------------------------- UI stubs */

void hmi_init(Hmi *hmi) { if (hmi != NULL) memset(hmi, 0, sizeof(*hmi)); }
void hmi_handle_key(Hmi *hmi, Key key) { (void)hmi; (void)key; }
bool hmi_render(Hmi *hmi, const HmiDisplay *display, const HmiSnapshot *snapshot)
{
    (void)hmi; (void)display; (void)snapshot;
    return false;
}
bool hmi_has_pending(const Hmi *hmi) { (void)hmi; return false; }
bool smoke_panel_init(void) { return true; }
void smoke_panel_set_backlight(bool on) { (void)on; }
bool smoke_panel_blit565(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint8_t *pixels)
{
    (void)x; (void)y; (void)w; (void)h; (void)pixels;
    return true;
}
