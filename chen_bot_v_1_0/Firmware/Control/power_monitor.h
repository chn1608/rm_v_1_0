#ifndef CHEN_CONTROL_POWER_MONITOR_H
#define CHEN_CONTROL_POWER_MONITOR_H
#include <stdbool.h>
#include <stdint.h>

/* Bus-voltage qualification for the V1.5.4.2 recovery firmware.
 *
 * The ADC driver owns acquisition; this small pure module owns the policy
 * that the application and tests can exercise without HAL:
 *
 *   - start-up: bounded measurement wait (default 500 ms). No output may be
 *     enabled while waiting. A valid sample is shown; a severe out-of-range
 *     sample ends the wait early and faults immediately. Running out of the
 *     wait with no good sample faults, but does not erase diagnostics or
 *     block the LCD/PC/BLE.
 *   - run-time: an out-of-range sample faults immediately; a missed/invalid
 *     sample is tolerated for a short grace window (default 20 ms) so one
 *     ADC timeout does not stop a healthy session, then faults.
 *   - recovery: the fault clears only after good samples persist for the
 *     recovery window (default 100 ms). It never clears back to ARMED and
 *     never bypasses PE2 or the physical emergency stop.
 *
 * The unfiltered computed value is used for safety decisions. The EMA value is
 * for display/diagnostics only and is never allowed to hide a severe fault.
 */
#define POWER_MONITOR_STARTUP_WAIT_MS 500u
#define POWER_MONITOR_INVALID_GRACE_MS 20u
#define POWER_MONITOR_RECOVER_MS 100u
#define POWER_MONITOR_AGE_UNKNOWN 0xFFFFFFFFu

typedef struct {
    uint32_t startup_since;
    uint32_t last_valid_ms;
    uint32_t good_since;
    uint32_t invalid_since;
    uint32_t startup_wait_ms;
    uint32_t invalid_grace_ms;
    uint32_t recovery_ms;

    int32_t filtered_mv;
    bool filter_valid;
    bool ever_valid;
    bool sample_valid;
    bool sample_good;
    bool power_stable;
    bool power_bad;
    bool startup_waiting;
    bool good_active;
    bool invalid_active;
    uint8_t good_count;
    uint8_t invalid_count;
} PowerMonitor;

void power_monitor_init(PowerMonitor *pm, uint32_t now, uint32_t startup_wait_ms,
                        uint32_t invalid_grace_ms, uint32_t recovery_ms);
/* Feed one control-tick sample. `min_mv`/`max_mv` are the effective limits. */
void power_monitor_step(PowerMonitor *pm, bool sample_valid, int32_t mv, uint32_t now,
                        int32_t min_mv, int32_t max_mv);
/* Age of the latest valid ADC sample; POWER_MONITOR_AGE_UNKNOWN if none. */
uint32_t power_monitor_age_ms(const PowerMonitor *pm, uint32_t now);

#endif
