#ifndef CHEN_VERSION_H
#define CHEN_VERSION_H

/* Single source of truth for the firmware version.
 *
 * Scheme: MAJOR . MINOR . PATCH
 *   MAJOR  architecture-level change (link layer, task model)
 *   MINOR  feature batch that changes observable behaviour
 *   PATCH  fixes that do not change the interface
 *
 */
#ifndef CHEN_FW_VERSION_MAJOR
#define CHEN_FW_VERSION_MAJOR 0
#endif
#ifndef CHEN_FW_VERSION_MINOR
#define CHEN_FW_VERSION_MINOR 4
#endif
#ifndef CHEN_FW_VERSION_PATCH
#define CHEN_FW_VERSION_PATCH 0
#endif
#ifndef CHEN_FW_VERSION_STR
#define CHEN_FW_VERSION_STR "1.4.0"
#endif

#endif
