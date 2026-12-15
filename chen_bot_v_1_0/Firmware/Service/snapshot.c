#include "snapshot.h"
#include "protocol.h"
#include "version.h"
#include <string.h>

void snapshot_clear(Snapshot *s)
{
    memset(s, 0, sizeof(*s));
    s->battery_mv = (Reading){0, 0, DATA_ABSENT, false};
    s->current_ma = (Reading){0, 0, DATA_ABSENT, false};
    s->k1_mv = (Reading){0, 0, DATA_ABSENT, false};
    s->k2_mv = (Reading){0, 0, DATA_ABSENT, false};
    s->wheel_rpm[0] = (Reading){0, 0, DATA_ABSENT, false};
    s->wheel_rpm[1] = (Reading){0, 0, DATA_ABSENT, false};
    s->servo_feedback_mdeg = (Reading){0, 0, DATA_ABSENT, false};
    s->imu_ok = false;
    s->imu_temp_centi = 0;
    s->last_deny = 0xFFu;
}

static uint16_t clamp_u16(int32_t value)
{
    if (value < 0) return 0u;
    if (value > 0xFFFF) return 0xFFFFu;
    return (uint16_t)value;
}

void snapshot_encode_status(const Snapshot *s, uint8_t out[SNAPSHOT_STATUS_BYTES])
{
    uint8_t flags = 0u;
    if (s->motion_permitted) flags |= SNAP_FLAG_MOTION;
    if (s->battery_mv.valid) flags |= SNAP_FLAG_BATTERY;
    if (s->current_ma.valid) flags |= SNAP_FLAG_CURRENT;
    if (s->power_enabled) flags |= SNAP_FLAG_POWER;
    if (s->ble_link) flags |= SNAP_FLAG_BLE;
    if (s->pc_link) flags |= SNAP_FLAG_PC;
    if (s->relay_closed[0]) flags |= SNAP_FLAG_K1;
    if (s->relay_closed[1]) flags |= SNAP_FLAG_K2;

    uint8_t flags2 = 0u;
    if (s->estop_active) flags2 |= SNAP_FLAG2_ESTOP;
    if (s->reenable_ok) flags2 |= SNAP_FLAG2_REENABLE;
    if (s->encoder_ok) flags2 |= SNAP_FLAG2_ENCODER;
    if (s->link_stage == LINK_DEGRADED) flags2 |= SNAP_FLAG2_LINK_DEGRADED;
    else if (s->link_stage == LINK_LOST) flags2 |= SNAP_FLAG2_LINK_LOST;
    if ((s->reset_cause & 0x04u) != 0u) flags2 |= SNAP_FLAG2_IWDG;
    if (s->speed_loop) flags2 |= SNAP_FLAG2_SPEED_LOOP;
    if (s->nvm_ok) flags2 |= SNAP_FLAG2_NVM;

    memset(out, 0, SNAPSHOT_STATUS_BYTES);
    out[0] = SNAPSHOT_STATUS_LAYOUT;
    out[1] = (uint8_t)s->state;
    out[2] = (uint8_t)s->owner;
    out[3] = flags;
    protocol_put_u16(out + 4, (uint16_t)s->left_cmd);
    protocol_put_u16(out + 6, (uint16_t)s->right_cmd);
    protocol_put_u16(out + 8, (uint16_t)s->left_out);
    protocol_put_u16(out + 10, (uint16_t)s->right_out);
    protocol_put_u16(out + 12, s->servo_us);
    protocol_put_u16(out + 14, (uint16_t)(int16_t)(s->servo_mdeg / 10)); /* decidegrees */
    protocol_put_u16(out + 16, s->battery_mv.valid ? clamp_u16(s->battery_mv.value) : 0u);
    protocol_put_u16(out + 18, s->current_ma.valid ? clamp_u16(s->current_ma.value) : 0u);
    protocol_put_u32(out + 20, s->faults);
    protocol_put_u32(out + 24, s->uptime_s);
    protocol_put_u16(out + 28, (uint16_t)(s->good_frames > 0xFFFFu ? 0xFFFFu : s->good_frames));
    protocol_put_u16(out + 30, (uint16_t)(s->bad_frames > 0xFFFFu ? 0xFFFFu : s->bad_frames));
    protocol_put_u16(out + 32, (uint16_t)(s->loop_max_us > 0xFFFFu ? 0xFFFFu : s->loop_max_us));
    out[34] = (uint8_t)s->battery_mv.source;
    out[35] = (uint8_t)s->current_ma.source;
    /* Layout 2 additions. */
    protocol_put_u16(out + 36, (uint16_t)(int16_t)(s->wheel_rpm[0].valid ? s->wheel_rpm[0].value : 0));
    protocol_put_u16(out + 38, (uint16_t)(int16_t)(s->wheel_rpm[1].valid ? s->wheel_rpm[1].value : 0));
    /* Not fitted on V1.5.1: send the sentinel rather than a plausible 0 V. */
    protocol_put_u16(out + 40, s->k1_mv.valid ? clamp_u16(s->k1_mv.value) : SNAPSHOT_ABSENT_MV);
    protocol_put_u16(out + 42, s->k2_mv.valid ? clamp_u16(s->k2_mv.value) : SNAPSHOT_ABSENT_MV);
    protocol_put_u16(out + 44, s->stall_ms);
    out[46] = flags2;
    out[47] = s->health_mask;
}

