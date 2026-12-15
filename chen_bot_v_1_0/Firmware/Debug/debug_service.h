#ifndef CHEN_DEBUG_DEBUG_SERVICE_H
#define CHEN_DEBUG_DEBUG_SERVICE_H
#include <stdbool.h>
#include <stdint.h>
#include "params.h"
#include "protocol.h"
#include "safety.h"
#include "snapshot.h"

/* Protocol application layer, V1.5.4.
 *
 * The task model matters here (V1.5.0 §7.2): only the control task may change
 * motion, authority or the power request. The service is therefore split.
 *
 *   debug_inline()  read-only commands (status, health, version, faults, param
 *                   read, ping) answered by the communication task from the
 *                   published snapshot. No shared state is written.
 *   debug_apply()   state changing commands (arm, disarm, stop, motion, servo,
 *                   param set/save) applied by the control task with the real
 *                   safety inputs it gathered that tick. Nothing is faked: the
 *                   interlock, link and voltage flags come from the board.
 *
 * Permission matrix (see docs/PROTOCOL.md):
 *
 *   source        status/health/version   param get   param set      arm/motion   servo
 *   OWNER_PC      yes                     yes         runtime only   yes          yes
 *   OWNER_BLE     yes                     yes         no             yes          yes
 *   OWNER_LOCAL   yes                     yes         maintenance    yes          yes
 *
 * V1.5.1/V1.5.4: the PC link is a wired remote (same ARM/MOTION/SERVO/STOP
 * rights as BLE, still gated by PE2 estop, PE3 re-enable policy, command
 * timeout and PC-link supervision). Safety/calibration parameter writes stay
 * local-only; runtime values may be tuned from PC. V1.5.4 deliberately keeps
 * PC/BLE remote ownership although V3.2 §6.2 describes a single remote owner.
 * STOP/DISARM are accepted from every source and never wait behind the queue.
 */
typedef struct {
    Params *params;
    Safety *safety;
    Snapshot *snapshot;
    void (*read_snapshot)(Snapshot *out); /* atomic copy; NULL falls back to snapshot */
    uint8_t version_major;
    uint8_t version_minor;
    uint8_t version_patch;
    bool maintenance;        /* local maintenance authority (LCD settings page) */
    uint32_t handled;
    uint32_t denied;
    uint32_t bad_length;
} DebugService;

void debug_init(DebugService *svc, Params *params, Safety *safety, Snapshot *snapshot,
                void (*read_snapshot)(Snapshot *out));

/* True when the command may be answered directly from the snapshot. */
bool debug_is_inline(uint8_t type);
void debug_inline(DebugService *svc, Owner source, const Frame *request, Frame *reply);

/* Applies a state changing command. `inputs` and `now` come from the control
 * task, so authority decisions see the same measurements the safety step used. */
void debug_apply(DebugService *svc, Owner source, const Frame *request,
                 const SafetyInputs *inputs, uint32_t now, Frame *reply);

/* Reusable NAK builder for callers that need to reject a frame early. */
void debug_nak(Frame *reply, uint16_t sequence, uint8_t reason);

/* ACK/NAK reason codes, shared with the PC and Android clients. */
enum {
    ACK_OK = 0,
    ACK_DENIED = 1,
    ACK_RANGE = 2,
    ACK_UNKNOWN = 3,
    ACK_LENGTH = 4,
    ACK_NOT_ARMED = 5,
    ACK_STATE = 6,
    ACK_REENABLE = 7
};

#endif
