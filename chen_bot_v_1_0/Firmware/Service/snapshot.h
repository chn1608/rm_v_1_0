#ifndef CHEN_SERVICE_SNAPSHOT_H
#define CHEN_SERVICE_SNAPSHOT_H
#include <stdbool.h>
#include <stdint.h>
#include "devices.h"
#include "safety.h"

/* One authoritative status structure. The LCD, the PC telemetry and the BLE
 * status reply all read this same shape so the three terminals can never
 * disagree about what the robot is doing.
 *
 * Producers update it under a lock (see snapshot_begin/end on the MCU); pure
 * consumers copy it and then read fields.
 */
typedef struct {
    uint32_t now_ms;
    uint32_t uptime_s;
    SafetyState state;
    Owner owner;
    uint32_t faults;
    uint32_t motor_faults;
    uint32_t first_fault;
    uint32_t first_fault_ms;
    uint32_t trip_count;
    uint32_t session;
    uint32_t arm_count;
    uint32_t params_revision;

    /* Commands actually handed to the actuators. */
    bool motion_permitted;
    int16_t left_cmd;        /* permille */
    int16_t right_cmd;       /* permille */
    int16_t left_out;        /* permille after ramp */
    int16_t right_out;
    uint16_t servo_us;       /* commanded pulse */
    int32_t servo_mdeg;      /* commanded angle */

    /* Measurements; check `.source` and `.valid` before displaying. */
    Reading battery_mv;
    Reading current_ma;
    Reading k1_mv;           /* reserved absent (V3.2 C01: no K1/K2 sense) */
    Reading k2_mv;           /* reserved absent (V3.2 C01: no K1/K2 sense) */
    Reading wheel_rpm[2];    /* from the hall encoders, TIM3/TIM4 */
    /* BMI088 raw counts (SPI2). No attitude is computed here: the numbers
     * are exactly what the chip returned, scaled by the datasheet only. */
    bool imu_ok;
    int16_t imu_accel[3];
    int16_t imu_gyro[3];
    int16_t imu_temp_centi;
    Reading servo_feedback_mdeg;
    /* Sampled once per control tick by the only task that owns the ADC, so the
     * HMI never touches the converter concurrently. */
    uint16_t key_raw;
    bool key_valid;
    bool power_enabled;      /* relays requested closed */
    bool relay_closed[2];    /* always false: no K1/K2 feedback (V3.2 C01) */
    bool estop_active;
    bool estop_monitored;    /* false on BENCH/SIM: the contact is not wired */
    bool reenable_ok;        /* a physical re-enable is valid and unused */
    bool encoder_ok;
    bool speed_loop;
    bool nvm_ok;
    uint8_t nvm_load_status;   /* ParamLoadStatus */
    bool nvm_calibration_ignored;
    bool outputs_ready;
    bool pwm_ready;
    bool analog_ready;
    bool power_wait;           /* bounded start-up measurement wait */
    bool power_ok;             /* latest sample inside the configured window */
    bool power_stable;
    bool power_bad;
    bool power_overvoltage;
    bool power_undervoltage;
    uint16_t vbat_min_mv;
    uint16_t vbat_max_mv;
    uint16_t vbat_effective_max_mv;
    /* Bus ADC diagnostics; all values are command/readback, not scope proof. */
    uint16_t adc_raw_bus;
    uint16_t adc_raw_key;
    uint16_t adc_timeout_count;
    uint16_t adc_overrun_count;
    uint16_t adc_start_error_count;
    uint16_t adc_rank_error_count;
    int32_t adc_gain_milli;
    int32_t adc_offset_mv;
    bool adc_ready;
    bool adc_refresh_ok;
    bool adc_calibrated;
    int32_t battery_filtered_mv;
    bool battery_filtered_valid;
    uint32_t battery_age_ms;
    uint8_t consecutive_valid;
    uint8_t consecutive_invalid;
    uint16_t stall_ms;
    uint8_t link_stage;      /* LINK_OK / LINK_DEGRADED / LINK_LOST */

    /* Link and health counters. */
    uint32_t good_frames;
    uint32_t bad_frames;
    uint32_t crc_errors;
    uint32_t timeouts;
    uint32_t dropped_tx;
    uint32_t loop_max_us;
    uint16_t stack_min_free; /* smallest high water mark, words */
    uint8_t health_mask;     /* bit per task, 1 = healthy */
    uint8_t reset_cause;
    uint16_t boot_count;
    bool ble_link;
    uint8_t ble_pins;   /* bit0 LINK, bit1 STA (raw module pins) */
    bool pc_link;

    /* V1.5.4 motor diagnostics. Internal state only; STATUS stays 48 bytes and
     * MOTOR_DIAG (0x8F) publishes these fields in a compatible extension. */
    bool motor_enabled;      /* STBY command state */
    int8_t left_dir;         /* -1/0/+1 direction command */
    int8_t right_dir;
    uint16_t left_pwm_ccr;   /* TIM5 CCR command values (0..1000), not waveform */
    uint16_t right_pwm_ccr;
    uint8_t power_stage;     /* 0 off, 1 K2 only, 2 K1+K2 commanded */
    bool k1_cmd;
    bool k2_cmd;
    int16_t left_enc_delta;  /* raw counts since previous control tick */
    int16_t right_enc_delta;
    int32_t left_enc_total;
    int32_t right_enc_total;
    bool left_rpm_valid;
    bool right_rpm_valid;
    bool guard_tripped;
    bool left_stall;
    bool right_stall;
    bool left_budget;
    bool right_budget;
    bool left_encoder_invalid;
    bool right_encoder_invalid;
    uint16_t left_stall_ms;
    uint16_t right_stall_ms;
    uint16_t shared_budget_ms;
    int32_t left_loop_setpoint_rpm;
    int32_t right_loop_setpoint_rpm;
    int16_t left_loop_out;
    int16_t right_loop_out;
    int32_t left_loop_integral;
    int32_t right_loop_integral;
    uint16_t loop_max_rpm;
    bool speed_loop_engaged;
    bool speed_loop_invalid;
    uint8_t last_deny;       /* last NAK/deny code, 0xFF = none */
} Snapshot;

