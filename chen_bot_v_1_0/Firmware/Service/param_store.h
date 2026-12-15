#ifndef CHEN_SERVICE_PARAM_STORE_H
#define CHEN_SERVICE_PARAM_STORE_H
#include <stdbool.h>
#include <stdint.h>
#include "params.h"

/* Parameter persistence, V1.5.4.2 recovery.
 *
 * Record shape (128 bytes): magic, version, slot sequence, revision, 22 values,
 * FNV-1a over bytes 0..119, tail 0xFFFFFFFF.
 *
 * V1.5.4.2 deliberately changes the schema to version 3:
 *   - versions 2 records are VALID DATA but carry unknown calibration/limits
 *     from earlier work; they are preserved on flash and NOT auto-applied;
 *     the board boots with nominal defaults and reports nvm_load_status=LEGACY;
 *   - no boot-time erase/compaction is performed. A full sector keeps its
 *     unique records and save() refuses until an explicit maintenance erase;
 *   - the scan is a pure function over a memory image so fake-flash tests can
 *     prove blank/legacy/CRC/out-of-range/dirty/full behavior on the host.
 *
 * Sector 7 (0x080E0000, last 128 KB) remains the parameter region.
 */
#define PARAM_STORE_BYTES 128u
#define PARAM_STORE_MAGIC 0x434E564Du
#define PARAM_STORE_VERSION 3u
#define PARAM_STORE_BASE 0x080E0000u
#define PARAM_STORE_SECTOR 7u
#define PARAM_STORE_SLOTS (0x20000u / PARAM_STORE_BYTES)   /* 1024 records */

/* Result of the last load/scan; stored in SYS_DIAG. */
typedef enum {
    PARAM_LOAD_BLANK = 0,       /* erased / no valid record; defaults in use */
    PARAM_LOAD_OK = 1,          /* v3 record applied */
    PARAM_LOAD_LEGACY = 2,      /* only v2 records; preserved, not applied */
    PARAM_LOAD_INVALID = 3,     /* dirty/CRC/range invalid only; defaults */
    PARAM_LOAD_FULL = 4,        /* no free append slot (v3 may still be valid) */
    PARAM_LOAD_LEGACY_FULL = 5, /* full of legacy/invalid; no erase performed */
    PARAM_LOAD_NO_FLASH = 6     /* host build / no flash backend */
} ParamLoadStatus;

/* Pure record codec (host tested). Returns the number of bytes written. */
unsigned param_store_build(const Params *params, uint8_t out[PARAM_STORE_BYTES]);
bool param_store_parse(const uint8_t in[PARAM_STORE_BYTES], Params *params);

/* Pure scan of a flash image. Never writes or erases the image.
 * Returns true when a usable v3 record was found and written to *params.
 * `status` and `next_slot` are optional. `slots` is the number of 128-byte
 * records in the image. */
bool param_store_scan(const uint8_t *image, uint32_t slots, Params *params,
                      uint8_t *status, uint32_t *next_slot);

/* Flash access. Without an MCU these return false so the caller falls back to
 * defaults; the codec/scan above stays testable. */
bool param_store_load(Params *params);
bool param_store_save(const Params *params);
/* Explicit maintenance only; never called at boot. */
bool param_store_erase_all(void);
bool param_store_ok(void);
uint32_t param_store_saves(void);
uint8_t param_store_load_status(void);

#endif
