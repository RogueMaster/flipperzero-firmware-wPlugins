#include <lib/nfc/protocols/mf_desfire/mf_desfire.h>
#include "../metroflip_i.h"
#include "desfire.h"
#include <string.h>
#include <applications/services/storage/storage.h>
#include <toolbox/stream/stream.h>
#include <toolbox/stream/buffered_file_stream.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a_poller.h>

#define DESFIRE_CARDS_PATH APP_ASSETS_PATH("desfire/cards.txt")

#define DESFIRE_AID_SIZE sizeof(((MfDesfireApplicationId*)0)->data)

// The list of known cards, made of "AAAAAA,card_name,locked" lines
typedef struct {
    Storage* storage;
    Stream* stream;
    FuriString* name;

    // Last line read. The name is in the string above
    uint8_t aid[DESFIRE_AID_SIZE];
    bool locked;
} DesfireCards;

static void desfire_cards_open(DesfireCards* cards) {
    cards->storage = furi_record_open(RECORD_STORAGE);
    cards->stream = buffered_file_stream_alloc(cards->storage);
    cards->name = furi_string_alloc();
    buffered_file_stream_open(cards->stream, DESFIRE_CARDS_PATH, FSAM_READ, FSOM_OPEN_EXISTING);
}

static void desfire_cards_close(DesfireCards* cards) {
    furi_string_free(cards->name);
    buffered_file_stream_close(cards->stream);
    stream_free(cards->stream);
    furi_record_close(RECORD_STORAGE);
}

// Go to the next valid line. Returns false at the end of the list
static bool desfire_cards_next(DesfireCards* cards) {
    while(stream_read_line(cards->stream, cards->name)) {
        const char* line = furi_string_get_cstr(cards->name);
        char* name;
        uint32_t aid = strtoul(line, &name, 16);
        const char* name_end = strrchr(line, ',');
        if(name - line != 2 * DESFIRE_AID_SIZE || *name != ',' || name_end <= name + 1) continue;

        cards->aid[0] = aid >> 16;
        cards->aid[1] = aid >> 8;
        cards->aid[2] = aid;
        cards->locked = name_end[1] == '1';
        furi_string_left(cards->name, name_end - line);
        furi_string_right(cards->name, 2 * DESFIRE_AID_SIZE + 1);
        return true;
    }
    return false;
}

const char* desfire_type(const MfDesfireData* data) {
    if(!data || !data->application_ids) return "Unknown Card";

    // Static buffer to hold the matched card name across function calls.
    // Caller uses the pointer until next call to desfire_type.
    static char matched_name[64];
    const char* card_name = "Unknown Card";

    DesfireCards cards;
    desfire_cards_open(&cards);

    // A card can have several known applications: the first one on the card tells its type
    uint32_t count = simple_array_get_count(data->application_ids);
    while(count > 0 && desfire_cards_next(&cards)) {
        for(uint32_t i = 0; i < count; i++) {
            const MfDesfireApplicationId* app = simple_array_cget(data->application_ids, i);
            if(memcmp(app->data, cards.aid, sizeof(cards.aid)) == 0) {
                strlcpy(matched_name, furi_string_get_cstr(cards.name), sizeof(matched_name));
                card_name = matched_name;
                count = i; // only the ones before it matter now
            }
        }
    }

    desfire_cards_close(&cards);
    return card_name;
}

#define DESFIRE_SELECT           0x5A
#define DESFIRE_READ_RECORDS     0xBB
#define DESFIRE_ADDITIONAL_FRAME 0xAF // the command and the status for the next part of an answer
#define DESFIRE_FREE_ACCESS      0x0E // no key needed
#define DESFIRE_MAX_RECORDS_SIZE 4096
#define DESFIRE_FRAME_SIZE       256

static bool desfire_is_free(const MfDesfireFileSettings* settings) {
    for(uint32_t i = 0; i < settings->access_rights_len; i++) {
        uint16_t rights = settings->access_rights[i];
        if(rights >> 12 == DESFIRE_FREE_ACCESS) return true; // to read
        if((rights >> 4 & 0x0F) == DESFIRE_FREE_ACCESS) return true; // to read and write
    }
    return false;
}

