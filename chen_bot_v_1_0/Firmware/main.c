/* chen_bot_v_1_0 firmware entry point, V1.5.4.2 recovery.
 *
 * Start-up order is deliberate: safe pin levels first (before HAL or clocks),
 * then clocks, then the buses, then the device table, then the application.
 * A failed motor/servo timer no longer stops the whole board: LCD/PC/BLE and
 * diagnostics still start, ARM is refused by the safety self-test/flag, and
 * the candidate stays flashable/debuggable. Only a failure to drive the power
 * stage safe (or a core clock failure) is fatal.
 */
#include "app.h"
#include "board.h"
#include "features.h"
#include "lcd.h"
#include "imu.h"
#include "mock.h"
#include "profile.h"
#include "real_devices.h"
#include "safety.h"

#include "stm32h7xx_hal.h"
#include "FreeRTOS.h"
#include "task.h"

/* Recorded in the RTC backup register so the next boot knows why it happened. */
enum {
    PANIC_HARDFAULT = 1,
    PANIC_MEMMANAGE,
    PANIC_BUSFAULT,
    PANIC_USAGEFAULT,
    PANIC_NMI,
    PANIC_STACK,
    PANIC_INIT
};

#if CHEN_PROFILE == CHEN_SIM
static Mock sim_model;
#endif

static StaticTask_t idle_task;
static StackType_t idle_stack[configMINIMAL_STACK_SIZE];

void vApplicationGetIdleTaskMemory(StaticTask_t **tcb, StackType_t **stack, uint32_t *size)
{
    *tcb = &idle_task;
    *stack = idle_stack;
    *size = configMINIMAL_STACK_SIZE;
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    /* A stack overflow is not recoverable: the task's context is already
     * damaged. Remove the outputs, record the reason, reset. */
    board_panic(PANIC_STACK);
}

void HardFault_Handler(void) { board_panic(PANIC_HARDFAULT); }
void MemManage_Handler(void) { board_panic(PANIC_MEMMANAGE); }
void BusFault_Handler(void) { board_panic(PANIC_BUSFAULT); }
void UsageFault_Handler(void) { board_panic(PANIC_USAGEFAULT); }
void NMI_Handler(void) { board_panic(PANIC_NMI); }

int main(void)
{
    /* 1. Safe electrical state before anything can run code. */
    board_safe_defaults();

    /* 2. Core, clocks, interrupt grouping, cycle counter. */
    if (HAL_Init() != HAL_OK) board_panic(PANIC_INIT);
    board_clock_init();
    board_cycles_init();
    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);

    /* 3. Buses and analog front end. A missing LCD or link is degraded, not
     *    fatal: the robot can still run and report over whichever link works.
     *    SIM is compile-isolated from every real output peripheral: it starts
     *    no motor/servo timers and never configures PE9/PA0/PA2/relays. */
    const bool links = board_links_init();
#if CHEN_PROFILE == CHEN_SIM
    const bool pwm_ok = true;       /* no real PWM init in SIM */
    const bool analog_ok = false;
    const bool encoder_ok = false;
    const bool imu_ok = false;
    const bool lcd_ok = false;
    (void)pwm_ok;
#else
    const bool pwm_ok = board_pwm_init();
    const bool analog_ok = board_analog_init();
    const bool encoder_ok = board_encoder_init();
    const bool imu_ok = board_imu_init();
    const bool lcd_ok = smoke_panel_init();
    if (lcd_ok) smoke_panel_set_backlight(true);
#endif

    /* 4. Device table for this profile. */
    Devices devices;
#if CHEN_PROFILE == CHEN_SIM
    sim_model.battery_mv = 14800;
    sim_model.now_ms = 0u;
    devices = mock_devices(&sim_model);
#else
    devices = real_devices();
#endif

    /* 5. Application: parameters, safety, tasks. A failed power-off check is
     * reported as a self-test fault instead of a silent WFI park: keep
     * PC/BLE/LCD diagnostics reachable for the owner. */
    (void)app_init(&devices, links || lcd_ok, lcd_ok);
    app_start();

    /* 6. Hand control to the scheduler; reaching here again is a failure. */
    (void)analog_ok;
    (void)encoder_ok;
    (void)imu_ok;
    (void)pwm_ok;
    vTaskStartScheduler();
    board_fatal();
    return 1;
}
