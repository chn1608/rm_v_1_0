#include "debug_service.h"
#include "features.h"
#include "param_store.h"
#include "profile.h"
#include "version.h"
#include <string.h>

static void ack(Frame *reply, uint16_t sequence, uint8_t code, uint32_t detail)
{
    memset(reply, 0, sizeof(*reply));
    reply->type = code == ACK_OK ? MSG_ACK : MSG_NAK;
    reply->sequence = sequence;
    reply->length = 5u;
    reply->payload[0] = code;
    protocol_put_u32(reply->payload + 1, detail);
}

void debug_nak(Frame *reply, uint16_t sequence, uint8_t reason)
{
    ack(reply, sequence, reason, 0u);
}

void debug_init(DebugService *svc, Params *params, Safety *safety, Snapshot *snapshot,
                void (*read_snapshot)(Snapshot *out))
{
    memset(svc, 0, sizeof(*svc));
    svc->params = params;
    svc->safety = safety;
    svc->snapshot = snapshot;
    svc->read_snapshot = read_snapshot;
    svc->version_major = CHEN_FW_VERSION_MAJOR;
    svc->version_minor = CHEN_FW_VERSION_MINOR;
    svc->version_patch = CHEN_FW_VERSION_PATCH;
}

static bool may_control(Owner source)
{
    /* V1.5.1: the wired PC link is a remote controller like BLE. Authority is
     * still granted only by safety_arm(), never by this check alone. */
    return source == OWNER_BLE || source == OWNER_LOCAL || source == OWNER_PC;
}

bool debug_is_inline(uint8_t type)
{
    switch (type) {
    case MSG_PING:
    case MSG_STATUS:
    case MSG_HEALTH:
    case MSG_VERSION:
    case MSG_FAULTS:
    case MSG_PARAM_GET:
    case MSG_IMU:
    case MSG_MOTOR_DIAG:
    case MSG_BUILD_INFO:
    case MSG_SYS_DIAG:
        return true;
    default:
        return false;
    }
}

/* ------------------------------------------------------------------ inline */

static void handle_status(DebugService *svc, const Frame *req, Frame *reply)
{
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_STATUS_REPLY;
    reply->sequence = req->sequence;
    reply->length = (uint8_t)SNAPSHOT_STATUS_BYTES;
    Snapshot copy;
    if (svc->read_snapshot != NULL) svc->read_snapshot(&copy);
    else copy = *svc->snapshot;
    snapshot_encode_status(&copy, reply->payload);
}

static void handle_motor_diag(DebugService *svc, const Frame *req, Frame *reply)
{
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_MOTOR_DIAG_REPLY;
    reply->sequence = req->sequence;
    reply->length = (uint8_t)SNAPSHOT_MOTOR_DIAG_BYTES;
    Snapshot copy;
    if (svc->read_snapshot != NULL) svc->read_snapshot(&copy);
    else copy = *svc->snapshot;
    snapshot_encode_motor_diag(&copy, reply->payload);
}

static void handle_build_info(const Frame *req, Frame *reply)
{
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_BUILD_INFO_REPLY;
    reply->sequence = req->sequence;
    reply->length = (uint8_t)SNAPSHOT_BUILD_INFO_BYTES;
    snapshot_encode_build_info(reply->payload);
}

static void handle_sys_diag(DebugService *svc, const Frame *req, Frame *reply)
{
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_SYS_DIAG_REPLY;
    reply->sequence = req->sequence;
    reply->length = (uint8_t)SNAPSHOT_SYS_DIAG_BYTES;
    Snapshot copy;
    if (svc->read_snapshot != NULL) svc->read_snapshot(&copy);
    else copy = *svc->snapshot;
    snapshot_encode_sys_diag(&copy, reply->payload);
}

static void handle_health(DebugService *svc, const Frame *req, Frame *reply)
{
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_HEALTH_REPLY;
    reply->sequence = req->sequence;
    reply->length = (uint8_t)SNAPSHOT_HEALTH_BYTES;
    snapshot_encode_health(svc->snapshot, reply->payload);
}

static void handle_version(DebugService *svc, const Frame *req, Frame *reply)
{
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_VERSION_REPLY;
    reply->sequence = req->sequence;
    reply->length = 12u;
    reply->payload[0] = svc->version_major;
    reply->payload[1] = svc->version_minor;
    reply->payload[2] = svc->version_patch;
    reply->payload[3] = (uint8_t)CHEN_PROFILE;
    reply->payload[4] = PROTOCOL_VERSION;
    protocol_put_u32(reply->payload + 5, svc->params->revision);
    /* 24 bit feature bitmap: a host can verify what the image really contains
     * instead of trusting a document (V1.5.0 §5). */
    const uint32_t features = (uint32_t)CHEN_FEATURE_BITS;
    reply->payload[9] = (uint8_t)features;
    reply->payload[10] = (uint8_t)(features >> 8);
    reply->payload[11] = (uint8_t)(features >> 16);
}