// A file with records that anyone can read, but the firmware did not
static bool desfire_is_missing(const MfDesfireApplication* app, uint32_t file) {
    const MfDesfireFileSettings* settings = simple_array_cget(app->file_settings, file);
    const MfDesfireFileData* data = simple_array_cget(app->file_data, file);
    return (settings->type == MfDesfireFileTypeLinearRecord ||
            settings->type == MfDesfireFileTypeCyclicRecord) &&
           desfire_is_free(settings) && simple_array_get_count(data->data) == 0;
}

// The firmware has stopped before it came to the data of the files, or even to the list of them
static bool desfire_is_unfinished(const MfDesfireApplication* app) {
    uint32_t files = simple_array_get_count(app->file_ids);
    return simple_array_get_count(app->file_data) != files ||
           (!files && app->key_settings.is_free_directory_list);
}

bool desfire_is_complete(const MfDesfireData* data, MfDesfireError error) {
    bool is_record_missing = false; // in the last application
    for(uint32_t i = 0; i < simple_array_get_count(data->applications); i++) {
        const MfDesfireApplication* app = simple_array_cget(data->applications, i);
        if(desfire_is_unfinished(app)) return false;

        is_record_missing = false;
        for(uint32_t j = 0; j < simple_array_get_count(app->file_data); j++) {
            const MfDesfireFileSettings* settings = simple_array_cget(app->file_settings, j);
            const MfDesfireFileData* file = simple_array_cget(app->file_data, j);
            if(desfire_is_missing(app, j)) {
                is_record_missing = true;
            } else if(
                settings->type <= MfDesfireFileTypeValue && desfire_is_free(settings) &&
                simple_array_get_count(file->data) == 0) {
                return false;
            }
        }
    }

    // The first two are answers of the card, which it gives each time. What the firmware asks for the
    // records ends with the last one
    return error == MfDesfireErrorNone || error == MfDesfireErrorAuthentication ||
           error == MfDesfireErrorCommandNotSupported ||
           (error == MfDesfireErrorProtocol && is_record_missing);
}

uint32_t desfire_size(const MfDesfireData* data) {
    uint32_t size = simple_array_get_count(data->application_ids);
    for(uint32_t i = 0; i < simple_array_get_count(data->applications); i++) {
        const MfDesfireApplication* app = simple_array_cget(data->applications, i);
        size += simple_array_get_count(app->key_versions);
        size += simple_array_get_count(app->file_ids);
        size += simple_array_get_count(app->file_settings);
        for(uint32_t j = 0; j < simple_array_get_count(app->file_data); j++) {
            const MfDesfireFileData* file = simple_array_cget(app->file_data, j);
            size += simple_array_get_count(file->data);
        }
    }
    return size;
}

void desfire_remove_unfinished(MfDesfireData* data) {
    for(uint32_t i = 0; i < simple_array_get_count(data->applications); i++) {
        MfDesfireApplication* app = simple_array_get(data->applications, i);
        if(!desfire_is_unfinished(app)) continue;
        simple_array_reset(app->file_ids);
        simple_array_reset(app->file_settings);
        simple_array_reset(app->file_data);
    }
}

/* The answer to a command, and its status. The firmware has functions for this, but their names are not
 * the same in all firmwares, and an app that needs a missing one does not start at all.
 *
 * The command is overwritten. Returns false if there is no answer */
static bool desfire_send(
    Iso14443_4aPoller* poller,
    BitBuffer* command,
    BitBuffer* frame,
    BitBuffer* answer,
    uint8_t* status) {
    bit_buffer_reset(answer);
    do {
        bit_buffer_reset(frame);
        if(iso14443_4a_poller_send_block(poller, command, frame) != Iso14443_4aErrorNone) {
            return false;
        }
        const size_t size = bit_buffer_get_size_bytes(frame);
        if(!size) return false;
        *status = bit_buffer_get_byte(frame, 0);

        // More than what was asked for, there is something wrong
        const size_t free_size =
            bit_buffer_get_capacity_bytes(answer) - bit_buffer_get_size_bytes(answer);
        if(size - 1 > free_size) return false;
        bit_buffer_append_right(answer, frame, 1);

        bit_buffer_reset(command);
        bit_buffer_append_byte(command, DESFIRE_ADDITIONAL_FRAME);
    } while(*status == DESFIRE_ADDITIONAL_FRAME);
    return true;
}

