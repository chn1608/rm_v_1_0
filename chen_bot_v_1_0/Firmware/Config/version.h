#ifndef CHEN_VERSION_H
#define CHEN_VERSION_H

/* Single source of truth for the firmware version (V1.5.4.5m1).
 *
 * Scheme: MAJOR . MINOR . PATCH
 *   MAJOR  architecture-level change (link layer, task model)
 *   MINOR  feature batch that changes observable behaviour
 *   PATCH  fixes that do not change the interface
 *
 * Every outward facing number must agree with this file:
 *   - Keil Define CHEN_FW_VERSION_STR
 *   - VERSION reply (0x8B) bytes 0..2
 *   - LCD 软件版本 row
 *   - PC host footer / About box
 *   - Android versionName
 */
#ifndef CHEN_FW_VERSION_MAJOR
#define CHEN_FW_VERSION_MAJOR 1
#endif
#ifndef CHEN_FW_VERSION_MINOR
#define CHEN_FW_VERSION_MINOR 5
#endif
#ifndef CHEN_FW_VERSION_PATCH
#define CHEN_FW_VERSION_PATCH 4
#endif
#ifndef CHEN_FW_VERSION_STR
#define CHEN_FW_VERSION_STR "1.5.4.5m1"
#endif

/* V1.5.4.5: the three-byte VERSION reply stays 1/5/4 for old hosts; the full
 * four-segment identity is carried by the LCD/build manifest. */
#ifndef CHEN_FW_VERSION_ITERATION
#define CHEN_FW_VERSION_ITERATION 5
#endif
#ifndef CHEN_FW_FULL_VERSION_STR
#define CHEN_FW_FULL_VERSION_STR "1.5.4.5m1"
#endif
#ifndef CHEN_FW_VERSION_SUFFIX
#define CHEN_FW_VERSION_SUFFIX "m1"
#endif

/* Packed form used by the HMI: major*1000000 + minor*10000 + patch*100 +
 * iteration. 1.5.4.5 -> 1050405. */
#define CHEN_FW_VERSION_CODE \
    (CHEN_FW_VERSION_MAJOR * 1000000 + CHEN_FW_VERSION_MINOR * 10000 + \
     CHEN_FW_VERSION_PATCH * 100 + CHEN_FW_VERSION_ITERATION)

#endif