static void handle_faults(DebugService *svc, const Frame *req, Frame *reply)
{
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_FAULTS_REPLY;
    reply->sequence = req->sequence;
    reply->length = 12u;
    protocol_put_u32(reply->payload, svc->safety->faults);
    protocol_put_u32(reply->payload + 4, svc->safety->arm_count);
    protocol_put_u32(reply->payload + 8, svc->safety->trip_count);
}

/* Raw BMI088 counts: flags(1), temperature 0.01 degC (i16), accel xyz (i16),
 * gyro xyz (i16). Deliberately raw: no attitude is computed anywhere. */
static void handle_imu(DebugService *svc, const Frame *req, Frame *reply)
{
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_IMU_REPLY;
    reply->sequence = req->sequence;
    reply->length = 16u;
    reply->payload[0] = svc->snapshot->imu_ok ? 0x01u : 0x00u;
    protocol_put_u16(reply->payload + 2, (uint16_t)svc->snapshot->imu_temp_centi);
    for (unsigned axis = 0; axis < 3u; ++axis) {
        protocol_put_u16(reply->payload + 4u + axis * 2u,
                         (uint16_t)svc->snapshot->imu_accel[axis]);
        protocol_put_u16(reply->payload + 10u + axis * 2u,
                         (uint16_t)svc->snapshot->imu_gyro[axis]);
    }
}

static void handle_param_get(DebugService *svc, const Frame *req, Frame *reply)
{
    if (req->length != 1u) { debug_nak(reply, req->sequence, ACK_LENGTH); return; }
    const ParamId id = (ParamId)req->payload[0];
    const ParamInfo *info = params_info(id);
    int32_t value;
    if (info == NULL || !params_get(svc->params, id, &value)) {
        debug_nak(reply, req->sequence, ACK_UNKNOWN);
        return;
    }
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_PARAM_REPLY;
    reply->sequence = req->sequence;
    reply->length = 21u;
    reply->payload[0] = (uint8_t)id;
    protocol_put_u32(reply->payload + 1, (uint32_t)value);
    protocol_put_u32(reply->payload + 5, (uint32_t)info->minimum);
    protocol_put_u32(reply->payload + 9, (uint32_t)info->maximum);
    protocol_put_u32(reply->payload + 13, svc->params->revision);
    protocol_put_u32(reply->payload + 17, (uint32_t)info->klass);
}

void debug_inline(DebugService *svc, Owner source, const Frame *req, Frame *reply)
{
    (void)source;
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_NAK;
    reply->sequence = req->sequence;
    reply->length = 5u;
    reply->payload[0] = ACK_UNKNOWN;

    switch (req->type) {
    case MSG_PING:
        ++svc->handled;
        ack(reply, req->sequence, ACK_OK, svc->snapshot->now_ms);
        return;
    case MSG_STATUS: handle_status(svc, req, reply); break;
    case MSG_HEALTH: handle_health(svc, req, reply); break;
    case MSG_VERSION: handle_version(svc, req, reply); break;
    case MSG_FAULTS: handle_faults(svc, req, reply); break;
    case MSG_PARAM_GET: handle_param_get(svc, req, reply); break;
    case MSG_IMU: handle_imu(svc, req, reply); break;
    case MSG_MOTOR_DIAG:
        if (req->length != 0u) { debug_nak(reply, req->sequence, ACK_LENGTH); break; }
        handle_motor_diag(svc, req, reply);
        break;
    case MSG_BUILD_INFO:
        if (req->length != 0u) { debug_nak(reply, req->sequence, ACK_LENGTH); break; }
        handle_build_info(req, reply);
        break;
    case MSG_SYS_DIAG:
        if (req->length != 0u) { debug_nak(reply, req->sequence, ACK_LENGTH); break; }
        handle_sys_diag(svc, req, reply);
        break;
    default:
        debug_nak(reply, req->sequence, ACK_UNKNOWN);
        break;
    }
    ++svc->handled;
    if (reply->type == MSG_NAK) ++svc->denied;
}

/* ------------------------------------------------------------------- apply */

static void handle_param_set(DebugService *svc, Owner source, const Frame *req, Frame *reply)
{
    if (req->length != 5u) { debug_nak(reply, req->sequence, ACK_LENGTH); return; }
    const ParamId id = (ParamId)req->payload[0];
    const int32_t value = (int32_t)protocol_u32(req->payload + 1);
    const ParamInfo *info = params_info(id);
    if (info == NULL) { debug_nak(reply, req->sequence, ACK_UNKNOWN); return; }

    /* The PC may tune runtime values; safety and calibration values need the
     * local maintenance authority, whatever the transport. */
    if (info->klass != PARAM_RUNTIME) {
        if (source == OWNER_PC) { debug_nak(reply, req->sequence, ACK_DENIED); return; }
        if (!svc->maintenance) { debug_nak(reply, req->sequence, ACK_DENIED); return; }
    }
    const bool stopped = !safety_active(svc->safety);
    if (!params_set(svc->params, id, value, stopped)) {
        debug_nak(reply, req->sequence, ACK_RANGE);
        return;
    }
    ack(reply, req->sequence, ACK_OK, svc->params->revision);
}

