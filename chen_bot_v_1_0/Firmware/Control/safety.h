#ifndef CHEN_CONTROL_SAFETY_H
#define CHEN_CONTROL_SAFETY_H
#include <stdbool.h>
#include <stdint.h>
#include "faults.h"

/* Control authority and safety state machine, V1.5.4.
 *
 * V1.5.1 grants the wired PC link (USART1) the same remote authority as BLE:
 * it may arm, disarm, and drive motion/servo under the same timeout and
 * link-supervision rules. Each owner supervises its own link.
 *
 * V1.5.4 restores the V3.2 safety-chain policy while keeping the successful
 * servo/PC/BLE paths:
 *   - PE2 (NC2) is an interlock again in RUN/BENCH: opening it latches ESTOP,
 *     drops motion authority and power, and requires a fresh PE3 release.
 *   - PE3 is required after boot/reset, a latched hard fault, a long link loss
 *     or a link recovery, and after an emergency-stop release. A normal STOP
 *     or a soft fault (timeout/stall/encoder) can be followed by ARM without
 *     another PE3 press, matching V3.2's four-case re-enable discipline.
 *   - the 200 ms motion dead-man still runs only while a non-zero motion
 *     command is active; (0,0) clears it and an armed idle session does not
 *     time out (documented V1.5.3 behaviour retained).
 *
 *   BOOT -> SELF_TEST -> STANDBY <-> {LOCAL_ACTIVE, REMOTE_ACTIVE}
 *                            \-> FAULT (latched hard fault)
 *
 * Rules that the rest of the firmware relies on:
 *   - only one owner may drive motion at a time, granted only by safety_arm()
 *   - a link loss degrades in two stages (V3.0 §6.7): motion stops at 500 ms
 *     but the relays stay closed; at 10 s the power is cut and the fault latches
 *   - soft faults (command timeout, stall, encoder) disarm but keep power and
 *     are cleared by the next successful arm
 *   - a new session id is issued on every arm, so replayed frames cannot move
 *     the robot and a reconnect never resumes an old command
 */
typedef enum {
    BOOT, SELF_TEST, STANDBY, LOCAL_ACTIVE, REMOTE_ACTIVE, FAULT, ESTOP
} SafetyState;

typedef enum { OWNER_NONE, OWNER_LOCAL, OWNER_BLE, OWNER_PC } Owner;

/* Link supervision stages (V3.0 §6.7). */
enum { LINK_OK = 0, LINK_DEGRADED = 1, LINK_LOST = 2 };

typedef struct {
    bool estop;              /* true = emergency stop asserted (contact open) */
    bool estop_monitored;    /* false when the contact is not wired (BENCH/SIM) */
    bool interlocks_valid;   /* wiring/interlock chain proven closed */
    bool ble_link;           /* BLE transport considered healthy */
    bool ble_connected;      /* BLE transport initialised */
    bool pc_link;            /* wired PC link considered healthy */
    bool power_ok;           /* battery inside the configured window */
    bool voltage_valid;      /* the bus measurement is believable */
    uint32_t motion_timeout_ms; /* 0 = use compiled CHEN_MOTION_TIMEOUT_MS */
    uint32_t reported_faults;
} SafetyInputs;

typedef struct {
    SafetyState state;
    Owner owner;
    uint32_t faults;
    uint32_t session;
    uint32_t last_motion_ms;
    uint32_t last_arm_ms;
    uint32_t last_servo_ms;
    uint32_t reenable_ms;
    uint32_t link_lost_ms;
    uint16_t seq;
    int16_t left, right;
    uint16_t servo_us;
    bool have_seq;
    bool servo_valid;
    bool motion_permitted;
    bool motion_timeout_armed; /* a non-zero MOTION is being commanded */
    bool reenable_ok;        /* a physical re-enable was pressed and not consumed */
    bool reenable_required;  /* a fresh PE3 confirmation is required before ARM */
    bool link_watch;         /* a remote session is being supervised */
    Owner link_owner;        /* which remote link is supervised */
    bool want_power;         /* relay request derived from the state */
    uint8_t link_stage;
    uint32_t arm_count, trip_count;
} Safety;

void safety_begin(Safety *s);
/* Faults found before the first tick (watchdog reset, bad parameter block). */
void safety_note_boot_faults(Safety *s, uint32_t faults);
void safety_self_test(Safety *s, bool passed);
/* Physical re-enable (PE3). Only accepted while not active; clears latched
 * hard faults, clears motion/servo commands and returns to STANDBY. Callers
 * pass the real PE2 state (!estop). */
bool safety_reenable(Safety *s, bool estop_ok, bool interlocks_ok, uint32_t now);
void safety_step(Safety *s, SafetyInputs in, uint32_t now);
void safety_stop(Safety *s);
/* Latch a hard fault: power cut, motion disarmed, re-enable required. */
void safety_trip(Safety *s, uint32_t faults);
/* Latch a soft fault: motion disarmed, power may stay closed. */
void safety_soft_fault(Safety *s, uint32_t faults);
bool safety_clear(Safety *s, SafetyInputs in, bool local_ack, uint32_t now);

/* Request control. `local_ack` is the physical confirmation (centre key) for a
 * local owner. RUN/BENCH require PE2 healthy, a valid bus voltage and no
 * outstanding PE3 re-enable request. */
bool safety_arm(Safety *s, SafetyInputs in, Owner owner, bool local_ack, uint32_t now);
void safety_disarm(Safety *s);

/* Motor command. Rejected unless this owner holds the current session and the
 * sequence number advances. Also refreshes the motion heartbeat. */
bool safety_motion(Safety *s, SafetyInputs in, Owner owner, uint32_t session,
                   uint16_t seq, int16_t left, int16_t right, uint32_t now);

/* Steering command, gated by the same authority as motion. */
bool safety_servo(Safety *s, SafetyInputs in, Owner owner, uint32_t session,
                  uint16_t pulse_us, uint32_t now);

bool safety_active(const Safety *s);
bool safety_want_power(const Safety *s);
uint8_t safety_link_stage(const Safety *s);
const char *safety_state_name(SafetyState state);
const char *owner_name(Owner owner);

#endif
