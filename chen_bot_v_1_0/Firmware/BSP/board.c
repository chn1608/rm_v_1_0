/* Board support, V1.5.0.
 *
 * Clock tree adapted from the DM-MC-Board02 reference project
 * (mc02_control Core/Src/main.c) and the V3.0 pin table.
 * Copyright (c) 2025 STMicroelectronics; see the reference component licenses.
 *
 * Layering: nothing above BSP touches a register. Every actuator has exactly
 * one entry point and a matching "cut now" path that works without the
 * scheduler, the HAL tick or a relay sequence.
 */
#include "board.h"
#include "board_config.h"
#include "features.h"
#include "profile.h"
#include "stm32h7xx_hal.h"

/* Legacy power-control pads on the MC02 PCB. They must stay low at reset. */
#define BOARD_FIXED_POWER_PINS (GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15)

/* RTC backup register slots (survive a reset, powered from the always-on U4
 * rail). Slot 7 counts consecutive panics. */
#define BKP_MAGIC_SLOT 0u
#define BKP_BOOT_SLOT 1u
#define BKP_CAUSE_SLOT 2u
#define BKP_REASON_SLOT 3u
#define BKP_PANIC_SLOT 7u
#define BKP_MAGIC 0x4348454Eu   /* "CHEN" */

static TIM_HandleTypeDef motor_pwm;
static TIM_HandleTypeDef servo_pwm;
static ADC_HandleTypeDef analog_adc;
static TIM_HandleTypeDef enc_left;
static TIM_HandleTypeDef enc_right;

static bool pwm_ready;
static bool analog_ready;
static bool encoder_ready;
static bool motor_enabled;
static bool iwdg_running;
static uint32_t reset_cause;
static uint32_t boot_count;
static int16_t motor_left_cmd;
static int16_t motor_right_cmd;
static uint16_t motor_left_ccr;
static uint16_t motor_right_ccr;
static int8_t motor_left_dir;
static int8_t motor_right_dir;
static int32_t encoder_total[2];
static uint16_t encoder_last[2];
static bool encoder_seeded[2];

static GPIO_TypeDef *port(char which)
{
    switch (which) {
    case 'A': return GPIOA;
    case 'B': return GPIOB;
    case 'C': return GPIOC;
    case 'D': return GPIOD;
    default: return GPIOE;
    }
}

static void output(char which, uint16_t pin)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = pin;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(port(which), &gpio);
    HAL_GPIO_WritePin(port(which), pin, GPIO_PIN_RESET);
}

/* ------------------------------------------------------- backup registers */

static bool backup_ready;

static void backup_init(void)
{
    /* On the STM32H7 the PWR registers are always clocked (there is no PWREN
     * bit in APB4ENR), but the RTC APB interface does need its clock before the
     * backup registers can be read or written. */
    RCC->APB4ENR |= RCC_APB4ENR_RTCAPBEN;
    (void)RCC->APB4ENR;
    HAL_PWR_EnableBkUpAccess();
    backup_ready = true;
}

void board_persist(uint32_t slot, uint32_t value)
{
    if (slot > 19u) return;
    if (!backup_ready) backup_init();
    volatile uint32_t *reg = &RTC->BKP0R + slot;
    *reg = value;
}

uint32_t board_recall(uint32_t slot)
{
    if (slot > 19u) return 0u;
    if (!backup_ready) backup_init();
    return *(&RTC->BKP0R + slot);
}

/* Relay sequencing (V3.0 §6.6): closing K2 -> 100 ms -> K1; opening the other
 * way round. Runs from the 5 ms control task, never blocks. Declared before the
 * fault paths so board_power_cut_now() can reset the sequencer state. */
static struct {
    bool requested;
    unsigned stage;          /* 0 = all off, 1 = K2 closed, 2 = K1 closed */
    uint32_t stamp;
} power_seq;

/* --------------------------------------------------------------- fatal IO */

void board_power_cut_now(void)
{
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    /* Direct register writes: no HAL, no tick, no relay sequence. K1 first so
     * the motor loses VM before the servo rail drops (V3.0 §6.6 order). */
    GPIOE->BSRR = (uint32_t)GPIO_PIN_1 << 16u;
    GPIOE->BSRR = (uint32_t)GPIO_PIN_0 << 16u;
    GPIOC->BSRR = (uint32_t)GPIO_PIN_10 << 16u;
    GPIOC->BSRR = (uint32_t)(GPIO_PIN_11 | GPIO_PIN_12) << 16u;
    GPIOE->BSRR = (uint32_t)(GPIO_PIN_13 | GPIO_PIN_14) << 16u;
    if (motor_pwm.Instance == TIM5) {
        motor_pwm.Instance->CCR1 = 0u;
        motor_pwm.Instance->CCR3 = 0u;
    }
    motor_left_cmd = 0;
    motor_right_cmd = 0;
    motor_left_ccr = 0u;
    motor_right_ccr = 0u;
    motor_left_dir = 0;
    motor_right_dir = 0;
    motor_enabled = false;
    power_seq.requested = false;
    power_seq.stage = 0u;
    power_seq.stamp = 0u;
    if (!primask) __enable_irq();
}

