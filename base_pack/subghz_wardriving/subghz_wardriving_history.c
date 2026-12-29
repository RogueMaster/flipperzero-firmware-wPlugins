#include "subghz_wardriving_history.h"
#include "helpers/subghz_wardriving_txrx.h"
#include <lib/subghz/receiver.h>
#include <lib/subghz/blocks/custom_btn.h>
#include <lib/subghz/protocols/alutech_at_4n.h>
#include <lib/subghz/protocols/came_twee.h>
#include <lib/subghz/protocols/hcs362.h>
#include <lib/subghz/protocols/keeloq.h>
#include <bit_lib/bit_lib.h>
#include <flipper_format/flipper_format.h>

#include <furi.h>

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

// The largest block that one signal needs, for its text. A decoded one has up to about 330
// characters; a few have more and take up to 1800 bytes, but asking for that would make "Delete
// old signals" drop more. The text of a BinRAW takes up to 7300, next to holes that are too small
#define SUBGHZ_HISTORY_BLOCK_ITEM 1024
#define SUBGHZ_HISTORY_BLOCK_RAW  10240

typedef struct {
    // Only what a row of the list shows, a few dozen bytes. The full text is made again from
    // flipper_string when the signal is opened
    FuriString* row_text;
    FlipperFormat* flipper_string;
    uint8_t type;
    SubGhzRadioPreset* preset;
    DateTime datetime;
    uint64_t key; // 0 for a signal without one
    const SubGhzProtocol* protocol;
    SubGhzGeoPoint point;
    uint16_t id;
    uint16_t repeats;
    uint8_t hash_data;
    SubGhzSaveState save_state;
} SubGhzHistoryItem;

ARRAY_DEF(SubGhzHistoryItemArray, SubGhzHistoryItem, M_POD_OPLIST) //-V658

#define M_OPL_SubGhzHistoryItemArray_t() ARRAY_OPLIST(SubGhzHistoryItemArray, M_POD_OPLIST)

struct SubGhzHistory {
    uint32_t last_update_timestamp;
    uint16_t last_id;
    uint8_t code_last_hash_data;
    bool code_last_hash_data_set;
    bool full;
    SubGhzHistoryItemArray_t data;
};

SubGhzHistory* subghz_wardriving_history_alloc(void) {
    SubGhzHistory* instance = malloc(sizeof(SubGhzHistory));
    SubGhzHistoryItemArray_init(instance->data);
    instance->full = false;
    return instance;
}

static void subghz_wardriving_history_item_free(SubGhzHistoryItem* item) {
    furi_string_free(item->row_text);
    furi_string_free(item->preset->name);
    free(item->preset);
    flipper_format_free(item->flipper_string);
}

void subghz_wardriving_history_free(SubGhzHistory* instance) {
    furi_assert(instance);
    for
        M_EACH(item, instance->data, SubGhzHistoryItemArray_t) {
            subghz_wardriving_history_item_free(item);
        }
    SubGhzHistoryItemArray_clear(instance->data);
    free(instance);
}

uint16_t subghz_wardriving_history_get_id(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    return SubGhzHistoryItemArray_get(instance->data, idx)->id;
}

bool subghz_wardriving_history_find(SubGhzHistory* instance, uint16_t id, uint16_t* idx) {
    furi_assert(instance);
    for(size_t i = 0; i < SubGhzHistoryItemArray_size(instance->data); i++) {
        if(SubGhzHistoryItemArray_get(instance->data, i)->id == id) {
            *idx = (uint16_t)i;
            return true;
        }
    }
    return false;
}

uint16_t subghz_wardriving_history_get_repeats(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->data, idx);
    return item->repeats;
}

SubGhzRadioPreset*
    subghz_wardriving_history_get_radio_preset(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->data, idx);
    return item->preset;
}

SubGhzGeoPoint subghz_wardriving_history_get_point(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    return SubGhzHistoryItemArray_get(instance->data, idx)->point;
}

void subghz_wardriving_history_reset(SubGhzHistory* instance) {
    furi_assert(instance);
    for
        M_EACH(item, instance->data, SubGhzHistoryItemArray_t) {
            subghz_wardriving_history_item_free(item);
        }
    SubGhzHistoryItemArray_reset(instance->data);
    subghz_wardriving_txrx_tx_block_reserve(SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT);
    instance->full = false;
    instance->code_last_hash_data_set = false;
}

