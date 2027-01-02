/*
 * Suica Scene
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "suica_plugin_icons.h"
#include "../../api/suica/suica_drawings.h"
#include "../../metroflip_plugins.h"

#include <lib/nfc/protocols/felica/felica.h>
#include <lib/nfc/protocols/felica/felica_poller.h>
#include <lib/nfc/helpers/felica_crc.h>
// #include <lib/nfc/protocols/felica/felica_poller_i.h>
#include <lib/bit_lib/bit_lib.h>

#include <applications/services/locale/locale.h>
#include <datetime.h>

// Probably not needed after upstream include this in their suica_i.h

#define TAG                  "Metroflip:Scene:Suica"
#define JAPAN_IC_SYSTEM_CODE 0x0003
#define OKICA_SYSTEM_CODE    0x8FC1
#define OCTOPUS_SYSTEM_CODE  0x8008

#define REQUEST_SERVICE_COMMAND  0x02
#define REQUEST_SERVICE_RESPONSE 0x03
#define REQUEST_SERVICE_FWT_FC   2000000 // Up to 0.15 s, phones may take that long
#define KEY_VERSION_NO_SERVICE   0xFFFF
#define FELICA_MAX_FRAME_SIZE    256

// One service per company that no other company's cards have
static const struct {
    uint16_t service_code;
    const char* name;
} suica_card_types[] = {
    {0x1808, "Suica"},
    {0x1CC8, "PASMO"},
    {0x1A48, "ICOCA"},
    {0x1E08, "TOICA"},
    {0x9888, "manaca"},
    {0x2088, "Kitaca"},
    {0x1F48, "nimoca"},
    {0x21C8, "SUGOCA"},
    {0x2448, "Hayakaken"},
    {0x1B88, "PiTaPa"},
    {0xBD48, "icsca"},
    {SERVICE_CODE_OKICA_IN_LE, "OKICA"},
};

const char* suica_service_names[] = {
    "Travel History",
    "Taps Log",
};

static void suica_railway_set_unknown(Railway* railway) {
    memset(railway, 0, sizeof(Railway));
    strlcpy(railway->long_name, SUICA_RAILWAY_UNKNOWN_NAME, sizeof(railway->long_name));
    strlcpy(railway->short_name, "??", sizeof(railway->short_name));
    railway->type = SuicaRailwayTypeMax;
    railway->logo_icon = &I_Suica_QuestionMarkBig;
}

static void suica_history_initialize(SuicaHistory* history) {
    memset(history, 0, sizeof(SuicaHistory));
    history->entry_station.name = furi_string_alloc_set("Unknown");
    history->entry_station.jr_header = furi_string_alloc_set("0");
    history->exit_station.name = furi_string_alloc_set("Unknown");
    history->exit_station.jr_header = furi_string_alloc_set("0");
    suica_railway_set_unknown(&history->entry_line);
    suica_railway_set_unknown(&history->exit_line);
}

static void suica_history_free(SuicaHistory* history) {
    /* The station FuriStrings are only allocated once the first history entry
       is added (or after a file load). A scan that found no history (Octopus,
       unrecorded service, user backed out early) must not free NULLs. */
    if(history->entry_station.name) furi_string_free(history->entry_station.name);
    if(history->entry_station.jr_header) furi_string_free(history->entry_station.jr_header);
    if(history->exit_station.name) furi_string_free(history->exit_station.name);
    if(history->exit_station.jr_header) furi_string_free(history->exit_station.jr_header);
    free(history->entry_japanese);
    free(history->exit_japanese);
    free(history->bus_sign);
    memset(history, 0, sizeof(SuicaHistory));
}

static void suica_model_initialize(SuicaHistoryViewModel* model, size_t initial_capacity) {
    model->travel_history =
        (uint8_t*)malloc(initial_capacity * FELICA_DATA_BLOCK_SIZE); // Each entry is 16 bytes
    if(!model->travel_history) {
        FURI_LOG_E(TAG, "Failed to allocate travel history buffer");
        model->capacity = 0;
        model->size = 0;
        return;
    }
    model->size = 0;
    model->capacity = initial_capacity;
    model->entry = 1;
    model->page = 0;
    model->animator_tick = 0;
    suica_history_initialize(&model->history);
}

static void suica_model_initialize_after_load(SuicaHistoryViewModel* model) {
    model->entry = 1;
    model->page = 0;
    model->animator_tick = 0;
    suica_history_initialize(&model->history);
}

static void suica_model_free(SuicaHistoryViewModel* model) {
    if(model->travel_history) {
        free(model->travel_history);
        model->travel_history = NULL;
    }
    suica_history_free(&model->history);
}

static void suica_add_entry(SuicaHistoryViewModel* model, const uint8_t* entry) {
    /* travel_history (not size) is the "initialized" sentinel - a model can
       legitimately be initialized with zero entries. */
    if(!model->travel_history) {
        suica_model_initialize(model, 3);
        if(!model->travel_history) return; // OOM - drop the entry
    }
    // Check if resizing is needed
    if(model->size == model->capacity) {
        size_t new_capacity = model->capacity * 2; // Double the capacity
        uint8_t* new_data =
            (uint8_t*)realloc(model->travel_history, new_capacity * FELICA_DATA_BLOCK_SIZE);
        if(!new_data) {
            // Keep the existing buffer/entries; drop this entry
            FURI_LOG_E(TAG, "History buffer realloc failed, entry dropped");
            return;
        }
        model->travel_history = new_data;
        model->capacity = new_capacity;
    }

    // Copy the 16-byte entry to the next slot
    for(size_t i = 0; i < FELICA_DATA_BLOCK_SIZE; i++) {
        model->travel_history[(model->size * FELICA_DATA_BLOCK_SIZE) + i] = entry[i];
    }

    model->size++;
}

// Cuts the first field off a comma separated row and moves row to the next one
static const char* suica_next_field(char** row) {
    char* field = *row;
    char* comma = strchr(field, ',');
    if(comma) {
        *comma = '\0';
        *row = comma + 1;
    } else {
        *row = field + strlen(field);
    }
    return field;
}

