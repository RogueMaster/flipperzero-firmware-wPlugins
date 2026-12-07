#include "pwn_blacklist.h"

#include <storage/storage.h>
#include <furi_hal.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define BL_TMP_BUF 256

typedef struct {
    char bssid[PWN_BL_BSSID_LEN];
    char ssid[PWN_BL_SSID_LEN];
} PwnBlEntry;

struct PwnBlacklist {
    PwnBlEntry entries[PWN_BL_MAX];
    uint8_t count;
};

PwnBlacklist* pwn_blacklist_alloc(void) {
    PwnBlacklist* bl = malloc(sizeof(PwnBlacklist));
    furi_check(bl != NULL);
    memset(bl, 0, sizeof(PwnBlacklist));
    return bl;
}

void pwn_blacklist_free(PwnBlacklist* bl) {
    free(bl);
}

static void ensure_dirs(Storage* storage) {
    storage_common_mkdir(storage, "/ext/apps_data");
    storage_common_mkdir(storage, PWN_DATA_DIR);
}

static bool is_valid_bssid(const char* s) {
    return strlen(s) == 17 && s[2] == ':' && s[5] == ':' && s[8] == ':' &&
           s[11] == ':' && s[14] == ':';
}

static void trim(char* s) {
    char* start = s;
    while(*start == ' ' || *start == '\t') start++;
    size_t len = strlen(start);
    while(len > 0 && (start[len - 1] == ' ' || start[len - 1] == '\t')) {
        start[--len] = '\0';
    }
    if(start != s) memmove(s, start, len + 1);
}

bool pwn_blacklist_load(PwnBlacklist* bl) {
    furi_check(bl != NULL);
    bl->count = 0;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    ensure_dirs(storage);

    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, PWN_BLACKLIST_PATH, FSAM_READ, FSOM_OPEN_EXISTING);
    if(!ok) {
        storage_file_free(file);
        furi_record_close(RECORD_STORAGE);
        return false;
    }

    char buf[BL_TMP_BUF];
    uint8_t idx = 0;
    while(!storage_file_eof(file) && idx < PWN_BL_MAX) {
        size_t pos = 0;
        memset(buf, 0, sizeof(buf));
        while(pos < sizeof(buf) - 1) {
            uint8_t ch;
            size_t rd = storage_file_read(file, &ch, 1);
            if(rd != 1) break;
            if(ch == '\n') break;
            if(ch == '\r') continue;
            buf[pos++] = (char)ch;
        }
        buf[pos] = '\0';

        // Format: "<bssid>\t<ssid>" (old files may contain only the BSSID).
        char* tab = strchr(buf, '\t');
        char* ssid = NULL;
        if(tab != NULL) {
            *tab = '\0';
            ssid = tab + 1;
        }
        trim(buf);
        if(ssid != NULL) trim(ssid);

        if(is_valid_bssid(buf)) {
            strncpy(bl->entries[idx].bssid, buf, PWN_BL_BSSID_LEN - 1);
            bl->entries[idx].bssid[PWN_BL_BSSID_LEN - 1] = '\0';
            if(ssid != NULL) {
                strncpy(bl->entries[idx].ssid, ssid, PWN_BL_SSID_LEN - 1);
                bl->entries[idx].ssid[PWN_BL_SSID_LEN - 1] = '\0';
            }
            idx++;
        }
    }
    bl->count = idx;

    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return true;
}

bool pwn_blacklist_save(PwnBlacklist* bl) {
    furi_check(bl != NULL);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    ensure_dirs(storage);

    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, PWN_BLACKLIST_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(!ok) {
        storage_file_free(file);
        furi_record_close(RECORD_STORAGE);
        return false;
    }

    for(uint8_t i = 0; i < bl->count; i++) {
        storage_file_write(
            file, (const uint8_t*)bl->entries[i].bssid, strlen(bl->entries[i].bssid));
        if(bl->entries[i].ssid[0] != '\0') {
            storage_file_write(file, (const uint8_t*)"\t", 1);
            storage_file_write(
                file, (const uint8_t*)bl->entries[i].ssid,
                strlen(bl->entries[i].ssid));
        }
        storage_file_write(file, (const uint8_t*)"\n", 1);
    }

    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return true;
}

bool pwn_blacklist_contains(PwnBlacklist* bl, const char* bssid) {
    if(!bl || !bssid) return false;
    for(uint8_t i = 0; i < bl->count; i++) {
        if(strcmp(bl->entries[i].bssid, bssid) == 0) return true;
    }
    return false;
}

bool pwn_blacklist_add(PwnBlacklist* bl, const char* bssid, const char* ssid) {
    if(!bl || !bssid) return false;
    if(pwn_blacklist_contains(bl, bssid)) return true; // already present
    if(bl->count >= PWN_BL_MAX) return false;
    strncpy(bl->entries[bl->count].bssid, bssid, PWN_BL_BSSID_LEN - 1);
    bl->entries[bl->count].bssid[PWN_BL_BSSID_LEN - 1] = '\0';
    if(ssid != NULL) {
        strncpy(bl->entries[bl->count].ssid, ssid, PWN_BL_SSID_LEN - 1);
        bl->entries[bl->count].ssid[PWN_BL_SSID_LEN - 1] = '\0';
    }
    bl->count++;
    return true;
}

bool pwn_blacklist_remove(PwnBlacklist* bl, const char* bssid) {
    if(!bl || !bssid) return false;
    for(uint8_t i = 0; i < bl->count; i++) {
        if(strcmp(bl->entries[i].bssid, bssid) == 0) {
            for(uint8_t j = i; j + 1 < bl->count; j++) {
                bl->entries[j] = bl->entries[j + 1];
            }
            memset(&bl->entries[bl->count - 1], 0, sizeof(PwnBlEntry));
            bl->count--;
            return true;
        }
    }
    return false;
}

void pwn_blacklist_clear(PwnBlacklist* bl) {
    if(!bl) return;
    memset(bl->entries, 0, sizeof(bl->entries));
    bl->count = 0;
}

uint8_t pwn_blacklist_count(PwnBlacklist* bl) {
    return bl ? bl->count : 0;
}

const char* pwn_blacklist_at(PwnBlacklist* bl, uint8_t index) {
    if(!bl || index >= bl->count) return NULL;
    return bl->entries[index].bssid;
}

const char* pwn_blacklist_ssid_at(PwnBlacklist* bl, uint8_t index) {
    if(!bl || index >= bl->count) return NULL;
    return bl->entries[index].ssid;
}
