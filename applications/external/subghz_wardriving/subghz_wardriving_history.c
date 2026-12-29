#include "subghz_wardriving_history.h"
#include "helpers/subghz_wardriving_txrx.h"
#include <lib/subghz/receiver.h>
#include <toolbox/stream/stream.h>
#include <flipper_format/flipper_format.h>
#include <flipper_format/flipper_format_i.h>

#include <furi.h>

#define SUBGHZ_HISTORY_MAX 15
_Static_assert(
    SUBGHZ_HISTORY_MAX <= 16,
    "The list has to grow then, count that in subghz_wardriving_history_has_block_for()");

// Room a decoded signal needs. The repeater builds an encoder per received signal, so
// the send block is reserved on top. Every allocation the record makes happens at this
// margin, so it has to hold the largest of them
#define SUBGHZ_HISTORY_RESERVE_ITEM 6144

// A BinRAW capture prints up to 512 bytes as about 2100 characters of text, which grows by
// realloc, so the old and the new copy are live at once
#define SUBGHZ_HISTORY_RESERVE_RAW 14336

// What the largest allocation of one record needs in one block. For a
// decoded signal that is the string the protocol serializes itself into, a few hundred
// bytes. Asking for more than it needs makes a delete free nothing until several freed
// records happen to merge, which is what made one signal drop a whole run of them. The
// string grows by half of its size, so the last steps have the old and the new one live at
// once, next to holes too small for either: up to 7300 bytes for a BinRAW text, and
// 10000 when the position no longer fits the buffer of the text it is inserted into. 1024
// covers about 330 characters before the position is added. Longer ones take up to 1800, but
// asking for that would make "Delete old signals" drop more
#define SUBGHZ_HISTORY_BLOCK_ITEM 1024
#define SUBGHZ_HISTORY_BLOCK_RAW  10240

#define TAG "SubGhzWarDrivingHistory"

struct SubGhzWarDrivingHistoryData {
    FlipperFormat* format;
    uint16_t references;
    bool save_pending;
    SubGhzWarDrivingHistoryData* next_save;
    const char* protocol_name;
    DateTime datetime;
};

typedef struct {
    FuriString* item_str;
    SubGhzWarDrivingHistoryData* payload;
    uint8_t type;
    SubGhzRadioPreset* preset;
    DateTime datetime;
    uint32_t hash_data;
    const SubGhzProtocol* protocol;
    uint16_t repeats;
    float latitude;
    float longitude;
} SubGhzHistoryItem;

ARRAY_DEF(SubGhzHistoryItemArray, SubGhzHistoryItem, M_POD_OPLIST) //-V658

#define M_OPL_SubGhzHistoryItemArray_t() ARRAY_OPLIST(SubGhzHistoryItemArray, M_POD_OPLIST)

typedef struct {
    SubGhzHistoryItemArray_t data;
} SubGhzHistoryStruct;

struct SubGhzHistory {
    FuriMutex* mutex;
    SubGhzWarDrivingHistoryData* autosave_head;
    SubGhzWarDrivingHistoryData* autosave_tail;
    uint16_t autosave_pending; // includes the one payload currently being written
    uint32_t last_update_timestamp;
    uint16_t last_index_write;
    uint32_t code_last_hash_data;
    bool full;
    FuriString* tmp_string;
    SubGhzHistoryStruct* history;
};

void subghz_wardriving_history_lock(SubGhzHistory* instance) {
    furi_check(furi_mutex_acquire(instance->mutex, FuriWaitForever) == FuriStatusOk);
}

void subghz_wardriving_history_unlock(SubGhzHistory* instance) {
    furi_check(furi_mutex_release(instance->mutex) == FuriStatusOk);
}

// Called with the history mutex held. The row and at most one save own references.
static void subghz_wardriving_history_data_release(SubGhzWarDrivingHistoryData* data) {
    furi_check(data && data->references > 0);
    if(--data->references == 0) {
        flipper_format_free(data->format);
        free(data);
    }
}