void board_safe_defaults(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();

    HAL_GPIO_WritePin(GPIOC, BOARD_FIXED_POWER_PINS, GPIO_PIN_RESET);

    /* Motor bridge: directions low (coast), STBY low (disabled). PC10/PC11/PC12
     * replace the old PD8/PD9/PA1 pins; PA1/PB0/PA3 are W25Q64 and forbidden. */
    output('E', GPIO_PIN_13 | GPIO_PIN_14);
    output('C', GPIO_PIN_11 | GPIO_PIN_12);
    output('C', GPIO_PIN_10);

    /* Relays off (active high through ULN2003A). */
    output('E', GPIO_PIN_0 | GPIO_PIN_1);
}

void board_fatal(void)
{
    __disable_irq();
    board_power_cut_now();
    for (;;) { __WFI(); }
}

/* Explicit post-panic park, not a normal operating state. Outputs are off and
 * no scheduler task runs. The watchdog is fed here only so a repeated panic
 * cannot reboot the power stage forever; SWD remains the recovery path and the
 * operator must power-cycle/reflash deliberately. This does not hide a task
 * deadlock during normal operation (the normal feed is gated by task health).
 */
static void board_panic_park(void) __attribute__((noreturn));
static void board_panic_park(void)
{
    __disable_irq();
    board_power_cut_now();
    __enable_irq();
    for (;;) {
        board_iwdg_feed();
        __WFI();
    }
}

void board_panic(uint32_t reason)
{
    __disable_irq();
    board_power_cut_now();
    const uint32_t panics = board_recall(BKP_PANIC_SLOT) + 1u;
    board_persist(BKP_PANIC_SLOT, panics);
    board_persist(BKP_REASON_SLOT, reason);
    if (panics > 3u) {
        /* More than three consecutive failures: stop the reboot loop and park
         * safely with SWD available. IWDG feeding here is limited to this
         * deliberate park state; normal watchdog supervision is unchanged. */
        board_panic_park();
    }
    NVIC_SystemReset();
    for (;;) { __WFI(); }
}

void board_clock_init(void)
{
    if (HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY) != HAL_OK) board_fatal();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE0);
    const uint32_t start = HAL_GetTick();
    while (!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {
        if (HAL_GetTick() - start >= 100u) board_fatal();
    }

    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = 2;
    osc.PLL.PLLN = 40;
    osc.PLL.PLLP = 1;     /* 480 MHz VCO / 1 -> 480 MHz SYSCLK */
    osc.PLL.PLLQ = 6;     /* 80 MHz for SPI and friends */
    osc.PLL.PLLR = 2;
    osc.PLL.PLLRGE = RCC_PLL1VCIRANGE_3;
    osc.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) board_fatal();

    RCC_ClkInitTypeDef clock = {0};
    clock.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                      RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2 |
                      RCC_CLOCKTYPE_D3PCLK1 | RCC_CLOCKTYPE_D1PCLK1;
    clock.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clock.SYSCLKDivider = RCC_SYSCLK_DIV1;
    clock.AHBCLKDivider = RCC_HCLK_DIV2;
    clock.APB3CLKDivider = RCC_APB3_DIV2;
    clock.APB1CLKDivider = RCC_APB1_DIV2;
    clock.APB2CLKDivider = RCC_APB2_DIV2;
    clock.APB4CLKDivider = RCC_APB4_DIV2;
    if (HAL_RCC_ClockConfig(&clock, FLASH_LATENCY_3) != HAL_OK) board_fatal();

    backup_init();
    reset_cause = 0u;
    if (__HAL_RCC_GET_FLAG(RCC_FLAG_PORRST)) reset_cause |= BOARD_RST_POWER;
    if (__HAL_RCC_GET_FLAG(RCC_FLAG_PINRST)) reset_cause |= BOARD_RST_PIN;
    if (__HAL_RCC_GET_FLAG(RCC_FLAG_SFTRST)) reset_cause |= BOARD_RST_SOFT;
    if (__HAL_RCC_GET_FLAG(RCC_FLAG_IWDG1RST)) reset_cause |= BOARD_RST_IWDG;
    if (__HAL_RCC_GET_FLAG(RCC_FLAG_WWDG1RST)) reset_cause |= BOARD_RST_WWDG;
    if (__HAL_RCC_GET_FLAG(RCC_FLAG_BORRST)) reset_cause |= BOARD_RST_BOR;
    if (__HAL_RCC_GET_FLAG(RCC_FLAG_LPWR1RST) || __HAL_RCC_GET_FLAG(RCC_FLAG_LPWR2RST))
        reset_cause |= BOARD_RST_LPWR;
    /* A software reset we asked for ourselves is reported as a fault, not as
     * an unexplained soft reset. */
    if ((reset_cause & BOARD_RST_SOFT) != 0u && board_recall(BKP_REASON_SLOT) != 0u) {
        reset_cause |= BOARD_RST_FAULT;
    }
    __HAL_RCC_CLEAR_RESET_FLAGS();

    if (board_recall(BKP_MAGIC_SLOT) != BKP_MAGIC) {
        board_persist(BKP_MAGIC_SLOT, BKP_MAGIC);
        board_persist(BKP_BOOT_SLOT, 0u);
        board_persist(BKP_PANIC_SLOT, 0u);
    }
    boot_count = board_recall(BKP_BOOT_SLOT) + 1u;
    board_persist(BKP_BOOT_SLOT, boot_count);
    board_persist(BKP_CAUSE_SLOT, reset_cause);
    board_persist(BKP_REASON_SLOT, 0u);
}