// Returns SuicaRailwayTypeMax for a name that is not in suica_company_names
static size_t suica_find_company(const char* name) {
    size_t type = 0;
    while(type < SuicaRailwayTypeMax && strcmp(name, suica_company_names[type]) != 0) {
        type++;
    }
    return type;
}

// Fills railway from a LINE row, see suica_assets.h. line_name is the name in the
// station row, a different one means that the LINE row above it is missing.
static bool suica_parse_line_row(FuriString* line_row, const char* line_name, Railway* railway) {
    char fields[SUICA_STATION_LIST_ROW_SIZE];
    strlcpy(fields, furi_string_get_cstr(line_row), sizeof(fields));
    char* row = fields;

    suica_next_field(&row); // LINE
    const char* long_name = suica_next_field(&row);
    if(strcmp(long_name, line_name) != 0) return false;
    size_t type = suica_find_company(suica_next_field(&row));
    if(type == SuicaRailwayTypeMax) return false;

    memset(railway, 0, sizeof(Railway));
    railway->type = type;
    strlcpy(railway->long_name, long_name, sizeof(railway->long_name));
    strlcpy(railway->short_name, suica_next_field(&row), sizeof(railway->short_name));
    railway->logo_offset[0] = atoi(suica_next_field(&row));
    railway->logo_offset[1] = atoi(suica_next_field(&row));

    for(size_t i = 0; i < COUNT_OF(suica_line_logos); i++) {
        if(suica_line_logos[i].company == type &&
           strcmp(suica_line_logos[i].line_code, railway->short_name) == 0) {
            railway->logo_icon = suica_line_logos[i].icon;
            break;
        }
    }
    return true;
}

/* Draws a text into pixels, for names the built-in fonts have no characters for.
   A font file holds the number of characters and their codes in order (2 bytes each).
   Then follows each character: its width (1 byte) and its rows (2 bytes each).
   Returns the width of the text, or 0 if a character is missing. */
static uint8_t suica_draw_japanese(
    Storage* storage,
    const char* font,
    const char* text,
    uint8_t* pixels,
    uint8_t bytes_per_row,
    uint8_t height) {
    uint16_t count = 0;
    uint16_t* codes = NULL;
    File* file = storage_file_alloc(storage);
    bool success = storage_file_open(file, font, FSAM_READ, FSOM_OPEN_EXISTING) &&
                   storage_file_read(file, &count, sizeof(count)) == sizeof(count);
    size_t codes_size = count * sizeof(uint16_t);
    if(success) {
        codes = malloc(codes_size);
        success = storage_file_read(file, codes, codes_size) == codes_size;
    }

    uint8_t x = 0;
    FuriStringUTF8State state = FuriStringUTF8StateStarting;
    FuriStringUnicodeValue code = 0;
    for(; success && *text; text++) {
        furi_string_utf8_decode(*text, &state, &code);
        if(state != FuriStringUTF8StateStarting) continue; // In the middle of a character

        uint16_t index = 0;
        uint16_t end = count;
        while(index < end) {
            uint16_t middle = (index + end) / 2;
            if(codes[middle] < code) {
                index = middle + 1;
            } else {
                end = middle;
            }
        }

        uint8_t glyph[1 + 2 * SUICA_JAPANESE_LINE_HEIGHT];
        size_t glyph_size = 1 + 2 * height;
        success = index < count && codes[index] == code &&
                  storage_file_seek(file, sizeof(count) + codes_size + index * glyph_size, true) &&
                  storage_file_read(file, glyph, glyph_size) == glyph_size;
        if(!success) break;

        for(uint8_t row = 0; row < height; row++) {
            uint16_t bits = glyph[1 + 2 * row] | (glyph[2 + 2 * row] << 8);
            for(uint8_t i = 0; i < glyph[0] && x + i < bytes_per_row * 8; i++) {
                if(bits & (1 << i)) {
                    pixels[row * bytes_per_row + (x + i) / 8] |= 1 << ((x + i) % 8);
                }
            }
        }
        x = MIN(x + glyph[0], bytes_per_row * 8);
    }

    free(codes);
    storage_file_close(file);
    storage_file_free(file);
    return success ? x : 0;
}

// The last column of a LINE row, empty if it has none
static void suica_get_japanese_line_name(FuriString* line_row, char* name, size_t size) {
    char fields[SUICA_STATION_LIST_ROW_SIZE];
    strlcpy(fields, furi_string_get_cstr(line_row), sizeof(fields));
    char* rest = fields;
    for(uint8_t i = 0; i < 6; i++) {
        suica_next_field(&rest);
    }
    strlcpy(name, suica_next_field(&rest), size);
}

// Returns NULL if a name is missing or can't be drawn, the ride is then shown in English
static SuicaJapaneseNames*
    suica_japanese_names_alloc(Storage* storage, const char* line_name, const char* station_name) {
    if(!*line_name || !*station_name) return NULL;

    SuicaJapaneseNames* names = malloc(sizeof(SuicaJapaneseNames));
    memset(names, 0, sizeof(SuicaJapaneseNames));
    if(!suica_draw_japanese(
           storage,
           SUICA_FONT_LINE,
           line_name,
           names->line,
           SUICA_JAPANESE_BYTES_PER_ROW,
           SUICA_JAPANESE_LINE_HEIGHT) ||
       !suica_draw_japanese(
           storage,
           SUICA_FONT_STATION,
           station_name,
           names->station,
           SUICA_JAPANESE_BYTES_PER_ROW,
           SUICA_JAPANESE_STATION_HEIGHT)) {
        FURI_LOG_E(TAG, "No Japanese font or character for %s %s", line_name, station_name);
        free(names);
        return NULL;
    }
    return names;
}