// Returns false if the card was moved away
static bool desfire_read_records(Iso14443_4aPoller* poller, MfDesfireData* data) {
    BitBuffer* command = bit_buffer_alloc(8);
    BitBuffer* frame = bit_buffer_alloc(DESFIRE_FRAME_SIZE);
    bool is_there = true;

    uint32_t apps = simple_array_get_count(data->applications);
    for(uint32_t i = 0; i < apps && is_there; i++) {
        MfDesfireApplication* app = simple_array_get(data->applications, i);
        bool is_selected = false;
        for(uint32_t j = 0; j < simple_array_get_count(app->file_data) && is_there; j++) {
            const MfDesfireFileSettings* settings = simple_array_cget(app->file_settings, j);
            const uint32_t size = settings->record.size * settings->record.cur;
            if(!desfire_is_missing(app, j) || !size || size > DESFIRE_MAX_RECORDS_SIZE) continue;

            BitBuffer* records = bit_buffer_alloc(size);
            uint8_t status = 0;
            if(!is_selected) {
                const MfDesfireApplicationId* id = simple_array_cget(data->application_ids, i);
                bit_buffer_reset(command);
                bit_buffer_append_byte(command, DESFIRE_SELECT);
                bit_buffer_append_bytes(command, id->data, sizeof(id->data));
                is_there = desfire_send(poller, command, frame, records, &status);
                is_selected = is_there && !status;
            }
            if(is_selected) {
                // Up to the newest record, and all of them
                const uint8_t offset_and_count[2 * 3] = {0};
                bit_buffer_reset(command);
                bit_buffer_append_byte(command, DESFIRE_READ_RECORDS);
                bit_buffer_append_byte(
                    command, *(const MfDesfireFileId*)simple_array_cget(app->file_ids, j));
                bit_buffer_append_bytes(command, offset_and_count, sizeof(offset_and_count));
                is_there = desfire_send(poller, command, frame, records, &status);
                if(is_there && !status && bit_buffer_get_size_bytes(records) == size) {
                    MfDesfireFileData* file = simple_array_get(app->file_data, j);
                    simple_array_init(file->data, size);
                    bit_buffer_write_bytes(records, simple_array_get_data(file->data), size);
                }
            }
            bit_buffer_free(records);
            if(!is_selected) break;
        }
    }

    bit_buffer_free(frame);
    bit_buffer_free(command);
    return is_there;
}

static NfcCommand desfire_records_callback(NfcGenericEvent event, void* context) {
    Metroflip* app = context;
    const Iso14443_4aPollerEvent* card_event = event.event_data;
    MfDesfireData* data =
        (MfDesfireData*)nfc_device_get_data(app->nfc_device, NfcProtocolMfDesfire);

    bool success = card_event->type == Iso14443_4aPollerEventTypeReady &&
                   desfire_read_records(event.instance, data);
    view_dispatcher_send_custom_event(
        app->view_dispatcher,
        success ? MetroflipCustomEventPollerSuccess : MetroflipCustomEventCardLost);
    return NfcCommandStop;
}

bool desfire_start_reading_records(Metroflip* app) {
    const MfDesfireData* data = nfc_device_get_data(app->nfc_device, NfcProtocolMfDesfire);
    for(uint32_t i = 0; i < simple_array_get_count(data->applications); i++) {
        const MfDesfireApplication* desfire_app = simple_array_cget(data->applications, i);
        for(uint32_t j = 0; j < simple_array_get_count(desfire_app->file_data); j++) {
            const MfDesfireFileSettings* settings =
                simple_array_cget(desfire_app->file_settings, j);
            if(!desfire_is_missing(desfire_app, j) || !settings->record.cur) continue;

            app->poller = nfc_poller_alloc(app->nfc, NfcProtocolIso14443_4a);
            nfc_poller_start(app->poller, desfire_records_callback, app);
            return true;
        }
    }
    return false;
}

bool is_desfire_locked(const char* card_name) {
    if(!card_name) return true;

    DesfireCards cards;
    desfire_cards_open(&cards);

    bool locked = true;
    while(desfire_cards_next(&cards)) {
        if(furi_string_equal(cards.name, card_name)) {
            locked = cards.locked;
            break;
        }
    }

    desfire_cards_close(&cards);
    return locked;
}
