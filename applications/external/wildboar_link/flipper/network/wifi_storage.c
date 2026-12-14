#include "wifi_storage.h"
#include "../saved/slots.h"
#include "../../protocol/shared/wblp.h"
#include <furi.h>
#include <stdio.h>

enum {
    Header = 9,
    FileMax = Header + WBLP_NET_CONNECT_MAX + 2
};

typedef struct {
    uint8_t wire[FileMax];
    size_t size;
    SlotRead state;
} Entry;

static void path_for(char* path, size_t size, const uint8_t* address, unsigned slot) {
    snprintf(
        path,
        size,
        WILDBOAR_DATA_DIR "/wifi_%02x%02x%02x%02x%02x%02x.%c",
        address[0],
        address[1],
        address[2],
        address[3],
        address[4],
        address[5],
        'a' + slot);
}

static void read_entry(File* file, const uint8_t* address, unsigned slot, Entry* entry) {
    char path[sizeof(WILDBOAR_DATA_DIR) + 22];
    path_for(path, sizeof(path), address, slot);
    entry->state = slot_read(file, path, entry->wire, sizeof(entry->wire), &entry->size);
    if(entry->state != SlotReadOk) return;
    const uint8_t* p = entry->wire;
    const size_t n = entry->size;
    if(n >= 5 && !memcmp(p, "WBWF", 4) && p[4] > 1) {
        entry->state = SlotUnavailable;
    } else if(
        n < Header + WBLP_NET_CONNECT_HEADER + 2 || memcmp(p, "WBWF", 4) || p[4] != 1 ||
        wblp_crc(p, n - 2) != wblp_u16(p + n - 2) ||
        !wblp_net_valid_connect(p + Header, n - Header - 2) || memcmp(p + Header, address, 6)) {
        entry->state = SlotDamaged;
    }
}

static unsigned read_entries(const uint8_t* address, Entry entries[2]) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    read_entry(file, address, 0, &entries[0]);
    read_entry(file, address, 1, &entries[1]);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(entries[1].state != SlotReadOk) return 0;
    if(entries[0].state != SlotReadOk) return 1;
    const uint32_t difference = wblp_u32(entries[1].wire + 5) - wblp_u32(entries[0].wire + 5);
    return difference && difference < UINT32_C(0x80000000);
}

static bool
    entry_matches(const Entry* entry, uint8_t auth, const uint8_t* ssid, uint8_t ssid_len) {
    const uint8_t* p = entry->wire + Header;
    return entry->state == SlotReadOk && p[6] == auth && p[WBLP_NET_SSID_LEN] == ssid_len &&
           !memcmp(p + WBLP_NET_CONNECT_HEADER, ssid, ssid_len);
}

bool wifi_storage_load(
    const uint8_t address[6],
    uint8_t auth,
    const uint8_t* ssid,
    uint8_t ssid_len,
    uint8_t password[WBLP_NET_PASSWORD_MAX],
    uint8_t* length) {
    Entry entries[2];
    const Entry* current = &entries[read_entries(address, entries)];
    const uint8_t* p = current->wire + Header;
    const bool found = entry_matches(current, auth, ssid, ssid_len);
    if(found) {
        *length = p[WBLP_NET_PASSWORD_LEN];
        memcpy(password, p + WBLP_NET_CONNECT_HEADER + ssid_len, *length);
    }
    wblp_clear_secret(entries, sizeof(entries));
    return found;
}

bool wifi_storage_save(const uint8_t* request, size_t length) {
    if(!wblp_net_valid_connect(request, length)) return false;
    Entry entries[2];
    const unsigned active = read_entries(request, entries);
    const Entry* current = &entries[active];
    bool saved = false;
    if(current->state == SlotReadOk && current->size == Header + length + 2 &&
       !memcmp(current->wire + Header, request, length)) {
        saved = true;
    } else if(entries[0].state != SlotUnavailable && entries[1].state != SlotUnavailable) {
        char path[sizeof(WILDBOAR_DATA_DIR) + 22];
        path_for(path, sizeof(path), request, 1 - active);
        uint8_t wire[FileMax] = {'W', 'B', 'W', 'F', 1};
        const uint32_t generation = current->state == SlotReadOk ? wblp_u32(current->wire + 5) : 0;
        wblp_put32(wire + 5, generation + 1);
        memcpy(wire + Header, request, length);
        const uint16_t crc = wblp_crc(wire, Header + length);
        wire[Header + length] = (uint8_t)crc;
        wire[Header + length + 1] = (uint8_t)(crc >> 8);
        saved = slot_write(path, wire, Header + length + 2);
        wblp_clear_secret(wire, sizeof(wire));
    }
    wblp_clear_secret(entries, sizeof(entries));
    return saved;
}

static bool remove_entry(Storage* storage, const uint8_t address[6], unsigned slot) {
    char path[sizeof(WILDBOAR_DATA_DIR) + 22];
    path_for(path, sizeof(path), address, slot);
    const FS_Error result = storage_common_remove(storage, path);
    return result == FSE_OK || result == FSE_NOT_EXIST;
}

bool wifi_storage_forget(
    const uint8_t address[6],
    uint8_t auth,
    const uint8_t* ssid,
    uint8_t ssid_len) {
    Entry entries[2];
    const unsigned active = read_entries(address, entries);
    const bool safe_selection = entries[0].state != SlotUnavailable &&
                                entries[1].state != SlotUnavailable &&
                                (entries[active].state != SlotReadOk ||
                                 entry_matches(&entries[active], auth, ssid, ssid_len));
    wblp_clear_secret(entries, sizeof(entries));
    if(!safe_selection) return false;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    /* Keep the newest selection until deleting its fallback has succeeded. */
    const bool removed = remove_entry(storage, address, 1 - active) &&
                         remove_entry(storage, address, active);
    furi_record_close(RECORD_STORAGE);
    return removed;
}
