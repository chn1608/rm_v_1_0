#ifndef CHEN_BSP_BOARD_H
#define CHEN_BSP_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include "devices.h"

/* Board support: clocks, safe defaults, PWM, analog, encoders, watchdog and the
 * two serial links. Nothing above this layer touches a register. */

/* Reset causes recorded across a reset (RTC backup registers). */
#define BOARD_RST_POWER 0x01u
#define BOARD_RST_PIN 0x02u
#define BOARD_RST_IWDG 0x04u
#define BOARD_RST_WWDG 0x08u
#define BOARD_RST_SOFT 0x10u
#define BOARD_RST_BOR 0x20u
#define BOARD_RST_FAULT 0x40u
#define BOARD_RST_LPWR 0x80u

void board_clock_init(void);
/* Drives every actuator pin to its safe state before anything else runs.
 * Called before HAL_Init so a reset during start-up cannot energise a motor. */
void board_safe_defaults(void);
/* Park with all outputs off. Never returns. */
void board_fatal(void) __attribute__((noreturn));
/* Drop outputs, record the reason and reset. A repeating fault parks instead,
 * so a broken image cannot reboot the power stage forever. */
void board_panic(uint32_t reason) __attribute__((noreturn));
/* Immediate, sequence-free removal of every actuator output (fault paths). */
void board_power_cut_now(void);

bool board_pwm_init(void);
bool board_analog_init(void);
bool board_encoder_init(void);
bool board_imu_init(void);
bool board_links_init(void);

/* Permille of full scale, already limited by the caller. STBY is controlled
 * separately so "output enabled" is never implied by a non-zero command.
 * Returns false for a bad range or an unready/isolated bridge. */
bool board_motor_set(int16_t left, int16_t right);
void board_motor_off(void);
bool board_motor_enable(bool enable);
bool board_motor_enabled(void);
void board_servo_set(uint16_t pulse_us);
bool board_power_set(bool enable);
bool board_power_ready(void);
bool board_power_closed(void);
typedef struct {
    bool pwm_ready;
    bool enabled;
    int16_t left;
    int16_t right;
    uint16_t left_ccr;
    uint16_t right_ccr;
    int8_t left_dir;
    int8_t right_dir;
} BoardMotorState;
void board_motor_get_state(BoardMotorState *out);
typedef struct {
    uint8_t stage;  /* 0 off, 1 K2 only, 2 K1+K2 commanded */
    bool requested;
    bool k1_cmd;
    bool k2_cmd;
} BoardPowerState;
void board_power_get_state(BoardPowerState *out);
bool board_pwm_ready(void);
bool board_analog_ready(void);
bool board_encoder_ready(void);
bool board_estop_healthy(void);
bool board_reenable_pressed(void);

bool board_analog_battery(Reading *out);
bool board_analog_k1(Reading *out);
bool board_analog_k2(Reading *out);
typedef struct {
    bool ready;
    bool cache_ok;
    bool refresh_ok;
    bool calibrated;
    uint16_t raw_bus;
    uint16_t raw_key;
    uint16_t timeout_count;
    uint16_t overrun_count;
    uint16_t start_error_count;
    uint16_t rank_error_count;
    int32_t gain_milli;
    int32_t offset_mv;
    uint32_t last_attempt_ms;
    uint32_t last_ok_ms;
} BoardAdcDiag;
void board_analog_get_diag(BoardAdcDiag *out);
/* Two point calibration: millivolts = raw * gain_milli / 1000 + offset_mv.
 * Channel 0 = bus (PC4); channels 1/2 (K1/K2 sense) are reserved absent in
 * V3.2 C01 (PA4/PA6 are camera connector pins). Returns false for a bad
 * channel or an implausible gain. */
bool board_analog_set_cal(unsigned channel, int32_t gain_milli, int32_t offset_mv);
void board_analog_refresh(void);
bool board_analog_key(uint16_t *counts);
bool board_relay_state(unsigned relay, bool *closed);

/* Signed count difference since the previous call (hardware counter wrap is
 * handled by the cast; at a 5 ms poll the delta never approaches +-32768). */
int16_t board_encoder_delta(unsigned wheel);
/* Pure free-running 16-bit encoder difference (host-testable). */
static inline int16_t board_encoder_wrap_delta(uint16_t previous, uint16_t current)
{
    return (int16_t)(uint16_t)(current - previous);
}
uint16_t board_encoder_raw(unsigned wheel);
int32_t board_encoder_total(unsigned wheel);
void board_encoder_reset_total(void);

void board_iwdg_start(uint32_t timeout_ms);
void board_iwdg_feed(void);
bool board_iwdg_running(void);
/* Bounded exception intended for a runtime sector erase. V1.5.4 has no runtime
 * erase (PARAM_SAVE only appends; full-sector compaction happens at boot
 * before the IWDG starts), so these remain unused/dead code. If a runtime
 * erase is added, bind this and test that the hold lapses before reset. */
void board_iwdg_hold(uint32_t max_ms);
bool board_iwdg_held(void);
void board_iwdg_tick(void);

uint32_t board_reset_cause(void);
uint32_t board_boot_count(void);
/* Clears the consecutive-boot counter once the image has run healthily. */
void board_boot_mark_healthy(void);
void board_persist(uint32_t slot, uint32_t value);
uint32_t board_recall(uint32_t slot);

/* Cycle counter for real execution time measurement (DWT). */
void board_cycles_init(void);
uint32_t board_cycles(void);
uint32_t board_cycles_to_us(uint32_t cycles);

/* PC link over USART1 (PA9/PA10) through a USB-UART bridge. */

Transport board_pc_transport(void);
bool board_pc_ready(void);
Transport board_ble_transport(void);
bool board_ble_ready(void);
bool board_ble_linked(void);
bool board_ble_sta(void);

#endif
