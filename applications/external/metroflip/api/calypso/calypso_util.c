#include "metroflip_i.h"
#include "calypso_util.h"
#include "calypso_structure.h"
#include "../metroflip/metroflip_api.h"

#include <toolbox/stream/buffered_file_stream.h>

uint32_t calypso_get_bits(const uint8_t* data, size_t offset, size_t size) {
    uint32_t value = 0;
    for(size_t bit = offset; bit < offset + size; bit++) {
        value <<= 1;
        if(bit < CALYPSO_RECORD_SIZE * 8) value |= (data[bit / 8] >> (7 - bit % 8)) & 1;
    }
    return value;
}

int calypso_get_digits(const uint8_t* data, size_t offset, size_t count) {
    int value = 0;
    for(size_t i = 0; i < count; i++) {
        value = value * 10 + calypso_get_bits(data, offset + i * 4, 4);
    }
    return value;
}

typedef struct {
    const uint8_t* data;
    size_t offset; // in the record, in bits
    const CalypsoNode* node; // that describes the bits at this offset
} CalypsoCursor;

/* Go through a node and all the nodes below it, looking for a key. When it is found, returns true
 * and leaves the cursor on it, otherwise moves the cursor past the node. A node that is not present
 * in the record has no bits, and none of the nodes below it is present either. */
static bool calypso_find(CalypsoCursor* cursor, CalypsoKey key, bool present) {
    const CalypsoNode* node = cursor->node;
    if(present && node->key == key) return true;
    cursor->node++;

    // The value, the bitmap or the count
    size_t header = cursor->offset;
    if(present && node->type != CalypsoNodeContainer) cursor->offset += node->size;

    if(node->type == CalypsoNodeRepeater) {
        const CalypsoNode* item = cursor->node;
        size_t count = present ? calypso_get_bits(cursor->data, header, node->size) : 0;
        // At least once, to move past the item
        do {
            cursor->node = item;
            if(calypso_find(cursor, key, count > 0)) return true;
        } while(count-- > 1);
    } else if(node->type != CalypsoNodeFinal) {
        for(size_t i = 0; i < node->size; i++) {
            bool item_present = present &&
                                (node->type == CalypsoNodeContainer ||
                                 calypso_get_bits(cursor->data, header + node->size - 1 - i, 1));
            if(calypso_find(cursor, key, item_present)) return true;
        }
    }

    return false;
}

bool calypso_get(const CalypsoRecord* record, CalypsoKey key, int* value) {
    CalypsoCursor cursor = {.data = record->data, .node = record->structure};
    bool found = calypso_find(&cursor, key, true);
    *value = found ? calypso_get_bits(record->data, cursor.offset, cursor.node->size) : 0;
    return found;
}

void calypso_days_to_date(uint32_t days, DateTime* date) {
    if(days == 0) {
        memset(date, 0, sizeof(DateTime)); // not set, and not the first day of 1997
        return;
    }
    datetime_timestamp_to_datetime(days * 24 * 3600 + epoch + 3600, date);
}

bool calypso_get_date(const CalypsoRecord* record, CalypsoKey key, DateTime* date) {
    int days;
    bool found = calypso_get(record, key, &days);
    if(found) calypso_days_to_date(days, date);
    return found;
}

void calypso_get_date_time(
    const CalypsoRecord* record,
    CalypsoKey date_key,
    CalypsoKey time_key,
    DateTime* date) {
    int days, minutes;
    calypso_get(record, date_key, &days);
    calypso_get(record, time_key, &minutes);
    calypso_days_to_date(days, date);
    date->hour = minutes / 60;
    date->minute = minutes % 60;
}

void calypso_cat_date(FuriString* out, const char* label, const DateTime* date, bool time) {
    if(date->day == 0) return;
    if(label) furi_string_cat_printf(out, "%s: ", label);
    locale_format_datetime_cat(out, date, time);
    furi_string_push_back(out, '\n');
}

bool calypso_cat_name(FuriString* out, const char* path, const char* start) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = buffered_file_stream_alloc(storage);
    FuriString* line = furi_string_alloc();
    bool found = false;

    if(buffered_file_stream_open(stream, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(!found && stream_read_line(stream, line)) {
            found = furi_string_start_with_str(line, start);
        }
    }

    if(found) {
        furi_string_right(line, strlen(start));
        furi_string_trim(line, "\r\n");
        furi_string_cat(out, line);
    }

    furi_string_free(line);
    buffered_file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
    return found;
}

