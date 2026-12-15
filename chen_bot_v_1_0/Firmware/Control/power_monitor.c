#include "power_monitor.h"
#include <string.h>

void power_monitor_init(PowerMonitor *pm, uint32_t now, uint32_t startup_wait_ms,
                        uint32_t invalid_grace_ms, uint32_t recovery_ms)
{
    if (pm == NULL) return;
    memset(pm, 0, sizeof(*pm));
    pm->startup_since = now;
    pm->startup_wait_ms = startup_wait_ms;
    pm->invalid_grace_ms = invalid_grace_ms;
    pm->recovery_ms = recovery_ms;
    pm->startup_waiting = startup_wait_ms != 0u;
    pm->last_valid_ms = 0u;
}

void power_monitor_step(PowerMonitor *pm, bool sample_valid, int32_t mv, uint32_t now,
                        int32_t min_mv, int32_t max_mv)
{
    if (pm == NULL) return;
    const bool in_range = sample_valid && mv >= min_mv && mv <= max_mv;
    pm->sample_valid = sample_valid;
    pm->sample_good = in_range;

    if (sample_valid) {
        pm->invalid_count = 0u;
        pm->ever_valid = true;
        pm->last_valid_ms = now;
        if (!pm->filter_valid) {
            pm->filtered_mv = mv;
            pm->filter_valid = true;
        } else {
            /* Display/diagnostic EMA only (1/4); safety uses the raw value. */
            pm->filtered_mv += (mv - pm->filtered_mv) / 4;
        }
    }

    if (in_range) {
        if (!pm->good_active) {
            pm->good_active = true;
            pm->good_since = now;
            pm->good_count = 0u;
        }
        if (pm->good_count < 255u) ++pm->good_count;
        if (now - pm->good_since >= pm->recovery_ms) {
            pm->power_stable = true;
            pm->startup_waiting = false;
        }
        pm->invalid_active = false;
        pm->invalid_since = 0u;
        if (!pm->startup_waiting) pm->power_bad = false;
    } else {
        if (!sample_valid && pm->invalid_count < 255u) ++pm->invalid_count;
        pm->power_stable = false;
        pm->good_active = false;
        pm->good_count = 0u;
        pm->good_since = 0u;

        if (sample_valid) {
            /* A believable measurement outside the window is severe: no
             * averaging or grace may hide it. */
            pm->power_bad = true;
            pm->startup_waiting = false;
            pm->invalid_active = false;
            pm->invalid_since = 0u;
        } else if (!pm->startup_waiting) {
            if (!pm->invalid_active) {
                pm->invalid_active = true;
                pm->invalid_since = now;
            }
            if (now - pm->invalid_since >= pm->invalid_grace_ms) pm->power_bad = true;
        } else {
            /* Startup: no sample yet. Keep the bounded wait and diagnostics
             * alive; timeout below turns this into an explained power fault. */
            if (!pm->invalid_active) {
                pm->invalid_active = true;
                pm->invalid_since = now;
            }
            pm->power_bad = false;
        }
    }

    if (pm->startup_waiting && now - pm->startup_since >= pm->startup_wait_ms) {
        pm->startup_waiting = false;
        if (!pm->power_stable && !in_range) pm->power_bad = true;
    }
}

uint32_t power_monitor_age_ms(const PowerMonitor *pm, uint32_t now)
{
    if (pm == NULL || !pm->ever_valid) return POWER_MONITOR_AGE_UNKNOWN;
    return now - pm->last_valid_ms;
}