// japanese is NULL when the names are only needed in English
static void suica_parse_train_code(
    uint8_t line_code,
    uint8_t station_code,
    uint8_t area_code,
    Railway* railway,
    Station* station,
    SuicaJapaneseNames** japanese) {
    suica_railway_set_unknown(railway);
    furi_string_set(station->name, "Unknown");
    furi_string_set(station->jr_header, "0");
    station->station_number = 0;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    // Buffered, because reading line by line costs several SD card requests per line
    Stream* stream = buffered_file_stream_alloc(storage);

    FuriString* file_name = furi_string_alloc_printf(
        "%sArea%01X/line_0x%02X.txt", SUICA_STATION_LIST_PATH, area_code, line_code);
    FuriString* codes = furi_string_alloc_printf("0x%02X,0x%02X,", line_code, station_code);
    FuriString* line_row = furi_string_alloc();
    FuriString* row = furi_string_alloc();

    if(buffered_file_stream_open(
           stream, furi_string_get_cstr(file_name), FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(stream_read_line(stream, row)) {
            if(furi_string_start_with_str(row, "LINE,")) {
                furi_string_trim(row, "\r\n");
                furi_string_set(line_row, row);
                continue;
            }
            // One line code can be shared by several lines, so only an exact
            // line + station match tells us which line it is.
            if(!furi_string_start_with(row, codes)) continue;

            furi_string_trim(row, "\r\n"); // 0xD5,0x02,Keikyu Main,Shinagawa,1,0,品川
            char fields[SUICA_STATION_LIST_ROW_SIZE];
            strlcpy(fields, furi_string_get_cstr(row), sizeof(fields));
            char* rest = fields;
            suica_next_field(&rest); // 0xD5
            suica_next_field(&rest); // 0x02
            const char* line_name = suica_next_field(&rest); // Keikyu Main
            if(suica_parse_line_row(line_row, line_name, railway)) {
                furi_string_set(station->name, suica_next_field(&rest)); // Shinagawa
                station->station_number = atoi(suica_next_field(&rest)); // 1
                furi_string_set(station->jr_header, suica_next_field(&rest)); // 0
                if(japanese) {
                    char japanese_line_name[SUICA_JAPANESE_NAME_SIZE];
                    suica_get_japanese_line_name(
                        line_row, japanese_line_name, sizeof(japanese_line_name));
                    *japanese = suica_japanese_names_alloc(
                        storage, japanese_line_name, suica_next_field(&rest)); // 品川
                }
            }
            break;
        }
    } else {
        FURI_LOG_E(
            TAG, "Failed to open stations list text file: %s", furi_string_get_cstr(file_name));
    }

    if(japanese && railway->type == SuicaRailwayTypeMax) {
        *japanese = suica_japanese_names_alloc(storage, "不明", "不明"); // Unknown
    }

    furi_string_free(row);
    furi_string_free(line_row);
    furi_string_free(codes);
    furi_string_free(file_name);

    buffered_file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
}

// Moves the stream to the last few rows before a stop. Some companies have 2000 stops, so
// this halves the part of the file to search each time instead of reading every row.
static void suica_skip_to_bus_stop(Stream* stream, FuriString* row, uint16_t stop_code) {
    size_t low = stream_tell(stream);
    size_t high = stream_size(stream);
    while(high - low > SUICA_STATION_LIST_ROW_SIZE * 4) {
        size_t middle = low + (high - low) / 2;
        if(!stream_seek(stream, middle, StreamOffsetFromStart)) break;
        stream_read_line(stream, row); // The middle is inside of a row, so take the next one
        size_t next = stream_tell(stream);
        if(stream_read_line(stream, row) &&
           strtoul(furi_string_get_cstr(row), NULL, 16) <= stop_code) {
            low = next;
        } else {
            high = middle;
        }
    }
    stream_seek(stream, low, StreamOffsetFromStart);
}

// Looks up the company and the stop of a bus ride. A code that is not in the files is
// shown as it is, stop 0 means that the bus only recorded its company.
static SuicaBusSign* suica_bus_sign_alloc(uint16_t line_code, uint16_t stop_code, bool japanese) {
    SuicaBusSign* sign = malloc(sizeof(SuicaBusSign));
    memset(sign, 0, sizeof(SuicaBusSign));

    char company[SUICA_BUS_NAME_SIZE];
    char stop[SUICA_BUS_NAME_SIZE] = "";
    snprintf(company, sizeof(company), "不明 %04X", line_code); // Unknown
    snprintf(sign->company_english, sizeof(sign->company_english), "Unknown %04X", line_code);
    if(stop_code != 0) {
        snprintf(stop, sizeof(stop), "不明 %04X", stop_code);
        snprintf(sign->stop_english, sizeof(sign->stop_english), "Unknown %04X", stop_code);
    }

    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = buffered_file_stream_alloc(storage);
    FuriString* file_name =
        furi_string_alloc_printf("%sBus/company_0x%04X.txt", SUICA_STATION_LIST_PATH, line_code);
    FuriString* row = furi_string_alloc();

    if(buffered_file_stream_open(
           stream, furi_string_get_cstr(file_name), FSAM_READ, FSOM_OPEN_EXISTING)) {
        char fields[SUICA_STATION_LIST_ROW_SIZE];
        if(stream_read_line(stream, row) && furi_string_start_with_str(row, "COMPANY,")) {
            furi_string_trim(row, "\r\n");
            strlcpy(fields, furi_string_get_cstr(row), sizeof(fields));
            char* rest = fields;
            suica_next_field(&rest); // COMPANY
            strlcpy(company, suica_next_field(&rest), sizeof(company)); // 奈良交通
            strlcpy(
                sign->company_english, // Nara Kotsu
                suica_next_field(&rest),
                sizeof(sign->company_english));
            size_t type = suica_find_company(suica_next_field(&rest)); // 0
            if(type < SuicaRailwayTypeMax) sign->logo = suica_flag_logos[type];
        }

        suica_skip_to_bus_stop(stream, row, stop_code);
        while(stream_read_line(stream, row)) {
            uint32_t row_code = strtoul(furi_string_get_cstr(row), NULL, 16);
            if(row_code < stop_code) continue;
            if(row_code == stop_code) {
                furi_string_trim(row, "\r\n");
                strlcpy(fields, furi_string_get_cstr(row), sizeof(fields));
                char* rest = fields;
                suica_next_field(&rest); // 0x0C45
                strlcpy(stop, suica_next_field(&rest), sizeof(stop)); // 奈良ホテル
                strlcpy(
                    sign->stop_english, // Nara Hotel
                    suica_next_field(&rest),
                    sizeof(sign->stop_english));
            }
            break;
        }
    }

    furi_string_free(row);
    furi_string_free(file_name);
    buffered_file_stream_close(stream);
    stream_free(stream);

    if(japanese) {
        sign->company_width = suica_draw_japanese(
            storage,
            SUICA_FONT_LINE,
            company,
            sign->company,
            SUICA_SIGN_BYTES_PER_ROW,
            SUICA_JAPANESE_LINE_HEIGHT);
        sign->stop_width = suica_draw_japanese(
            storage,
            SUICA_FONT_STATION,
            stop,
            sign->stop,
            SUICA_SIGN_BYTES_PER_ROW,
            SUICA_JAPANESE_STATION_HEIGHT);
    }
    furi_record_close(RECORD_STORAGE);
    return sign;
}

static bool suica_is_top_up(uint8_t processing) {
    switch(processing) {
    case PROCESSING_TOP_UP:
    case PROCESSING_AUTO_TOP_UP:
    case PROCESSING_AUTO_TOP_UP_EXIT:
    case PROCESSING_AUTO_TOP_UP_PITAPA:
    case PROCESSING_BUS_TOP_UP:
    case PROCESSING_BONUS_TOP_UP:
    case PROCESSING_REGISTER_TOP_UP:
        return true;
    default:
        return false;
    }
}

/* Works on a history that is not shared with the draw callback yet, because
   the station lookups read the SD card and must not run under the model lock. */
static void suica_parse(const uint8_t* current_block, SuicaHistory* history, bool japanese) {
    /* Reset per-entry fields so an entry whose terminal code we don't handle
       doesn't inherit the type/time/shop of the previously viewed entry. */
    history->history_type = SuicaHistoryNull;
    history->top_up = suica_is_top_up(current_block[1]);
    history->hour = 0;
    history->minute = 0;
    memset(history->terminal_id, 0, sizeof(history->terminal_id));

    if(((uint8_t)current_block[4] + (uint8_t)current_block[5]) != 0) {
        history->year = ((uint8_t)current_block[4] & 0xFE) >> 1;
        history->month = (((uint8_t)current_block[4] & 0x01) << 3) |
                         (((uint8_t)current_block[5] & 0xE0) >> 5);
        history->day = (uint8_t)current_block[5] & 0x1F;
    } else {
        history->year = 0;
        history->month = 0;
        history->day = 0;
    }
    history->balance = ((uint16_t)current_block[11] << 8) | (uint16_t)current_block[10];
    if(((uint8_t)current_block[0] >= TERMINAL_FARE_ADJUST_MACHINE &&
        (uint8_t)current_block[0] <= TERMINAL_IN_CAR_MACHINE &&
        (uint8_t)current_block[0] != TERMINAL_BUS) ||
       (history->top_up && ((uint8_t)current_block[0] == TERMINAL_VIEW_ALTTE_ATM_TYPE_1 ||
                            (uint8_t)current_block[0] == TERMINAL_VIEW_ALTTE_ATM_TYPE_2))) {
        /* TERMINAL_BUS sits inside the train range but bytes 6-9 are bus
           line/stop codes, not rail stations - the CSV lookups below would
           be 2 wasted SD file scans. Handled in the switch further down. */
        // Train rides
        // Will be overwritton is is ticket sale (TERMINAL_TICKET_VENDING_MACHINE)
        history->history_type = SuicaHistoryTrain;
        uint8_t entry_line = current_block[6];
        uint8_t entry_station = current_block[7];
        uint8_t entry_area = (current_block[15] & 0xC0) >> 6; // 0xC0 = 11000000
        uint8_t exit_line = current_block[8];
        uint8_t exit_station = current_block[9];
        uint8_t exit_area = (current_block[15] & 0x30) >> 4; // 0x30 = 00110000

        // A top-up has one station. At the exit gate that is the exit station.
        if(current_block[1] == PROCESSING_AUTO_TOP_UP_EXIT && (exit_line || exit_station)) {
            entry_line = exit_line;
            entry_station = exit_station;
            entry_area = exit_area;
        }

        suica_parse_train_code(
            entry_line,
            entry_station,
            entry_area,
            &history->entry_line,
            &history->entry_station,
            japanese ? &history->entry_japanese : NULL);

        // 13 & 14 are the transaction number, high byte first. Number 1 is the
        // card being issued, which has a place of sale but no exit station.
        if(!history->top_up && (current_block[13] != 0x00 || current_block[14] != 0x01)) {
            suica_parse_train_code(
                exit_line,
                exit_station,
                exit_area,
                &history->exit_line,
                &history->exit_station,
                japanese ? &history->exit_japanese : NULL);
        }

        if(((uint8_t)current_block[4] + (uint8_t)current_block[5]) != 0) {
            history->year = ((uint8_t)current_block[4] & 0xFE) >> 1;
            history->month = (((uint8_t)current_block[4] & 0x01) << 3) |
                             (((uint8_t)current_block[5] & 0xE0) >> 5);
            history->day = (uint8_t)current_block[5] & 0x1F;
        }
    }
    switch((uint8_t)current_block[1]) {
    case PROCESSING_NEW_ISSUE:
        history->history_type = SuicaHistoryHappyBirthday;
        break;
    default:
        switch((uint8_t)current_block[0]) {
        case TERMINAL_BUS:
            // 6 & 7 bus line code
            // 8 & 9 bus stop code
            history->history_type = SuicaHistoryBus;
            history->bus_sign = suica_bus_sign_alloc(
                (current_block[6] << 8) | current_block[7],
                (current_block[8] << 8) | current_block[9],
                japanese);
            break;
        case TERMINAL_POS:
        case TERMINAL_VENDING_MACHINE:
            // 6 to 9 are hour (5 bits), minute (6 bits) and terminal number (21 bits)
            history->history_type = ((uint8_t)current_block[0] == TERMINAL_POS) ?
                                        SuicaHistoryPosAndTaxi :
                                        SuicaHistoryVendingMachine;
            history->hour = ((uint8_t)current_block[6] & 0xF8) >> 3;
            history->minute = (((uint8_t)current_block[6] & 0x07) << 3) |
                              (((uint8_t)current_block[7] & 0xE0) >> 5);
            history->terminal_id[0] = current_block[7] & 0x1F;
            history->terminal_id[1] = current_block[8];
            history->terminal_id[2] = current_block[9];
            break;
        case TERMINAL_MOBILE_PHONE:
            break;
        default:
            if((uint8_t)current_block[0] <= TERMINAL_NULL) {
                history->history_type = SuicaHistoryNull;
            }
            break;
        }
        // Stores, machines and buses keep their own page 1
        if(history->top_up && (history->history_type == SuicaHistoryTrain ||
                               history->history_type == SuicaHistoryNull)) {
            history->history_type = SuicaHistoryTopUp;
        }
    }
}

static void suica_model_pack_data(SuicaHistoryViewModel* model, const FelicaSystem* suica_system) {
    uint32_t public_block_count = simple_array_get_count(suica_system->public_blocks);
    for(uint16_t i = 0; i < public_block_count; i++) {
        const FelicaPublicBlock* public_block = simple_array_cget(suica_system->public_blocks, i);
        if(public_block->service_code == SERVICE_CODE_HISTORY_IN_LE ||
           public_block->service_code == SERVICE_CODE_OKICA_IN_LE) {
            suica_add_entry(model, public_block->block.data);
        }
    }
}

static bool suica_help_with_octopus(const FelicaSystem* suica_system, FuriString* parsed_data) {
    bool found = false;
    for(uint16_t i = 0; i < simple_array_get_count(suica_system->public_blocks); i++) {
        FelicaPublicBlock* public_block = simple_array_get(suica_system->public_blocks, i);
        if(public_block->service_code == SERVICE_CODE_OCTOPUS_IN_LE) {
            uint16_t unsigned_balance = ((uint16_t)public_block->block.data[2] << 8) |
                                        (uint16_t)public_block->block.data[3]; // 0x0000..0xFFFF

            // Balance is stored in units of HK$0.10, offset by the HK$50
            // refundable deposit on cards issued from 2017-10-01.
            int32_t balance = (int32_t)unsigned_balance - 500;
            int32_t abs_balance = balance < 0 ? -balance : balance;

            furi_string_printf(parsed_data, "\e#Octopus Card\n");
            furi_string_cat_printf(
                parsed_data,
                "Balance: %sHK$ %ld.%01ld",
                balance < 0 ? "-" : "",
                (long)(abs_balance / 10),
                (long)(abs_balance % 10));

            found = true;
            break; // Octopus only has one public block
        }
    }
    return found;
}

/* Moves `step` entries from the current one, parses it and shows it. The
   station lookups run without the model lock, so a slow SD card never blocks
   the GUI thread, and the draw callback never sees a half-parsed entry. */
static void suica_show_entry(Metroflip* app, int8_t step) {
    View* view = app->suica_context->view_history;
    uint8_t block[FELICA_DATA_BLOCK_SIZE];
    uint8_t entry;

    SuicaHistoryViewModel* model = view_get_model(view);
    entry = model->entry;
    if(step < 0 && entry > 1) {
        entry--;
    } else if(step > 0 && entry < model->size) {
        entry++;
    }
    memcpy(block, &model->travel_history[(entry - 1) * FELICA_DATA_BLOCK_SIZE], sizeof(block));
    view_commit_model(view, false);

    SuicaHistory history;
    suica_history_initialize(&history);
    bool japanese = false;
    with_view_model(
        app->suica_context->view_log,
        SuicaLogViewModel * log_model,
        { japanese = log_model->japanese; },
        false);
    suica_parse(block, &history, japanese);

    model = view_get_model(view);
    SuicaHistory old_history = model->history;
    model->history = history;
    model->japanese = japanese;
    model->entry = entry;
    view_commit_model(view, true);

    suica_history_free(&old_history);
}

static void suica_switch_language(Metroflip* app) {
    with_view_model(
        app->suica_context->view_log,
        SuicaLogViewModel * model,
        { model->japanese = !model->japanese; },
        true);
}

static void suica_show_log(Metroflip* app) {
    const uint8_t* travel_history = NULL;
    uint8_t entry_count = 0;
    with_view_model(
        app->suica_context->view_history,
        SuicaHistoryViewModel * model,
        {
            travel_history = model->travel_history;
            entry_count = model->size;
        },
        false);
    with_view_model(
        app->suica_context->view_log,
        SuicaLogViewModel * model,
        {
            model->travel_history = travel_history;
            model->entry_count = entry_count;
            model->row = 0;
            model->japanese = true;
        },
        false);
    view_dispatcher_switch_to_view(app->view_dispatcher, SUICA_VIEW_LOG);
}

// on_card tells for each of suica_card_types whether the card has its service
static void suica_set_card_type(Metroflip* app, const bool* on_card) {
    const char* card_type = NULL;
    uint8_t matches = 0;
    for(uint8_t i = 0; i < COUNT_OF(suica_card_types); i++) {
        if(on_card[i]) {
            card_type = suica_card_types[i].name;
            matches++;
        }
    }
    with_view_model(
        app->suica_context->view_log,
        SuicaLogViewModel * model,
        { model->card_type = (matches == 1) ? card_type : NULL; },
        false);
}

static void suica_load_card_type(Metroflip* app, const FelicaSystem* suica_system) {
    bool on_card[COUNT_OF(suica_card_types)] = {false};
    for(uint32_t i = 0; i < simple_array_get_count(suica_system->services); i++) {
        const FelicaService* service = simple_array_cget(suica_system->services, i);
        for(uint8_t j = 0; j < COUNT_OF(suica_card_types); j++) {
            if(service->code == suica_card_types[j].service_code) on_card[j] = true;
        }
    }
    suica_set_card_type(app, on_card);
}

// Asks the card about all of suica_card_types in one message. It answers with a key
// version for each, also for the services that need a key to read.
static void suica_read_card_type(Metroflip* app) {
    const FelicaData* data = nfc_poller_get_data(app->poller);
    const uint8_t count = COUNT_OF(suica_card_types);
    const uint8_t header_size = 3 + sizeof(FelicaIDm); // Length, command, IDm, count

    BitBuffer* tx_buffer = bit_buffer_alloc(header_size + count * 2 + FELICA_CRC_SIZE);
    BitBuffer* rx_buffer = bit_buffer_alloc(FELICA_MAX_FRAME_SIZE);
    bit_buffer_append_byte(tx_buffer, header_size + count * 2);
    bit_buffer_append_byte(tx_buffer, REQUEST_SERVICE_COMMAND);
    bit_buffer_append_bytes(tx_buffer, data->idm.data, sizeof(FelicaIDm));
    bit_buffer_append_byte(tx_buffer, count);
    for(uint8_t i = 0; i < count; i++) {
        bit_buffer_append_byte(tx_buffer, suica_card_types[i].service_code & 0xFF);
        bit_buffer_append_byte(tx_buffer, suica_card_types[i].service_code >> 8);
    }
    felica_crc_append(tx_buffer);

    NfcError error = nfc_poller_trx(app->nfc, tx_buffer, rx_buffer, REQUEST_SERVICE_FWT_FC);
    const uint8_t* response = bit_buffer_get_data(rx_buffer);
    if(error == NfcErrorNone &&
       bit_buffer_get_size_bytes(rx_buffer) == header_size + count * 2 + FELICA_CRC_SIZE &&
       felica_crc_check(rx_buffer) && response[1] == REQUEST_SERVICE_RESPONSE) {
        bool on_card[COUNT_OF(suica_card_types)];
        for(uint8_t i = 0; i < count; i++) {
            const uint8_t* key_version = &response[header_size + i * 2];
            on_card[i] = (key_version[0] | (key_version[1] << 8)) != KEY_VERSION_NO_SERVICE;
        }
        suica_set_card_type(app, on_card);
    } else {
        FURI_LOG_W(TAG, "Card type not read: err=%d", error);
    }

    bit_buffer_free(tx_buffer);
    bit_buffer_free(rx_buffer);
}

static bool suica_log_input_callback(InputEvent* event, void* context) {
    Metroflip* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    switch(event->key) {
    case InputKeyUp:
        with_view_model(
            app->suica_context->view_log,
            SuicaLogViewModel * model,
            {
                if(model->row > 0) model->row--;
            },
            true);
        return true;
    case InputKeyDown:
        with_view_model(
            app->suica_context->view_log,
            SuicaLogViewModel * model,
            {
                if(model->row + SUICA_LOG_VISIBLE_ROWS < suica_log_row_count(model)) model->row++;
            },
            true);
        return true;
    case InputKeyOk:
        if(event->type == InputTypeShort) suica_switch_language(app);
        return true;
    case InputKeyRight:
        if(event->type == InputTypeShort) {
            suica_show_entry(app, 0);
            view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewCanvas);
        }
        return true;
    default:
        return false; // Back leaves the plugin
    }
}

