#include "profile_storage.h"
#include "../saved/slots.h"
#include <furi.h>
#include <storage/storage.h>

static const char* const slots[] = {WILDBOAR_DATA_DIR "/servers.a", WILDBOAR_DATA_DIR "/servers.b"};

static ProfileRead read_slot(File* file, const char* path, ProfileStore* store) {
    uint8_t bytes[ProfileFileMax];
    size_t count = 0;
    switch(slot_read(file, path, bytes, sizeof(bytes), &count)) {
    case SlotReadOk:
        if(count >= 5 && !memcmp(bytes, "WBSP", 4) && bytes[4] > ProfileVersion)
            return ProfilesUnavailable;
        return profile_decode(store, bytes, count) ? ProfilesLoaded : ProfilesBroken;
    case SlotMissing:
        return ProfilesEmpty;
    case SlotDamaged:
        return ProfilesBroken;
    default:
        return ProfilesUnavailable;
    }
}

ProfileRead profile_storage_load(ProfileStore* store, uint8_t* slot) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    ProfileStore alternate;
    memset(store, 0, sizeof(*store));
    *slot = 1;
    const ProfileRead first = read_slot(file, slots[0], store);
    const ProfileRead second = read_slot(file, slots[1], &alternate);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(second == ProfilesLoaded &&
       (first != ProfilesLoaded || profile_newer(alternate.generation, store->generation))) {
        *store = alternate;
        *slot = first == ProfilesUnavailable ? SlotReadOnly : 1;
        return ProfilesLoaded;
    }
    if(first == ProfilesLoaded) {
        *slot = second == ProfilesUnavailable ? SlotReadOnly : 0;
        return ProfilesLoaded;
    }
    if(first == ProfilesUnavailable || second == ProfilesUnavailable) return ProfilesUnavailable;
    if(first == ProfilesBroken || second == ProfilesBroken) return ProfilesBroken;
    return ProfilesEmpty;
}

bool profile_storage_save(ProfileStore* store, uint8_t* slot) {
    if(*slot > 1) return false;
    const uint8_t next = 1 - *slot;
    const uint32_t previous = store->generation++;
    uint8_t bytes[ProfileFileMax];
    const size_t count = profile_encode(store, bytes);
    const bool success = slot_write(slots[next], bytes, count);
    if(success)
        *slot = next;
    else
        store->generation = previous;
    return success;
}
