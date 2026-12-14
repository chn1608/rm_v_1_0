#include "snapshot.h"
#include "protocol.h"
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
