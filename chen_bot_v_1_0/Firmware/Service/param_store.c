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
    /* Range checking is what turns a "valid record" into a "usable record":
     * a flash image written by a different firmware version can pass the CRC
     * and still hold values this build must not accept. */
    if (!params_self_check(&candidate)) return false;
    *params = candidate;
    return true;
}

/* ------------------------------------------------------------------- flash */

static bool store_ok;
static uint32_t save_count;

bool param_store_ok(void) { return store_ok; }
uint32_t param_store_saves(void) { return save_count; }

#if defined(STM32H723xx) && CHEN_FEATURE_PARAM_NVM

static uint32_t next_slot;
static __attribute__((aligned(32))) uint8_t save_record[PARAM_STORE_BYTES];

static bool record_valid_at(uint32_t slot, Params *out)
{
    const uint8_t *flash = (const uint8_t *)(PARAM_STORE_BASE + slot * PARAM_STORE_BYTES);
    /* Erased flash starts with 0xFF; skip the CRC work for empty slots. */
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

    Params best;
    memset(&best, 0, sizeof(best));
    bool found = false;
    uint32_t last = 0u;
    uint32_t scan = 0u;
    for (uint32_t slot = 0u; slot < PARAM_STORE_SLOTS; ++slot) {
        Params candidate;
        if (record_valid_at(slot, &candidate)) {
            best = candidate;
            found = true;
            last = slot + 1u;
        } else {
            const uint8_t *flash = (const uint8_t *)(PARAM_STORE_BASE + slot * PARAM_STORE_BYTES);
            if (flash[0] == 0xFFu) {       /* first empty slot: stop scanning */
                scan = slot;
                break;
            }
            scan = slot + 1u;
        }
    }
    if (!found && scan >= PARAM_STORE_SLOTS) {
        /* The whole sector is used but nothing parses: reclaim it now, while
         * the scheduler and the watchdog are still stopped. */
        if (!flash_erase_sector()) {
            store_ok = false;
            return false;
        }
        scan = 0u;
    }
    /* V1.5.4: the selected record must actually become the live parameter
     * block. V1.5.3 only set store_ok/next_slot and silently kept defaults. */
    if (found) *params = best;
    /* The first erased slot is the only safe append target. A dirty slot after
     * the last valid record must not be overwritten in place. */
    next_slot = scan;
    if (found && next_slot >= PARAM_STORE_SLOTS) {
        /* Sector full of valid records: compact at boot, before the scheduler
         * and IWDG start, so saving is not permanently disabled. */
        if (!flash_erase_sector()) {
            store_ok = false;
            return found;
        }
        next_slot = 0u;
        if (!param_store_save(&best)) {
            store_ok = false;
            return found;
        }
    }
    (void)last;
    store_ok = found;
    return found;
}

bool param_store_save(const Params *params)
{
    if (params == NULL) return false;
    if (next_slot >= PARAM_STORE_SLOTS) {
        /* Full: the next boot compacts the sector. Refusing here keeps the save
         * path free of a 1-2 s erase that the 500 ms watchdog cannot tolerate. */
        store_ok = false;
        return false;
    }

    /* The H723 programs 256 bit flash words; both the destination and the
     * source buffer must be 32 byte aligned. An automatic object cannot carry
     * that alignment on the stack, so the buffer is static. Only the control
     * task calls this function. */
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

    /* Verify from flash, not from the buffer that was just written. */
    Params check;
    ok = record_valid_at(next_slot, &check);
    store_ok = ok;
    if (ok) {
        ++next_slot;
        ++save_count;
    }
    return ok;
}

#else

bool param_store_load(Params *params) { (void)params; store_ok = false; return false; }
bool param_store_save(const Params *params) { (void)params; store_ok = false; return false; }

#endif