uint32_t board_reset_cause(void) { return reset_cause; }
uint32_t board_boot_count(void) { return boot_count; }

void board_boot_mark_healthy(void)
{
    board_persist(BKP_BOOT_SLOT, 0u);
    board_persist(BKP_PANIC_SLOT, 0u);
    boot_count = 0u;
}

/* ---------------------------------------------------------- cycle counter */

void board_cycles_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0u;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t board_cycles(void)
{
    return DWT->CYCCNT;
}

uint32_t board_cycles_to_us(uint32_t cycles)
{
    const uint32_t hz = SystemCoreClock / 1000000u;
    return hz == 0u ? 0u : cycles / hz;
}

/* ------------------------------------------------------------------- motor */

void board_motor_off(void)
{
    /* Disable the bridge first, then remove the command so a fault/stop cannot
     * leave STBY high while a stale CCR or direction is still being updated. */
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_10, GPIO_PIN_RESET);
    if (motor_pwm.Instance == TIM5) {
        motor_pwm.Instance->CCR1 = 0u;
        motor_pwm.Instance->CCR3 = 0u;
    }
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_13 | GPIO_PIN_14, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_11 | GPIO_PIN_12, GPIO_PIN_RESET);
    motor_enabled = false;
    motor_left_cmd = 0;
    motor_right_cmd = 0;
    motor_left_ccr = 0u;
    motor_right_ccr = 0u;
    motor_left_dir = 0;
    motor_right_dir = 0;
}

bool board_motor_enable(bool enable)
{
    if (!CHEN_REAL_OUTPUTS || !pwm_ready) {
        motor_enabled = false;
        return false;
    }
    if (!enable) {
        board_motor_off();
        return true;
    }
    motor_enabled = enable;
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_10, GPIO_PIN_SET);
    return true;
}

bool board_motor_enabled(void) { return motor_enabled; }

#if CHEN_REAL_OUTPUTS
static void motor_pin_af(uint16_t pin)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = pin;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF2_TIM5;
    HAL_GPIO_Init(GPIOA, &gpio);
}

static void safety_inputs_init(void);
#endif

bool board_pwm_init(void)
{
    /* Defensive compile-time isolation: SIM must never start the real output
     * timers. main() also skips this call for SIM; both layers agree. */
#if !CHEN_REAL_OUTPUTS
    pwm_ready = false;
    return false;
#else
    __HAL_RCC_TIM5_CLK_ENABLE();
    __HAL_RCC_TIM1_CLK_ENABLE();

    motor_pin_af(GPIO_PIN_0);   /* TIM5_CH1 */
    motor_pin_af(GPIO_PIN_2);   /* TIM5_CH3 */

    /* 240 MHz timer clock: /12 = 20 MHz, /1000 = 20 kHz. */
    motor_pwm.Instance = TIM5;
    motor_pwm.Init.Prescaler = 11u;
    motor_pwm.Init.CounterMode = TIM_COUNTERMODE_UP;
    motor_pwm.Init.Period = 999u;
    motor_pwm.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    motor_pwm.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_PWM_Init(&motor_pwm) != HAL_OK) return false;

    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode = TIM_OCMODE_PWM1;
    oc.Pulse = 0u;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    if (HAL_TIM_PWM_ConfigChannel(&motor_pwm, &oc, TIM_CHANNEL_1) != HAL_OK) return false;
    if (HAL_TIM_PWM_ConfigChannel(&motor_pwm, &oc, TIM_CHANNEL_3) != HAL_OK) return false;
    safety_inputs_init();
    if (HAL_TIM_PWM_Start(&motor_pwm, TIM_CHANNEL_1) != HAL_OK) return false;
    if (HAL_TIM_PWM_Start(&motor_pwm, TIM_CHANNEL_3) != HAL_OK) return false;
    /* This HAL revision has no OCPreload field; enable compare preload bits so
     * CCR updates take effect on the next timer update instead of mid-period. */
    motor_pwm.Instance->CCMR1 |= TIM_CCMR1_OC1PE;
    motor_pwm.Instance->CCMR2 |= TIM_CCMR2_OC3PE;

    /* Servo: PE9 TIM1_CH1, 1 MHz tick, 20 ms period. The HAL time base lives on
     * TIM6 (BSP/timebase.c) so TIM1 is free. */
    GPIO_InitTypeDef servo_pin = {0};
    servo_pin.Pin = GPIO_PIN_9;
    servo_pin.Mode = GPIO_MODE_AF_PP;
    servo_pin.Pull = GPIO_NOPULL;
    servo_pin.Speed = GPIO_SPEED_FREQ_HIGH;
    servo_pin.Alternate = GPIO_AF1_TIM1;
    HAL_GPIO_Init(GPIOE, &servo_pin);

    servo_pwm.Instance = TIM1;
    servo_pwm.Init.Prescaler = 239u;
    servo_pwm.Init.CounterMode = TIM_COUNTERMODE_UP;
    servo_pwm.Init.Period = BOARD_SERVO_PERIOD_US - 1u;
    servo_pwm.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    servo_pwm.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_PWM_Init(&servo_pwm) != HAL_OK) return false;
    TIM_OC_InitTypeDef soc = {0};
    soc.OCMode = TIM_OCMODE_PWM1;
    soc.Pulse = BOARD_SERVO_CENTER_US;
    soc.OCPolarity = TIM_OCPOLARITY_HIGH;
    if (HAL_TIM_PWM_ConfigChannel(&servo_pwm, &soc, TIM_CHANNEL_1) != HAL_OK) return false;
    pwm_ready = HAL_TIM_PWM_Start(&servo_pwm, TIM_CHANNEL_1) == HAL_OK;
    return pwm_ready;
