#ifndef CHEN_CONFIG_PROFILE_H
#define CHEN_CONFIG_PROFILE_H

/* Build profiles. The profile chooses which devices are linked in and whether
 * real actuation is allowed.
 *
 *   SIM   host or MCU with mock devices, never drives real outputs
 *   BENCH single-module bench bring-up
 *   RUN   delivery build: PE2 e-stop interlock + voltage window + PE3
 *         re-enable policy (V1.5.4 / V3.2). V1.5.3 was the measured servo
 *         pass with the interlocks relaxed; it is frozen and not V1.5.4.
 *
 * The 200 ms motion dead-man runs only while a non-zero motion command is
 * active; a (0,0) command clears it. An armed idle session can wait.
 */
#define CHEN_SIM 1
#define CHEN_BENCH 2
#define CHEN_RUN 3

#ifndef CHEN_PROFILE
#error Select CHEN_PROFILE=1 (SIM), 2 (BENCH) or 3 (RUN)
#endif
#if CHEN_PROFILE < CHEN_SIM || CHEN_PROFILE > CHEN_RUN
#error Unknown build profile
#endif

/* Scheduling periods. The control loop is the safety heartbeat; every other
 * task may slip but this one must keep its deadline. */
#define CHEN_CONTROL_PERIOD_MS 5u
#define CHEN_COMM_PERIOD_MS 5u
#define CHEN_HMI_PERIOD_MS 20u
#define CHEN_TELEMETRY_PERIOD_MS 50u
#define CHEN_DIAG_PERIOD_MS 1000u

/* Command validity windows (V3.0 §6.3). */
#define CHEN_MOTION_TIMEOUT_MS 200u
/* Servo commands have their own validity window so a steering pulse cannot
 * keep the chassis heartbeat alive. */
#define CHEN_SERVO_TIMEOUT_MS 300u
#define CHEN_FRAME_TIMEOUT_MS 100u

/* Two stage link supervision (V3.0 §6.7 items 2 and 3):
 *   500 ms without a valid frame  -> PWM 0, relays stay closed, reconnect OK
 *   10 s still down               -> K1 off, then K2 off, fault latched
 * Keeping the relays closed for the short window is what makes a reconnect
 * usable; cutting power on every 500 ms hiccup is what makes it miserable. */
#define CHEN_LINK_DEGRADE_MS 500u
#define CHEN_LINK_LOST_MS 10000u
/* Kept for compatibility with the parameter table and older logs. */
#define CHEN_LINK_TIMEOUT_MS 500u

/* A physical re-enable press authorises exactly one arming session. The
 * confirmation lapses if it is not used quickly. */
#define CHEN_REENABLE_WINDOW_MS 60000u

/* Task health and the independent watchdog (V1.5.0 §7.1). A task is healthy
 * while its heartbeat is younger than the window below. The watchdog timeout
 * must exceed the slowest healthy period plus scheduling jitter. */
#define CHEN_HEALTH_CONTROL_MS 30u
#define CHEN_HEALTH_COMM_MS 60u
#define CHEN_HEALTH_HMI_MS 150u
#define CHEN_HEALTH_TELEMETRY_MS 300u
#define CHEN_HEALTH_DIAG_MS 2500u
#define CHEN_IWDG_TIMEOUT_MS 500u

/* Motion deadline used by the LCD/HMI health row. */
#define CHEN_TASK_DEADLINE_MS 20u

/* Serial links. */
#define CHEN_DEBUG_BAUD 115200u
#define CHEN_BLE_BAUD 115200u

/* Stack sizes in words (4 bytes each). */
#define CHEN_STACK_CONTROL 1024u
#define CHEN_STACK_COMM 640u
#define CHEN_STACK_HMI 1024u
#define CHEN_STACK_TELEMETRY 512u
#define CHEN_STACK_DIAG 512u

/* Priorities: numeric value is the FreeRTOS priority, higher runs first.
 * Safety/control outranks communication; HMI is deliberately low. */
#define CHEN_PRIO_CONTROL 5u
#define CHEN_PRIO_COMM 4u
#define CHEN_PRIO_TELEMETRY 2u
#define CHEN_PRIO_DIAG 1u
#define CHEN_PRIO_HMI 1u

/* Request/reply rings between the communication task and the control task.
 * Sizes are powers of two so the index arithmetic stays a mask. */
#define CHEN_REQUEST_RING 16u
#define CHEN_REPLY_RING 16u

#endif
