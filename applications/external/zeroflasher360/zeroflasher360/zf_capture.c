/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_capture.h"
#include "../app/nand_paths.h"
#include "../app/nand_backup_name.h"
#include "../app/nand_publish.h"

const ZfCaptureTarget* zf_capture_target(unsigned index) {
    static const ZfCaptureTarget targets[ZfCaptureTargetCount] = {
        {"Xenon/Zephyr/Falcon 16M", 0x01198010, 16},
        {"Xenon/Zephyr/Falcon 64M", 0x01198030, 64},
        {"Jasper/Trinity 16M", 0x00023010, 16},
        {"Corona 16M", 0x00043000, 16},
        {"Jasper/Trinity 256M", 0x008a3020, 256},
        {"Jasper/Trinity 512M", 0x00aa3020, 512},
        {"Corona 256M", 0x008c3020, 256},
        {"Corona 512M", 0x00ac3020, 512},
        {"4GB eMMC: 48M system", 0xc0462002, 48},
    };
    return index < ZfCaptureTargetCount ? &targets[index] : NULL;
}

const char* zf_capture_start(Storage* s, ZfCapture* c, char stage[48], char final[48]) {
    char base[sizeof(ZF_DATA_DIR "/JRunner-0000")];
    _Static_assert(sizeof(base) + sizeof(".part") - 1 <= 48, "Capture path too long");
    for(unsigned i = 1; i <= 9999; ++i) {
        snprintf(base, sizeof(base), ZF_DATA_DIR "/JRunner-%04u", i);
        FS_Error status = nand_backup_name_status(s, base, NULL);
        if(status == FSE_OK) continue;
        if(status != FSE_NOT_EXIST) break;
        snprintf(stage, 48, "%s.part", base);
        snprintf(final, 48, "%s.bin", base);
        c->output = storage_file_alloc(s);
        if(!c->output) return "Low memory.";
        if(!nand_pub_open(c->output, stage, FSAM_WRITE, FSOM_CREATE_NEW)) {
            storage_file_free(c->output);
            c->output = NULL;
            break;
        }
        c->next = 0;
        nand_sha256_init(&c->hash);
        return NULL;
    }
    return "Cannot create file.\nCheck the SD card.";
}

const char* zf_capture_finish(
    Storage* s,
    ZfCapture* c,
    const char* stage,
    const char* final,
    const char* error,
    ZfCaptureProgress progress,
    void* ctx) {
    bool complete = c->pages && c->next == c->pages;
    uint32_t bytes = c->pages * c->sector;
    bool synced = nand_pub_sync(c->output);
    uint64_t stored = nand_pub_size(c->output);
    bool closed = nand_pub_close(c->output);
    bool saved = synced && closed && stored == bytes;
    storage_file_free(c->output);
    c->output = NULL;
    if(!c->next && stored == 0 && closed)
        (void)storage_common_remove(s, stage); /* This exclusively created empty stage is ours. */
    if(error) return error;
    if(!complete) return "Incomplete transfer.\nNo BIN saved.";
    if(!saved) return "SD sync failed.\nCheck the card.";
    uint8_t expected[32], actual[32];
    uint32_t size;
    nand_sha256_final(&c->hash, expected);
    if(!nand_publish_hash(s, stage, actual, &size, progress, ctx) || size != bytes ||
       memcmp(actual, expected, 32))
        return "Check stopped.\nNo BIN saved.";
    /* Keep a persistent blocker while a final BIN is being published. */
    char marker[64];
    snprintf(marker, sizeof marker, "%s.part", final);
    File* guard = storage_file_alloc(s);
    bool opened = guard && storage_file_open(guard, marker, FSAM_WRITE, FSOM_CREATE_NEW);
    bool marked = opened && storage_file_get_error(guard) == FSE_OK && nand_pub_sync(guard);
    if(guard) {
        if((opened || storage_file_is_open(guard)) && !nand_pub_close(guard)) marked = false;
        storage_file_free(guard);
    }
    if(!marked) return "Cannot mark capture.\nKeep the stage file.";
#ifdef FW_ORIGIN_Official
    /* OFW has no exclusive rename. Verify both files before dropping the stage. */
    if(!nand_publish_file(s, stage, final, expected, progress, ctx))
        return "Copy stopped.\nCheck SD files.\nDo not program.";
#else
    /* Same-directory, no-clobber rename. No console receipt is generated. */
    if(storage_common_stat(s, final, NULL) != FSE_NOT_EXIST ||
       storage_common_rename_safe(s, stage, final) != FSE_OK ||
       storage_common_stat(s, stage, NULL) != FSE_NOT_EXIST ||
       storage_common_stat(s, final, NULL) != FSE_OK)
        return "Check SD filenames.\nVerify before use.";
    if(!nand_publish_hash(s, final, actual, &size, progress, ctx) || size != bytes ||
       memcmp(actual, expected, 32))
        return "BIN not verified.\nDo not program it.";
#endif
    if(storage_common_remove(s, marker) != FSE_OK ||
       storage_common_stat(s, marker, NULL) != FSE_NOT_EXIST)
        return "Capture checked.\nFinal marker remains.\nDo not program.";
    return NULL;
}