#endif
}

bool board_pwm_ready(void) { return pwm_ready; }

bool board_analog_ready(void) { return analog_ready; }

bool board_encoder_ready(void) { return encoder_ready; }

bool board_motor_set(int16_t left, int16_t right)
{
#if !CHEN_REAL_OUTPUTS
    (void)left;
    (void)right;
    return false;
#else
    if (!pwm_ready) return false;
    if (left < -1000 || left > 1000 || right < -1000 || right > 1000) return false;
    /* Direction pins follow the sign, PWM the magnitude. A zero command leaves
     * both direction pins low, which is coast, not brake. STBY is owned by
     * board_motor_enable() so a command alone can never energise the bridge. */
    const uint16_t left_mag = (uint16_t)(left < 0 ? -left : left);
    const uint16_t right_mag = (uint16_t)(right < 0 ? -right : right);
    const int8_t new_left_dir = (int8_t)((left > 0) - (left < 0));
    const int8_t new_right_dir = (int8_t)((right > 0) - (right < 0));
    const bool left_flip = motor_enabled && motor_left_dir != 0 &&
                           new_left_dir != 0 && new_left_dir != motor_left_dir;
    const bool right_flip = motor_enabled && motor_right_dir != 0 &&
                            new_right_dir != 0 && new_right_dir != motor_right_dir;
    if (left_flip || right_flip) {
        /* Direct-caller defence: disable STBY and clear CCR/update before
         * changing direction. The normal chassis path already ramps through
         * zero for reversal_ticks. */
        board_motor_off();
        motor_pwm.Instance->EGR = TIM_EGR_UG;
    }

    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_13, left > 0 ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_14, left < 0 ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_12, right > 0 ? GPIO_PIN_SET : GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOC, GPIO_PIN_11, right < 0 ? GPIO_PIN_SET : GPIO_PIN_RESET);

    motor_left_ccr = (uint16_t)((uint32_t)left_mag * BOARD_MOTOR_PWM_PERIOD_TICKS / 1000u);
    motor_right_ccr = (uint16_t)((uint32_t)right_mag * BOARD_MOTOR_PWM_PERIOD_TICKS / 1000u);
    motor_pwm.Instance->CCR1 = motor_left_ccr;
    motor_pwm.Instance->CCR3 = motor_right_ccr;
    motor_left_cmd = left;
    motor_right_cmd = right;
    motor_left_dir = new_left_dir;
    motor_right_dir = new_right_dir;
    return true;
#endif
}

void board_servo_set(uint16_t pulse_us)
{
#if !CHEN_REAL_OUTPUTS
    (void)pulse_us;
    return;
#else
    if (!pwm_ready) return;
    if (pulse_us < BOARD_SERVO_MIN_US) pulse_us = BOARD_SERVO_MIN_US;
    if (pulse_us > BOARD_SERVO_MAX_US) pulse_us = BOARD_SERVO_MAX_US;
    servo_pwm.Instance->CCR1 = pulse_us;
#endif
}

void board_motor_get_state(BoardMotorState *out)
{
    if (out == NULL) return;
    out->pwm_ready = pwm_ready;
    out->enabled = motor_enabled;
    out->left = motor_left_cmd;
    out->right = motor_right_cmd;
    out->left_ccr = motor_left_ccr;
    out->right_ccr = motor_right_ccr;
    out->left_dir = motor_left_dir;
    out->right_dir = motor_right_dir;
}

/* ------------------------------------------------------------------- power */

bool board_power_ready(void)
{
    return power_seq.stage == 2u;
}

bool board_power_closed(void)
{
    return power_seq.stage != 0u;
}

void board_power_get_state(BoardPowerState *out)
{
    if (out == NULL) return;
    out->stage = (uint8_t)power_seq.stage;
    out->requested = power_seq.requested;
    out->k2_cmd = power_seq.stage >= 1u;
    out->k1_cmd = power_seq.stage >= 2u;
}

