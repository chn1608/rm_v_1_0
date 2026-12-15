#ifndef CHEN_CONFIG_BOARD_CONFIG_H
#define CHEN_CONFIG_BOARD_CONFIG_H

/* Single source of truth for pin, peripheral and scaling constants.
 *
 * Every entry carries the evidence level from docs/GPIO_MAP.md:
 *   L0  fixed on the DM-MC-Board02 PCB, must follow the vendor schematic
 *   L1  wired and confirmed by a human
 *   L2  planned, not yet wired/validated, free to re-plan
 *   L3  newly assigned or reserved
 *
 * V1.5.0 aligns this file with the V3.0 final hardware plan (§5 引脚定版表).
 * Nothing here is a measurement: ADC gains and servo limits keep their
 * "uncalibrated" tag until bench data exists.
 */

/* ---- L0: on-board LCD module (DM_TFT-V1.1, ST7789V2, 240x280) ---------- */
#define BOARD_LCD_SPI_INSTANCE 1
#define BOARD_LCD_SCK_PIN 3u          /* PB3  SPI1_SCK  */
#define BOARD_LCD_MOSI_PIN 7u         /* PD7  SPI1_MOSI */
#define BOARD_LCD_CS_PORT 'E'
#define BOARD_LCD_CS_PIN 15u          /* PE15 */
#define BOARD_LCD_DC_PORT 'D'
#define BOARD_LCD_DC_PIN 10u          /* PD10 */
#define BOARD_LCD_BLK_PORT 'B'
#define BOARD_LCD_BLK_PIN 10u         /* PB10 */
#define BOARD_LCD_RST_PORT 'B'
#define BOARD_LCD_RST_PIN 11u         /* PB11 */
#define BOARD_LCD_ROW_OFFSET 20u      /* visible glass starts at RAM row 20 */
#define BOARD_LCD_WIDTH 240u
#define BOARD_LCD_HEIGHT 280u

/* ---- L0: five-way keys on the LCD module ------------------------------ */
#define BOARD_KEY_ADC_CHANNEL 19u     /* PA5 = ADC1_INP19 */
#define BOARD_KEY_ADC_GPIO_PIN 5u     /* GPIOA */
#define BOARD_KEY_ADC_FULL_SCALE 4095u
#define BOARD_KEY_ADC_VREF_MV 3300u   /* nominal; see key_calibration below */
#define BOARD_KEY_IDLE_MV 3300u
#define BOARD_KEY_DETECT_MV 3120u

/* Raw-count windows from the official DM-MC02 KEY example (see keys.h). */
#define BOARD_KEY_WIN_CENTER_MAX 200u
#define BOARD_KEY_WIN_RIGHT_MIN 700u
#define BOARD_KEY_WIN_RIGHT_MAX 1000u
#define BOARD_KEY_WIN_LEFT_MIN 1500u
#define BOARD_KEY_WIN_LEFT_MAX 1800u
#define BOARD_KEY_WIN_UP_MIN 2200u
#define BOARD_KEY_WIN_UP_MAX 2500u
#define BOARD_KEY_WIN_DOWN_MIN 2800u
#define BOARD_KEY_WIN_DOWN_MAX 3500u

/* ---- L0: debug UART (USART1) ------------------------------------------ */
#define BOARD_DEBUG_UART 1u
#define BOARD_DEBUG_TX_PIN 9u         /* PA9  */
#define BOARD_DEBUG_RX_PIN 10u        /* PA10 */

/* ---- L2: ATK-BLE02 on UART7 ------------------------------------------- */
#define BOARD_BLE_UART 7u
#define BOARD_BLE_TX_PIN 8u           /* PE8 */
#define BOARD_BLE_RX_PIN 7u           /* PE7 */
#define BOARD_BLE_LINK_PIN 14u        /* PD14, active low when connected */
#define BOARD_BLE_STA_PIN 15u         /* PD15, polarity not confirmed: diagnostics only */

/* ---- L1: chassis motors (TB6612FNG) ----------------------------------- */
#define BOARD_MOTOR_PWM_A_PIN 0u      /* PA0  TIM5_CH1 (TIM2 kept free for the 1 ms tick) */
#define BOARD_MOTOR_PWM_B_PIN 2u      /* PA2  TIM5_CH3 */
#define BOARD_MOTOR_AIN1_PIN 13u      /* PE13 */
#define BOARD_MOTOR_AIN2_PIN 14u      /* PE14 */
#define BOARD_MOTOR_BIN1_PIN 12u      /* PC12 */
#define BOARD_MOTOR_BIN2_PIN 11u      /* PC11 */
#define BOARD_MOTOR_STBY_PIN 10u      /* PC10 (PA1 is W25Q64, forbidden) */
#define BOARD_MOTOR_PWM_PERIOD_TICKS 1000u  /* TIM5: 240 MHz / (11+1) / (999+1) = 20 kHz */

