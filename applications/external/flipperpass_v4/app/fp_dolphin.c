#include "fp_dolphin.h"
#include "../fp_config.h"
#include <furi.h>
#include <storage/storage.h>

static void fp_dolphin_read(File* file, const char* path, FpDolphin* dolphin) {
    // Older asset files append five 8x8 loader frames.
    const size_t legacy_loader_bytes = 40;
    dolphin->loaded = false;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(file);
        size_t pictures = sizeof(dolphin->welcome) + sizeof(dolphin->unlocking);
        dolphin->loaded = (size == pictures || size == pictures + legacy_loader_bytes) &&
                          storage_file_read(file, dolphin->welcome, sizeof(dolphin->welcome)) ==
                              sizeof(dolphin->welcome) &&
                          storage_file_read(file, dolphin->unlocking, sizeof(dolphin->unlocking)) ==
                              sizeof(dolphin->unlocking);
    }
    storage_file_close(file);
}

void fp_dolphin_load(FpDolphin* dolphin) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    fp_dolphin_read(file, APP_ASSETS_PATH("flipperpass_dolphin.bin"), dolphin);
    if(!dolphin->loaded) {
        fp_dolphin_read(file, FP_DATA_DIR "/flipperpass_dolphin.bin", dolphin);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}