static NfcCommand suica_poller_callback(NfcGenericEvent event, void* context) {
    furi_assert(event.protocol == NfcProtocolFelica);
    Metroflip* app = context;
    const FelicaPollerEvent* felica_event = event.event_data;
    FURI_LOG_I(TAG, "Felica event: %d", felica_event->type);

    if(felica_event->type == FelicaPollerEventTypeRequestAuthContext) {
        // Skip authentication
        felica_event->data->auth_context->skip_auth = true;

        // Read only the blocks we need instead of letting the poller traverse
        // all 60+ services (which exhausts memory and crashes).
        FelicaPoller* poller = (FelicaPoller*)event.instance;
        FuriString* parsed_data = furi_string_alloc();

        // Try reading the history blocks, OKICA keeps them in another service
        const uint16_t history_services[] = {SERVICE_CODE_HISTORY_IN_LE, SERVICE_CODE_OKICA_IN_LE};
        bool suica_found = false;
        for(uint8_t s = 0; s < COUNT_OF(history_services) && !suica_found; s++) {
            for(uint8_t start = 0; start < 20; start += 4) {
                uint8_t count = (start + 4 <= 20) ? 4 : (20 - start);
                uint8_t block_nums[4];
                for(uint8_t i = 0; i < count; i++) {
                    block_nums[i] = start + i;
                }

                FelicaPollerReadCommandResponse* resp = NULL;
                FelicaError err = felica_poller_read_blocks(
                    poller, count, block_nums, history_services[s], &resp);

                FURI_LOG_I(TAG, "Read blocks %d-%d: err=%d", start, start + count - 1, err);

                if(err != FelicaErrorNone || !resp || resp->SF1 != 0) {
                    break;
                }

                for(uint8_t i = 0; i < resp->block_count; i++) {
                    const uint8_t* blk = resp->data + (i * FELICA_DATA_BLOCK_SIZE);
                    with_view_model(
                        app->suica_context->view_history,
                        SuicaHistoryViewModel * model,
                        { suica_add_entry(model, blk); },
                        false);
                    suica_found = true;
                }
            }
        }

        if(suica_found) {
            suica_read_card_type(app);
        } else {
            // Try Octopus balance from service 0x0117
            uint8_t block_num = 0;
            FelicaPollerReadCommandResponse* resp = NULL;
            FelicaError err = felica_poller_read_blocks(
                poller, 1, &block_num, SERVICE_CODE_OCTOPUS_IN_LE, &resp);

            FURI_LOG_I(TAG, "Octopus read: err=%d", err);

            if(err == FelicaErrorNone && resp && resp->SF1 == 0 && resp->block_count > 0) {
                furi_string_reset(parsed_data);
                const uint8_t* data = resp->data;
                uint16_t unsigned_balance = ((uint16_t)data[2] << 8) | (uint16_t)data[3];

                // Balance is stored in units of HK$0.10, offset by the HK$50
                // refundable deposit on cards issued from 2017-10-01.
                int32_t balance = (int32_t)unsigned_balance - 500;
                int32_t abs_balance = balance < 0 ? -balance : balance;

                furi_string_printf(parsed_data, "\e#Octopus Card\n");
                furi_string_cat_printf(
                    parsed_data,
                    "Balance: %sHK$ %ld.%01ld",
                    balance < 0 ? "-" : "",
                    (long)(abs_balance / 10),
                    (long)(abs_balance % 10));
            } else {
                furi_string_reset(parsed_data);
                furi_string_printf(
                    parsed_data,
                    "\e#FeliCa\nSorry, unrecorded service code.\nPlease let the developers know and we will add support.");
            }
        }

        // Store parsed data and result in context for the main thread to build the UI
        app->suica_context->parsed_data = parsed_data;
        app->suica_context->suica_found = suica_found;

        FURI_LOG_I(TAG, "Manual read complete, stopping poller");
        dolphin_deed(DolphinDeedNfcRead);
        metroflip_app_blink_stop(app);
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventPollerSuccess);
        return NfcCommandStop;
    }

    return NfcCommandContinue;
}