/* ---- L1: steering servo (LD-220MG) ------------------------------------ */
#define BOARD_SERVO_TIM_CHANNEL 1u    /* PE9  TIM1_CH1 */
#define BOARD_SERVO_PERIOD_US 20000u
#define BOARD_SERVO_TIMER_HZ 1000000u

/* ---- L1: power stage --------------------------------------------------- */
#define BOARD_RELAY_K1_PIN 1u         /* PE1, ULN IN1: 5V -> TB6612 VM */
#define BOARD_RELAY_K2_PIN 0u         /* PE0, ULN IN2: 16.8V -> UBEC servo */
#define BOARD_VBAT_ADC_CHANNEL 4u     /* PC4 = ADC1_INP4, board 100k/10k divider */
#define BOARD_VBAT_ADC_PIN 4u
/* V3.2 C01: PA4/PA6 exist only on the 24-pin camera connector (DCMI_HSYNC /
 * DCMI_PIXCLK). They cannot be wired to the K1/K2 downstream rails, so the
 * ADC sequence has only the bus (PC4) and the key ladder (PA5).
 * V1.5.0 configured four ranks and inferred relay state from the two floating
 * pins: 11.5 V / 6.2 V readings and a false "relay closed". */
#define BOARD_ADC_RANKS 2u            /* bus, key ladder (fixed order) */
#define BOARD_VBAT_DIVIDER_NUM 11u    /* R86 100k / R87 10k -> 11:1 */
#define BOARD_VBAT_DIVIDER_DEN 1u

/* ---- L1 safety inputs -------------------------------------------------- */
#define BOARD_ESTOP_HEALTH_PIN 2u      /* PE2, 2NC dry contact, closed = healthy */
#define BOARD_REENABLE_PIN 3u          /* PE3, NO push button, closed = pressed */
#define BOARD_REENABLE_DEBOUNCE_MS 40u /* pressed this long -> valid press */

/* Relay sequencing (V3.0 §6.6): the servo must already be at 1500 us, then
 * K2 -> 100 ms -> K1 -> STBY. Opening is always K1 -> 100 ms -> K2. */
#define BOARD_RELAY_GAP_MS 100u

/* ---- L1: encoders ------------------------------------------------------ */
#define BOARD_ENC_LEFT_TIM 3          /* TIM3_CH1/CH2 = PB4/PB5, FT pins */
#define BOARD_ENC_RIGHT_TIM 4         /* TIM4_CH1/CH2 = PB6/PB7, FT pins */
#define BOARD_ENC_LEFT_A_PIN 4u
#define BOARD_ENC_LEFT_B_PIN 5u
#define BOARD_ENC_RIGHT_A_PIN 6u
#define BOARD_ENC_RIGHT_B_PIN 7u
#define BOARD_ENCODER_LINES 13u       /* hall lines per motor revolution */
#define BOARD_ENCODER_GEAR 90u        /* 1:90 gearbox */
#define BOARD_ENCODER_COUNTS_PER_REV (BOARD_ENCODER_LINES * BOARD_ENCODER_GEAR * 4u) /* 4680 */
#define BOARD_WHEEL_DIAMETER_MM 65u   /* planned TT wheel, NOT measured: rpm only */
/* TIM3/TIM4 input filter. The encoder timers run at 240 MHz with
 * CKD=DIV4 (tDTS=16.67 ns); filter code 15 (fDTS/32, N=8) gives ~4.27 us,
 * matching the original ~4 us intent (the frozen code used filter 4, ~50 ns).
 * Hardware bench confirmation of the filter and A/B edges is still required. */
#define BOARD_ENCODER_INPUT_FILTER 15u

/* ---- motor datasheet (松甲 V1.0) --------------------------------------- */
#define BOARD_MOTOR_RATED_MV 6000
#define BOARD_MOTOR_STALL_MA 1300
#define BOARD_MOTOR_FREE_RPM 180
#define BOARD_MOTOR_SUPPLY_MV 5000    /* TB6612 VM is the 5V rail in V3.0 */