SubGhzHistory* subghz_wardriving_history_alloc(void) {
    SubGhzHistory* instance = malloc(sizeof(SubGhzHistory));
    instance->mutex = furi_mutex_alloc(FuriMutexTypeRecursive);
    instance->autosave_head = NULL;
    instance->autosave_tail = NULL;
    instance->autosave_pending = 0;
    instance->tmp_string = furi_string_alloc();
    instance->history = malloc(sizeof(SubGhzHistoryStruct));
    SubGhzHistoryItemArray_init(instance->history->data);
    instance->full = false;
    return instance;
}

void subghz_wardriving_history_free(SubGhzHistory* instance) {
    furi_assert(instance);
    subghz_wardriving_history_lock(instance);
    while(instance->autosave_head) {
        SubGhzWarDrivingHistoryData* data = instance->autosave_head;
        instance->autosave_head = data->next_save;
        instance->autosave_pending--;
        subghz_wardriving_history_data_release(data);
    }
    furi_check(instance->autosave_pending == 0); // dispatcher has released its active write
    furi_string_free(instance->tmp_string);
    for
        M_EACH(item, instance->history->data, SubGhzHistoryItemArray_t) {
            furi_string_free(item->item_str);
            furi_string_free(item->preset->name);
            free(item->preset);
            subghz_wardriving_history_data_release(item->payload);
            item->type = 0;
        }
    SubGhzHistoryItemArray_clear(instance->history->data);
    free(instance->history);
    subghz_wardriving_history_unlock(instance);
    furi_mutex_free(instance->mutex);
    free(instance);
}

uint32_t subghz_wardriving_history_get_hash_data(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->hash_data;
}

const SubGhzProtocol*
    subghz_wardriving_history_get_protocol(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->protocol;
}

uint16_t subghz_wardriving_history_get_repeats(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->repeats;
}

uint32_t subghz_wardriving_history_get_frequency(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->preset->frequency;
}

SubGhzRadioPreset*
    subghz_wardriving_history_get_radio_preset(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->preset;
}

const char* subghz_wardriving_history_get_preset(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return furi_string_get_cstr(item->preset->name);
}

float subghz_wardriving_history_get_latitude(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->latitude;
}

float subghz_wardriving_history_get_longitude(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->longitude;
}

void subghz_wardriving_history_reset(SubGhzHistory* instance) {
    furi_assert(instance);
    subghz_wardriving_history_lock(instance);
    furi_string_reset(instance->tmp_string);
    for
        M_EACH(item, instance->history->data, SubGhzHistoryItemArray_t) {
            furi_string_free(item->item_str);
            furi_string_free(item->preset->name);
            free(item->preset);
            subghz_wardriving_history_data_release(item->payload);
            item->type = 0;
        }
    SubGhzHistoryItemArray_reset(instance->history->data);
    subghz_wardriving_txrx_tx_block_reserve(SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT);
    instance->full = false;
    instance->last_index_write = 0;
    instance->code_last_hash_data = 0;
    subghz_wardriving_history_unlock(instance);
}

// The held send block only has to cover the widest protocol still in the list
static size_t subghz_wardriving_history_tx_block_need(SubGhzHistory* instance) {
    size_t need = SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT;
    for(size_t i = 0; i < SubGhzHistoryItemArray_size(instance->history->data); i++) {
        const size_t item_need = subghz_wardriving_txrx_tx_block_need(
            SubGhzHistoryItemArray_get(instance->history->data, i)->protocol->name);
        if(item_need > need) need = item_need;
    }
    return need;
}