bool board_power_set(bool enable)
{
    if (!CHEN_REAL_OUTPUTS && enable) return false;   /* rejected, not a fault */

    if (!enable) {
        if (power_seq.stage == 2u) {
            HAL_GPIO_WritePin(GPIOE, GPIO_PIN_1, GPIO_PIN_RESET);   /* K1 off first */
            power_seq.stage = 1u;
            power_seq.stamp = HAL_GetTick();
        } else if (power_seq.stage == 1u &&
                   HAL_GetTick() - power_seq.stamp >= BOARD_RELAY_GAP_MS) {
            HAL_GPIO_WritePin(GPIOE, GPIO_PIN_0, GPIO_PIN_RESET);   /* then K2 */
            power_seq.stage = 0u;
        }
        power_seq.requested = false;
        return true;                     /* request accepted; OFF is the safe end */
    }

    power_seq.requested = true;
    if (power_seq.stage == 0u) {
        HAL_GPIO_WritePin(GPIOE, GPIO_PIN_0, GPIO_PIN_SET);         /* K2 first */
        power_seq.stage = 1u;
        power_seq.stamp = HAL_GetTick();
    } else if (power_seq.stage == 1u &&
               HAL_GetTick() - power_seq.stamp >= BOARD_RELAY_GAP_MS) {
        HAL_GPIO_WritePin(GPIOE, GPIO_PIN_1, GPIO_PIN_SET);         /* then K1 */
        power_seq.stage = 2u;
    }
    return true;                         /* accepted; poll board_power_ready() */
}

bool board_estop_healthy(void)
{
    /* 2NC dry contact to GND with an internal pull-up: closed reads low. */
    return HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_2) == GPIO_PIN_RESET;
}

bool board_reenable_pressed(void)
{
    return HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_3) == GPIO_PIN_RESET;
}

#if CHEN_REAL_OUTPUTS
static void safety_inputs_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    /* board_config stores bare pin numbers; HAL wants a bit mask. Building the
     * mask with "|" on the numbers selected PE0/PE1 (the relays) instead. */
    gpio.Pin = (uint32_t)(1u << BOARD_ESTOP_HEALTH_PIN) |
               (uint32_t)(1u << BOARD_REENABLE_PIN);
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOE, &gpio);
}
#endif

bool board_relay_state(unsigned relay, bool *closed)
{
    /* No auxiliary contacts and no sense channels (V3.2 C01): the relay state
     * cannot be observed. In V1.5.0 this function inferred "closed" from two
     * floating pins; it now reports unavailable and leaves closed false. */
    (void)relay;
    if (closed != NULL) *closed = false;
    return false;
}

/* ----------------------------------------------------------------- encoders */

static void encoder_pin(uint16_t pin, uint32_t alternate)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = pin;
    gpio.Mode = GPIO_MODE_AF_PP;
    /* The hall outputs idle high through their 5V pull-ups; the internal
     * pull-up keeps the input defined when a motor is unplugged. PB4..PB7 are
     * 5V tolerant (FT) pins, which is why V3.0 put the encoders there. */
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = alternate;
    HAL_GPIO_Init(GPIOB, &gpio);
}

static bool encoder_start(TIM_HandleTypeDef *timer, TIM_TypeDef *instance, bool left)
{
    __HAL_RCC_TIM3_CLK_ENABLE();
    __HAL_RCC_TIM4_CLK_ENABLE();

    timer->Instance = instance;
    timer->Init.Prescaler = 0u;
    timer->Init.CounterMode = TIM_COUNTERMODE_UP;
    timer->Init.Period = 0xFFFFu;
    /* tDTS = 4 * tCK_INT = 16.67 ns; ICxF=15 samples at fDTS/32 (1.875 MHz),
     * N=8 -> ~4.27 us. The frozen configuration used ICxF=4 (~50 ns at
     * 240 MHz) while its comment claimed ~4 us. Bench confirmation required. */
    timer->Init.ClockDivision = TIM_CLOCKDIVISION_DIV4;
    timer->Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    timer->Init.RepetitionCounter = 0u;

    TIM_Encoder_InitTypeDef enc = {0};
    enc.EncoderMode = TIM_ENCODERMODE_TI12;
    enc.IC1Polarity = TIM_ICPOLARITY_RISING;
    enc.IC1Selection = TIM_ICSELECTION_DIRECTTI;
    enc.IC1Prescaler = TIM_ICPSC_DIV1;
    enc.IC1Filter = BOARD_ENCODER_INPUT_FILTER;
    enc.IC2Polarity = TIM_ICPOLARITY_RISING;
    enc.IC2Selection = TIM_ICSELECTION_DIRECTTI;
    enc.IC2Prescaler = TIM_ICPSC_DIV1;
    enc.IC2Filter = BOARD_ENCODER_INPUT_FILTER;

    if (HAL_TIM_Encoder_Init(timer, &enc) != HAL_OK) return false;
    (void)left;
    if (HAL_TIM_Encoder_Start(timer, TIM_CHANNEL_ALL) != HAL_OK) return false;
    timer->Instance->CNT = 0u;
    return true;
}