static void handle_param_save(DebugService *svc, const Frame *req, Frame *reply)
{
    if (!safety_active(svc->safety)) {
        if (param_store_save(svc->params)) {
            ack(reply, req->sequence, ACK_OK, svc->params->revision);
        } else {
            debug_nak(reply, req->sequence, ACK_STATE);
        }
        return;
    }
    debug_nak(reply, req->sequence, ACK_STATE);
}

static void handle_motion(DebugService *svc, Owner source, const Frame *req,
                          const SafetyInputs *in, uint32_t now, Frame *reply)
{
    if (!may_control(source)) { debug_nak(reply, req->sequence, ACK_DENIED); return; }
    if (req->length != 4u) { debug_nak(reply, req->sequence, ACK_LENGTH); return; }
    if (svc->safety->owner != source) { debug_nak(reply, req->sequence, ACK_NOT_ARMED); return; }

    const int16_t left = (int16_t)protocol_u16(req->payload);
    const int16_t right = (int16_t)protocol_u16(req->payload + 2);
    if (!safety_motion(svc->safety, *in, source, svc->safety->session,
                       req->sequence, left, right, now)) {
        debug_nak(reply, req->sequence, ACK_STATE);
        return;
    }
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_MOTION_REPLY;
    reply->sequence = req->sequence;
    reply->length = 4u;
    protocol_put_u16(reply->payload, (uint16_t)svc->safety->left);
    protocol_put_u16(reply->payload + 2, (uint16_t)svc->safety->right);
}

static void handle_servo(DebugService *svc, Owner source, const Frame *req,
                         const SafetyInputs *in, uint32_t now, Frame *reply)
{
    if (!may_control(source)) { debug_nak(reply, req->sequence, ACK_DENIED); return; }
    if (req->length != 2u) { debug_nak(reply, req->sequence, ACK_LENGTH); return; }
    const uint16_t pulse = protocol_u16(req->payload);
    if (!safety_servo(svc->safety, *in, source, svc->safety->session, pulse, now)) {
        debug_nak(reply, req->sequence, ACK_STATE);
        return;
    }
    ack(reply, req->sequence, ACK_OK, pulse);
}

static void handle_arm(DebugService *svc, Owner source, const Frame *req,
                       const SafetyInputs *in, uint32_t now, Frame *reply)
{
    if (!may_control(source)) { debug_nak(reply, req->sequence, ACK_DENIED); return; }
    int32_t require_local = 1;
    (void)params_get(svc->params, PARAM_ARM_REQUIRE_LOCAL, &require_local);
    /* LOCAL means a human is pressing the centre key. V1.5.4.2 keeps PC and BLE
     * as remote owners (documented divergence from V3.2 §6.2). PE2 and bus
     * voltage are live conditions; PE3 is only for latched hard faults.
     * PARAM_ARM_REQUIRE_LOCAL is a retained legacy record. */
    const bool local_ack = source == OWNER_LOCAL || require_local == 0;
    if (!safety_arm(svc->safety, *in, source, local_ack, now)) {
        /* Report the actual blocking class: latched hard fault -> PE3; live
         * e-stop/voltage/startup/state -> state; otherwise denied. */
        uint8_t reason = (uint8_t)ACK_DENIED;
        if (svc->safety->state == FAULT && svc->safety->reenable_required) {
            reason = (uint8_t)ACK_REENABLE;
        } else if (svc->safety->state != STANDBY ||
                   (in->estop_monitored && in->estop) ||
                   !in->voltage_valid || !in->power_ok || !in->power_stable ||
                   in->power_wait || !in->outputs_ready) {
            reason = (uint8_t)ACK_STATE;
        }
        debug_nak(reply, req->sequence, reason);
        return;
    }
    ack(reply, req->sequence, ACK_OK, svc->safety->session);
}

static void handle_stop(DebugService *svc, Owner source, const Frame *req, Frame *reply)
{
    /* Stopping is always allowed: the owner check that V1.5.0 had here could
     * refuse a STOP from the port that was watching the machine. */
    (void)source;
    safety_stop(svc->safety);
    ack(reply, req->sequence, ACK_OK, 0u);
}

void debug_apply(DebugService *svc, Owner source, const Frame *req,
                 const SafetyInputs *inputs, uint32_t now, Frame *reply)
{
    memset(reply, 0, sizeof(*reply));
    reply->type = MSG_NAK;
    reply->sequence = req->sequence;
    reply->length = 5u;
    reply->payload[0] = ACK_UNKNOWN;

    switch (req->type) {
    case MSG_PARAM_SET: handle_param_set(svc, source, req, reply); break;
    case MSG_PARAM_SAVE: handle_param_save(svc, req, reply); break;
    case MSG_MOTION: handle_motion(svc, source, req, inputs, now, reply); break;
    case MSG_SERVO: handle_servo(svc, source, req, inputs, now, reply); break;
    case MSG_ARM: handle_arm(svc, source, req, inputs, now, reply); break;
    case MSG_DISARM:
    case MSG_STOP: handle_stop(svc, source, req, reply); break;
    default:
        debug_nak(reply, req->sequence, ACK_UNKNOWN);
        break;
    }

    ++svc->handled;
    if (reply->type == MSG_NAK) ++svc->denied;
}
