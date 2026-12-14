#ifndef CHEN_SERVICE_PARAM_STORE_H
#define CHEN_SERVICE_PARAM_STORE_H
#include <stdbool.h>
#include <stdint.h>
#include "params.h"

/* Parameter persistence, V1.5.1.
 *
 * The record is exactly 128 bytes (four 256-bit flash words on the H723).
 * Layout, little endian:
 *
 *   0   4   magic 'CHEN' as 0x434E564D
 *   4   4   record version (2)
 *   8   4   slot sequence (1 based; the highest valid slot wins)
 *   12  4   parameter revision at save time
 *   16  104 the parameter value array
 *   120 4   FNV-1a over bytes 0..119
 *   124 4   0xFFFFFFFF
 *
 * Sector 7 (0x080E0000, the last 128 KB) is reserved for these records and is
 * deliberately outside the code load region. A save *appends* a record to the
 * next free slot instead of erasing the sector: a 128-byte program takes about
 * a millisecond, while a sector erase blocks the flash for one to two seconds
 * and would trip the 500 ms watchdog. The sector is only erased at boot, before
 * the scheduler and the watchdog start, and only when it is full.
 */
#define PARAM_STORE_BYTES 128u
#define PARAM_STORE_MAGIC 0x434E564Du
/* V1.5.1 removed the K1/K2 calibration entries: the record shape changed.
 * Version 1 records are rejected instead of being read into the wrong fields. */
#define PARAM_STORE_VERSION 2u
#define PARAM_STORE_BASE 0x080E0000u
#define PARAM_STORE_SECTOR 7u
#define PARAM_STORE_SLOTS (0x20000u / PARAM_STORE_BYTES)   /* 1024 records */

/* Pure record codec (host tested). Returns the number of bytes written. */
unsigned param_store_build(const Params *params, uint8_t out[PARAM_STORE_BYTES]);
bool param_store_parse(const uint8_t in[PARAM_STORE_BYTES], Params *params);

/* Flash access. Without an MCU these return false so the caller falls back to
 * defaults; the codec above stays testable. */
bool param_store_load(Params *params);
bool param_store_save(const Params *params);
/* True when the last save or load touched the flash successfully. */
bool param_store_ok(void);
uint32_t param_store_saves(void);

#endif