bool board_encoder_init(void)
{
#if CHEN_FEATURE_ENCODER
    __HAL_RCC_GPIOB_CLK_ENABLE();
    encoder_pin(GPIO_PIN_4, GPIO_AF2_TIM3);   /* E1A, NJTRST released (SWD only) */
    encoder_pin(GPIO_PIN_5, GPIO_AF2_TIM3);   /* E1B */
    encoder_pin(GPIO_PIN_6, GPIO_AF2_TIM4);   /* E2A */
    encoder_pin(GPIO_PIN_7, GPIO_AF2_TIM4);   /* E2B */

    const bool left = encoder_start(&enc_left, TIM3, true);
    const bool right = encoder_start(&enc_right, TIM4, false);
    encoder_ready = left && right;
    encoder_total[0] = 0;
    encoder_total[1] = 0;
    encoder_seeded[0] = false;
    encoder_seeded[1] = false;
    return encoder_ready;
#else
    encoder_ready = false;
    return false;
#endif
}

int16_t board_encoder_delta(unsigned wheel)
{
    if (!encoder_ready || wheel > 1u) return 0;
    TIM_TypeDef *instance = wheel == 0u ? TIM3 : TIM4;
    const uint16_t now = (uint16_t)instance->CNT;
    if (!encoder_seeded[wheel]) {
        encoder_seeded[wheel] = true;
        encoder_last[wheel] = now;
        return 0;
    }
    /* Free-running 16-bit counter difference: no read-then-clear race and the
     * signed cast handles wraparound. At a 5 ms poll the delta is far below
     * +-32768 counts even at maximum speed. */
    const int16_t delta = board_encoder_wrap_delta(encoder_last[wheel], now);
    encoder_last[wheel] = now;
    encoder_total[wheel] += delta;
    return delta;
}

uint16_t board_encoder_raw(unsigned wheel)
{
    if (!encoder_ready || wheel > 1u) return 0u;
    return (uint16_t)(wheel == 0u ? TIM3->CNT : TIM4->CNT);
}

int32_t board_encoder_total(unsigned wheel)
{
    return wheel > 1u ? 0 : encoder_total[wheel];
}

void board_encoder_reset_total(void)
{
    encoder_total[0] = 0;
    encoder_total[1] = 0;
    for (unsigned wheel = 0u; wheel < 2u; ++wheel) {
        encoder_last[wheel] = board_encoder_raw(wheel);
        encoder_seeded[wheel] = true;
    }
}

/* ------------------------------------------------------------------- analog */

bool board_analog_init(void)
{
#if CHEN_FEATURE_BATTERY_ADC
    __HAL_RCC_ADC12_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    RCC_PeriphCLKInitTypeDef clock = {0};
    clock.PeriphClockSelection = RCC_PERIPHCLK_ADC;
    clock.PLL2.PLL2M = 2u;
    clock.PLL2.PLL2N = 16u;
    clock.PLL2.PLL2P = 2u;
    clock.PLL2.PLL2Q = 2u;
    clock.PLL2.PLL2R = 2u;
    clock.PLL2.PLL2RGE = RCC_PLL2VCIRANGE_3;
    clock.PLL2.PLL2VCOSEL = RCC_PLL2VCOWIDE;
    clock.AdcClockSelection = RCC_ADCCLKSOURCE_PLL2;
    if (HAL_RCCEx_PeriphCLKConfig(&clock) != HAL_OK) return false;

    GPIO_InitTypeDef pin = {0};
    pin.Mode = GPIO_MODE_ANALOG;
    pin.Pull = GPIO_NOPULL;
    /* V3.2 C01: PA4/PA6 are on the camera connector only; PC4 bus + PA5 key. */
    pin.Pin = GPIO_PIN_5;                             /* PA5 key ladder */
    HAL_GPIO_Init(GPIOA, &pin);
    pin.Pin = GPIO_PIN_4;                             /* PC4 bus */
    HAL_GPIO_Init(GPIOC, &pin);

    analog_adc.Instance = ADC1;
    analog_adc.Init.ClockPrescaler = ADC_CLOCK_ASYNC_DIV8;
    analog_adc.Init.Resolution = ADC_RESOLUTION_12B;
    /* Fixed rank sequence programmed once at init. The channel must not be
     * switched at run time: re-configuring a rank while the converter is
     * enabled left the ADC converting the previous channel.
     * Rank order: bus, key ladder (V1.5.1 has two ranks). */
    analog_adc.Init.ScanConvMode = ADC_SCAN_ENABLE;
    analog_adc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    analog_adc.Init.NbrOfConversion = BOARD_ADC_RANKS;
    analog_adc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    analog_adc.Init.ConversionDataManagement = ADC_CONVERSIONDATA_DR;
    analog_adc.Init.Overrun = ADC_OVR_DATA_PRESERVED;
    if (HAL_ADC_Init(&analog_adc) != HAL_OK) return false;

    ADC_ChannelConfTypeDef ch = {0};
    ch.SamplingTime = ADC_SAMPLETIME_32CYCLES_5;
    ch.SingleDiff = ADC_SINGLE_ENDED;
    ch.OffsetNumber = ADC_OFFSET_NONE;
    /* HAL passes Channel straight to LL, which decodes bits 26..30. A plain
     * decimal (4/3/19) decodes to channel 0, so every rank silently converted
     * the same floating pin. */
    ch.Channel = __LL_ADC_DECIMAL_NB_TO_CHANNEL(BOARD_VBAT_ADC_CHANNEL);
    ch.Rank = ADC_REGULAR_RANK_1;
    if (HAL_ADC_ConfigChannel(&analog_adc, &ch) != HAL_OK) return false;
    ch.Channel = __LL_ADC_DECIMAL_NB_TO_CHANNEL(BOARD_KEY_ADC_CHANNEL);
    ch.Rank = ADC_REGULAR_RANK_2;
    if (HAL_ADC_ConfigChannel(&analog_adc, &ch) != HAL_OK) return false;

    analog_ready = HAL_ADCEx_Calibration_Start(&analog_adc, ADC_CALIB_OFFSET,
                                                ADC_SINGLE_ENDED) == HAL_OK;
    return analog_ready;
#else
    analog_ready = false;
    return false;
#endif
}

