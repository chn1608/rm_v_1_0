#ifndef CHEN_BSP_BOARD_H
#define CHEN_BSP_BOARD_H
#include <stdbool.h>
#include <stdint.h>
#include "board_config.h"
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
 * separately so "output enabled" is never implied by a non-zero command. */
bool board_motor_set(int16_t left, int16_t right);
void board_motor_off(void);
bool board_motor_enable(bool enable);
bool board_motor_enabled(void);
/* Host-testable pure mapping shared with board.c. Range checking stays in
 * board_motor_set(); these helpers clamp only for display/testing. */
static inline uint16_t board_motor_permille_to_ccr(int16_t permille)
{
    int32_t magnitude = permille < 0 ? -(int32_t)permille : (int32_t)permille;
    if (magnitude > 1000) magnitude = 1000;
    return (uint16_t)((uint32_t)magnitude * BOARD_MOTOR_PWM_PERIOD_TICKS / 1000u);
}

static inline int8_t board_motor_direction(int16_t permille)
{
    return (int8_t)((permille > 0) - (permille < 0));
}

static inline int16_t board_encoder_wrap_delta(uint16_t previous, uint16_t current)
{
    return (int16_t)(uint16_t)(current - previous);
}
typedef struct {
    bool pwm_ready;
    bool enabled;
    int16_t left_cmd;
    int16_t right_cmd;
    uint16_t left_ccr;
    uint16_t right_ccr;
    int8_t left_dir;
    int8_t right_dir;
} BoardMotorState;
void board_motor_get_state(BoardMotorState *out);
void board_servo_set(uint16_t pulse_us);
bool board_power_set(bool enable);
bool board_power_ready(void);
bool board_power_closed(void);
bool board_pwm_ready(void);
bool board_analog_ready(void);
bool board_encoder_ready(void);
bool board_estop_healthy(void);
bool board_reenable_pressed(void);

bool board_analog_battery(Reading *out);
bool board_analog_k1(Reading *out);
bool board_analog_k2(Reading *out);
/* Two point calibration: millivolts = raw * gain_milli / 1000 + offset_mv.
 * Channel 0 = bus (PC4), 1 = K1 (PA4), 2 = K2 (PA6). Returns false for a bad
 * channel or an implausible gain. */
bool board_analog_set_cal(unsigned channel, int32_t gain_milli, int32_t offset_mv);
void board_analog_refresh(void);
bool board_analog_key(uint16_t *counts);
bool board_relay_state(unsigned relay, bool *closed);

/* Signed count difference since the previous call (hardware counter wrap is
 * handled by the cast; at a 5 ms poll the delta never approaches +-32768). */
int16_t board_encoder_delta(unsigned wheel);
int32_t board_encoder_total(unsigned wheel);
void board_encoder_reset_total(void);

void board_iwdg_start(uint32_t timeout_ms);
void board_iwdg_feed(void);
bool board_iwdg_running(void);
/* Bounded exception for flash operations: while held, the 1 ms tick feeds the
 * watchdog so a 2 s sector erase cannot reset the MCU. The hold lapses by
 * itself, so a stuck erase still ends in a reset. */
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