CALYPSO_CARD_TYPE guess_card_type(int country_num, int network_num) {
    switch(country_num) {
    case 56:
        switch(network_num) {
        case 1:
            return CALYPSO_CARD_MOBIB;
        default:
            return CALYPSO_CARD_UNKNOWN;
        }
    case 124:
        switch(network_num) {
        case 1:
            return CALYPSO_CARD_OPUS;
        default:
            return CALYPSO_CARD_UNKNOWN;
        }
    case 131:
        return CALYPSO_CARD_VIVA;
    case 250:
        switch(network_num) {
        case 0:
            return CALYPSO_CARD_PASSPASS;
        case 57:
            return CALYPSO_CARD_TCL; // Lyon
        case 64:
            return CALYPSO_CARD_TAM; // Montpellier
        case 69:
            return CALYPSO_CARD_LIGNES_AZUR; // Nice
        case 91:
            return CALYPSO_CARD_CTS; // Strasbourg
        case 149:
            return CALYPSO_CARD_TRANSPOLE; // Lille
        case 303:
            return CALYPSO_CARD_TAO; // Orleans
        case 502:
            return CALYPSO_CARD_OURA;
        case 901:
            return CALYPSO_CARD_NAVIGO;
        case 908:
            return CALYPSO_CARD_KORRIGO;
        case 915:
            return CALYPSO_CARD_FLUO; // Reims and the region Grand Est
        case 916:
            return CALYPSO_CARD_TISSEO;
        case 920:
            return CALYPSO_CARD_ENVIBUS;
        case 921:
            return CALYPSO_CARD_GIRONDE;
        default:
            return CALYPSO_CARD_UNKNOWN;
        }
    case 988:
        return network_num == 8 ? CALYPSO_CARD_ANDANTE : CALYPSO_CARD_UNKNOWN;
    default:
        return CALYPSO_CARD_UNKNOWN;
    }
}

const char* get_country_string(int country_num) {
    switch(country_num) {
    case 56:
        return "Belgium";
    case 124:
        return "Canada";
    case 131:
    case 988: // Porto
        return "Portugal";
    case 250:
        return "France";
    case 376:
        return "Israel";
    case 380:
        return "Italy";
    default: {
        // Use static buffer to avoid memory leak - caller doesn't need to free
        static char country[8];
        snprintf(country, sizeof(country), "%d", country_num);
        return country;
    }
    }
}

const char* get_network_string(CALYPSO_CARD_TYPE card_type) {
    switch(card_type) {
    case CALYPSO_CARD_MOBIB:
        return "Mobib";
    case CALYPSO_CARD_OPUS:
        return "Opus";
    case CALYPSO_CARD_VIVA:
        return "Viva";
    case CALYPSO_CARD_PASSPASS:
        return "PassPass";
    case CALYPSO_CARD_TAM:
        return "TAM";
    case CALYPSO_CARD_TRANSPOLE:
        return "Transpole";
    case CALYPSO_CARD_OURA:
        return "Oura";
    case CALYPSO_CARD_NAVIGO:
        return "IDFM";
    case CALYPSO_CARD_KORRIGO:
        return "KorriGo";
    case CALYPSO_CARD_TISSEO:
        return "Tisseo";
    case CALYPSO_CARD_ENVIBUS:
        return "Envibus";
    case CALYPSO_CARD_GIRONDE:
        return "Gironde";
    case CALYPSO_CARD_RAVKAV:
        return "Rav-Kav";
    case CALYPSO_CARD_GTT:
        return "GTT";
    case CALYPSO_CARD_MEXICO:
        return "Movilidad Integrada";
    case CALYPSO_CARD_PISA:
        return "Carta Mobile";
    case CALYPSO_CARD_VENEZIA:
        return "Venezia Unica";
    case CALYPSO_CARD_TCL:
        return "TCL";
    case CALYPSO_CARD_LIGNES_AZUR:
        return "Lignes d'Azur";
    case CALYPSO_CARD_CTS:
        return "CTS";
    case CALYPSO_CARD_TAO:
        return "TAO";
    case CALYPSO_CARD_FLUO:
        return "Fluo Grand Est";
    case CALYPSO_CARD_ANDANTE:
        return "Andante";
    default:
        return "Unknown";
    }
}