/* One scan of the fixed rank sequence; results cached so the getters share one
 * conversion set per control tick. */
static uint16_t analog_cache[BOARD_ADC_RANKS];
static bool analog_cache_ok;
static bool adc_refresh_ok;
static uint16_t adc_raw_bus;
static uint16_t adc_raw_key;
static uint16_t adc_timeout_count;
static uint16_t adc_overrun_count;
static uint16_t adc_start_error_count;
static uint16_t adc_rank_error_count;
static uint32_t adc_last_attempt_ms;
static uint32_t adc_last_ok_ms;

static void adc_count_inc(uint16_t *counter)
{
    if (*counter < 0xFFFFu) ++(*counter);
}

void board_analog_refresh(void)
{
    if (!analog_ready) {
        analog_cache_ok = false;
        adc_refresh_ok = false;
        return;
    }
    adc_last_attempt_ms = HAL_GetTick();
    analog_cache_ok = false;
    adc_refresh_ok = false;
    /* Clear EOC/EOS/OVR from the previous scan; an OVR means rank data cannot
     * be trusted even with OVR_DATA_PRESERVED. */
    __HAL_ADC_CLEAR_FLAG(&analog_adc, ADC_FLAG_OVR | ADC_FLAG_EOC | ADC_FLAG_EOS);
    HAL_StatusTypeDef started = HAL_ADC_Start(&analog_adc);
    if (started == HAL_BUSY) {          /* recover a stale transaction */
        (void)HAL_ADC_Stop(&analog_adc);
        started = HAL_ADC_Start(&analog_adc);
    }
    if (started != HAL_OK) {
        adc_count_inc(&adc_start_error_count);
        return;
    }

    bool ok = true;
    for (unsigned i = 0; i < BOARD_ADC_RANKS; ++i) {
        if (HAL_ADC_PollForConversion(&analog_adc, 1u) != HAL_OK) {
            adc_count_inc(&adc_timeout_count);
            ok = false;
            break;
        }
        if (__HAL_ADC_GET_FLAG(&analog_adc, ADC_FLAG_OVR)) {
            adc_count_inc(&adc_overrun_count);
            ok = false;
            break;
        }
        const uint16_t raw = (uint16_t)HAL_ADC_GetValue(&analog_adc);
        analog_cache[i] = raw;
        if (i == 0u) adc_raw_bus = raw;
        else adc_raw_key = raw;
    }
    if (ok && !__HAL_ADC_GET_FLAG(&analog_adc, ADC_FLAG_EOS)) {
        /* Both ranks were read, but the sequence did not terminate cleanly. */
        adc_count_inc(&adc_rank_error_count);
        ok = false;
    }
    if (__HAL_ADC_GET_FLAG(&analog_adc, ADC_FLAG_OVR)) {
        adc_count_inc(&adc_overrun_count);
        ok = false;
    }
    (void)HAL_ADC_Stop(&analog_adc);
    __HAL_ADC_CLEAR_FLAG(&analog_adc, ADC_FLAG_OVR | ADC_FLAG_EOC | ADC_FLAG_EOS);
    if (ok) {
        analog_cache_ok = true;
        adc_refresh_ok = true;
        adc_last_ok_ms = adc_last_attempt_ms;
    }
}

bool board_analog_key(uint16_t *raw_counts)
{
    if (raw_counts == NULL || !analog_cache_ok) return false;
    *raw_counts = analog_cache[1];   /* raw 12-bit counts, official thresholds */
    return true;
}

/* Per channel calibration: millivolts = raw * gain_milli / 1000 + offset_mv.
 * V1.5.1 has one calibrated channel: the PC4 bus. The K1/K2 channels that
 * V1.5.0 calibrated via PA4/PA6 do not exist (V3.2 C01). */
typedef struct {
    int32_t gain_milli;
    int32_t offset_mv;
    int32_t nominal_gain;
    bool calibrated;
} AnalogCal;

static AnalogCal analog_cal[1] = {
    {BOARD_ADC_GAIN_MILLI, 0, BOARD_ADC_GAIN_MILLI, false},
};

