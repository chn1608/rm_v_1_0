#ifndef FAKE_BSP_H
#define FAKE_BSP_H
#include <stdbool.h>
#include <stdint.h>

/* Host fake board used by test_app.c. It is deliberately explicit: every
 * value is test-injected, nothing pretends to be a hardware measurement. */
typedef struct {
    uint32_t now_ms;
    bool analog_ready;
    bool adc_valid;
    int32_t battery_mv;
    uint16_t raw_bus;
    uint16_t raw_key;
    uint16_t timeout_count;
    uint16_t overrun_count;
    uint16_t start_error_count;
    uint16_t rank_error_count;
    bool calibrated;
    int32_t gain_milli;
    int32_t offset_mv;

    bool estop_healthy;
    bool reenable_pressed;
    bool pwm_ready;
    bool encoder_ready;
    bool imu_ready;
    int32_t enc_total[2];
    int32_t rpm[2];
    bool rpm_valid[2];

    uint8_t power_stage;       /* 0 off, 1 K2 only, 2 K1+K2 */
    bool power_requested;
    bool motor_enabled;
    int16_t motor_left;
    int16_t motor_right;
    uint16_t servo_us;

    bool pc_ready;
    bool ble_ready;
    bool ble_linked;
    bool ble_sta;
    bool fatal;
    uint32_t reset_cause;
    uint32_t boot_count;
    uint16_t events[128];
    unsigned event_count;
} FakeBoard;

extern FakeBoard fake;

void fake_init(void);
void fake_set_time(uint32_t now_ms);
void fake_set_battery(bool valid, int32_t mv);
void fake_set_adc(bool valid, uint16_t raw_bus, uint16_t raw_key, int32_t mv);
void fake_event(uint16_t code);

#endif
