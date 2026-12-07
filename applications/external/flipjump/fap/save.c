#include "fap/save.h"
#include <furi.h>
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define SAVE_DIR  "/ext/apps_data/FlipJump"
#define SAVE_PATH "/ext/apps_data/FlipJump/save.txt"

static void save_defaults(SaveData* d) {
    d->high = 0;
    d->coins = 0;
    d->sound_on = true;
    d->vibro_on = true;
    d->skin = 0;
    d->owned = 1;
}

void save_load(SaveData* d) {
    save_defaults(d);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[128];
        size_t n = storage_file_read(f, buf, sizeof(buf) - 1);
        buf[n] = 0;
        storage_file_close(f);
        char* line = buf;
        while(line && *line) {
            char* eol = strchr(line, '\n');
            if(eol) {
                *eol = 0;
            }
            char* sp = strchr(line, ' ');
            if(sp) {
                *sp = 0;
                const char* val = sp + 1;
                if(strcmp(line, "high") == 0) {
                    d->high = (uint32_t)strtoul(val, NULL, 10);
                } else if(strcmp(line, "coins") == 0) {
                    d->coins = (uint32_t)strtoul(val, NULL, 10);
                } else if(strcmp(line, "sound") == 0) {
                    d->sound_on = strcmp(val, "0") != 0;
                } else if(strcmp(line, "vibro") == 0) {
                    d->vibro_on = strcmp(val, "0") != 0;
                } else if(strcmp(line, "skin") == 0) {
                    d->skin = (uint8_t)strtoul(val, NULL, 10);
                } else if(strcmp(line, "owned") == 0) {
                    d->owned = (uint32_t)strtoul(val, NULL, 10) | 1u;
                }
            }
            line = eol ? eol + 1 : NULL;
        }
    } else {
        storage_file_close(f);
    }
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    if((d->owned & (1u << d->skin)) == 0) {
        d->skin = 0;
    }
}

void save_write(const SaveData* d) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, SAVE_DIR);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char out[96];
        int pos = snprintf(
            out,
            sizeof(out),
            "high %lu\ncoins %lu\nsound %lu\nvibro %lu\nskin %lu\nowned %lu\n",
            (unsigned long)d->high,
            (unsigned long)d->coins,
            (unsigned long)(d->sound_on ? 1 : 0),
            (unsigned long)(d->vibro_on ? 1 : 0),
            (unsigned long)d->skin,
            (unsigned long)d->owned);
        if(pos > 0) {
            storage_file_write(f, out, (size_t)pos);
        }
        storage_file_close(f);
    } else {
        storage_file_close(f);
    }
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}
