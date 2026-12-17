#include "uhf_tag_list.h"

struct UHFTagList {
    FuriMutex* mutex;
    size_t count;
    UHFTagListEntry entries[UHF_TAG_LIST_MAX];
};

UHFTagList* uhf_tag_list_alloc() {
    UHFTagList* list = malloc(sizeof(UHFTagList));
    list->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    list->count = 0;
    return list;
}

void uhf_tag_list_free(UHFTagList* list) {
    furi_mutex_free(list->mutex);
    free(list);
}

void uhf_tag_list_reset(UHFTagList* list) {
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    list->count = 0;
    furi_mutex_release(list->mutex);
}

UHFTagListResult uhf_tag_list_add(UHFTagList* list, const UHFEpc* epc, int8_t rssi) {
    UHFTagListResult result = UHFTagListFull;
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    for(size_t i = 0; i < list->count; i++) {
        UHFTagListEntry* entry = &list->entries[i];
        if(uhf_epc_equal(&entry->epc, epc)) {
            // Smooth out the jitter between reads, but start over when the tag
            // comes back after going out of range
            if(uhf_tag_list_entry_is_live(entry)) {
                entry->rssi = (int8_t)((3 * entry->rssi + rssi - 2) / 4);
            } else {
                entry->rssi = rssi;
            }
            entry->last_seen = furi_get_tick();
            if(entry->count < UINT16_MAX) entry->count++;
            result = UHFTagListUpdated;
            break;
        }
    }
    if(result == UHFTagListFull && list->count < UHF_TAG_LIST_MAX) {
        UHFTagListEntry* entry = &list->entries[list->count++];
        entry->epc = *epc;
        entry->rssi = rssi;
        entry->count = 1;
        entry->last_seen = furi_get_tick();
        result = UHFTagListAdded;
    }
    furi_mutex_release(list->mutex);
    return result;
}

size_t uhf_tag_list_get_count(UHFTagList* list) {
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    size_t count = list->count;
    furi_mutex_release(list->mutex);
    return count;
}

bool uhf_tag_list_get(UHFTagList* list, size_t index, UHFTagListEntry* out) {
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    bool found = index < list->count;
    if(found) *out = list->entries[index];
    furi_mutex_release(list->mutex);
    return found;
}

bool uhf_tag_list_entry_is_live(const UHFTagListEntry* entry) {
    return furi_get_tick() - entry->last_seen < furi_ms_to_ticks(UHF_TAG_LIST_STALE_MS);
}

bool uhf_tag_list_find(UHFTagList* list, const UHFEpc* epc, UHFTagListEntry* out) {
    bool found = false;
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    for(size_t i = 0; i < list->count; i++) {
        if(uhf_epc_equal(&list->entries[i].epc, epc)) {
            *out = list->entries[i];
            found = true;
            break;
        }
    }
    furi_mutex_release(list->mutex);
    return found;
}