void subghz_wardriving_history_delete_item(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    subghz_wardriving_history_lock(instance);

    if(idx < SubGhzHistoryItemArray_size(instance->history->data)) {
        SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
        furi_string_free(item->item_str);
        furi_string_free(item->preset->name);
        free(item->preset);
        subghz_wardriving_history_data_release(item->payload);
        item->type = 0;
        SubGhzHistoryItemArray_remove_v(instance->history->data, idx, idx + 1);
        instance->last_index_write--;
        // Something real changed, so the next check measures the heap as it is now
        instance->full = false;
        subghz_wardriving_txrx_tx_block_shrink(subghz_wardriving_history_tx_block_need(instance));
    }
    subghz_wardriving_history_unlock(instance);
}

uint16_t subghz_wardriving_history_get_item(SubGhzHistory* instance) {
    furi_assert(instance);
    return instance->last_index_write;
}

uint8_t subghz_wardriving_history_get_type_protocol(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    return item->type;
}

const char* subghz_wardriving_history_get_protocol_name(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    if(!item || !item->payload->format) {
        FURI_LOG_E(TAG, "Missing Item");
        furi_string_reset(instance->tmp_string);
        return furi_string_get_cstr(instance->tmp_string);
    }
    flipper_format_rewind(item->payload->format);
    if(!flipper_format_read_string(item->payload->format, "Protocol", instance->tmp_string)) {
        FURI_LOG_E(TAG, "Missing Protocol get_protocol_name");
        furi_string_reset(instance->tmp_string);
    }
    return furi_string_get_cstr(instance->tmp_string);
}

DateTime subghz_wardriving_history_get_datetime(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    if(item) {
        return item->datetime;
    } else {
        return (DateTime){};
    }
}

FlipperFormat* subghz_wardriving_history_get_raw_data(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    if(item->payload->format) {
        return item->payload->format;
    } else {
        return NULL;
    }
}

// Is there a free block for the largest allocation one more signal of this type makes
static bool subghz_wardriving_history_has_block_for(uint8_t type, size_t slack) {
    size_t block = (type == SubGhzProtocolTypeBinRAW) ? SUBGHZ_HISTORY_BLOCK_RAW :
                                                        SUBGHZ_HISTORY_BLOCK_ITEM;
    // Only what the record itself asks for is measured here. Whether a send is still
    // possible is the send block's business and the popup's: a receiver that stops
    // receiving because a send might not fit is the wrong way round, and the block it
    // would be waiting for is one that dropping records cannot produce
    return subghz_wardriving_txrx_tx_memory_available(block + slack);
}

static size_t subghz_wardriving_history_reserve_for(uint8_t type) {
    return (type == SubGhzProtocolTypeBinRAW) ? SUBGHZ_HISTORY_RESERVE_RAW :
                                                SUBGHZ_HISTORY_RESERVE_ITEM;
}

// Is there heap left for one more signal of this type. The slack is what a history that
// already reads full has to get back before it reads otherwise
static bool subghz_wardriving_history_has_room_for(uint8_t type, size_t slack) {
    return (memmgr_get_free_heap() >= subghz_wardriving_history_reserve_for(type) + slack) &&
           subghz_wardriving_history_has_block_for(type, slack);
}

// Widen the send block, unless the list would then read full before this signal is stored, or
// a signal of this type would no longer fit
static void subghz_wardriving_history_tx_block_widen(size_t need, uint8_t type) {
    const size_t held = subghz_wardriving_txrx_tx_block_size();
    if((need > held) && subghz_wardriving_txrx_tx_block_reserve(need) &&
       ((memmgr_get_free_heap() < SUBGHZ_HISTORY_RESERVE_ITEM) ||
        !subghz_wardriving_history_has_block_for(type, 0))) {
        if(held != 0) {
            subghz_wardriving_txrx_tx_block_reserve(held);
        } else {
            // The next RX start tries again and does not check that a signal still fits next to
            // it, so only for the default
            subghz_wardriving_txrx_tx_block_drop();
            subghz_wardriving_txrx_tx_block_shrink(SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT);
        }
    }
}

