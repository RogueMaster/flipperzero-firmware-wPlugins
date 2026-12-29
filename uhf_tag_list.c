#include "uhf_tag_list.h"

struct UHFTagList {
    FuriMutex* mutex;
    size_t count;
    UHFTagListEntry entries[UHF_TAG_LIST_MAX];
    UHFTag* tags[UHF_TAG_LIST_MAX]; // NULL until one of the tag's banks was read
};

UHFTagList* uhf_tag_list_alloc() {
    UHFTagList* list = malloc(sizeof(UHFTagList));
    list->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    list->count = 0;
    memset(list->tags, 0, sizeof(list->tags));
    return list;
}

static void uhf_tag_list_free_tags(UHFTagList* list) {
    for(size_t i = 0; i < UHF_TAG_LIST_MAX; i++) {
        if(list->tags[i]) uhf_tag_free(list->tags[i]);
        list->tags[i] = NULL;
    }
}

void uhf_tag_list_free(UHFTagList* list) {
    uhf_tag_list_free_tags(list);
    furi_mutex_free(list->mutex);
    free(list);
}

void uhf_tag_list_reset(UHFTagList* list) {
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    uhf_tag_list_free_tags(list);
    list->count = 0;
    furi_mutex_release(list->mutex);
}

// The entry for this EPC, or NULL. The caller holds the mutex.
static UHFTagListEntry* uhf_tag_list_lookup(UHFTagList* list, const UHFEpc* epc) {
    for(size_t i = 0; i < list->count; i++) {
        if(uhf_epc_equal(&list->entries[i].epc, epc)) return &list->entries[i];
    }
    return NULL;
}