// The held send block only has to cover the widest protocol still in the list
static size_t subghz_wardriving_history_tx_block_need(SubGhzHistory* instance) {
    size_t need = SUBGHZ_TX_MIN_FREE_BLOCK_DEFAULT;
    for(size_t i = 0; i < SubGhzHistoryItemArray_size(instance->data); i++) {
        const size_t item_need = subghz_wardriving_txrx_tx_block_need(
            SubGhzHistoryItemArray_get(instance->data, i)->protocol->name);
        if(item_need > need) need = item_need;
    }
    return need;
}

void subghz_wardriving_history_delete_item(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);

    if(idx < SubGhzHistoryItemArray_size(instance->data)) {
        SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->data, idx);
        subghz_wardriving_history_item_free(item);
        SubGhzHistoryItemArray_remove_v(instance->data, idx, idx + 1);
        // Something real changed, so the next check measures the heap as it is now
        instance->full = false;
        subghz_wardriving_txrx_tx_block_shrink(subghz_wardriving_history_tx_block_need(instance));
    }
}

uint16_t subghz_wardriving_history_get_count(SubGhzHistory* instance) {
    furi_assert(instance);
    return (uint16_t)SubGhzHistoryItemArray_size(instance->data);
}

uint8_t subghz_wardriving_history_get_type_protocol(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->data, idx);
    return item->type;
}

const char* subghz_wardriving_history_get_protocol_name(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    return SubGhzHistoryItemArray_get(instance->data, idx)->protocol->name;
}

DateTime subghz_wardriving_history_get_datetime(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    return SubGhzHistoryItemArray_get(instance->data, idx)->datetime;
}

FlipperFormat* subghz_wardriving_history_get_raw_data(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    return SubGhzHistoryItemArray_get(instance->data, idx)->flipper_string;
}

// Is there a free block for the largest allocation one more signal of this type makes
static bool subghz_wardriving_history_has_block_for(uint8_t type, size_t slack) {
    size_t block = (type == SubGhzProtocolTypeBinRAW) ? SUBGHZ_HISTORY_BLOCK_RAW :
                                                        SUBGHZ_HISTORY_BLOCK_ITEM;
    // Only what the record needs. Room for a send is up to the send block: receiving must not
    // stop because a send might not fit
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
    if(subghz_wardriving_history_get_count(instance) >= SUBGHZ_HISTORY_MAX) return true;
    // It needs more than twice as much, so it says nothing about room for the others
    if(type == SubGhzProtocolTypeBinRAW) return !subghz_wardriving_history_has_room_for(type, 0);
    instance->full = !subghz_wardriving_history_has_room_for(
        type, instance->full ? SUBGHZ_HISTORY_FULL_CLEAR_SLACK : 0);
    return instance->full;
}

bool subghz_wardriving_history_was_full(SubGhzHistory* instance) {
    furi_assert(instance);
    return instance->full || (subghz_wardriving_history_get_count(instance) >= SUBGHZ_HISTORY_MAX);
}

SubGhzHistoryRoom subghz_wardriving_history_get_room(SubGhzHistory* instance) {
    furi_assert(instance);
    if(subghz_wardriving_history_get_count(instance) >= SUBGHZ_HISTORY_MAX)
        return SubGhzHistoryRoomNoRow;
    return subghz_wardriving_history_full(instance, SubGhzProtocolTypeStatic) ?
               SubGhzHistoryRoomNoMemory :
               SubGhzHistoryRoomLeft;
}

const char* subghz_wardriving_history_get_row_text(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    return furi_string_get_cstr(SubGhzHistoryItemArray_get(instance->data, idx)->row_text);
}

// Find "<key>[0x]<HEX>" as a word of its own. Skips the likes of "Btn:left" and "Cnt:????"
static bool subghz_wardriving_history_find_hex(
    const char* text,
    const char* key,
    const char** start,
    size_t* length) {
    const size_t key_length = strlen(key);
    for(const char* p = text; (p = strstr(p, key)) != NULL; p += key_length) {
        if((p != text) && !strchr(" \r\n", p[-1])) continue;
        const char* value = p + key_length;
        value += strspn(value, " ");
        if((value[0] == '0') && ((value[1] == 'x') || (value[1] == 'X'))) value += 2;
        const char* end = value + strspn(value, "0123456789ABCDEFabcdef");
        // strchr also finds the end of the text
        if((end > value) && strchr(" \r\n", *end)) {
            *start = value;
            *length = (size_t)(end - value);
            return true;
        }
    }
    return false;
}

