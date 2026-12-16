#ifndef CHEN_APP_APP_H
#define CHEN_APP_APP_H
#include <stdbool.h>
#include "devices.h"
#include "params.h"
#include "protocol.h"
#include "safety.h"
#include "snapshot.h"

/* Application wiring: one owner for the device table, the safety state, the
 * parameter block and the tasks that consume them. */
bool app_init(const Devices *devices, bool can_arm, bool panel_ready);
void app_start(void);

/* The single status snapshot, copied out atomically. Readers on any task get a
 * consistent view; writers are only the control task. */
void app_snapshot(Snapshot *out);
Safety *app_safety(void);
Params *app_params(void);
/* Out-of-band, highest-priority stop request from the LCD/HMI task. The
 * control task consumes it before the blocking acquisition path. */
void app_request_stop(void);

#ifdef CHEN_HOST_TEST
/* Host motor-contract harness only; never compiled into Keil/ARM images. */
void app_control_tick(uint32_t now);
void app_test_frame(Owner source, const Frame *request);
void app_test_motor_diag(Frame *reply);
#endif

#endif
