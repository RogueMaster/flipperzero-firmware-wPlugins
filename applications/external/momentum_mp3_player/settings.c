#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <furi.h>
#include <storage/storage.h>

void settings_set_defaults(PlayerSettings* settings) {
    memset(settings, 0, sizeof(*settings));
    settings->repeat_mode = RepeatModeAll;
    settings->shuffle = false;
    settings->volume = MP3_DEFAULT_VOLUME;
    strlcpy(settings->music_dir, MP3_DEFAULT_MUSIC_DIR, sizeof(settings->music_dir));
}

static void parse_line(PlayerSettings* settings, char* line) {
    char* eq = strchr(line, '=');
    if(!eq) {
        return;
    }
    *eq = '\0';
    char* key = line;
    char* val = eq + 1;

    /* Trim trailing CR/LF */
    size_t vlen = strlen(val);
    while(vlen > 0 && (val[vlen - 1] == '\r' || val[vlen - 1] == '\n')) {
        val[--vlen] = '\0';
    }

    if(strcmp(key, "repeat") == 0) {
        int r = atoi(val);
        if(r >= 0 && r < RepeatModeCount) {
            settings->repeat_mode = (RepeatMode)r;
        }
    } else if(strcmp(key, "shuffle") == 0) {
        settings->shuffle = (atoi(val) != 0);
    } else if(strcmp(key, "volume") == 0) {
        int v = atoi(val);
        if(v < 0) v = 0;
        if(v > 100) v = 100;
        settings->volume = (uint8_t)v;
    } else if(strcmp(key, "dir") == 0 && val[0] == '/') {
        strlcpy(settings->music_dir, val, sizeof(settings->music_dir));
    }
}

bool settings_load(PlayerSettings* settings) {
    settings_set_defaults(settings);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool loaded = false;

    if(storage_file_open(file, MP3_SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buf[256];
        size_t read_len = storage_file_read(file, buf, sizeof(buf) - 1);
        buf[read_len] = '\0';
        storage_file_close(file);

        char* cursor = buf;
        while(*cursor) {
            char* nl = strchr(cursor, '\n');
            if(nl) {
                *nl = '\0';
                parse_line(settings, cursor);
                cursor = nl + 1;
            } else {
                parse_line(settings, cursor);
                break;
            }
        }
        loaded = true;
    }

    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return loaded;
}

bool settings_save(const PlayerSettings* settings) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, MP3_APP_DATA_DIR);

    File* file = storage_file_alloc(storage);
    bool ok = false;

    if(storage_file_open(file, MP3_SETTINGS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char buf[256];
        int len = snprintf(
            buf,
            sizeof(buf),
            "repeat=%u\nshuffle=%u\nvolume=%u\ndir=%s\n",
            (unsigned)settings->repeat_mode,
            settings->shuffle ? 1U : 0U,
            (unsigned)settings->volume,
            settings->music_dir);
        if(len > 0 && (size_t)len < sizeof(buf)) {
            ok = (storage_file_write(file, buf, (size_t)len) == (size_t)len);
        }
        storage_file_close(file);
    }

    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}