/* Fixed-size wire encodings, little endian. Layouts are documented in
 * docs/PROTOCOL.md and must stay in sync with the PC and Android decoders.
 *
 * Status layout 2 (V1.5.0) appends rpm, K1/K2 sense and the stall/link state to
 * the 36 byte layout 1 that V1.4.2 used. A decoder must accept a shorter payload
 * and leave the new fields unknown rather than refusing the frame. */
#define SNAPSHOT_STATUS_BYTES 48u
/* STATUS offsets 40/42 carry millivolts when a relay sense channel exists. On
 * V1.5.1 it does not: 0xFFFF is the "not fitted" sentinel (V3.2 C01). */
#define SNAPSHOT_ABSENT_MV 0xFFFFu
#define SNAPSHOT_STATUS_LAYOUT 2u
#define SNAPSHOT_HEALTH_BYTES 20u
#define SNAPSHOT_MOTOR_DIAG_BYTES 64u
#define SNAPSHOT_MOTOR_DIAG_LAYOUT 1u
#define SNAPSHOT_BUILD_INFO_BYTES 16u
#define SNAPSHOT_BUILD_INFO_LAYOUT 1u
#define SNAPSHOT_SYS_DIAG_BYTES 64u
#define SNAPSHOT_SYS_DIAG_LAYOUT 1u

/* Status flags, byte 3. */
#define SNAP_FLAG_MOTION 0x01u
#define SNAP_FLAG_BATTERY 0x02u
#define SNAP_FLAG_CURRENT 0x04u
#define SNAP_FLAG_POWER 0x08u
#define SNAP_FLAG_BLE 0x10u
#define SNAP_FLAG_PC 0x20u
#define SNAP_FLAG_K1 0x40u
#define SNAP_FLAG_K2 0x80u

/* Status flags 2, byte 46. */
#define SNAP_FLAG2_ESTOP 0x01u
#define SNAP_FLAG2_REENABLE 0x02u
#define SNAP_FLAG2_ENCODER 0x04u
#define SNAP_FLAG2_LINK_DEGRADED 0x08u
#define SNAP_FLAG2_LINK_LOST 0x10u
#define SNAP_FLAG2_IWDG 0x20u
#define SNAP_FLAG2_SPEED_LOOP 0x40u
#define SNAP_FLAG2_NVM 0x80u

/* Health mask bits, in task order. */
#define SNAP_HEALTH_CONTROL 0x01u
#define SNAP_HEALTH_COMM 0x02u
#define SNAP_HEALTH_HMI 0x04u
#define SNAP_HEALTH_TELEMETRY 0x08u
#define SNAP_HEALTH_DIAG 0x10u

void snapshot_clear(Snapshot *s);
void snapshot_encode_status(const Snapshot *s, uint8_t out[SNAPSHOT_STATUS_BYTES]);
void snapshot_encode_health(const Snapshot *s, uint8_t out[SNAPSHOT_HEALTH_BYTES]);
void snapshot_encode_motor_diag(const Snapshot *s, uint8_t out[SNAPSHOT_MOTOR_DIAG_BYTES]);
void snapshot_encode_build_info(uint8_t out[SNAPSHOT_BUILD_INFO_BYTES]);
void snapshot_encode_sys_diag(const Snapshot *s, uint8_t out[SNAPSHOT_SYS_DIAG_BYTES]);

#endif
