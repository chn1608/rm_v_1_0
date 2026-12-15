#ifndef FAKE_MOTOR_BSP_H
#define FAKE_MOTOR_BSP_H
#include <stdbool.h>
#include <stdint.h>

/* Minimal fake board for the V1.5.4.3 host motor-contract harness. It proves
 * output ordering/state logic only; it does not replace Keil/hardware tests. */
typedef struct {
    uint32_t now_ms;
    bool pwm_ready;
    bool encoder_ready;
    bool analog_ready;
    bool adc_valid;
    int32_t battery_mv;
    bool estop_healthy;
    bool reenable_pressed;
    bool imu_ready;
    int32_t rpm[2];
    bool rpm_valid[2];
    uint8_t power_stage;      /* 0 off, 1 K2 only, 2 K1+K2 */
    bool power_requested;
    bool motor_enabled;
    int16_t motor_left;
    int16_t motor_right;
    uint16_t motor_left_ccr;
    uint16_t motor_right_ccr;
    int8_t motor_left_dir;
    int8_t motor_right_dir;
    uint16_t servo_us;
    bool pc_ready;
    bool ble_ready;
    bool ble_linked;
    bool ble_sta;
    uint16_t events[128];
    unsigned event_count;
} FakeMotorBoard;

extern FakeMotorBoard fake;

void fake_motor_init(void);
void fake_motor_set_time(uint32_t now_ms);
void fake_event(uint16_t code);

#endif