/* ---- stall guard (V3.0 §7.3, §9.1) ------------------------------------ */
/* TB6612 has no current sense, so stall protection combines two things:
 *   - high-duty time / rolling budget (protects the 5 V buck and TB6612), and
 *   - per-wheel feedback stall: commanded output above a floor, after a
 *     start/reversal grace period, with valid RPM stuck near zero.
 * Defaults stay at the frozen thresholds; do not raise them to make a motor
 * spin. Physical calibration is a bench item (V3.2 §9.1/§10.4). */
#define BOARD_STALL_PWM_PERMILLE 700
#define BOARD_STALL_MS 2000u
#define BOARD_STALL_RECOVER_MS 500u
/* Duty-cycle budget: high duty may not occupy more than this fraction of a
 * 10 s window, which is what actually protects the 4A 5V buck. */
#define BOARD_STALL_WINDOW_MS 10000u
#define BOARD_STALL_BUDGET_MS 5000u
/* Feedback-stall floor and start/reversal grace (V1.5.4). A low-duty wheel is
 * still monitored once it is actually driven; do not mistake a low PWM for a
 * healthy wheel. */
#define BOARD_STALL_FEEDBACK_MIN_PERMILLE 200u
#define BOARD_STALL_FEEDBACK_GRACE_MS 200u
#define BOARD_STALL_RPM_EPSILON 5

/* ---- L0: board indicators --------------------------------------------- */
#define BOARD_BUZZER_PIN 15u          /* PB15 */
#define BOARD_USER_KEY_PIN 15u        /* PA15, active low, 100 ms debounce */

/* ---- Scaling helpers --------------------------------------------------- */
/* Millivolts per raw count, x1000, for an 11:1 divider on a 3.3 V reference:
 * 3300 * 11 / 4095 * 1000 = 8864. This is the uncalibrated default; the two
 * point calibration writes the real value into the parameter block. */
#define BOARD_ADC_GAIN_MILLI 8864

#define BOARD_ADC_MV(raw, num, den) \
    ((int32_t)(((uint32_t)(raw) * BOARD_KEY_ADC_VREF_MV * (num)) / \
               (BOARD_KEY_ADC_FULL_SCALE * (den))))

/* Battery pack millivolts from a raw 12-bit sample, 11:1 divider. */
#define BOARD_VBAT_MV(raw) BOARD_ADC_MV((raw), BOARD_VBAT_DIVIDER_NUM, BOARD_VBAT_DIVIDER_DEN)

/* Servo travel. Defaults are the LD-220MG datasheet centre (1500 us) and the
 * mechanical end stops are deliberately narrower than the electrical range. */
#define BOARD_SERVO_MIN_US 500u
#define BOARD_SERVO_CENTER_US 1500u
#define BOARD_SERVO_MAX_US 2500u
#define BOARD_SERVO_MIN_MDEG (-90000)
#define BOARD_SERVO_CENTER_MDEG 0
#define BOARD_SERVO_MAX_MDEG 90000
#define BOARD_SERVO_SLEW_US_PER_TICK 8u   /* 8 us per 5 ms control tick */

/* ---- Limits ------------------------------------------------------------ */
#define BOARD_MOTOR_LIMIT_PERMILLE 1000
#define BOARD_MOTOR_RAMP_STEP 40          /* permille per 5 ms tick */
#define BOARD_MOTOR_REVERSAL_TICKS 20u    /* 100 ms at zero before reversing */
#define BOARD_VBAT_MIN_MV 12000           /* 4S pack: 3.0 V/cell hard floor */
#define BOARD_VBAT_MAX_MV 17400           /* 4.35 V/cell */
/* V3.0 §6.7 wants an over-voltage cut above 16.8 V. Until the 11:1 divider and
 * the 3.3 V reference have been two-point calibrated, their combined error is a
 * few percent, so a correctly charged 16.8 V pack can read 17.4 V. Tripping at
 * 16.8 V today would cut power on a full battery, so the default is 17.5 V and
 * docs/HARDWARE_TODO.md records that it must be tightened after calibration. */
#define BOARD_VBAT_OVERVOLT_MV 17500

/* ---- Local (LCD) jog --------------------------------------------------- */
/* One key press produces one short command; the 200 ms motion window stops it
 * automatically, so a stuck key can never drive the chassis continuously. */
#define BOARD_LOCAL_JOG_PERMILLE 300
#define BOARD_LOCAL_SERVO_STEP_US 20u

#endif
