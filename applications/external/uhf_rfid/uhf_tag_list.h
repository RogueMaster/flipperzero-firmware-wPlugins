#pragma once

#include <furi.h>
#include "uhf_tag.h"

// Tags found by a multi-read (inventory), unique by EPC.
// Filled by the worker thread and read by the UI, so every access takes the mutex.
#define UHF_TAG_LIST_MAX      32
// A tag not heard from for this long is treated as out of range
#define UHF_TAG_LIST_STALE_MS 1500

typedef struct {
    UHFEpc epc;
    int8_t rssi; // dBm, smoothed over recent reads
    uint16_t count; // times seen, saturating
    uint32_t last_seen; // furi tick of the most recent read
} UHFTagListEntry;

typedef enum {
    UHFTagListAdded,
    UHFTagListUpdated,
    UHFTagListFull,
} UHFTagListResult;

typedef struct UHFTagList UHFTagList;

UHFTagList* uhf_tag_list_alloc();
void uhf_tag_list_free(UHFTagList* list);
void uhf_tag_list_reset(UHFTagList* list);

/** Add a tag, or bump its count and update its RSSI when its EPC is already listed. */
UHFTagListResult uhf_tag_list_add(UHFTagList* list, const UHFEpc* epc, int8_t rssi);

size_t uhf_tag_list_get_count(UHFTagList* list);

/** Copy an entry out; returns false when index is out of range. */
bool uhf_tag_list_get(UHFTagList* list, size_t index, UHFTagListEntry* out);

/** Copy out the entry for this EPC; returns false if it isn't listed. */
bool uhf_tag_list_find(UHFTagList* list, const UHFEpc* epc, UHFTagListEntry* out);

/** True if the entry was read within the last UHF_TAG_LIST_STALE_MS. */
bool uhf_tag_list_entry_is_live(const UHFTagListEntry* entry);
