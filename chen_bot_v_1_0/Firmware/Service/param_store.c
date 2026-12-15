#include "param_store.h"
#include "board.h"
#include "features.h"
#include <string.h>

#if defined(STM32H723xx)
#include "stm32h7xx_hal.h"
#endif

#define RECORD_HEAD 16u
#define RECORD_CRC_OFFSET (PARAM_STORE_BYTES - 8u)
#define RECORD_TAIL (PARAM_STORE_BYTES - 4u)
#define PARAM_STORE_LEGACY_VERSION 2u

static uint32_t fnv1a(const uint8_t *data, unsigned length)
{
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < length; ++i) {
        hash ^= data[i];
        hash *= 16777619u;
    }
    return hash;
}

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

unsigned param_store_build(const Params *params, uint8_t out[PARAM_STORE_BYTES])
{
    if (params == NULL || out == NULL) return 0u;
    memset(out, 0xFF, PARAM_STORE_BYTES);
    put_u32(out + 0, PARAM_STORE_MAGIC);
    put_u32(out + 4, PARAM_STORE_VERSION);
    put_u32(out + 8, 0u);                        /* sequence set by the driver */
    put_u32(out + 12, params->revision);
    memcpy(out + RECORD_HEAD, params->value, sizeof(params->value));
    put_u32(out + RECORD_CRC_OFFSET, fnv1a(out, RECORD_CRC_OFFSET));
    put_u32(out + RECORD_TAIL, 0xFFFFFFFFu);
    return PARAM_STORE_BYTES;
}

bool param_store_parse(const uint8_t in[PARAM_STORE_BYTES], Params *params)
{
    if (in == NULL || params == NULL) return false;
    if (get_u32(in + 0) != PARAM_STORE_MAGIC) return false;
    if (get_u32(in + 4) != PARAM_STORE_VERSION) return false;
    if (get_u32(in + RECORD_TAIL) != 0xFFFFFFFFu) return false;
    if (get_u32(in + RECORD_CRC_OFFSET) != fnv1a(in, RECORD_CRC_OFFSET)) return false;

    Params candidate;
    memset(&candidate, 0, sizeof(candidate));
    memcpy(candidate.value, in + RECORD_HEAD, sizeof(candidate.value));
    candidate.revision = get_u32(in + 12);
    candidate.crc = params_block_crc(&candidate);
    /* CRC proves integrity only; range checking prevents an image from another
     * firmware/layout from becoming live. Calibration trust is handled in app. */
    if (!params_self_check(&candidate)) return false;
    *params = candidate;
    return true;
}

/* ------------------------------------------------------------------- scan */

bool param_store_scan(const uint8_t *image, uint32_t slots, Params *params,
                      uint8_t *status, uint32_t *next_slot)
{
    if (image == NULL || params == NULL || slots == 0u) {
        if (status != NULL) *status = (uint8_t)PARAM_LOAD_NO_FLASH;
        if (next_slot != NULL) *next_slot = 0u;
        return false;
    }

    Params best;
    memset(&best, 0, sizeof(best));
    bool found = false;
    uint32_t legacy = 0u;
    uint32_t invalid = 0u;
    uint32_t first_empty = slots;
    bool have_empty = false;

    for (uint32_t slot = 0u; slot < slots; ++slot) {
        const uint8_t *p = image + (uint32_t)slot * PARAM_STORE_BYTES;
        if (p[0] == 0xFFu) {
            if (!have_empty) {
                have_empty = true;
                first_empty = slot;
            }
            continue;
        }
        Params candidate;
        if (param_store_parse(p, &candidate)) {
            best = candidate;
            found = true;
        } else if (get_u32(p + 0) == PARAM_STORE_MAGIC &&
                   get_u32(p + 4) == PARAM_STORE_LEGACY_VERSION) {
            ++legacy;
        } else {
            ++invalid;
        }
    }

    const uint32_t next = have_empty ? first_empty : slots;
    if (next_slot != NULL) *next_slot = next;

    if (found) {
        *params = best;
        if (status != NULL) {
            *status = (uint8_t)((next >= slots) ? PARAM_LOAD_FULL : PARAM_LOAD_OK);
        }
        return true;
    }
    if (legacy != 0u) {
        if (status != NULL) {
            *status = (uint8_t)((next >= slots) ? PARAM_LOAD_LEGACY_FULL : PARAM_LOAD_LEGACY);
        }
        return false;
    }
    if (status != NULL) {
        *status = (uint8_t)((invalid != 0u) ? ((next >= slots) ? PARAM_LOAD_FULL : PARAM_LOAD_INVALID)
                                           : PARAM_LOAD_BLANK);
    }
    return false;
}