// Is what the history is short of plain heap? Dropping a record always returns some, so
// while this is true dropping another one gets closer to room. A block wide enough for a
// big signal is the other case: that only appears if freed records happen to sit next to
// each other, and a run of small ones never will, so a reception that is making room has to
// stop there instead of emptying the list for a signal that gets turned away anyway
bool subghz_wardriving_history_needs_heap(SubGhzHistory* instance, uint8_t type) {
    furi_assert(instance);
    return memmgr_get_free_heap() < subghz_wardriving_history_reserve_for(type);
}

bool subghz_wardriving_history_full(SubGhzHistory* instance, uint8_t type) {
    furi_assert(instance);
    subghz_wardriving_history_lock(instance);
    bool full = (instance->autosave_pending >= SUBGHZ_HISTORY_MAX) ||
                (instance->last_index_write >= SUBGHZ_HISTORY_MAX);
    if(!full) {
        instance->full = !subghz_wardriving_history_has_room_for(
            type, instance->full ? SUBGHZ_HISTORY_FULL_CLEAR_SLACK : 0);
        full = instance->full;
    }
    subghz_wardriving_history_unlock(instance);
    return full;
}

bool subghz_wardriving_history_get_text_space_left(
    SubGhzHistory* instance,
    FuriString* output,
    bool ignore_full,
    bool show_sats,
    uint8_t sats,
    uint8_t type) {
    furi_assert(instance);
    subghz_wardriving_history_lock(instance);
    if(subghz_wardriving_history_autosave_full(instance)) {
        if(output != NULL) furi_string_set(output, "Autosave busy");
        subghz_wardriving_history_unlock(instance);
        return true;
    }
    if(!ignore_full) {
        if(instance->last_index_write >= SUBGHZ_HISTORY_MAX) {
            if(output != NULL) furi_string_set(output, "History is FULL");
            subghz_wardriving_history_unlock(instance);
            return true;
        }
        if(subghz_wardriving_history_full(instance, type)) {
            if(output != NULL) furi_string_set(output, "Memory is FULL");
            subghz_wardriving_history_unlock(instance);
            return true;
        }
    }
    if(output != NULL) {
        if(show_sats) {
            furi_string_printf(output, "%d", sats);
        } else {
            furi_string_printf(output, "%02u", instance->last_index_write);
        }
    }
    subghz_wardriving_history_unlock(instance);
    return false;
}

uint16_t subghz_wardriving_history_get_last_index(SubGhzHistory* instance) {
    return instance->last_index_write;
}
void subghz_wardriving_history_get_text_item_menu(
    SubGhzHistory* instance,
    FuriString* output,
    uint16_t idx) {
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    furi_string_set(output, item->item_str);
}

void subghz_wardriving_history_get_time_item_menu(
    SubGhzHistory* instance,
    FuriString* output,
    uint16_t idx) {
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
    DateTime* t = &item->datetime;
    furi_string_printf(output, "%.2d:%.2d:%.2d ", t->hour, t->minute, t->second);
}

