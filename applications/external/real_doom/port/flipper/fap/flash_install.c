// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: install the engine image into the free internal flash gap.
 *
 * Stock firmware no longer links its flash write functions, so this mirrors
 * the locking protocol of furi_hal_flash.c (core2 mutex, HSEM 2/6/7). The one
 * piece apps cannot reach is SHCI_C2_FLASH_EraseActivity, which lets the radio
 * core schedule around an erase; erasing is therefore only done with Bluetooth
 * off, when the radio core has nothing to schedule. Verified on 1.5.1-rc with
 * tools/flashexec.
 */

#include <furi.h>
#include <furi_hal.h>
#include <stm32wbxx.h>
#include <stm32wbxx_ll_hsem.h>

#include "flash_install.h"
#include "fzwad.h"

#define TAG "DoomFlash"

#define PAGE_SIZE 4096U
#define GAP_END   0x080D7000U // first page of the secure radio area on 1.5.1-rc

#define SEM_FLASH      2 // CFG_HW_FLASH_SEMID
#define SEM_BLOCK_CPU1 6 // CFG_HW_BLOCK_FLASH_REQ_BY_CPU1_SEMID
#define SEM_BLOCK_CPU2 7 // CFG_HW_BLOCK_FLASH_REQ_BY_CPU2_SEMID

#define FLASH_KEY1 0x45670123U
#define FLASH_KEY2 0xCDEF89ABU
#define SR_ERRORS                                                                              \
    (FLASH_SR_OPERR | FLASH_SR_PROGERR | FLASH_SR_WRPERR | FLASH_SR_PGAERR | FLASH_SR_SIZERR | \
     FLASH_SR_PGSERR | FLASH_SR_MISERR | FLASH_SR_FASTERR | FLASH_SR_RDERR | FLASH_SR_OPTVERR)

// Firmware builds whose code is known to end below FZ_IMAGE_ADDRESS.
static const char* const known_firmware[] = {"1.5.1-rc", "1.5.1"}; // both end at 0x080BC4xx
#define OVERRIDE_FILE EXT_PATH("apps_data/flipper_doom/allow_any_firmware")

static __FuriCriticalInfo crit;

bool flash_gap_is_free(const char** why) {
    uint32_t secure =
        FLASH_BASE + ((FLASH->SFR & FLASH_SFR_SFSA) >> FLASH_SFR_SFSA_Pos) * PAGE_SIZE;
    if(secure < GAP_END) {
        *why = "Radio stack overlaps the gap";
        return false;
    }

    const char* version = version_get_version(NULL);
    for(size_t i = 0; i < COUNT_OF(known_firmware); i++)
        if(strcmp(version, known_firmware[i]) == 0) return true;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool allowed = storage_file_exists(storage, OVERRIDE_FILE);
    furi_record_close(RECORD_STORAGE);
    if(!allowed) *why = "Untested firmware version";
    return allowed;
}

static uint32_t image_crc(const uint8_t* data, uint32_t size, uint32_t crc) {
    crc = ~crc;
    for(uint32_t i = 0; i < size; i++) {
        crc ^= data[i];
        for(int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320U & -(crc & 1));
    }
    return ~crc;
}

// the flash used, the WAD's pages included
static uint32_t flash_end_offset(const fz_image_header_t* hdr) {
    return hdr->pins_offset + FZ_PIN_TABLE(hdr->pin_count) + hdr->pin_count * FZ_PIN_BYTES;
}

static bool
    wad_page(const FlashWad* w, uint16_t i, uint32_t offset, uint8_t* buf, uint32_t length) {
    return storage_file_seek(w->wad, (uint32_t)w->pins[i] * FZ_PIN_BYTES + offset, true) &&
           storage_file_read(w->wad, buf, length) == length;
}

