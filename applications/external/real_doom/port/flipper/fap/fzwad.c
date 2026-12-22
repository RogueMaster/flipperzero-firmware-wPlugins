// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
#include "fzwad.h"

#include <string.h>

bool fzwad_find(Storage* storage, const char* name, uint32_t* pos, uint16_t* size) {
    File* f = storage_file_alloc(storage);
    bool found = false;
    uint8_t h[12];
    if(storage_file_open(f, FZWAD_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(f, h, 12) == 12 && memcmp(h, "IWAD", 4) == 0) {
        const uint16_t n = h[4] | h[5] << 8;
        const uint32_t ofs = h[8] | h[9] << 8 | h[10] << 16 | (uint32_t)h[11] << 24;
        uint8_t e[16 * 32];
        for(uint16_t i = 0; i < n && !found && storage_file_seek(f, ofs + 16 * i, true);) {
            const uint16_t k = n - i < 32 ? n - i : 32;
            if(storage_file_read(f, e, 16 * k) != 16u * k) break;
            for(uint16_t j = 0; j < k && !found; j++) {
                const uint8_t* d = e + 16 * j;
                if(strncmp((const char*)d + 8, name, 8) == 0) {
                    *pos = d[0] | d[1] << 8 | d[2] << 16 | (uint32_t)d[3] << 24;
                    *size = d[4] | d[5] << 8;
                    found = true;
                }
            }
            i += k;
        }
    }
    storage_file_free(f);
    return found;
}

bool fzwad_read_lump(Storage* storage, const char* name, void* dest, uint16_t size) {
    uint32_t pos;
    uint16_t length;
    if(!fzwad_find(storage, name, &pos, &length) || length != size) return false;
    File* f = storage_file_alloc(storage);
    const bool ok = storage_file_open(f, FZWAD_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
                    storage_file_seek(f, pos, true) && storage_file_read(f, dest, size) == size;
    storage_file_free(f);
    return ok;
}