static bool subghz_wardriving_history_is_zero(const char* text, size_t length) {
    return strspn(text, "0") >= length;
}

// "\t<serial>/<button>" from the text of a rolling code
static bool
    subghz_wardriving_history_cat_serial(FuriString* out, const char* protocol, const char* text) {
    const char* serial = NULL;
    size_t serial_length = 0;
    if(!subghz_wardriving_history_find_hex(text, "Sn:", &serial, &serial_length) &&
       !subghz_wardriving_history_find_hex(text, "Serial:", &serial, &serial_length) &&
       !subghz_wardriving_history_find_hex(text, "Id:", &serial, &serial_length)) {
        if(!subghz_wardriving_history_find_hex(text, "Fix:", &serial, &serial_length)) {
            return false;
        }
        // The first digit of these is the button
        if((serial_length == 8) && (!strcmp(protocol, SUBGHZ_PROTOCOL_KEELOQ_NAME) ||
                                    !strcmp(protocol, SUBGHZ_PROTOCOL_HCS362_NAME))) {
            serial++;
            serial_length--;
        }
    }

    const char* button = NULL;
    size_t button_length = 0;
    if(!subghz_wardriving_history_find_hex(text, "Btn:", &button, &button_length)) {
        subghz_wardriving_history_find_hex(text, "SwID:", &button, &button_length);
    }

    // Without its keys on the SD card a decoder leaves both at zero
    if(subghz_wardriving_history_is_zero(serial, serial_length) &&
       (!button || subghz_wardriving_history_is_zero(button, button_length))) {
        return false;
    }

    while(button && (button_length > 1) && (*button == '0')) {
        button++;
        button_length--;
    }

    // After \t the name may be cut to keep the serial number whole, after \v it may not
    furi_string_cat_printf(
        out,
        "%c%.*s",
        strcmp(protocol, SUBGHZ_PROTOCOL_ALUTECH_AT_4N_NAME) ? '\t' : '\v',
        (int)serial_length,
        serial);
    if(button) furi_string_cat_printf(out, "/%.*s", (int)button_length, button);
    return true;
}

// Without the bits at the end of "Princeton 24bit" and "Hay21 - 21bit"
static size_t subghz_wardriving_history_name_length(const char* line, size_t length) {
    size_t name_length = length;
    while(name_length && (line[name_length - 1] != ' ')) {
        name_length--;
    }
    const size_t digits = strspn(&line[name_length], "0123456789");
    if(!name_length || !digits || (line[name_length + digits] != 'b')) name_length = length;
    while(name_length && strchr(" -", line[name_length - 1])) {
        name_length--;
    }
    return name_length;
}

// The name of the remote and what tells it apart from another one, as in the list of the
// firmware's Read
static FuriString* subghz_wardriving_history_make_row_text(
    SubGhzProtocolDecoderBase* decoder_base,
    FlipperFormat* saved,
    uint64_t key) {
    const char* protocol = decoder_base->protocol->name;
    FuriString* text = furi_string_alloc();
    FuriString* maker = furi_string_alloc();
    subghz_protocol_decoder_base_get_string(decoder_base, text);
    // That has also set up the buttons to send, for whatever signal is open now
    subghz_custom_btns_reset();

    // The first line has the name of the variant, which the protocol's own name lacks
    const char* line = furi_string_get_cstr(text);
    const size_t length = strcspn(line, "\r\n");

    // These two are used by many makers, and that name says more
    FuriString* row = furi_string_alloc();
    const char* hcs_maker = strcmp(protocol, SUBGHZ_PROTOCOL_HCS362_NAME) ? NULL :
                                                                            strstr(line, "MF:");
    if(hcs_maker) {
        hcs_maker += strlen("MF:");
        if(!strncmp(hcs_maker, "Unknown", 7)) furi_string_set_str(row, "HCS362 ");
        furi_string_cat_printf(row, "%.*s", (int)strcspn(hcs_maker, "\r\n"), hcs_maker);
    } else if(
        !strcmp(protocol, SUBGHZ_PROTOCOL_KEELOQ_NAME) && flipper_format_rewind(saved) &&
        flipper_format_read_string(saved, "Manufacture", maker)) {
        // HR: the variant with a shorter pulse
        const bool hr = (length > 3) && !strncmp(&line[length - 3], " HR", 3);
        furi_string_printf(row, "KL %s%s", hr ? "HR " : "", furi_string_get_cstr(maker));
    } else {
        furi_string_set_strn(row, line, subghz_wardriving_history_name_length(line, length));
    }

    const bool rolling =
        (subghz_protocol_decoder_base_get_type(decoder_base) == SubGhzProtocolTypeDynamic) ||
        !strcmp(protocol, SUBGHZ_PROTOCOL_CAME_TWEE_NAME);
    if(!(rolling && subghz_wardriving_history_cat_serial(row, protocol, line))) {
        if(key >> 32) {
            furi_string_cat_printf(row, " %lX%08lX", (uint32_t)(key >> 32), (uint32_t)key);
        } else if(key) {
            // Short enough to be shown whole, as a serial number is
            furi_string_cat_printf(row, "\t%lX", (uint32_t)key);
        } else {
            furi_string_set_strn(row, line, length);
        }
    }
    furi_string_free(maker);
    furi_string_free(text);
    return row;
}