bool subghz_wardriving_history_add_to_history(
    SubGhzHistory* instance,
    void* context,
    SubGhzRadioPreset* preset,
    float latitude,
    float longitude) {
    furi_assert(instance);
    furi_assert(context);
    subghz_wardriving_history_lock(instance);

    SubGhzProtocolDecoderBase* decoder_base = context;
    if(subghz_wardriving_history_full(instance, decoder_base->protocol->type)) {
        subghz_wardriving_history_unlock(instance);
        return false;
    }

    uint32_t hash_data = subghz_protocol_decoder_base_get_hash_data(decoder_base);
    if((instance->code_last_hash_data == hash_data) &&
       ((furi_get_tick() - instance->last_update_timestamp) < 600)) {
        instance->last_update_timestamp = furi_get_tick();
        subghz_wardriving_history_unlock(instance);
        return false;
    }

    // Widen the held block so this signal stays sendable. A repeat that was just suppressed
    // never gets here, so it cannot widen it for a record nobody keeps. Failing is allowed:
    // the record is kept either way and the send says so if it comes to that, which beats
    // turning away signals over a block no amount of deleting can produce. The next signal
    // tries again
    subghz_wardriving_history_tx_block_widen(
        subghz_wardriving_history_tx_block_need(instance), decoder_base->protocol->type);
    subghz_wardriving_history_tx_block_widen(
        subghz_wardriving_txrx_tx_block_need(decoder_base->protocol->name),
        decoder_base->protocol->type);

    uint16_t repeats = 0;
    SubGhzHistoryItemArray_it_t it;
    SubGhzHistoryItemArray_it_last(it, instance->history->data);
    while(!SubGhzHistoryItemArray_end_p(it)) {
        SubGhzHistoryItem* search = SubGhzHistoryItemArray_ref(it);
        if(search->hash_data == hash_data && search->protocol == decoder_base->protocol) {
            repeats = search->repeats + 1;
            break;
        }
        SubGhzHistoryItemArray_previous(it);
    }

    instance->code_last_hash_data = hash_data;
    instance->last_update_timestamp = furi_get_tick();

    SubGhzHistoryItem* item = SubGhzHistoryItemArray_push_raw(instance->history->data);
    item->preset = malloc(sizeof(SubGhzRadioPreset));
    item->type = decoder_base->protocol->type;
    // if(decoder_base->protocol->filter & SubGhzProtocolFilter_Weather) {
    //     // Other code uses protocol type to check if signal is usable
    //     // so we can't change the actual protocol type, we fake it here
    //     item->type = SubGhzProtocolWeatherStation;
    // }
    item->preset->frequency = preset->frequency;
    item->preset->name = furi_string_alloc();
    furi_string_set(item->preset->name, preset->name);
    item->preset->data = preset->data;
    item->preset->data_size = preset->data_size;
    furi_hal_rtc_get_datetime(&item->datetime);
    item->hash_data = hash_data;
    item->protocol = decoder_base->protocol;
    item->repeats = repeats;
    item->latitude = latitude;
    item->longitude = longitude;

    item->item_str = furi_string_alloc();
    item->payload = malloc(sizeof(SubGhzWarDrivingHistoryData));
    item->payload->references = 1;
    item->payload->format = flipper_format_string_alloc();
    item->payload->save_pending = false;
    item->payload->next_save = NULL;
    subghz_protocol_decoder_base_serialize(decoder_base, item->payload->format, preset);

    do {
        if(!flipper_format_rewind(item->payload->format)) {
            FURI_LOG_E(TAG, "Rewind error");
            break;
        }
        if(!flipper_format_read_string(item->payload->format, "Protocol", instance->tmp_string)) {
            FURI_LOG_E(TAG, "Missing Protocol add_to_history");
            break;
        }

        // Rewind to line before Protocol
        Stream* stream = flipper_format_get_raw_stream(item->payload->format);
        if(!stream_seek_to_char(stream, '\n', StreamDirectionBackward)) {
            FURI_LOG_E(TAG, "Seek 1 failed");
            break;
        }
        if(!stream_seek(stream, 1, StreamOffsetFromCurrent)) {
            FURI_LOG_E(TAG, "Seek 2 failed");
            break;
        }
        // Insert Lat and Lon at the right place
        if(!stream_insert_format(stream, "Lat: %f\n", (double)latitude)) {
            FURI_LOG_E(TAG, "Unable to add Lat");
            break;
        }
        if(!stream_insert_format(stream, "Lon: %f\n", (double)longitude)) {
            FURI_LOG_E(TAG, "Unable to add Lon");
            break;
        }
    } while(false);

    furi_check(
        decoder_base->protocol && decoder_base->protocol->decoder &&
        decoder_base->protocol->decoder->get_string);
    decoder_base->protocol->decoder->get_string(decoder_base, item->item_str);
    instance->last_index_write++;
    subghz_wardriving_history_unlock(instance);
    return true;
}