static bool suica_history_input_callback(InputEvent* event, void* context) {
    Metroflip* app = (Metroflip*)context;
    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        switch(event->key) {
        case InputKeyLeft: {
            suica_show_entry(app, -1);
            break;
        }
        case InputKeyRight: {
            suica_show_entry(app, 1);
            break;
        }
        case InputKeyOk: {
            if(event->type == InputTypeShort) {
                suica_switch_language(app);
                suica_show_entry(app, 0);
            }
            break;
        }
        case InputKeyUp: {
            bool redraw = true;
            with_view_model(
                app->suica_context->view_history,
                SuicaHistoryViewModel * model,
                {
                    if(model->page > 0) {
                        model->page--;
                    }
                },
                redraw);
            break;
        }
        case InputKeyDown: {
            bool redraw = true;
            with_view_model(
                app->suica_context->view_history,
                SuicaHistoryViewModel * model,
                {
                    if(model->page < HISTORY_VIEW_PAGE_NUM - 1) {
                        model->page++;
                    }
                },
                redraw);
            break;
        }
        default:
            // Handle other keys or do nothing
            break;
        }
    }
    return false;
}

static void suica_on_enter(Metroflip* app) {
    if(app->data_loaded == false) {
        app->suica_context = malloc(sizeof(SuicaContext));
        /* Explicit init - on_exit frees parsed_data if non-NULL and the view
           enter callback asserts timer==NULL; don't rely on the allocator
           zero-filling memory. */
        memset(app->suica_context, 0, sizeof(SuicaContext));
        app->suica_context->view_history = view_alloc();
        view_set_context(app->suica_context->view_history, app);
        view_allocate_model(
            app->suica_context->view_history, ViewModelTypeLocking, sizeof(SuicaHistoryViewModel));
    }

    app->suica_context->view_log = view_alloc();
    view_set_context(app->suica_context->view_log, app);
    view_allocate_model(
        app->suica_context->view_log, ViewModelTypeLocking, sizeof(SuicaLogViewModel));
    view_set_input_callback(app->suica_context->view_log, suica_log_input_callback);
    view_set_draw_callback(app->suica_context->view_log, suica_log_draw_callback);
    view_dispatcher_add_view(app->view_dispatcher, SUICA_VIEW_LOG, app->suica_context->view_log);

    view_set_input_callback(app->suica_context->view_history, suica_history_input_callback);
    view_set_previous_callback(app->suica_context->view_history, suica_navigation_raw_callback);
    view_set_enter_callback(app->suica_context->view_history, suica_view_history_enter_callback);
    view_set_exit_callback(app->suica_context->view_history, suica_view_history_exit_callback);
    view_set_custom_callback(
        app->suica_context->view_history, suica_view_history_custom_event_callback);
    view_set_draw_callback(app->suica_context->view_history, suica_history_draw_callback);

    view_dispatcher_add_view(
        app->view_dispatcher, MetroflipViewCanvas, app->suica_context->view_history);

    if(app->data_loaded == false) {
        popup_set_header(app->popup, "Apply\n card to\nthe back", 68, 30, AlignLeft, AlignTop);
        popup_set_icon(app->popup, 0, 3, &I_RFIDDolphinReceive_97x61);
        view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewPopup);

        app->poller = nfc_poller_alloc(app->nfc, NfcProtocolFelica);
        nfc_poller_start(app->poller, suica_poller_callback, app);
        FURI_LOG_I(TAG, "Poller started");

        metroflip_app_blink_start(app);
    } else {
        FURI_LOG_I(TAG, "Loading FeliCa data");
        Storage* storage = furi_record_open(RECORD_STORAGE);
        FlipperFormat* ff = flipper_format_file_alloc(storage);
        if(flipper_format_file_open_existing(ff, app->file_path)) {
            FURI_LOG_I(TAG, "File path: %s", app->file_path);
            FelicaData* felica_data = felica_alloc();
            bool is_stock_nfc_file = felica_load(felica_data, ff, 4);

            SuicaHistoryViewModel* model = view_get_model(app->suica_context->view_history);
            suica_model_initialize_after_load(model);
            Widget* widget = app->widget;
            FuriString* parsed_data = furi_string_alloc();
            bool suica_found = false;
            do {
                if(is_stock_nfc_file) { // loading from stock NFC file (API 87.0+)
                    FURI_LOG_I(TAG, "Loading from stock NFC file");
                    uint32_t system_count = simple_array_get_count(felica_data->systems);
                    bool octopus_found = false;
                    uint8_t suica_system_index = 0;
                    uint8_t octopus_system_index = 0;
                    for(uint8_t i = 0; i < system_count; i++) {
                        FelicaSystem* system = simple_array_get(felica_data->systems, i);
                        if(system->system_code == JAPAN_IC_SYSTEM_CODE ||
                           system->system_code == OKICA_SYSTEM_CODE) {
                            suica_found = true;
                            suica_system_index = i;
                        } else if(system->system_code == OCTOPUS_SYSTEM_CODE) {
                            octopus_found = true;
                            octopus_system_index = i;
                        }
                    }

                    if(suica_found) {
                        FelicaSystem* suica_system =
                            simple_array_get(felica_data->systems, suica_system_index);
                        suica_model_pack_data(model, suica_system);
                        suica_load_card_type(app, suica_system);
                        break;
                    } else if(octopus_found) {
                        FelicaSystem* octopus_system =
                            simple_array_get(felica_data->systems, octopus_system_index);
                        suica_help_with_octopus(octopus_system, parsed_data);
                        break;
                    }
                } else { // loading from legacy saved file (pre API 87.0)
                    suica_found = true;
                    break;
                }

                furi_string_printf(
                    parsed_data,
                    "\e#FeliCa\nSorry, unrecorded service code.\nPlease let the developers know and we will add support.");
            } while(false);

            view_commit_model(app->suica_context->view_history, false);

            if(suica_found) {
                suica_show_log(app);
            } else {
                // Text scroll must be added before buttons to prevent overlay
                widget_add_text_scroll_element(
                    widget, 0, 0, 128, 64, furi_string_get_cstr(parsed_data));
                widget_add_button_element(
                    widget, GuiButtonTypeRight, "Exit", metroflip_exit_widget_callback, app);
                view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewWidget);
            }
            furi_string_free(parsed_data);
            felica_free(felica_data);
        } else {
            /* Without this the user is left staring at whatever view was
               active before, with no feedback at all. */
            FURI_LOG_E(TAG, "Failed to open saved file: %s", app->file_path);
            Widget* widget = app->widget;
            widget_add_text_scroll_element(
                widget, 0, 0, 128, 64, "\e#Error\nFailed to open\nsaved file.");
            widget_add_button_element(
                widget, GuiButtonTypeRight, "Exit", metroflip_exit_widget_callback, app);
            view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewWidget);
        }
        flipper_format_free(ff);
        furi_record_close(RECORD_STORAGE);
    }
}