bool subghz_wardriving_history_is_echo(SubGhzHistory* instance, void* context) {
    furi_assert(instance);
    furi_assert(context);

    const uint8_t hash_data = subghz_protocol_decoder_base_get_hash_data(context);
    const uint32_t now = furi_get_tick();
    const bool echo = instance->code_last_hash_data_set &&
                      (instance->code_last_hash_data == hash_data) &&
                      ((now - instance->last_update_timestamp) < 600);
    instance->code_last_hash_data = hash_data;
    instance->code_last_hash_data_set = true;
    instance->last_update_timestamp = now;
    return echo;
}

static uint64_t subghz_wardriving_history_read_key(FlipperFormat* flipper_format) {
    uint8_t data[sizeof(uint64_t)];
    return flipper_format_rewind(flipper_format) &&
                   flipper_format_read_hex(flipper_format, "Key", data, sizeof(data)) ?
               bit_lib_bytes_to_num_be(data, sizeof(data)) :
               0;
}

// The newest record of the same signal, or NULL. The hash is 8 bits, so it only says what is
// worth comparing: with 15 signals of one protocol two of them share it in one list out of three.
// NULL as the key stands for any. Bin RAW has none, so its signals are never taken for the same
static SubGhzHistoryItem* subghz_wardriving_history_find_same(
    SubGhzHistory* instance,
    const SubGhzProtocol* protocol,
    uint8_t hash_data,
    const uint64_t* key) {
    if(protocol->type == SubGhzProtocolTypeBinRAW) return NULL;
    for(size_t i = SubGhzHistoryItemArray_size(instance->data); i > 0; i--) {
        SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->data, i - 1);
        if((item->protocol == protocol) && (item->hash_data == hash_data) &&
           (!key || (item->key == *key))) {
            return item;
        }
    }
    return NULL;
}

// A file without a position is not all there is to save any more
static void subghz_wardriving_history_set_point(SubGhzHistoryItem* item, SubGhzGeoPoint point) {
    if((item->save_state == SubGhzSaveStateSaved) && !subghz_geo_is_known(item->point)) {
        item->save_state = SubGhzSaveStateNone;
    }
    item->point = point;
}

bool subghz_wardriving_history_merge(
    SubGhzHistory* instance,
    void* context,
    SubGhzRadioPreset* preset,
    SubGhzGeoPoint point) {
    furi_assert(instance);
    furi_assert(context);

    SubGhzProtocolDecoderBase* decoder_base = context;
    const SubGhzProtocol* protocol = decoder_base->protocol;
    const uint8_t hash_data = subghz_protocol_decoder_base_get_hash_data(decoder_base);

    if(!subghz_wardriving_history_find_same(instance, protocol, hash_data, NULL)) return false;

    // Read from the text, as only that is the same for all protocols
    if(!subghz_wardriving_txrx_tx_memory_available(SUBGHZ_HISTORY_BLOCK_ITEM)) return false;
    FlipperFormat* text = flipper_format_string_alloc();
    subghz_protocol_decoder_base_serialize(decoder_base, text, preset);
    const uint64_t key = subghz_wardriving_history_read_key(text);
    flipper_format_free(text);
    SubGhzHistoryItem* item =
        subghz_wardriving_history_find_same(instance, protocol, hash_data, &key);
    if(!item) return false;

    furi_hal_rtc_get_datetime(&item->datetime);
    item->repeats++;
    // Heard again without a position: the last known one still says more than none
    if(subghz_geo_is_known(point)) subghz_wardriving_history_set_point(item, point);

    // To the end
    const SubGhzHistoryItem moved = *item;
    const size_t idx = item - SubGhzHistoryItemArray_get(instance->data, 0);
    SubGhzHistoryItemArray_remove_v(instance->data, idx, idx + 1);
    *SubGhzHistoryItemArray_push_raw(instance->data) = moved;
    return true;
}

