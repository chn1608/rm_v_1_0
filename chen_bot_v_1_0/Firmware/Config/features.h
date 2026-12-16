#ifndef CHEN_CONFIG_FEATURES_H
#define CHEN_CONFIG_FEATURES_H

/* CHEN_PROFILE decides whether real output is compiled in, so it must be known
 * here. Including profile.h from this header removes the old trap where
 * features.h was included before profile.h, CHEN_PROFILE looked undefined and
 * every translation unit silently compiled the SIM branch (CHEN_REAL_OUTPUTS 0)
 * - which made safety_arm() refuse every request even in the RUN build. */
#include "profile.h"

/* Hardware feature switches, V1.5.2.
 *
 * V1.5.0 unlocks every function whose hardware is confirmed in the V3.0 final
 * hardware plan. A feature is now about *capability*, not about permission:
 *
 *   - compiled in  -> the driver and the control path exist and run
 *   - fitted       -> the wiring/part is physically present (V3.0)
 *   - safe to run  -> the safety state machine allows output right now
 *   - authorised   -> the operator armed the machine (re-enable + ARM)
 *
 * Those four are deliberately separate. Enabling a feature never bypasses the
 * safety chain, and a sensor that does not exist stays 0 instead of being
 * faked. See docs/HARDWARE_INTERFACE.md for the evidence per line.
 */

/* TB6612 bridge + LD-220MG servo output stage: fitted in V3.0, unlocked in
 * V1.5.0. Output still requires profile RUN/BENCH, a healthy safety chain and
 * an armed session. */
#ifndef CHEN_FEATURE_ACTUATION
#define CHEN_FEATURE_ACTUATION 1
#endif
#ifndef CHEN_FEATURE_LCD
#define CHEN_FEATURE_LCD 1
#endif
#ifndef CHEN_FEATURE_LCD_KEY
#define CHEN_FEATURE_LCD_KEY 1
#endif
#ifndef CHEN_FEATURE_BLE
#define CHEN_FEATURE_BLE 1
#endif
/* PC link: USART1 (PA9/PA10) through a USB-UART bridge. V3.0 removed CAN. */
#ifndef CHEN_FEATURE_PC_UART
#define CHEN_FEATURE_PC_UART 1
#endif
/* One voltage channel: PC4 board VIN, 11:1 divider. V3.2 C01 moved PA4/PA6
 * onto the 24-pin camera connector only, so there is no downstream sense. */
#ifndef CHEN_FEATURE_BATTERY_ADC
#define CHEN_FEATURE_BATTERY_ADC 1
#endif
/* TB6612FNG has no current sense output on this carrier board: no shunt, no
 * INA, nothing on the schematic. Reported as absent, never estimated. */
#ifndef CHEN_FEATURE_CURRENT_SENSOR
#define CHEN_FEATURE_CURRENT_SENSOR 0
#endif
/* V3.2 C01: PA4/PA6 are DCMI_HSYNC / DCMI_PIXCLK on the 24-pin camera
 * connector. The expansion header cannot reach them, so the K1/K2 sense
 * channels do not exist on this board. Relay state is not observable: the
 * feature bit stays 0 and STATUS reports the absent sentinel 0xFFFF. */
#ifndef CHEN_FEATURE_RELAY_FEEDBACK
#define CHEN_FEATURE_RELAY_FEEDBACK 0
#endif
/* LD-220MG is a plain PWM servo: no position wire. Commanded angle only. */
#ifndef CHEN_FEATURE_SERVO_FEEDBACK
#define CHEN_FEATURE_SERVO_FEEDBACK 0
#endif
/* 1:90 hall TT motors, 13 lines, A/B on PB4/PB5 (TIM3) and PB6/PB7 (TIM4).
 * Quadrature x4 = 4680 counts per output revolution. */
#ifndef CHEN_FEATURE_ENCODER
#define CHEN_FEATURE_ENCODER 1
#endif
/* LA38 2NC second contact on PE2, closed = healthy. V1.5.2 reports it for
 * display only; it is not an arming interlock. */