void snapshot_encode_health(const Snapshot *s, uint8_t out[SNAPSHOT_HEALTH_BYTES])
{
    memset(out, 0, SNAPSHOT_HEALTH_BYTES);
    protocol_put_u32(out + 0, s->good_frames);
    protocol_put_u32(out + 4, s->bad_frames + s->crc_errors);
    protocol_put_u32(out + 8, s->timeouts);
    protocol_put_u16(out + 12, (uint16_t)(s->loop_max_us > 0xFFFFu ? 0xFFFFu : s->loop_max_us));
    out[14] = (uint8_t)s->state;
    out[15] = s->ble_pins;
    out[16] = s->health_mask;
    out[17] = s->reset_cause;
    protocol_put_u16(out + 18, s->boot_count);
}

/* V1.5.4 read-only motor diagnostics. This is an independent command so the
 * V1.5.3 STATUS 48-byte layout and all old field meanings stay untouched.
 * Command/register values and measured feedback are deliberately separate:
 * CCR is the programmed compare value, not a scope measurement of the pin, and
 * K1/K2 are command intentions because V3.2 has no relay feedback channel. */
void snapshot_encode_motor_diag(const Snapshot *s, uint8_t out[SNAPSHOT_MOTOR_DIAG_BYTES])
{
    memset(out, 0, SNAPSHOT_MOTOR_DIAG_BYTES);
    out[0] = SNAPSHOT_MOTOR_DIAG_LAYOUT;
    uint8_t flags = 0u;
    if (s->motion_permitted) flags |= 0x01u;
    if (s->motor_enabled) flags |= 0x02u;
    if (s->k1_cmd) flags |= 0x04u;
    if (s->k2_cmd) flags |= 0x08u;
    if (s->speed_loop) flags |= 0x10u;
    if (s->speed_loop_engaged) flags |= 0x20u;
    if (s->left_rpm_valid) flags |= 0x40u;
    if (s->right_rpm_valid) flags |= 0x80u;
    out[1] = flags;
    out[2] = (uint8_t)s->owner;
    out[3] = s->last_deny;
    protocol_put_u16(out + 4, (uint16_t)(int16_t)s->left_cmd);
    protocol_put_u16(out + 6, (uint16_t)(int16_t)s->right_cmd);
    protocol_put_u16(out + 8, (uint16_t)(int16_t)s->left_out);
    protocol_put_u16(out + 10, (uint16_t)(int16_t)s->right_out);
    protocol_put_u16(out + 12, s->left_pwm_ccr);
    protocol_put_u16(out + 14, s->right_pwm_ccr);
    out[16] = (uint8_t)(int8_t)s->left_dir;
    out[17] = (uint8_t)(int8_t)s->right_dir;
    uint8_t flags3 = 0u;
    if (s->guard_tripped) flags3 |= 0x01u;
    if (s->left_stall) flags3 |= 0x02u;
    if (s->right_stall) flags3 |= 0x04u;
    if (s->left_budget) flags3 |= 0x08u;
    if (s->right_budget) flags3 |= 0x10u;
    if (s->encoder_ok) flags3 |= 0x20u;
    if (s->left_encoder_invalid) flags3 |= 0x40u;
    if (s->right_encoder_invalid) flags3 |= 0x80u;
    out[18] = flags3;
    out[19] = s->link_stage;
    protocol_put_u16(out + 20, s->wheel_rpm[0].valid
                               ? (uint16_t)(int16_t)s->wheel_rpm[0].value : 0u);
    protocol_put_u16(out + 22, s->wheel_rpm[1].valid
                               ? (uint16_t)(int16_t)s->wheel_rpm[1].value : 0u);
    protocol_put_u16(out + 24, (uint16_t)s->left_enc_delta);
    protocol_put_u16(out + 26, (uint16_t)s->right_enc_delta);
    protocol_put_u32(out + 28, (uint32_t)s->left_enc_total);
    protocol_put_u32(out + 32, (uint32_t)s->right_enc_total);
    protocol_put_u16(out + 36, s->left_stall_ms);
    protocol_put_u16(out + 38, s->right_stall_ms);
    protocol_put_u16(out + 40, s->shared_budget_ms);
    protocol_put_u16(out + 42, (uint16_t)(int16_t)s->left_loop_setpoint_rpm);
    protocol_put_u16(out + 44, (uint16_t)(int16_t)s->right_loop_setpoint_rpm);
    protocol_put_u16(out + 46, (uint16_t)s->left_loop_out);
    protocol_put_u16(out + 48, (uint16_t)s->right_loop_out);
    protocol_put_u32(out + 50, (uint32_t)s->left_loop_integral);
    protocol_put_u32(out + 54, (uint32_t)s->right_loop_integral);
    protocol_put_u16(out + 58, s->loop_max_rpm);
    protocol_put_u16(out + 60, 0u);
    out[62] = 2u;   /* per-wheel feedback stall + shared duty budget */
    out[63] = 0u;
}