static bool analog_reading(unsigned rank, Reading *out)
{
    if (out == NULL) return false;
    if (!analog_cache_ok) {
        *out = (Reading){0, HAL_GetTick(), DATA_INVALID, false};
        return false;
    }
    const int32_t mv =
        (int32_t)(((int32_t)analog_cache[rank] * analog_cal[rank].gain_milli) / 1000) +
        analog_cal[rank].offset_mv;
    *out = (Reading){mv, HAL_GetTick(),
                     analog_cal[rank].calibrated ? DATA_MEASURED : DATA_UNCALIBRATED,
                     true};
    return true;
}

bool board_analog_set_cal(unsigned channel, int32_t gain_milli, int32_t offset_mv)
{
    if (channel > 0u) return false;
    if (gain_milli < 1000 || gain_milli > 30000) return false;
    if (offset_mv < -5000 || offset_mv > 5000) return false;
    analog_cal[channel].gain_milli = gain_milli;
    analog_cal[channel].offset_mv = offset_mv;
    /* A value that moved away from the divider default is a calibration the
     * operator performed; keep reporting it as measured from then on. */
    analog_cal[channel].calibrated =
        gain_milli != analog_cal[channel].nominal_gain ||
        offset_mv != 0;
    return true;
}

bool board_analog_battery(Reading *out)
{
    if (!CHEN_FEATURE_BATTERY_ADC) {
        if (out != NULL) *out = (Reading){0, HAL_GetTick(), DATA_ABSENT, false};
        return false;
    }
    return analog_reading(0u, out);
}

void board_analog_get_diag(BoardAdcDiag *out)
{
    if (out == NULL) return;
    out->ready = analog_ready;
    out->cache_ok = analog_cache_ok;
    out->refresh_ok = adc_refresh_ok;
    out->calibrated = analog_cal[0].calibrated;
    out->raw_bus = adc_raw_bus;
    out->raw_key = adc_raw_key;
    out->timeout_count = adc_timeout_count;
    out->overrun_count = adc_overrun_count;
    out->start_error_count = adc_start_error_count;
    out->rank_error_count = adc_rank_error_count;
    out->gain_milli = analog_cal[0].gain_milli;
    out->offset_mv = analog_cal[0].offset_mv;
    out->last_attempt_ms = adc_last_attempt_ms;
    out->last_ok_ms = adc_last_ok_ms;
}

bool board_analog_k1(Reading *out)
{
    /* V3.2 C01: no K1 sense channel exists. Always absent, never a value. */
    if (out != NULL) *out = (Reading){0, HAL_GetTick(), DATA_ABSENT, false};
    return false;
}

bool board_analog_k2(Reading *out)
{
    /* V3.2 C01: no K2 sense channel exists. Always absent, never a value. */
    if (out != NULL) *out = (Reading){0, HAL_GetTick(), DATA_ABSENT, false};
    return false;
}

/* ---------------------------------------------------------------- watchdog */

void board_iwdg_start(uint32_t timeout_ms)
{
    if (timeout_ms == 0u) timeout_ms = 1u;
    if (timeout_ms > 4095u) timeout_ms = 4095u;

    /* The IWDG runs from the LSI. On the H7 the oscillator is not started for
     * us, so enable it and wait for the ready flag with a bounded loop. */
    RCC->CSR |= RCC_CSR_LSION;
    uint32_t guard = 100000u;
    while ((RCC->CSR & RCC_CSR_LSIRDY) == 0u) {
        if (--guard == 0u) { iwdg_running = false; return; }
    }

    /* LSI ~32 kHz, /32 prescaler -> 1 kHz -> 1 ms per reload tick. */
    IWDG1->KR = 0x5555u;         /* unlock PR/RLR */
    IWDG1->PR = 3u;              /* /32 */
    IWDG1->RLR = timeout_ms;
    guard = 100000u;
    while ((IWDG1->SR & (IWDG_SR_PVU | IWDG_SR_RVU)) != 0u) {
        if (--guard == 0u) break;    /* the counter still starts below */
    }
    IWDG1->KR = 0xAAAAu;         /* load the counter */
    IWDG1->KR = 0xCCCCu;         /* start; cannot be stopped from software */
    iwdg_running = true;
}

void board_iwdg_feed(void)
{
    if (iwdg_running) IWDG1->KR = 0xAAAAu;
}

bool board_iwdg_running(void) { return iwdg_running; }

static uint32_t iwdg_hold_start;
static uint32_t iwdg_hold_max;

void board_iwdg_hold(uint32_t max_ms)
{
    if (max_ms == 0u) {
        iwdg_hold_max = 0u;
        return;
    }
    iwdg_hold_start = HAL_GetTick();
    iwdg_hold_max = max_ms;
}

bool board_iwdg_held(void)
{
    if (iwdg_hold_max == 0u) return false;
    if (HAL_GetTick() - iwdg_hold_start >= iwdg_hold_max) {
        iwdg_hold_max = 0u;    /* expired: stop feeding and let the IWDG fire */
        return false;
    }
    return true;
}

void board_iwdg_tick(void)
{
    if (board_iwdg_held()) board_iwdg_feed();
}
