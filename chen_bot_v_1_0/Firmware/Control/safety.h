#ifndef CHEN_CONTROL_SAFETY_H
#define CHEN_CONTROL_SAFETY_H
#include <stdbool.h>
#include <stdint.h>
#include "faults.h"

/* Control authority and safety state machine, V1.5.4.2 recovery.
 *
 * Design goals after the V1.5.4 field regression:
 *   - restore the proven V1.5.3 servo/PC/BLE control path (200 ms non-zero
 *     motion dead-man, 300 ms servo hold, 500 ms/10 s link supervision);
 *   - PE2 is a real, LIVE interlock in RUN/BENCH: opening it immediately
 *     removes motion authority, drops the power request and stops outputs.
 *     Releasing it returns to STANDBY (never auto-ARM); it is not a permanent
 *     lock that demands PE3;
 *   - a bus-voltage fault is LIVE too: it cuts output immediately, keeps the
 *     LCD/PC/BLE diagnostics alive, and clears after a stable good window.
 *     PE3 is not needed for a voltage/estop condition whose cause is gone;
 *   - PE3 is reserved for genuinely latched hard faults (watchdog/boot fault,
 *     10 s link loss, device/interlock/self-test, NVM maintenance lock).
 *     It clears latched faults only when PE2 is healthy and power is good;
 *   - motor-local faults (stall/feedback encoder/motor driver) stop the
 *     motors/chassis but keep a healthy session and steering authority, so a
 *     motor problem cannot take the servo away (fault domain separation);
 *   - the first fault cause is recorded once; a persistent condition is not
 *     counted or acted on every 5 ms tick.
 *
 * States: BOOT -> SELF_TEST -> STANDBY <-> {LOCAL_ACTIVE, REMOTE_ACTIVE}
 *                           \-> FAULT/ESTOP (live or latched)
 */
typedef enum {
    BOOT, SELF_TEST, STANDBY, LOCAL_ACTIVE, REMOTE_ACTIVE, FAULT, ESTOP
} SafetyState;

typedef enum { OWNER_NONE, OWNER_LOCAL, OWNER_BLE, OWNER_PC } Owner;

/* Link supervision stages (V3.0 §6.7). */
enum { LINK_OK = 0, LINK_DEGRADED = 1, LINK_LOST = 2 };

typedef struct {
    bool estop;              /* true = emergency stop asserted (contact open) */
    bool estop_monitored;    /* false when the contact is not wired (SIM) */
    bool interlocks_valid;   /* wiring/interlock chain proven closed */
    bool ble_link;           /* BLE transport considered healthy */
    bool ble_connected;      /* BLE transport initialised */
    bool pc_link;            /* wired PC link considered healthy */
    bool power_ok;           /* latest sample inside the configured window */
    bool voltage_valid;      /* latest bus sample is believable */
    bool power_stable;       /* good samples persisted for the recovery window */
    bool power_bad;          /* power monitor says fault (grace/severe applied) */
    bool power_wait;         /* bounded start-up measurement wait */
    bool outputs_ready;      /* PWM/output hardware initialised */
    uint32_t motion_timeout_ms; /* 0 = use compiled CHEN_MOTION_TIMEOUT_MS */
    uint32_t reported_faults;
} SafetyInputs;

typedef struct {
    SafetyState state;
    Owner owner;
    uint32_t faults;
    uint32_t motor_faults;   /* subset of faults; motor-local, not global */
    uint32_t first_fault;    /* first fault bits since boot (diagnostic) */
    uint32_t first_fault_ms;
    uint32_t session;
    uint32_t last_motion_ms;
    uint32_t last_arm_ms;
    uint32_t last_servo_ms;
    uint32_t reenable_ms;
    uint32_t link_lost_ms;
    uint16_t seq;
    int16_t left, right;
    uint16_t servo_us;
    bool first_fault_valid;
    bool have_seq;
    bool servo_valid;
    bool motion_permitted;
    bool motion_timeout_armed;
    bool reenable_ok;        /* a PE3 press was seen and not consumed */
    bool reenable_required;  /* diagnostic: latched hard fault needs PE3 */
    bool link_watch;         /* a remote session is being supervised */
    Owner link_owner;
    bool want_power;
    uint8_t link_stage;
    uint32_t arm_count, trip_count;
} Safety;

void safety_begin(Safety *s);
void safety_note_boot_faults(Safety *s, uint32_t faults);
void safety_self_test(Safety *s, bool passed);
/* PE3: clear latched hard faults when the live conditions are healthy. */
bool safety_reenable(Safety *s, bool estop_ok, bool interlocks_ok, uint32_t now);
bool safety_reenable_checked(Safety *s, bool estop_ok, bool interlocks_ok,
                             bool power_ok, uint32_t now);
void safety_step(Safety *s, SafetyInputs in, uint32_t now);
void safety_stop(Safety *s);
/* Latched global faults; `now` is used for the first-fault timestamp. */
void safety_trip(Safety *s, uint32_t faults);
void safety_trip_at(Safety *s, uint32_t faults, uint32_t now);
/* Soft/global faults (timeout/overrun): motion disarmed, power may stay. */
void safety_soft_fault(Safety *s, uint32_t faults);
void safety_soft_fault_at(Safety *s, uint32_t faults, uint32_t now);
/* Motor-local faults: stop motor/chassis, keep session + steering authority. */
void safety_motor_fault(Safety *s, uint32_t faults);
void safety_motor_fault_at(Safety *s, uint32_t faults, uint32_t now);
bool safety_clear(Safety *s, SafetyInputs in, bool local_ack, uint32_t now);

bool safety_arm(Safety *s, SafetyInputs in, Owner owner, bool local_ack, uint32_t now);
void safety_disarm(Safety *s);

bool safety_motion(Safety *s, SafetyInputs in, Owner owner, uint32_t session,
                   uint16_t seq, int16_t left, int16_t right, uint32_t now);
bool safety_servo(Safety *s, SafetyInputs in, Owner owner, uint32_t session,
                  uint16_t pulse_us, uint32_t now);

bool safety_active(const Safety *s);
bool safety_want_power(const Safety *s);
bool safety_motor_faulted(const Safety *s);
uint8_t safety_link_stage(const Safety *s);
const char *safety_state_name(SafetyState state);
const char *owner_name(Owner owner);

#endif