void snapshot_encode_build_info(uint8_t out[SNAPSHOT_BUILD_INFO_BYTES])
{
    memset(out, 0, SNAPSHOT_BUILD_INFO_BYTES);
    const char *version = CHEN_FW_FULL_VERSION_STR;
    size_t length = strlen(version);
    if (length > 12u) length = 12u;
    out[0] = SNAPSHOT_BUILD_INFO_LAYOUT;
    out[1] = (uint8_t)length;
    memcpy(out + 2, version, length);
    protocol_put_u16(out + 14, 0u);
}

/* V1.5.4.2 read-only system/ADC/NVM/first-fault diagnostics (64 bytes).
 * This is deliberately separate from STATUS (48 B layout 2 unchanged) and
 * MOTOR_DIAG. Values are raw/readback/command data, never scope measurements.
 */
void snapshot_encode_sys_diag(const Snapshot *s, uint8_t out[SNAPSHOT_SYS_DIAG_BYTES])
{
    memset(out, 0, SNAPSHOT_SYS_DIAG_BYTES);
    out[0] = SNAPSHOT_SYS_DIAG_LAYOUT;
    uint8_t flags = 0u;
    if (s->adc_ready) flags |= 0x01u;
    if (s->adc_refresh_ok) flags |= 0x02u;
    if (s->battery_mv.valid) flags |= 0x04u;
    if (s->power_ok) flags |= 0x08u;
    if (s->power_wait) flags |= 0x10u;
    if (s->power_stable) flags |= 0x20u;
    if (s->power_bad) flags |= 0x40u;
    if (s->outputs_ready) flags |= 0x80u;
    out[1] = flags;
    uint8_t flags2 = 0u;
    if (s->power_overvoltage) flags2 |= 0x01u;
    if (s->power_undervoltage) flags2 |= 0x02u;
    if (s->adc_calibrated) flags2 |= 0x04u;
    if (s->nvm_calibration_ignored) flags2 |= 0x08u;
    if (s->pwm_ready) flags2 |= 0x10u;
    if (s->analog_ready) flags2 |= 0x20u;
    if (s->nvm_ok) flags2 |= 0x40u;
    if (s->battery_filtered_valid) flags2 |= 0x80u;
    out[2] = flags2;
    out[3] = (uint8_t)s->battery_mv.source;
    out[4] = (uint8_t)s->state;
    out[5] = s->nvm_load_status;
    out[6] = s->consecutive_valid;
    out[7] = s->consecutive_invalid;
    protocol_put_u16(out + 8, s->adc_raw_bus);
    protocol_put_u16(out + 10, s->adc_raw_key);
    protocol_put_u16(out + 12, s->adc_timeout_count);
    protocol_put_u16(out + 14, s->adc_overrun_count);
    protocol_put_u16(out + 16, s->adc_start_error_count);
    protocol_put_u16(out + 18, s->adc_rank_error_count);
    protocol_put_u32(out + 20, (uint32_t)s->adc_gain_milli);
    protocol_put_u32(out + 24, (uint32_t)s->adc_offset_mv);
    protocol_put_u32(out + 28, (uint32_t)s->battery_mv.value);
    protocol_put_u32(out + 32, (uint32_t)s->battery_filtered_mv);
    protocol_put_u32(out + 36, s->battery_age_ms);
    protocol_put_u32(out + 40, s->first_fault);
    protocol_put_u32(out + 44, s->faults);
    protocol_put_u16(out + 48, (uint16_t)(s->trip_count > 0xFFFFu ? 0xFFFFu : s->trip_count));
    protocol_put_u32(out + 50, s->params_revision);
    protocol_put_u16(out + 54, s->vbat_min_mv);
    protocol_put_u16(out + 56, s->vbat_effective_max_mv);
    protocol_put_u16(out + 58, s->vbat_max_mv);
    protocol_put_u16(out + 60, s->faults & 0xFFFFu); /* low half for convenience */
    protocol_put_u16(out + 62, 0u);
}
