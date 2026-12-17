/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "../app/nand_sha256.h"
#include <storage/storage.h>

/* J-Runner PicoFlasher.WriteNand / WriteEmmc send an LBA and one payload,
 * with no host digest or end command. Never infer coverage from the last LBA. */
enum {
    ZfCaptureTargetCount = 9
};
typedef struct {
    const char* name;
    uint32_t config, mib;
} ZfCaptureTarget;
const ZfCaptureTarget* zf_capture_target(unsigned index);

typedef struct {
    File* output;
    uint32_t pages, sector, next;
    NandSha256 hash;
} ZfCapture;

static inline bool zf_capture_page(ZfCapture* c, unsigned op, uint32_t page, const uint8_t* data) {
    if(!c || !data || !c->output || page != c->next || page >= c->pages ||
       (c->sector != 528 && c->sector != 512) || op != (c->sector == 528 ? 3u : 0x57u))
        return false;
    if(storage_file_write(c->output, data, c->sector) != c->sector ||
       storage_file_get_error(c->output))
        return false;
    nand_sha256_update(&c->hash, data, c->sector);
    ++c->next;
    return true;
}

typedef bool (*ZfCaptureProgress)(void*, uint32_t, uint32_t);
const char* zf_capture_start(Storage*, ZfCapture*, char stage[48], char final[48]);
const char* zf_capture_finish(
    Storage*,
    ZfCapture*,
    const char*,
    const char*,
    const char*,
    ZfCaptureProgress,
    void*);
