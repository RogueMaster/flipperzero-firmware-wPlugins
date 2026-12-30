#pragma once

#include <furi.h>
#include "uhf_tag.h"

// Tags found by a multi-read (inventory), unique by EPC.
// Filled by the worker thread and read by the UI, so every access takes the mutex.
#define UHF_TAG_LIST_MAX          32
// A tag not heard from for this long is treated as out of range
#define UHF_TAG_LIST_STALE_MS     1500
// A tag that answered this recently is read on before all others
#define UHF_TAG_LIST_ANSWERING_MS 200
// Banks read besides the EPC: TID, User and RFU
#define UHF_TAG_LIST_BANKS        3

// Channel and transmit power. Close to the antenna, a tag gets every command with the right
// ones and none at all with others.
typedef struct {
    uint8_t channel;
    uint8_t power_step; // see uhf_worker_power_steps
} UHFLink;

// How far reading a tag's other banks has got. Kept per tag, so that a read can be
// cut short at any point and picked up again later.
typedef struct {
    uint8_t banks_done; // UHF_TAG_LIST_BANKS once there is nothing left to read
    bool incomplete; // some bank may hold more than what got through
    uint8_t low; // the current bank's length in words is still (0: not started)
    uint8_t high; //   between low - 1 and high
    uint8_t fails; // times in a row the tag didn't answer at the current length
    uint8_t rounds; // searches that ended without the tag confirming the bank's end
    uint8_t denials; // times in a row the tag denied the access password
    bool locked; // a bank needs a password that we don't have
    bool unsure; // high was lowered only because the tag didn't answer
    UHFLink link; // where it last answered
    uint8_t backoff; // grows while the tag doesn't answer
    uint32_t retry_at; // furi tick, only meaningful with a backoff
} UHFTagListReadState;

typedef struct {
    UHFEpc epc;
    int8_t rssi; // dBm, smoothed over recent reads
    uint16_t count; // times seen, saturating
    uint32_t last_seen; // furi tick of the most recent read
    UHFTagListReadState read;
    uint32_t answered_at; // furi tick of its last answer to a read, 0 if there was none
    bool has_tid;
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
UHFTagListResult
    uhf_tag_list_add(UHFTagList* list, const UHFEpc* epc, int8_t rssi, const UHFLink* link);

size_t uhf_tag_list_get_count(UHFTagList* list);

/** Copy an entry out; returns false when index is out of range. */
bool uhf_tag_list_get(UHFTagList* list, size_t index, UHFTagListEntry* out);

/** Copy out the entry for this EPC; returns false if it isn't listed. */
bool uhf_tag_list_find(UHFTagList* list, const UHFEpc* epc, UHFTagListEntry* out);

/** Copy a listed tag out with whatever banks have been read so far. */
bool uhf_tag_list_get_tag(UHFTagList* list, size_t index, UHFTag* out);

/** Copy out the tag with this EPC, only if all of its banks have been read. */
bool uhf_tag_list_find_read_tag(UHFTagList* list, const UHFEpc* epc, UHFTag* out);

/** Number of tags that have all of their banks read. */
size_t uhf_tag_list_get_read_count(UHFTagList* list);

/**
 * Pick the tag whose banks to read next: in range, not finished and not backing off. One
 * that just answered is finished first, because it may be gone in a moment. Then come
 * tags with the fewest banks, then the strongest signal. Returns false if there is
 * nothing to read.
 */
bool uhf_tag_list_next_to_read(UHFTagList* list, size_t* index);

/** Keep the banks of tag and how far reading them has got. An answer also counts as
 *  hearing from the tag. */
void uhf_tag_list_set_banks(
    UHFTagList* list,
    size_t index,
    const UHFTag* tag,
    const UHFTagListReadState* read,
    bool answered);

/** Mark the tag with tag's EPC as fully read, if it is listed. */
void uhf_tag_list_set_read_tag(UHFTagList* list, const UHFTag* tag, bool locked);

/** Forget the banks of the tag with this EPC, because they may have changed. */
void uhf_tag_list_set_unread(UHFTagList* list, const UHFEpc* epc);

/** True if the entry was read within the last UHF_TAG_LIST_STALE_MS. */
bool uhf_tag_list_entry_is_live(const UHFTagListEntry* entry);