static bool suica_on_event(Metroflip* app, SceneManagerEvent event) {
    bool consumed = false;
    Popup* popup = app->popup;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == MetroflipCustomEventPollerSuccess) {
            // Stop and free the poller BEFORE building UI — releases NFC hardware
            // so it doesn't interfere with input processing
            if(app->poller) {
                nfc_poller_stop(app->poller);
                nfc_poller_free(app->poller);
                app->poller = NULL;
            }

            // Build widget on main thread using data prepared by poller callback
            Widget* widget = app->widget;
            FuriString* parsed_data = app->suica_context->parsed_data;
            bool suica_found = app->suica_context->suica_found;

            // No save button: we only read the history blocks, so we can't save the
            // same full dump the stock NFC app does
            if(suica_found) {
                suica_show_log(app);
            } else {
                widget_add_text_scroll_element(
                    widget, 0, 0, 128, 64, furi_string_get_cstr(parsed_data));
                widget_add_button_element(
                    widget, GuiButtonTypeRight, "Exit", metroflip_exit_widget_callback, app);
                view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewWidget);
            }

            furi_string_free(parsed_data);
            app->suica_context->parsed_data = NULL;
            consumed = true;
        } else if(event.event == MetroflipCustomEventCardDetected) {
            popup_set_header(popup, "DON'T\nMOVE", 68, 30, AlignLeft, AlignTop);
            consumed = true;
        } else if(event.event == MetroflipCustomEventCardLost) {
            popup_set_header(popup, "Card \n lost", 68, 30, AlignLeft, AlignTop);
            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, MetroflipSceneStart);
            consumed = true;
        } else if(event.event == MetroflipCustomEventWrongCard) {
            popup_set_header(popup, "WRONG \n CARD", 68, 30, AlignLeft, AlignTop);
            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, MetroflipSceneStart);
            consumed = true;
        } else if(event.event == MetroflipCustomEventPollerFail) {
            popup_set_header(popup, "Failed", 68, 30, AlignLeft, AlignTop);
            scene_manager_search_and_switch_to_previous_scene(
                app->scene_manager, MetroflipSceneStart);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        UNUSED(popup);
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, MetroflipSceneStart);
        consumed = true;
    }
    return consumed;
}

