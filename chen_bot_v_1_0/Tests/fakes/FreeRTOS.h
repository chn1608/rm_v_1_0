#ifndef FAKE_FREERTOS_H
#define FAKE_FREERTOS_H
#include <stdint.h>
#include <stddef.h>

/* Minimal FreeRTOS surface used by app.c on the host integration test. */
typedef uint32_t TickType_t;
typedef uint32_t UBaseType_t;
typedef void *TaskHandle_t;
typedef uint8_t StackType_t;
typedef struct { uint32_t dummy; } StaticTask_t;

#define taskENTER_CRITICAL() do { } while (0)
#define taskEXIT_CRITICAL() do { } while (0)
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define portTICK_PERIOD_MS 1u

static inline TickType_t xTaskGetTickCount(void) { return 0u; }
static inline void vTaskDelayUntil(TickType_t *last, TickType_t period)
{
    (void)last; (void)period;
}
static inline TaskHandle_t xTaskCreateStatic(
    void (*fn)(void *), const char *name, uint32_t stack, void *arg,
    unsigned priority, StackType_t *stack_mem, StaticTask_t *tcb)
{
    (void)fn; (void)name; (void)stack; (void)arg; (void)priority;
    (void)stack_mem; (void)tcb;
    return (TaskHandle_t)1;
}
static inline UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task)
{
    (void)task;
    return 256u;
}

#endif
