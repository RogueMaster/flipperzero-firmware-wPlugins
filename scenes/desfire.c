#include <lib/nfc/protocols/mf_desfire/mf_desfire.h>
#include "../metroflip_i.h"
#include "desfire.h"
#include <string.h>
#include <applications/services/storage/storage.h>
#include <toolbox/stream/stream.h>
#include <toolbox/stream/buffered_file_stream.h>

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
    buffered_file_stream_open(
        cards->stream, DESFIRE_CARDS_PATH, FSAM_READ, FSOM_OPEN_EXISTING);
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