bool subghz_wardriving_history_add_to_history(
    SubGhzHistory* instance,
    void* context,
    SubGhzRadioPreset* preset,
    SubGhzGeoPoint point) {
    furi_assert(instance);
    furi_assert(context);

    SubGhzProtocolDecoderBase* decoder_base = context;
    if(subghz_wardriving_history_full(instance, decoder_base->protocol->type)) return false;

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

    FlipperFormat* flipper_string = flipper_format_string_alloc();
    subghz_protocol_decoder_base_serialize(decoder_base, flipper_string, preset);
    const uint8_t hash_data = subghz_protocol_decoder_base_get_hash_data(decoder_base);
    const uint64_t key = subghz_wardriving_history_read_key(flipper_string);
    const SubGhzHistoryItem* same =
        subghz_wardriving_history_find_same(instance, decoder_base->protocol, hash_data, &key);
    const uint16_t repeats = same ? same->repeats + 1 : 0;

    SubGhzHistoryItem* item = SubGhzHistoryItemArray_push_raw(instance->data);
    item->flipper_string = flipper_string;
    item->preset = malloc(sizeof(SubGhzRadioPreset));
    // Of this signal: some protocols have fixed and rolling codes
    item->type = subghz_protocol_decoder_base_get_type(decoder_base);
    item->preset->frequency = preset->frequency;
    item->preset->name = furi_string_alloc();
    furi_string_set(item->preset->name, preset->name);
    item->preset->data = preset->data;
    item->preset->data_size = preset->data_size;
    furi_hal_rtc_get_datetime(&item->datetime);
    item->hash_data = hash_data;
    item->key = key;
    item->protocol = decoder_base->protocol;
    item->repeats = repeats;
    item->point = point;
    item->save_state = SubGhzSaveStateNone;
    // 0 stands for no signal
    if(++instance->last_id == 0) instance->last_id = 1;
    item->id = instance->last_id;

    item->row_text = subghz_wardriving_history_make_row_text(decoder_base, flipper_string, key);
    return true;
}

void subghz_wardriving_history_remove_duplicates(SubGhzHistory* instance) {
    furi_assert(instance);

    // From the newest down, so that a delete moves only what was already looked at
    for(uint16_t idx = subghz_wardriving_history_get_count(instance); idx > 0; idx--) {
        const SubGhzHistoryItem* item = SubGhzHistoryItemArray_get(instance->data, idx - 1);
        SubGhzHistoryItem* newest = subghz_wardriving_history_find_same(
            instance, item->protocol, item->hash_data, &item->key);
        if(!newest || (newest == item)) continue;
        const bool placed = subghz_geo_is_known(item->point);
        if(placed && !subghz_geo_is_known(newest->point)) {
            subghz_wardriving_history_set_point(newest, item->point);
        }
        // Its file is as good as one of the newest, unless only that one has a position
        if((item->save_state == SubGhzSaveStateSaved) &&
           (placed || !subghz_geo_is_known(newest->point))) {
            newest->save_state = SubGhzSaveStateSaved;
        }
        subghz_wardriving_history_delete_item(instance, idx - 1);
    }
}

SubGhzSaveState subghz_wardriving_history_get_save_state(SubGhzHistory* instance, uint16_t idx) {
    furi_assert(instance);
    return SubGhzHistoryItemArray_get(instance->data, idx)->save_state;
}

void subghz_wardriving_history_set_save_state(
    SubGhzHistory* instance,
    uint16_t idx,
    SubGhzSaveState state) {
    furi_assert(instance);
    SubGhzHistoryItemArray_get(instance->data, idx)->save_state = state;
}

uint16_t subghz_wardriving_history_get_unsaved(SubGhzHistory* instance) {
    furi_assert(instance);
    uint16_t count = 0;
    for(uint16_t i = 0; i < subghz_wardriving_history_get_count(instance); i++) {
        if(subghz_wardriving_history_get_save_state(instance, i) != SubGhzSaveStateSaved) count++;
    }
    return count;
}