bool flash_wad_open(File* file, Storage* storage, FlashWad* w) {
    static const char* const lumps[] = FZ_PIN_LUMPS;
    uint32_t first[COUNT_OF(lumps)];
    bool found = true;
    for(size_t i = 0; i < COUNT_OF(lumps); i++) {
        uint16_t size;
        found = found && fzwad_find(storage, lumps[i], &first[i], &size);
    }
    w->pin_count = 0;
    if(!storage_file_open(w->wad, FZWAD_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) return false;

    fz_image_header_t hdr;
    storage_file_seek(file, 0, true);
    if(!found || storage_file_read(file, &hdr, sizeof(hdr)) != sizeof(hdr) ||
       hdr.pin_count > FLASH_PINS_MAX)
        return true;
    uint16_t list[FLASH_PINS_MAX];
    storage_file_seek(file, hdr.pin_list, true);
    if(storage_file_read(file, list, 2 * hdr.pin_count) != 2 * hdr.pin_count) return true;
    const uint32_t pages = storage_file_size(w->wad) / FZ_PIN_BYTES;
    for(uint32_t i = 0; i < hdr.pin_count; i++) {
        if(list[i] >> 14 >= COUNT_OF(lumps)) return true;
        const uint32_t page = first[list[i] >> 14] / FZ_PIN_BYTES + (list[i] & 0x3fff);
        if(page >= pages) return true;
        uint32_t at = i;
        for(; at && w->pins[at - 1] > page; at--)
            w->pins[at] = w->pins[at - 1];
        w->pins[at] = page;
    }
    w->pin_count = hdr.pin_count;
    return true;
}

FlashImageState
    flash_image_check(File* file, fz_image_header_t* hdr, bool read_flash, FlashWad* w) {
    const uint8_t* lum = w->lum;
    storage_file_seek(file, 0, true);
    if(storage_file_read(file, hdr, sizeof(*hdr)) != sizeof(*hdr) ||
       hdr->magic != FZ_IMAGE_MAGIC || hdr->api_version != FZ_API_VERSION ||
       hdr->image_size > GAP_END - FZ_IMAGE_ADDRESS ||
       storage_file_size(file) != hdr->image_size || hdr->lum_offset % 8 ||
       hdr->lum_size != FZ_LUM_SIZE || hdr->pin_count > FLASH_PINS_MAX || hdr->pins_offset % 8 ||
       hdr->pins_offset < hdr->image_size || flash_end_offset(hdr) > GAP_END - FZ_IMAGE_ADDRESS ||
       hdr->lum_offset < sizeof(*hdr) || hdr->lum_offset + hdr->lum_size > hdr->image_size)
        return FlashImageBadFile;

    // a page left half-erased by a reset has broken ECC, and reading it raises
    // an NMI the firmware does not handle (the Flipper freezes)
    if(!read_flash) return FlashImageMissing;

    const fz_image_header_t* installed = (const fz_image_header_t*)FZ_IMAGE_ADDRESS;
    if(memcmp(installed, hdr, sizeof(*hdr)) != 0) return FlashImageMissing;

    // header matches; make sure the body was not damaged (or half written):
    // its crc as in engine.bin, with zeros where the light table is, and the
    // table the WAD's (a WAD converted again may have another)
    const uint8_t* flash = (const uint8_t*)FZ_IMAGE_ADDRESS;
    static const uint8_t zeros[64];
    uint32_t crc = image_crc(flash + sizeof(*hdr), hdr->lum_offset - sizeof(*hdr), 0);
    for(uint32_t n = 0; n < hdr->lum_size; n += sizeof(zeros))
        crc = image_crc(
            zeros, hdr->lum_size - n < sizeof(zeros) ? hdr->lum_size - n : sizeof(zeros), crc);
    const uint32_t after = hdr->lum_offset + hdr->lum_size;
    crc = image_crc(flash + after, hdr->image_size - after, crc);
    if(crc != hdr->crc32 || memcmp(flash + hdr->lum_offset, lum, hdr->lum_size) != 0)
        return FlashImageMissing;

    // the WAD's pages behind it
    const uint8_t* pins = flash + hdr->pins_offset;
    if(memcmp(pins, w->pins, 2 * w->pin_count) != 0) return FlashImageMissing;
    pins += FZ_PIN_TABLE(hdr->pin_count);
    uint8_t* buf = w->buf;
    bool same = true;
    for(uint16_t i = 0; i < w->pin_count && same; i++)
        same = wad_page(w, i, 0, buf, FZ_PIN_BYTES) &&
               memcmp(buf, pins + i * FZ_PIN_BYTES, FZ_PIN_BYTES) == 0;
    return same ? FlashImageOk : FlashImageMissing;
}

static bool wait_not_busy(uint32_t timeout_us) {
    FuriHalCortexTimer t = furi_hal_cortex_timer_get(timeout_us);
    while(READ_BIT(FLASH->SR, FLASH_SR_BSY | FLASH_SR_CFGBSY))
        if(furi_hal_cortex_timer_is_expired(t)) return false;
    return true;
}

static void flush_caches(void) {
    CLEAR_BIT(FLASH->ACR, FLASH_ACR_ICEN | FLASH_ACR_DCEN);
    SET_BIT(FLASH->ACR, FLASH_ACR_ICRST | FLASH_ACR_DCRST);
    CLEAR_BIT(FLASH->ACR, FLASH_ACR_ICRST | FLASH_ACR_DCRST);
    SET_BIT(FLASH->ACR, FLASH_ACR_ICEN | FLASH_ACR_DCEN);
}

// furi_hal_flash_begin() without the erase notification; returns inside a
// critical section holding HSEM 2 and 7
static bool flash_begin(void) {
    furi_hal_bt_lock_core2();
    furi_hal_power_insomnia_enter();

    FuriHalCortexTimer t = furi_hal_cortex_timer_get(1000 * 1000);
    while(LL_HSEM_1StepLock(HSEM, SEM_FLASH) != 0) {
        if(furi_hal_cortex_timer_is_expired(t)) goto fail_sem;
        furi_thread_yield();
    }

    if(READ_BIT(FLASH->CR, FLASH_CR_LOCK)) {
        WRITE_REG(FLASH->KEYR, FLASH_KEY1);
        __ISB();
        WRITE_REG(FLASH->KEYR, FLASH_KEY2);
    }
    if(READ_BIT(FLASH->CR, FLASH_CR_LOCK)) goto fail_unlock;

    furi_delay_us(5);

    t = furi_hal_cortex_timer_get(3000 * 1000);
    while(true) {
        while(READ_BIT(FLASH->SR, FLASH_SR_PESD)) {
            if(furi_hal_cortex_timer_is_expired(t)) goto fail_unlock;
            furi_thread_yield();
        }
        crit = __furi_critical_enter();
        if(LL_HSEM_IsSemaphoreLocked(HSEM, SEM_BLOCK_CPU1) ||
           LL_HSEM_1StepLock(HSEM, SEM_BLOCK_CPU2) != 0) {
            __furi_critical_exit(crit);
            if(furi_hal_cortex_timer_is_expired(t)) goto fail_unlock;
            furi_thread_yield();
            continue;
        }
        break;
    }
    WRITE_REG(FLASH->SR, SR_ERRORS);
    return true;

fail_unlock:
    SET_BIT(FLASH->CR, FLASH_CR_LOCK);
    LL_HSEM_ReleaseLock(HSEM, SEM_FLASH, 0);
fail_sem:
    furi_hal_power_insomnia_exit();
    furi_hal_bt_unlock_core2();
    return false;
}

static void flash_end(void) {
    LL_HSEM_ReleaseLock(HSEM, SEM_BLOCK_CPU2, 0);
    __furi_critical_exit(crit);
    wait_not_busy(100 * 1000);
    SET_BIT(FLASH->CR, FLASH_CR_LOCK);
    LL_HSEM_ReleaseLock(HSEM, SEM_FLASH, 0);
    furi_hal_power_insomnia_exit();
    furi_hal_bt_unlock_core2();
    flush_caches();
}

static bool erase_page(uint32_t address) {
    if(address < FZ_IMAGE_ADDRESS || address + PAGE_SIZE > GAP_END || address % PAGE_SIZE)
        return false;
    if(!flash_begin()) return false;

    bool ok = wait_not_busy(100 * 1000);
    if(ok) {
        uint32_t page = (address - FLASH_BASE) / PAGE_SIZE;
        MODIFY_REG(
            FLASH->CR, FLASH_CR_PNB, (page << FLASH_CR_PNB_Pos) | FLASH_CR_PER | FLASH_CR_STRT);
        ok = wait_not_busy(100 * 1000) && !(FLASH->SR & SR_ERRORS);
        CLEAR_BIT(FLASH->CR, FLASH_CR_PER | FLASH_CR_PNB);
    }
    flash_end();
    return ok;
}

// length: multiple of 8, at most 512 so interrupts stay off for ~6 ms
static bool program(uint32_t address, const uint8_t* data, uint32_t length) {
    if(address < FZ_IMAGE_ADDRESS || address + length > GAP_END || address % 8 || length % 8)
        return false;
    if(!flash_begin()) return false;

    bool ok = wait_not_busy(100 * 1000);
    if(ok) {
        SET_BIT(FLASH->CR, FLASH_CR_PG);
        for(uint32_t i = 0; i < length && ok; i += 8) {
            uint32_t lo, hi;
            memcpy(&lo, data + i, 4);
            memcpy(&hi, data + i + 4, 4);
            *(volatile uint32_t*)(address + i) = lo;
            __ISB();
            *(volatile uint32_t*)(address + i + 4) = hi;
            ok = wait_not_busy(10 * 1000) && !(FLASH->SR & SR_ERRORS);
        }
        CLEAR_BIT(FLASH->CR, FLASH_CR_PG);
    }
    flash_end();
    return ok;
}

// trace: the loader's log on the SD card (setup_plugin.c)

// 512 bytes of the flash from pos on: the image, the light table over its
// zeros, then the WAD's pages
static bool flash_content(
    File* file,
    const fz_image_header_t* hdr,
    const FlashWad* w,
    uint32_t pos,
    uint8_t* buf) {
    memset(buf, 0xff, 512);
    if(pos < hdr->image_size) {
        const uint32_t len = hdr->image_size - pos < 512 ? hdr->image_size - pos : 512;
        storage_file_seek(file, pos, true);
        if(storage_file_read(file, buf, len) != len) return false;
    }
    const uint32_t data = hdr->pins_offset + FZ_PIN_TABLE(hdr->pin_count);
    for(uint32_t i = 0; i < 512; i++) {
        const uint32_t at = pos + i;
        if(at >= hdr->lum_offset && at < hdr->lum_offset + hdr->lum_size)
            buf[i] = w->lum[at - hdr->lum_offset];
        if(at >= hdr->pins_offset && at < hdr->pins_offset + 2 * w->pin_count)
            buf[i] = ((const uint8_t*)w->pins)[at - hdr->pins_offset];
    }
    for(uint32_t i = 0; i < w->pin_count; i++) {
        const uint32_t start = data + i * FZ_PIN_BYTES, end = start + FZ_PIN_BYTES;
        const uint32_t from = start > pos ? start : pos, to = end < pos + 512 ? end : pos + 512;
        if(from < to && !wad_page(w, i, from - start, buf + (from - pos), to - from)) return false;
    }
    return true;
}

bool flash_image_install(
    File* file,
    const fz_image_header_t* hdr,
    FlashWad* w,
    FlashProgress progress,
    void* context,
    const char** error) {
    if(furi_hal_bt_is_active()) {
        *error = "Turn Bluetooth off";
        return false;
    }

    const uint32_t total = flash_end_offset(hdr), pages = (total + PAGE_SIZE - 1) / PAGE_SIZE;
    uint8_t* buf = w->buf;

    // The header goes last, so an interrupted install never looks valid.
    bool ok = true;
    for(uint32_t p = 0; p < pages && ok; p++) {
        uint32_t page = FZ_IMAGE_ADDRESS + p * PAGE_SIZE;
        ok = erase_page(page);
        if(!ok) *error = "Flash erase failed";

        for(uint32_t off = 0; off < PAGE_SIZE && ok; off += 512) {
            uint32_t pos = p * PAGE_SIZE + off;
            if(pos >= total) break;
            uint32_t len = total - pos < 512 ? total - pos : 512;
            if(!flash_content(file, hdr, w, pos, buf)) {
                ok = false;
                *error = "SD read failed";
                break;
            }
            // skip the header now: an ECC-protected dword can be written only once
            uint32_t skip = pos == 0 ? sizeof(fz_image_header_t) : 0;
            ok = program(page + off + skip, buf + skip, ((len + 7) & ~7U) - skip);
            if(!ok) *error = "Flash write failed";
        }
        trace("page %lu: %s", p + 1, ok ? "ok" : *error);
        if(progress) progress(context, p + 1, pages);
    }

    if(ok) {
        memcpy(buf, hdr, sizeof(*hdr));
        ok = program(FZ_IMAGE_ADDRESS, buf, sizeof(*hdr));
        if(!ok) *error = "Header write failed";
        trace("header: %s", ok ? "ok" : *error);
    }

    fz_image_header_t check;
    trace("verify");
    if(ok && flash_image_check(file, &check, true, w) != FlashImageOk) {
        ok = false;
        *error = "Verification failed";
    }
    trace("verified: %s", ok ? "ok" : *error);
    FURI_LOG_I(TAG, "install %s (%lu pages)", ok ? "ok" : *error, pages);
    return ok;
}