void subghz_wardriving_history_remove_duplicates(SubGhzHistory* instance) {
    furi_assert(instance);
    subghz_wardriving_history_lock(instance);

    // Keep the newest occurrence of every signal. m-lib shifts down only what sits above
    // the removed slot, so deleting below the cursor keeps the lower indexes valid - but
    // the kept item slides down with it, hence the i--
    size_t i = SubGhzHistoryItemArray_size(instance->history->data);
    while(i > 0) {
        i--;
        SubGhzHistoryItem* keep = SubGhzHistoryItemArray_get(instance->history->data, i);
        const uint32_t hash_data = keep->hash_data;
        const SubGhzProtocol* protocol = keep->protocol;

        size_t j = i;
        while(j > 0) {
            j--;
            SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, j);
            if((item->hash_data == hash_data) && (item->protocol == protocol)) {
                subghz_wardriving_history_delete_item(instance, (uint16_t)j);
                i--;
            }
        }
    }
    subghz_wardriving_history_unlock(instance);
}

bool subghz_wardriving_history_queue_autosave(SubGhzHistory* instance, uint16_t idx) {
    bool queued = false;
    subghz_wardriving_history_lock(instance);
    if(idx < SubGhzHistoryItemArray_size(instance->history->data)) {
        SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->history->data, idx);
        SubGhzWarDrivingHistoryData* data = item->payload;
        if(data->save_pending) {
            queued = true;
        } else if(instance->autosave_pending < SUBGHZ_HISTORY_MAX) {
            data->references++;
            data->save_pending = true;
            data->protocol_name = item->protocol->name;
            data->datetime = item->datetime;
            data->next_save = NULL;
            if(instance->autosave_tail)
                instance->autosave_tail->next_save = data;
            else
                instance->autosave_head = data;
            instance->autosave_tail = data;
            instance->autosave_pending++;
            queued = true;
        }
    }
    subghz_wardriving_history_unlock(instance);
    return queued;
}

bool subghz_wardriving_history_autosave_full(SubGhzHistory* instance) {
    subghz_wardriving_history_lock(instance);
    const bool full = instance->autosave_pending >= SUBGHZ_HISTORY_MAX;
    subghz_wardriving_history_unlock(instance);
    return full;
}

bool subghz_wardriving_history_take_autosave(
    SubGhzHistory* instance,
    SubGhzWarDrivingHistorySnapshot* snapshot) {
    furi_assert(snapshot);
    memset(snapshot, 0, sizeof(*snapshot));
    subghz_wardriving_history_lock(instance);
    SubGhzWarDrivingHistoryData* data = instance->autosave_head;
    if(data) {
        instance->autosave_head = data->next_save;
        if(!instance->autosave_head) instance->autosave_tail = NULL;
        data->next_save = NULL;
        // Transfer the queue's reference to the active write. It still counts against
        // the backlog bound until release, and is independent of the history row.
        snapshot->owner = data;
        snapshot->data = data->format;
        snapshot->protocol_name = data->protocol_name;
        snapshot->datetime = data->datetime;
    }
    subghz_wardriving_history_unlock(instance);
    return snapshot->owner != NULL;
}

void subghz_wardriving_history_release_autosave(
    SubGhzHistory* instance,
    SubGhzWarDrivingHistorySnapshot* snapshot) {
    furi_assert(snapshot);
    subghz_wardriving_history_lock(instance);
    if(snapshot->owner) {
        snapshot->owner->save_pending = false;
        furi_check(instance->autosave_pending > 0);
        instance->autosave_pending--;
        subghz_wardriving_history_data_release(snapshot->owner);
    }
    memset(snapshot, 0, sizeof(*snapshot));
    subghz_wardriving_history_unlock(instance);
}