static void suica_on_exit(Metroflip* app) {
    /* Stop the poller first. Its callback runs on the NFC thread and uses
       suica_context and the view model, both of which are freed below. */
    if(app->poller && !app->data_loaded) {
        nfc_poller_stop(app->poller);
        nfc_poller_free(app->poller);
        app->poller = NULL;
    }
    widget_reset(app->widget);
    /* Stop the scan LED. The only other stop is in the poller callback's
       success path, so without this, backing out of a Suica scan before a
       card is tapped would leave the LED blinking. */
    metroflip_app_blink_stop(app);
    if(app->suica_context) {
        if(app->suica_context->parsed_data) {
            furi_string_free(app->suica_context->parsed_data);
            app->suica_context->parsed_data = NULL;
        }
        // Removing the view on screen would stop the whole app, so show another one first.
        // Once both views are removed nothing draws the history, and it can be freed.
        view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewWidget);
        view_dispatcher_remove_view(app->view_dispatcher, SUICA_VIEW_LOG);
        view_dispatcher_remove_view(app->view_dispatcher, MetroflipViewCanvas);
        view_free(app->suica_context->view_log);
        with_view_model(
            app->suica_context->view_history,
            SuicaHistoryViewModel * model,
            { suica_model_free(model); },
            false);
        view_free(app->suica_context->view_history);
        free(app->suica_context);
        app->suica_context = NULL;
    }
}

/* Actual implementation of app<>plugin interface */
static const MetroflipPlugin suica_plugin = {
    .card_name = "Suica",
    .plugin_on_enter = suica_on_enter,
    .plugin_on_event = suica_on_event,
    .plugin_on_exit = suica_on_exit,

};

/* Plugin descriptor to comply with basic plugin specification */
static const FlipperAppPluginDescriptor suica_plugin_descriptor = {
    .appid = METROFLIP_SUPPORTED_CARD_PLUGIN_APP_ID,
    .ep_api_version = METROFLIP_SUPPORTED_CARD_PLUGIN_API_VERSION,
    .entry_point = &suica_plugin,
};

/* Plugin entry point - must return a pointer to const descriptor  */
const FlipperAppPluginDescriptor* suica_plugin_ep(void) {
    return &suica_plugin_descriptor;
}