#ifndef CHEN_FEATURE_ESTOP_INPUT
#define CHEN_FEATURE_ESTOP_INPUT 1
#endif
/* Parameter block persisted in flash sector 1, CRC protected. */
#ifndef CHEN_FEATURE_PARAM_NVM
#define CHEN_FEATURE_PARAM_NVM 1
#endif
/* BMI088 on SPI2 (PB13/PC1/PC2_C, CS PC0/PC3), self-checked by WHO_AM_I.
 * Raw counts only: no attitude maths, nothing invented. */
#ifndef CHEN_FEATURE_IMU
#define CHEN_FEATURE_IMU 1
#endif
/* Independent watchdog with task health gating (V1.5.0 §7.1). */
#ifndef CHEN_FEATURE_IWDG
#define CHEN_FEATURE_IWDG 1
#endif
/* Minimal read-only first-cause/motor diagnostic query (PROTOCOL 0x0F/0x8F).
 * Additive; old clients do not send it and the existing 48-byte STATUS stays
 * unchanged. */
#ifndef CHEN_FEATURE_MOTOR_DIAG
#define CHEN_FEATURE_MOTOR_DIAG 1
#endif

/* Feature bitmap reported in the VERSION reply so a host can see what the
 * running image actually contains instead of trusting a document. */
#define CHEN_FEATURE_BIT_ACTUATION 0x000001u
#define CHEN_FEATURE_BIT_ENCODER 0x000002u
#define CHEN_FEATURE_BIT_ESTOP 0x000004u
#define CHEN_FEATURE_BIT_RELAY_FB 0x000008u
#define CHEN_FEATURE_BIT_PARAM_NVM 0x000010u
#define CHEN_FEATURE_BIT_IWDG 0x000020u
#define CHEN_FEATURE_BIT_CURRENT 0x000040u
#define CHEN_FEATURE_BIT_SERVO_FB 0x000080u
#define CHEN_FEATURE_BIT_BLE 0x000100u
#define CHEN_FEATURE_BIT_PC_UART 0x000200u
#define CHEN_FEATURE_BIT_LCD 0x000400u
#define CHEN_FEATURE_BIT_KEY 0x000800u
#define CHEN_FEATURE_BIT_IMU 0x001000u
#define CHEN_FEATURE_BIT_MOTOR_DIAG 0x002000u

#define CHEN_FEATURE_BITS \
    ((CHEN_FEATURE_ACTUATION ? CHEN_FEATURE_BIT_ACTUATION : 0u) | \
     (CHEN_FEATURE_ENCODER ? CHEN_FEATURE_BIT_ENCODER : 0u) | \
     (CHEN_FEATURE_ESTOP_INPUT ? CHEN_FEATURE_BIT_ESTOP : 0u) | \
     (CHEN_FEATURE_RELAY_FEEDBACK ? CHEN_FEATURE_BIT_RELAY_FB : 0u) | \
     (CHEN_FEATURE_PARAM_NVM ? CHEN_FEATURE_BIT_PARAM_NVM : 0u) | \
     (CHEN_FEATURE_IWDG ? CHEN_FEATURE_BIT_IWDG : 0u) | \
     (CHEN_FEATURE_CURRENT_SENSOR ? CHEN_FEATURE_BIT_CURRENT : 0u) | \
     (CHEN_FEATURE_SERVO_FEEDBACK ? CHEN_FEATURE_BIT_SERVO_FB : 0u) | \
     (CHEN_FEATURE_BLE ? CHEN_FEATURE_BIT_BLE : 0u) | \
     (CHEN_FEATURE_PC_UART ? CHEN_FEATURE_BIT_PC_UART : 0u) | \
     (CHEN_FEATURE_LCD ? CHEN_FEATURE_BIT_LCD : 0u) | \
     (CHEN_FEATURE_LCD_KEY ? CHEN_FEATURE_BIT_KEY : 0u) | \
     (CHEN_FEATURE_IMU ? CHEN_FEATURE_BIT_IMU : 0u) | \
     (CHEN_FEATURE_MOTOR_DIAG ? CHEN_FEATURE_BIT_MOTOR_DIAG : 0u))

/* Real actuation is compiled in only when the output stage is present and the
 * build is not the simulated one. SIM must never drive a pin. */
#if CHEN_PROFILE == CHEN_SIM
#define CHEN_REAL_OUTPUTS 0
#else
#define CHEN_REAL_OUTPUTS CHEN_FEATURE_ACTUATION
#endif

#endif