/* ------------------------------------------------------------------- flash */

static bool store_ok;
static uint32_t save_count;
static uint8_t load_status = (uint8_t)PARAM_LOAD_NO_FLASH;

bool param_store_ok(void) { return store_ok; }
uint32_t param_store_saves(void) { return save_count; }
uint8_t param_store_load_status(void) { return load_status; }

#if defined(STM32H723xx) && CHEN_FEATURE_PARAM_NVM

static uint32_t next_slot;
static __attribute__((aligned(32))) uint8_t save_record[PARAM_STORE_BYTES];

static bool record_valid_at(uint32_t slot, Params *out)
{
    const uint8_t *flash = (const uint8_t *)(PARAM_STORE_BASE + slot * PARAM_STORE_BYTES);
    if (flash[0] == 0xFFu) return false;
    uint8_t copy[PARAM_STORE_BYTES];
    memcpy(copy, flash, sizeof(copy));
    return param_store_parse(copy, out);
}

static bool flash_erase_sector(void)
{
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS_BANK1);
    HAL_FLASH_Unlock();
    FLASH_EraseInitTypeDef erase = {0};
    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Banks = FLASH_BANK_1;
    erase.Sector = PARAM_STORE_SECTOR;
    erase.NbSectors = 1u;
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
    uint32_t error = 0u;
    const bool ok = HAL_FLASHEx_Erase(&erase, &error) == HAL_OK;
    HAL_FLASH_Lock();
    return ok;
}

bool param_store_load(Params *params)
{
    if (params == NULL) return false;
    uint8_t status = (uint8_t)PARAM_LOAD_INVALID;
    uint32_t next = 0u;
    Params best;
    memset(&best, 0, sizeof(best));
    /* Read-only scan of the real flash image. No erase/compaction happens at
     * boot: a full or legacy sector is diagnosed, never silently destroyed. */
    const uint8_t *image = (const uint8_t *)(uintptr_t)PARAM_STORE_BASE;
    const bool found = param_store_scan(image, PARAM_STORE_SLOTS, &best, &status, &next);
    load_status = status;
    next_slot = next;
    store_ok = found;
    if (found) *params = best;
    return found;
}

bool param_store_save(const Params *params)
{
    if (params == NULL) return false;
    if (next_slot >= PARAM_STORE_SLOTS) {
        /* Full: keep the existing records. An explicit maintenance erase is
         * required; never erase at boot or on a failed save. */
        store_ok = false;
        return false;
    }

    /* The H723 programs 256-bit flash words; both the destination and source
     * buffer must be 32-byte aligned. Only the control task calls this. */
    (void)param_store_build(params, save_record);
    put_u32(save_record + 8, next_slot + 1u);
    put_u32(save_record + RECORD_CRC_OFFSET, fnv1a(save_record, RECORD_CRC_OFFSET));

    const uint32_t address = PARAM_STORE_BASE + next_slot * PARAM_STORE_BYTES;
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS_BANK1);
    HAL_FLASH_Unlock();
    bool ok = true;
    for (unsigned offset = 0; offset < PARAM_STORE_BYTES; offset += 32u) {
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_FLASHWORD, address + offset,
                              (uint32_t)(uintptr_t)&save_record[offset]) != HAL_OK) {
            ok = false;
            break;
        }
    }
    HAL_FLASH_Lock();
    if (!ok) {
        store_ok = false;
        return false;
    }

    Params check;
    ok = record_valid_at(next_slot, &check);
    store_ok = ok;
    if (ok) {
        ++next_slot;
        ++save_count;
        if (next_slot >= PARAM_STORE_SLOTS) load_status = (uint8_t)PARAM_LOAD_FULL;
    }
    return ok;
}

bool param_store_erase_all(void)
{
    const bool ok = flash_erase_sector();
    if (ok) {
        next_slot = 0u;
        store_ok = false;
        load_status = (uint8_t)PARAM_LOAD_BLANK;
    }
    return ok;
}

#else

bool param_store_load(Params *params) { (void)params; store_ok = false; load_status = (uint8_t)PARAM_LOAD_NO_FLASH; return false; }
bool param_store_save(const Params *params) { (void)params; store_ok = false; return false; }
bool param_store_erase_all(void) { store_ok = false; return false; }

#endif
