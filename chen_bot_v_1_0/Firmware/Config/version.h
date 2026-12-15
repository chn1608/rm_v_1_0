#ifndef CHEN_VERSION_H
#define CHEN_VERSION_H

/* Single source of truth for the firmware version (V1.5.4.2 recovery).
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
#define CHEN_FW_VERSION_STR "1.5.4.2"
#endif
/* Full externally visible version string, including the motor-series
 * iteration suffix (V1.5.4, V1.5.4.1, ...). The 3-byte VERSION reply and the
 * 32-bit version code can only carry major/minor/patch; BUILD_INFO (0x12)
 * returns this string so iteration numbers never have to be squeezed into an
 * unrelated field. */
#ifndef CHEN_FW_FULL_VERSION_STR
#define CHEN_FW_FULL_VERSION_STR "1.5.4.2"
#endif

/* Packed form used by the HMI: major*1000000 + minor*10000 + patch*100 +
 * iteration. V1.5.4.2 -> 1050402; the LCD can then show V1.5.4.2 while the
 * three-byte VERSION reply remains 1/5/4 for old hosts. */
#ifndef CHEN_FW_VERSION_ITERATION
#define CHEN_FW_VERSION_ITERATION 2
#endif
#define CHEN_FW_VERSION_CODE \
    (CHEN_FW_VERSION_MAJOR * 1000000 + CHEN_FW_VERSION_MINOR * 10000 + \
     CHEN_FW_VERSION_PATCH * 100 + CHEN_FW_VERSION_ITERATION)

#endif