UHFTagListResult
    uhf_tag_list_add(UHFTagList* list, const UHFEpc* epc, int8_t rssi, const UHFLink* link) {
    UHFTagListResult result = UHFTagListFull;
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    UHFTagListEntry* entry = uhf_tag_list_lookup(list, epc);
    if(entry) {
        // Smooth out the jitter between reads, but start over when the tag
        // comes back after going out of range
        if(uhf_tag_list_entry_is_live(entry)) {
            entry->rssi = (int8_t)((3 * entry->rssi + rssi - 2) / 4);
        } else {
            entry->rssi = rssi;
            entry->read.backoff = 0; // it moved, so reading it may work now
        }
        entry->last_seen = furi_get_tick();
        if(entry->count < UINT16_MAX) entry->count++;
        entry->read.link = *link; // it answers there
        result = UHFTagListUpdated;
    } else if(list->count < UHF_TAG_LIST_MAX) {
        entry = &list->entries[list->count++];
        entry->epc = *epc;
        entry->rssi = rssi;
        entry->count = 1;
        entry->last_seen = furi_get_tick();
        entry->read = (UHFTagListReadState){.link = *link};
        entry->answered_at = 0;
        entry->has_tid = false;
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
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    const UHFTagListEntry* entry = uhf_tag_list_lookup(list, epc);
    if(entry) *out = *entry;
    furi_mutex_release(list->mutex);
    return entry != NULL;
}

// The caller holds the mutex
static void uhf_tag_list_copy_tag(UHFTagList* list, size_t index, UHFTag* out) {
    if(list->tags[index]) {
        *out = *list->tags[index];
    } else {
        uhf_tag_reset(out);
    }
    uhf_tag_set_epc_id(out, &list->entries[index].epc);
    out->user_unread = list->entries[index].read.banks_done < UHF_TAG_LIST_BANKS;
}

bool uhf_tag_list_get_tag(UHFTagList* list, size_t index, UHFTag* out) {
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    bool found = index < list->count;
    if(found) uhf_tag_list_copy_tag(list, index, out);
    furi_mutex_release(list->mutex);
    return found;
}

bool uhf_tag_list_find_read_tag(UHFTagList* list, const UHFEpc* epc, UHFTag* out) {
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    const UHFTagListEntry* entry = uhf_tag_list_lookup(list, epc);
    bool found = entry && entry->read.banks_done >= UHF_TAG_LIST_BANKS;
    if(found) uhf_tag_list_copy_tag(list, entry - list->entries, out);
    furi_mutex_release(list->mutex);
    return found;
}

size_t uhf_tag_list_get_read_count(UHFTagList* list) {
    size_t read_count = 0;
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    for(size_t i = 0; i < list->count; i++) {
        if(list->entries[i].read.banks_done >= UHF_TAG_LIST_BANKS) read_count++;
    }
    furi_mutex_release(list->mutex);
    return read_count;
}

bool uhf_tag_list_next_to_read(UHFTagList* list, size_t* index) {
    const UHFTagListEntry* best = NULL;
    bool best_answering = false;
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    uint32_t now = furi_get_tick();
    for(size_t i = 0; i < list->count; i++) {
        const UHFTagListEntry* entry = &list->entries[i];
        if(entry->read.banks_done >= UHF_TAG_LIST_BANKS) continue;
        if(!uhf_tag_list_entry_is_live(entry)) continue;
        // the signed difference stays right when the tick counter wraps around
        if(entry->read.backoff && (int32_t)(now - entry->read.retry_at) < 0) continue;
        bool answering = entry->answered_at &&
                         now - entry->answered_at < furi_ms_to_ticks(UHF_TAG_LIST_ANSWERING_MS);
        bool better = !best;
        if(best && answering != best_answering) {
            better = answering;
        } else if(best && entry->read.backoff != best->read.backoff) {
            better = entry->read.backoff < best->read.backoff;
        } else if(best && entry->read.banks_done != best->read.banks_done) {
            better = entry->read.banks_done < best->read.banks_done;
        } else if(best) {
            better = entry->rssi > best->rssi;
        }
        if(!better) continue;
        best_answering = answering;
        best = entry;
        *index = i;
    }
    furi_mutex_release(list->mutex);
    return best != NULL;
}

// The caller holds the mutex
static void uhf_tag_list_store_tag(UHFTagList* list, size_t index, const UHFTag* tag) {
    if(!list->tags[index]) list->tags[index] = uhf_tag_alloc();
    *list->tags[index] = *tag;
}

void uhf_tag_list_set_banks(
    UHFTagList* list,
    size_t index,
    const UHFTag* tag,
    const UHFTagListReadState* read,
    bool answered) {
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    if(index < list->count) {
        list->entries[index].read = *read;
        list->entries[index].has_tid = tag->tid.size > 0;
        if(answered) {
            list->entries[index].last_seen = furi_get_tick();
            list->entries[index].answered_at = furi_get_tick();
        }
        // most tags have some empty banks; don't spend memory until there is data
        if(tag->tid.size || tag->user.size || tag->rfu.size) {
            uhf_tag_list_store_tag(list, index, tag);
        }
    }
    furi_mutex_release(list->mutex);
}

void uhf_tag_list_set_read_tag(UHFTagList* list, const UHFTag* tag, bool locked) {
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    UHFTagListEntry* entry = uhf_tag_list_lookup(list, &tag->epc);
    if(entry) {
        entry->read.banks_done = UHF_TAG_LIST_BANKS;
        entry->read.locked = locked;
        uhf_tag_list_store_tag(list, entry - list->entries, tag);
    }
    furi_mutex_release(list->mutex);
}

void uhf_tag_list_set_unread(UHFTagList* list, const UHFEpc* epc) {
    furi_check(furi_mutex_acquire(list->mutex, FuriWaitForever) == FuriStatusOk);
    UHFTagListEntry* entry = uhf_tag_list_lookup(list, epc);
    if(entry) {
        size_t index = entry - list->entries;
        entry->read = (UHFTagListReadState){0};
        entry->has_tid = false;
        if(list->tags[index]) uhf_tag_free(list->tags[index]);
        list->tags[index] = NULL;
    }
    furi_mutex_release(list->mutex);
}
