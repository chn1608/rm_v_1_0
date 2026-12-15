#ifndef CHEN_SERVICE_FAULTS_H
#define CHEN_SERVICE_FAULTS_H
#include <stdint.h>

/* Latched fault bits. A bit stays set until an explicit, authorised clear so a
 * transient event cannot be hidden by the next good sample.
 *
 * Two classes:
 *   HARD  power is cut, motion is disarmed and only a physical re-enable (PE3)
 *         plus a fresh ARM may resume operation
 *   SOFT  motion is disarmed (the operator must ARM again) but the power
 *         relays may stay closed so a reconnect does not cost a full power
 *         cycle (V3.0 §6.7)
 */
enum {
    FAULT_SELF_TEST = 1u << 0,
    FAULT_INTERLOCK = 1u << 1,
    FAULT_LINK = 1u << 2,        /* link lost for the long window */
    FAULT_TIMEOUT = 1u << 3,     /* MOTION / SERVO command expired */
    FAULT_DEVICE = 1u << 4,
    FAULT_ESTOP = 1u << 5,
    FAULT_POWER = 1u << 6,       /* bus outside the configured window */
    FAULT_PARAM = 1u << 7,
    FAULT_COMM = 1u << 8,
    FAULT_WATCHDOG = 1u << 9,
    FAULT_OVERRUN = 1u << 10,    /* control loop missed its deadline */
    FAULT_STALL = 1u << 11,      /* duty held at full scale too long */
    FAULT_ENCODER = 1u << 12,    /* drive commanded, no counts returned */
    FAULT_RELAY = 1u << 13,      /* sense channel disagrees with the command */
    FAULT_NVM = 1u << 14,        /* parameter block could not be stored */
    FAULT_MOTOR = 1u << 15       /* motor driver/actuator-local failure */
};

/* Bits that require the physical re-enable before anything may move again. */
#define FAULT_HARD_MASK \
    (FAULT_SELF_TEST | FAULT_INTERLOCK | FAULT_DEVICE | FAULT_ESTOP | FAULT_POWER | \
     FAULT_PARAM | FAULT_COMM | FAULT_WATCHDOG | FAULT_RELAY | FAULT_NVM | FAULT_LINK)
/* Bits a new ARM clears by itself. */
#define FAULT_SOFT_MASK (FAULT_TIMEOUT | FAULT_STALL | FAULT_ENCODER | FAULT_OVERRUN | FAULT_MOTOR)

/* Stable short name for telemetry and the LCD fault page. */
const char *fault_name(uint32_t bit);
/* Human readable list of the set bits, space separated, for a debug banner. */
void fault_describe(uint32_t faults, char *out, unsigned capacity);

#endif
