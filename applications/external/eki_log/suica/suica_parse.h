/* Eki Log - Suica/ICOCA history parsing, stats and CSV export.
   Derived from Metroflip (https://github.com/luu176/Metroflip), GPL-3.0. */
#pragma once
#include "suica_drawings.h"
#include <toolbox/stream/stream.h>
#include <toolbox/stream/file_stream.h>
#include <furi_hal_rtc.h>
#include <lib/nfc/protocols/felica/felica.h>

#ifndef TAG
#define TAG "EkiLog"
#endif

/* Eki Log: n-th comma separated field of a station row (0 based). */
static void suica_row_field(const char* row, uint8_t n, char* out, size_t len) {
    out[0] = '\0';
    while(n && *row) {
        if(*row++ == ',') n--;
    }
    if(n) return;
    size_t i = 0;
    while(row[i] && row[i] != ',' && i + 1 < len) {
        out[i] = row[i];
        i++;
    }
    out[i] = '\0';
}

/* Eki Log: draw a UTF-8 string with the 12 px glyph file into a model bitmap. */
static void suica_ja_render(SuicaHistoryViewModel* m, File* f, uint8_t slot, const char* s) {
    uint8_t* bmp = m->ja_bmp[slot];
    memset(bmp, 0, SUICA_JA_BYTES * 12);
    m->ja_w[slot] = 0;
    if(!m->ja_index || !s[0]) return;
    uint8_t x = 0;
    uint8_t glyph[24];
    const uint8_t* p = (const uint8_t*)s;
    while(*p) {
        uint32_t cp;
        if(p[0] < 0x80) {
            cp = *p++;
        } else if((p[0] & 0xE0) == 0xC0 && p[1]) {
            cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
            p += 2;
        } else if((p[0] & 0xF0) == 0xE0 && p[1] && p[2]) {
            cp = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
            p += 3;
        } else {
            p++;
            continue;
        }
        uint8_t w = (cp < 0x100 || (cp >= 0xFF61 && cp <= 0xFF9F)) ? 6 : 12;
        if(x + w > SUICA_JA_WIDTH) break;
        // binary search for the glyph
        int32_t lo = 0, hi = (int32_t)m->ja_count - 1, found = -1;
        while(lo <= hi) {
            int32_t mid = (lo + hi) / 2;
            if(m->ja_index[mid] == cp) {
                found = mid;
                break;
            }
            if(m->ja_index[mid] < cp)
                lo = mid + 1;
            else
                hi = mid - 1;
        }
        if(found >= 0 && storage_file_seek(f, 6 + m->ja_count * 2 + found * 24, true) &&
           storage_file_read(f, glyph, 24) == 24) {
            for(uint8_t y = 0; y < 12; y++) {
                uint16_t row = glyph[y * 2] | (glyph[y * 2 + 1] << 8);
                for(uint8_t gx = 0; gx < w; gx++) {
                    if(row & (1 << gx)) {
                        uint16_t px = x + gx;
                        bmp[y * SUICA_JA_BYTES + px / 8] |= 1 << (px % 8);
                    }
                }
            }
        } else if(cp != ' ') {
            // missing glyph: small box
            for(uint8_t y = 2; y < 11; y++) {
                for(uint8_t gx = 1; gx < w - 1; gx++) {
                    if(y == 2 || y == 10 || gx == 1 || gx == w - 2) {
                        uint16_t px = x + gx;
                        bmp[y * SUICA_JA_BYTES + px / 8] |= 1 << (px % 8);
                    }
                }
            }
        }
        x += w;
    }
    // canvas_draw_xbm wants rows of ceil(width / 8) bytes: pack the rows tight
    uint8_t stride = (x + 7) / 8;
    for(uint8_t y = 1; y < 12; y++) {
        memmove(bmp + y * stride, bmp + y * SUICA_JA_BYTES, stride);
    }
    m->ja_w[slot] = x;
}

static void suica_parse_train_code(
    uint8_t line_code,
    uint8_t station_code,
    uint8_t area_code,
    SuicaTrainRideType ride_type,
    SuicaHistoryViewModel* model) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = file_stream_alloc(storage);

    FuriString* line = furi_string_alloc();
    FuriString* line_code_str = furi_string_alloc();
    FuriString* line_and_station_code_str = furi_string_alloc();
    FuriString* line_candidate = furi_string_alloc_set(SUICA_RAILWAY_UNKNOWN_NAME);
    FuriString* station_candidate = furi_string_alloc_set(SUICA_RAILWAY_UNKNOWN_NAME);
    FuriString* station_num_candidate = furi_string_alloc_set("0");
    FuriString* station_JR_header_candidate = furi_string_alloc_set("0");
    FuriString* line_copy = furi_string_alloc();
    FuriString* file_name = furi_string_alloc();

    furi_string_printf(line_code_str, "0x%02X", line_code);
    furi_string_printf(line_and_station_code_str, "0x%02X,0x%02X", line_code, station_code);

    size_t line_comma_ind = 0;
    size_t station_comma_ind = 0;
    size_t station_num_comma_ind = 0;
    size_t station_JR_header_comma_ind = 0;

    bool station_found = false;

    furi_string_printf(
        file_name, "%sArea%01X/line_0x%02X.txt", SUICA_STATION_LIST_PATH, area_code, line_code);
    if(file_stream_open(stream, furi_string_get_cstr(file_name), FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(stream_read_line(stream, line) && !station_found) {
            // file is in csv format: station_group_id,station_id,station_sub_id,station_name
            // search for the station
            furi_string_replace_all(line, "\r", "");
            furi_string_replace_all(line, "\n", "");
            furi_string_set(line_copy, line); // 0xD5,0x02,Keikyu Main,Shinagawa,1,0

            if(furi_string_start_with(line, line_code_str)) {
                // set line name here
                furi_string_right(line_copy, 10); // Keikyu Main,Shinagawa,1,0
                furi_string_set(line_candidate, line_copy);
                line_comma_ind = furi_string_search_char(line_candidate, ',', 0);
                furi_string_left(line_candidate, line_comma_ind); // Keikyu Main
                // we cut the line and station code in the line line copy
                // and we leave only the line name for the line candidate
                if(furi_string_start_with(line, line_and_station_code_str)) {
                    furi_string_set(station_candidate, line_copy); // Keikyu Main,Shinagawa,1,0
                    furi_string_right(station_candidate, line_comma_ind + 1);
                    station_comma_ind =
                        furi_string_search_char(station_candidate, ',', 0); // Shinagawa,1,0
                    furi_string_left(station_candidate, station_comma_ind); //  Shinagawa
                    station_found = true;
                    break;
                }
            }
        }
    } else {
        FURI_LOG_E(
            TAG, "Failed to open stations list text file: %s", furi_string_get_cstr(file_name));
    }

    furi_string_set(station_num_candidate, line_copy); // Keikyu Main,Shinagawa,1,0
    furi_string_right(station_num_candidate, line_comma_ind + station_comma_ind + 2); // 1,0
    station_num_comma_ind = furi_string_search_char(station_num_candidate, ',', 0);
    furi_string_left(station_num_candidate, station_num_comma_ind); // 1

    furi_string_set(station_JR_header_candidate, line_copy); // Keikyu Main,Shinagawa,1,0
    furi_string_right(
        station_JR_header_candidate,
        line_comma_ind + station_comma_ind + station_num_comma_ind + 3); // 0
    station_JR_header_comma_ind = furi_string_search_char(station_JR_header_candidate, ',', 0);
    furi_string_left(station_JR_header_candidate, station_JR_header_comma_ind); // 0

    /* Lines without a RailwaysList entry (generated tables): use a generic
       railway whose name/badge come from the file row. The row's last column
       holds the badge ("JR" for JR lines). */
    bool generic = station_found;
    for(size_t i = 0; generic && i < SUICA_GENERIC_JR_IDX; i++) {
        if(furi_string_equal_str(line_candidate, RailwaysList[i].long_name)) generic = false;
    }
    if(generic) {
        bool is_exit = ride_type == SuicaTrainRideExit;
        bool jr = furi_string_equal_str(station_JR_header_candidate, "JR");
        Railway* rail = is_exit ? &model->history.exit_line : &model->history.entry_line;
        Station* st = is_exit ? &model->history.exit_station : &model->history.entry_station;
        char* name_buf = is_exit ? model->history.exit_line_name : model->history.entry_line_name;
        char* badge_buf = is_exit ? model->history.exit_badge : model->history.entry_badge;
        *rail = RailwaysList[jr ? SUICA_GENERIC_JR_IDX : SUICA_GENERIC_IDX];
        strlcpy(name_buf, furi_string_get_cstr(line_candidate), SUICA_LINE_NAME_LEN);
        strlcpy(badge_buf, furi_string_get_cstr(station_JR_header_candidate), SUICA_BADGE_LEN);
        rail->long_name = name_buf;
        rail->short_name = badge_buf;
        furi_string_set(st->name, station_candidate);
        furi_string_set(st->jr_header, "0");
        st->station_number = 0;
    }

    switch(generic ? (SuicaTrainRideType)0xFF : ride_type) {
    case SuicaTrainRideEntry:
        furi_string_set(model->history.entry_station.name, "Unknown");
        furi_string_set(model->history.entry_station.jr_header, "0");
        model->history.entry_line = RailwaysList[SUICA_RAILWAY_NUM];
        for(size_t i = 0; i < SUICA_RAILWAY_NUM; i++) {
            if(furi_string_equal_str(line_candidate, RailwaysList[i].long_name)) {
                model->history.entry_line = RailwaysList[i];
                furi_string_set(model->history.entry_station.name, station_candidate);
                model->history.entry_station.station_number =
                    atoi(furi_string_get_cstr(station_num_candidate));
                furi_string_set(
                    model->history.entry_station.jr_header, station_JR_header_candidate);
                break;
            }
        }
        break;
    case SuicaTrainRideExit:
        furi_string_set(model->history.exit_station.name, "Unknown");
        furi_string_set(model->history.exit_station.jr_header, "0");
        model->history.exit_line = RailwaysList[SUICA_RAILWAY_NUM];
        for(size_t i = 0; i < SUICA_RAILWAY_NUM; i++) {
            if(furi_string_equal_str(line_candidate, RailwaysList[i].long_name)) {
                model->history.exit_line = RailwaysList[i];
                furi_string_set(model->history.exit_station.name, station_candidate);
                model->history.exit_station.station_number =
                    atoi(furi_string_get_cstr(station_num_candidate));
                furi_string_set(
                    model->history.exit_station.jr_header, station_JR_header_candidate);
                break;
            }
        }
        break;
    default:
        UNUSED(model);
        break;
    }

    // Eki Log: station number and Japanese names (columns 7-9 of the row)
    if(station_found && (ride_type == SuicaTrainRideEntry || ride_type == SuicaTrainRideExit)) {
        bool is_exit = ride_type == SuicaTrainRideExit;
        const char* row = furi_string_get_cstr(line);
        char field[48];
        suica_row_field(row, 6, model->ja_code[is_exit ? 1 : 0], sizeof(model->ja_code[0]));
        File* jf = storage_file_alloc(storage);
        if(storage_file_open(jf, SUICA_JA_FONT_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
            suica_row_field(row, 7, field, sizeof(field));
            suica_ja_render(model, jf, is_exit ? 2 : 0, field);
            suica_row_field(row, 8, field, sizeof(field));
            suica_ja_render(model, jf, is_exit ? 3 : 1, field);
        }
        storage_file_close(jf);
        storage_file_free(jf);
    }

    furi_string_free(line);
    furi_string_free(line_copy);
    furi_string_free(line_code_str);
    furi_string_free(line_and_station_code_str);
    furi_string_free(line_candidate);
    furi_string_free(station_candidate);
    furi_string_free(station_num_candidate);
    furi_string_free(station_JR_header_candidate);
    furi_string_free(file_name);

    file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
}

/* Eki Log: gate times. Taps log blocks (service 0x108F), as documented by
   Metrodroid (SuicaTransitData.kt): byte 0 bit 7 = entry (1) / exit (0),
   bytes 2-3 station (line, station), 6-7 date (same packing as the history),
   8-9 time in BCD (hh mm), 10-11 fare (little endian, exits). */
static int16_t suica_bcd_time(const uint8_t* t) {
    uint8_t h = (t[8] >> 4) * 10 + (t[8] & 0x0F);
    uint8_t m = (t[9] >> 4) * 10 + (t[9] & 0x0F);
    if(h > 23 || m > 59) return -1;
    return h * 60 + m;
}

/* Fare of history entry i (newest first), -1 when the older entry is missing. */
static int32_t suica_entry_fare(const SuicaHistoryViewModel* m, uint16_t i) {
    if((size_t)i + 1 >= m->size) return -1;
    const uint8_t* b = &m->travel_history[i * FELICA_DATA_BLOCK_SIZE];
    const uint8_t* p = &m->travel_history[(i + 1) * FELICA_DATA_BLOCK_SIZE];
    return (int32_t)(p[10] | (p[11] << 8)) - (int32_t)(b[10] | (b[11] << 8));
}

/* The k-th latest time (k = 0 latest) among the taps of one direction at one
   station and date, optionally not after max_t; -1 if there are not that many. */
static int16_t suica_kth_tap(
    const SuicaHistoryViewModel* m,
    bool entry,
    const uint8_t* st,
    const uint8_t* date,
    int32_t fare,
    int16_t max_t,
    uint8_t k) {
    int16_t prev = 0x7FFF;
    for(uint8_t round = 0; round <= k; round++) {
        int16_t best = -1;
        for(uint16_t i = 0; i < m->taps_n; i++) {
            const uint8_t* t = &m->taps[i * FELICA_DATA_BLOCK_SIZE];
            if(((t[0] & 0x80) != 0) != entry) continue;
            if(t[2] != st[0] || t[3] != st[1] || t[6] != date[0] || t[7] != date[1]) continue;
            if(!entry && fare >= 0 && (int32_t)(t[10] | (t[11] << 8)) != fare) continue;
            int16_t tm = suica_bcd_time(t);
            if(tm < 0 || tm >= prev || (max_t >= 0 && tm > max_t)) continue;
            if(tm > best) best = tm;
        }
        if(best < 0) return -1;
        prev = best;
    }
    return prev;
}

/* Gate taps are matched newest ride first: when the same ride was made several
   times the same day, the latest tap goes to the newest of them. */
static void suica_match_taps(SuicaHistoryViewModel* m, const uint8_t* blk) {
    if(!m->taps || m->taps_n == 0 || blk[0] != TERMINAL_AUTO_TICKET_GATE) return;
    uint16_t cur = m->entry - 1;
    int32_t fare = suica_entry_fare(m, cur);
    uint8_t k_out = 0, k_in = 0;
    for(uint16_t j = 0; j < cur; j++) {
        const uint8_t* o = &m->travel_history[j * FELICA_DATA_BLOCK_SIZE];
        if(o[0] != TERMINAL_AUTO_TICKET_GATE || o[4] != blk[4] || o[5] != blk[5]) continue;
        if(o[8] == blk[8] && o[9] == blk[9] && suica_entry_fare(m, j) == fare) k_out++;
        if(o[6] == blk[6] && o[7] == blk[7]) k_in++;
    }
    m->history.out_time = suica_kth_tap(m, false, &blk[8], &blk[4], fare, -1, k_out);
    m->history.in_time = suica_kth_tap(m, true, &blk[6], &blk[4], -1, m->history.out_time, k_in);
}

static void suica_parse(SuicaHistoryViewModel* my_model) {
    uint8_t current_block[FELICA_DATA_BLOCK_SIZE];
    // Parse the current block/entry
    for(size_t i = 0; i < FELICA_DATA_BLOCK_SIZE; i++) {
        current_block[i] = my_model->travel_history[((my_model->entry - 1) * 16) + i];
    }

    /* Reset per-entry fields so an entry whose terminal code we don't handle
       doesn't inherit the type/time/shop of the previously viewed entry. */
    my_model->history.history_type = SuicaHistoryNull;
    my_model->history.hour = 0;
    my_model->history.minute = 0;
    my_model->history.shop_code[0] = 0;
    my_model->history.shop_code[1] = 0;
    my_model->history.in_time = -1;
    my_model->history.out_time = -1;
    memset(my_model->ja_code, 0, sizeof(my_model->ja_code));
    memset(my_model->ja_w, 0, sizeof(my_model->ja_w));

    if(((uint8_t)current_block[4] + (uint8_t)current_block[5]) != 0) {
        my_model->history.year = ((uint8_t)current_block[4] & 0xFE) >> 1;
        my_model->history.month = (((uint8_t)current_block[4] & 0x01) << 3) |
                                  (((uint8_t)current_block[5] & 0xE0) >> 5);
        my_model->history.day = (uint8_t)current_block[5] & 0x1F;
    } else {
        my_model->history.year = 0;
        my_model->history.month = 0;
        my_model->history.day = 0;
    }
    my_model->history.balance = ((uint16_t)current_block[11] << 8) | (uint16_t)current_block[10];
    my_model->history.area_code = current_block[15];
    if((uint8_t)current_block[0] >= TERMINAL_FARE_ADJUST_MACHINE &&
       (uint8_t)current_block[0] <= TERMINAL_IN_CAR_MACHINE &&
       (uint8_t)current_block[0] != TERMINAL_BUS) {
        /* TERMINAL_BUS sits inside the train range but bytes 6-9 are bus
           line/stop codes, not rail stations - the CSV lookups below would
           be 2 wasted SD file scans. Handled in the switch further down. */
        // Train rides
        // Will be overwritton is is ticket sale (TERMINAL_TICKET_VENDING_MACHINE)
        my_model->history.history_type = SuicaHistoryTrain;
        uint8_t entry_line = current_block[6];
        uint8_t entry_station = current_block[7];
        uint8_t entry_area = (current_block[15] & 0xC0) >> 6; // 0xC0 = 11000000
        uint8_t exit_line = current_block[8];
        uint8_t exit_station = current_block[9];
        uint8_t exit_area = (current_block[15] & 0x30) >> 4; // 0x30 = 00110000

        suica_parse_train_code(
            entry_line, entry_station, entry_area, SuicaTrainRideEntry, my_model);

        if((uint8_t)current_block[14] != 0x01) {
            suica_parse_train_code(
                exit_line, exit_station, exit_area, SuicaTrainRideExit, my_model);
        }

        if(((uint8_t)current_block[4] + (uint8_t)current_block[5]) != 0) {
            my_model->history.year = ((uint8_t)current_block[4] & 0xFE) >> 1;
            my_model->history.month = (((uint8_t)current_block[4] & 0x01) << 3) |
                                      (((uint8_t)current_block[5] & 0xE0) >> 5);
            my_model->history.day = (uint8_t)current_block[5] & 0x1F;
        }
    }
    switch((uint8_t)current_block[1]) {
    case PROCESSING_NEW_ISSUE:
        my_model->history.history_type = SuicaHistoryHappyBirthday;
        break;
    case PROCESSING_TOP_UP: // is this necessary?
        my_model->history.history_type = SuicaHistoryTopUp;
        // switch case the type of terminals here if necessary
        break;
    default:
        switch((uint8_t)current_block[0]) {
        case TERMINAL_BUS:
            // 6 & 7 bus line code
            // 8 & 9 bus stop code
            my_model->history.history_type = SuicaHistoryBus;
            my_model->history.bus_line_code[0] = current_block[6];
            my_model->history.bus_line_code[1] = current_block[7];
            my_model->history.shop_code[0] = current_block[8];
            my_model->history.shop_code[1] = current_block[9];
            break;
        case TERMINAL_POS:
        case TERMINAL_VENDING_MACHINE:
            // 6 & 7 are hour and minute
            my_model->history.history_type = ((uint8_t)current_block[0] == TERMINAL_POS) ?
                                                 SuicaHistoryPosAndTaxi :
                                                 SuicaHistoryVendingMachine;
            my_model->history.hour = ((uint8_t)current_block[6] & 0xF8) >> 3;
            my_model->history.minute = (((uint8_t)current_block[6] & 0x07) << 3) |
                                       (((uint8_t)current_block[7] & 0xE0) >> 5);
            my_model->history.shop_code[0] = current_block[8];
            my_model->history.shop_code[1] = current_block[9];
            break;
        case TERMINAL_MOBILE_PHONE:
            break;
        default:
            if((uint8_t)current_block[0] <= TERMINAL_NULL) {
                my_model->history.history_type = SuicaHistoryNull;
            }
            break;
        }
    }
    if(my_model->history.history_type == SuicaHistoryTrain) {
        suica_match_taps(my_model, current_block);
    }
}

/* ---- Stats & CSV export --------------------------------------------------
   Entries are stored newest first: index 0 is the latest operation, and the
   balance before entry i is the balance stored in entry i+1. */

#define SUICA_EXPORT_DIR APP_DATA_PATH("export")

static uint16_t suica_raw_balance(const SuicaHistoryViewModel* m, size_t index) {
    const uint8_t* raw = &m->travel_history[index * FELICA_DATA_BLOCK_SIZE];
    return (uint16_t)raw[10] | ((uint16_t)raw[11] << 8);
}

/* Signed balance change of 1-based entry e; false when unknown (oldest entry). */
static bool suica_entry_delta(const SuicaHistoryViewModel* m, size_t e, int32_t* delta) {
    if(e >= m->size) return false;
    *delta = (int32_t)suica_raw_balance(m, e - 1) - (int32_t)suica_raw_balance(m, e);
    return true;
}

/* A ride has an exit when the exit line/station bytes are set (entry-only
   taps leave them zero). */
static bool suica_entry_has_exit(const SuicaHistoryViewModel* m, size_t e) {
    const uint8_t* raw = &m->travel_history[(e - 1) * FELICA_DATA_BLOCK_SIZE];
    return (raw[8] | raw[9]) != 0;
}

/* Filter group of 1-based entry e from its raw bytes (same rules as
   suica_parse): 1 train, 2 shop/vending/bus, 3 top-up, 0 other. */
static uint8_t suica_entry_group(const SuicaHistoryViewModel* m, size_t e) {
    const uint8_t* b = &m->travel_history[(e - 1) * FELICA_DATA_BLOCK_SIZE];
    if(b[1] == PROCESSING_TOP_UP) return 3;
    if(b[1] == PROCESSING_NEW_ISSUE) return 0;
    if(b[0] == TERMINAL_BUS || b[0] == TERMINAL_POS || b[0] == TERMINAL_VENDING_MACHINE) return 2;
    if(b[0] >= TERMINAL_FARE_ADJUST_MACHINE && b[0] <= TERMINAL_IN_CAR_MACHINE) return 1;
    return 0;
}

typedef struct {
    char name[SUICA_STATS_NAME_LEN];
    uint8_t count;
} SuicaNameCount;

#define SUICA_MAX_NAMES  160
#define SUICA_MAX_ROUTES 40
#define SUICA_MAX_LINES  32

static void suica_count_station(SuicaNameCount* names, size_t* n, const char* name) {
    if(!name[0] || strcmp(name, "Unknown") == 0) return;
    for(size_t i = 0; i < *n; i++) {
        if(strncmp(names[i].name, name, SUICA_STATS_NAME_LEN - 1) == 0) {
            if(names[i].count < 255) names[i].count++;
            return;
        }
    }
    if(*n >= SUICA_MAX_NAMES) return;
    strlcpy(names[*n].name, name, SUICA_STATS_NAME_LEN);
    names[*n].count = 1;
    (*n)++;
}

typedef struct {
    char a[SUICA_STATS_NAME_LEN], b[SUICA_STATS_NAME_LEN];
    uint8_t count;
    uint32_t fare;
    uint8_t fare_n;
    uint32_t dur;
    uint8_t dur_n;
} SuicaRoute;

/* Count one ride on the route a-b (stored in name order so both directions
   add up together). */
static void suica_count_route(
    SuicaRoute* r,
    size_t* n,
    const char* a,
    const char* b,
    int32_t fare,
    int16_t dur) {
    if(!a[0] || !b[0] || strcmp(a, "Unknown") == 0 || strcmp(b, "Unknown") == 0) return;
    if(strcmp(a, b) > 0) {
        const char* t = a;
        a = b;
        b = t;
    }
    size_t i = 0;
    for(; i < *n; i++)
        if(strncmp(r[i].a, a, SUICA_STATS_NAME_LEN - 1) == 0 &&
           strncmp(r[i].b, b, SUICA_STATS_NAME_LEN - 1) == 0)
            break;
    if(i == *n) {
        if(*n >= SUICA_MAX_ROUTES) return;
        memset(&r[i], 0, sizeof(SuicaRoute));
        strlcpy(r[i].a, a, SUICA_STATS_NAME_LEN);
        strlcpy(r[i].b, b, SUICA_STATS_NAME_LEN);
        (*n)++;
    }
    if(r[i].count < 255) r[i].count++;
    if(fare > 0 && r[i].fare_n < 255) {
        r[i].fare += (uint32_t)fare;
        r[i].fare_n++;
    }
    if(dur >= 0 && r[i].dur_n < 255) {
        r[i].dur += (uint32_t)dur;
        r[i].dur_n++;
    }
}

SUICA_SPLIT static void suica_compute_stats(SuicaHistoryViewModel* m) {
    SuicaStats* st = &m->stats;
    memset(st, 0, sizeof(SuicaStats));
    if(!m->travel_history || m->size == 0) return;

    SuicaNameCount* names = malloc(sizeof(SuicaNameCount) * SUICA_MAX_NAMES);
    size_t name_n = 0;
    SuicaRoute* routes = malloc(sizeof(SuicaRoute) * SUICA_MAX_ROUTES);
    size_t route_n = 0;
    char(*lines)[SUICA_STATS_NAME_LEN] = malloc(SUICA_MAX_LINES * SUICA_STATS_NAME_LEN);
    uint8_t line_n = 0;
    uint32_t dur_sum = 0;
    bool airport = false, big_fare = false, early = false, late = false;
    st->gate_first = -1;
    st->gate_last = -1;
    uint16_t saved_entry = m->entry;
    uint32_t last_day_key = 0;

    // Walk oldest -> newest so the first/last dates and day count come out in order
    for(size_t e = m->size; e >= 1; e--) {
        m->entry = e;
        suica_parse(m);
        SuicaHistory* h = &m->history;
        if(h->history_type == SuicaHistoryNull) continue;

        if(h->year || h->month || h->day) {
            uint32_t key = ((uint32_t)h->year << 9) | ((uint32_t)h->month << 5) | h->day;
            if(!st->valid) {
                st->first_year = h->year;
                st->first_month = h->month;
                st->first_day = h->day;
            }
            st->last_year = h->year;
            st->last_month = h->month;
            st->last_day = h->day;
            if(key != last_day_key) {
                st->days++;
                last_day_key = key;
            }
            st->valid = true;
        }

        int32_t delta = 0;
        bool known = suica_entry_delta(m, e, &delta);
        // Eki Log: spend per day for the chart (keep the most recent days)
        if(h->year || h->month || h->day) {
            uint16_t dkey = ((uint16_t)h->year << 9) | ((uint16_t)h->month << 5) | h->day;
            if(st->chart_n == 0 || st->chart_key[st->chart_n - 1] != dkey) {
                if(st->chart_n == SUICA_CHART_DAYS) {
                    memmove(
                        st->chart_key,
                        st->chart_key + 1,
                        (SUICA_CHART_DAYS - 1) * sizeof(uint16_t));
                    memmove(
                        st->chart_spent,
                        st->chart_spent + 1,
                        (SUICA_CHART_DAYS - 1) * sizeof(uint32_t));
                    st->chart_n--;
                }
                st->chart_key[st->chart_n] = dkey;
                st->chart_spent[st->chart_n] = 0;
                st->chart_n++;
            }
            if(known && delta < 0 && h->history_type != SuicaHistoryTopUp)
                st->chart_spent[st->chart_n - 1] += (uint32_t)(-delta);
            // per month, with empty months in between kept as zero
            if(h->month >= 1 && h->month <= 12) {
                uint16_t mkey = (uint16_t)h->year * 12 + h->month - 1;
                while(st->month_n == 0 || st->month_key[st->month_n - 1] < mkey) {
                    uint16_t next = st->month_n ? st->month_key[st->month_n - 1] + 1 : mkey;
                    if(st->month_n == SUICA_MONTHS) {
                        memmove(
                            st->month_key,
                            st->month_key + 1,
                            (SUICA_MONTHS - 1) * sizeof(uint16_t));
                        memmove(
                            st->month_spent,
                            st->month_spent + 1,
                            (SUICA_MONTHS - 1) * sizeof(uint32_t));
                        st->month_n--;
                    }
                    st->month_key[st->month_n] = next;
                    st->month_spent[st->month_n] = 0;
                    st->month_n++;
                }
                if(st->month_key[st->month_n - 1] == mkey && known && delta < 0 &&
                   h->history_type != SuicaHistoryTopUp)
                    st->month_spent[st->month_n - 1] += (uint32_t)(-delta);
            }
        }
        switch(h->history_type) {
        case SuicaHistoryTrain:
            st->trips++;
            if(known && delta < 0) {
                st->spent_train += (uint32_t)(-delta);
                if((uint32_t)(-delta) > st->fare_max) st->fare_max = (uint16_t)(-delta);
            }
            suica_count_station(names, &name_n, furi_string_get_cstr(h->entry_station.name));
            if(suica_entry_has_exit(m, e)) {
                suica_count_station(names, &name_n, furi_string_get_cstr(h->exit_station.name));
            }
            {
                const char* in_name = furi_string_get_cstr(h->entry_station.name);
                const char* out_name = furi_string_get_cstr(h->exit_station.name);
                if(strstr(in_name, "Airport") || strstr(out_name, "Airport")) airport = true;
                if(known && delta <= -1000) big_fare = true;
                // ride time from the gate taps
                int16_t dur = -1;
                if(h->in_time >= 0 && h->out_time >= 0) {
                    dur = h->out_time - h->in_time;
                    if(dur < 0) dur += 1440;
                    if(dur > 600) dur = -1; // not the same ride
                }
                if(dur >= 0) {
                    st->timed_n++;
                    dur_sum += dur;
                    if(st->timed_n == 1 || dur > st->dur_max) st->dur_max = dur;
                    if(st->timed_n == 1 || dur < st->dur_min) st->dur_min = dur;
                }
                if(h->in_time >= 0) {
                    // the day starts at 04:00 for "earliest" / "latest"
                    int16_t t = (h->in_time + 1440 - 240) % 1440;
                    if(st->gate_first < 0 || t < (st->gate_first + 1440 - 240) % 1440)
                        st->gate_first = h->in_time;
                    if(st->gate_last < 0 || t > (st->gate_last + 1440 - 240) % 1440)
                        st->gate_last = h->in_time;
                    if(h->in_time >= 240 && h->in_time < 360) early = true;
                    if(h->in_time >= 1320 || h->in_time < 240) late = true;
                }
                if(suica_entry_has_exit(m, e))
                    suica_count_route(
                        routes, &route_n, in_name, out_name, known ? -delta : 0, dur);
                // distinct lines
                const char* ln[2] = {h->entry_line.long_name, h->exit_line.long_name};
                for(uint8_t k = 0; k < 2; k++) {
                    if(!ln[k] || !ln[k][0] || strcmp(ln[k], "Unknown") == 0) continue;
                    uint8_t j = 0;
                    while(j < line_n && strncmp(lines[j], ln[k], SUICA_STATS_NAME_LEN - 1) != 0)
                        j++;
                    if(j == line_n && line_n < SUICA_MAX_LINES)
                        strlcpy(lines[line_n++], ln[k], SUICA_STATS_NAME_LEN);
                }
            }
            break;
        case SuicaHistoryTopUp:
            st->topup_count++;
            if(known && delta > 0) st->topped_up += (uint32_t)delta;
            break;
        case SuicaHistoryBus:
        case SuicaHistoryPosAndTaxi:
        case SuicaHistoryVendingMachine:
            st->other_count++;
            if(known && delta < 0) st->spent_other += (uint32_t)(-delta);
            break;
        default:
            break;
        }
        if(e == 1) break; // size_t loop guard
    }
    st->balance = suica_raw_balance(m, 0);
    if(m->size > 0) st->valid = true;

    st->stations_seen = name_n;
    st->lines_seen = line_n;
    if(st->timed_n) st->dur_avg = dur_sum / st->timed_n;
    // Top routes
    for(uint8_t t = 0; t < SUICA_STATS_TOP_NUM; t++) {
        int best = -1;
        for(size_t i = 0; i < route_n; i++)
            if(routes[i].count && (best < 0 || routes[i].count > routes[best].count)) best = i;
        if(best < 0) break;
        SuicaRoute* r = &routes[best];
        strlcpy(st->route_a[t], r->a, SUICA_STATS_NAME_LEN);
        strlcpy(st->route_b[t], r->b, SUICA_STATS_NAME_LEN);
        st->route_count[t] = r->count;
        st->route_fare[t] = r->fare_n ? r->fare / r->fare_n : 0;
        st->route_dur[t] = r->dur_n ? (int16_t)(r->dur / r->dur_n) : -1;
        r->count = 0;
    }
    free(routes);
    free(lines);
    // Achievements
    const bool ach[SUICA_ACH_NUM] = {
        st->trips >= 1,
        st->trips >= 10,
        st->trips >= 50,
        st->trips >= 100,
        airport,
        big_fare,
        early,
        late,
        name_n >= 10,
        name_n >= 25,
        line_n >= 5,
        st->days >= 7};
    for(uint8_t i = 0; i < SUICA_ACH_NUM; i++)
        if(ach[i]) st->achievements |= 1UL << i;

    // Top stations: simple selection of the N largest counts
    for(uint8_t t = 0; t < SUICA_STATS_TOP_NUM; t++) {
        int best = -1;
        for(size_t i = 0; i < name_n; i++) {
            if(names[i].count && (best < 0 || names[i].count > names[best].count)) best = i;
        }
        if(best < 0) break;
        strlcpy(st->top_station[t], names[best].name, SUICA_STATS_NAME_LEN);
        st->top_count[t] = names[best].count;
        names[best].count = 0;
    }
    free(names);

    m->entry = saved_entry ? saved_entry : 1;
    suica_parse(m);
}

static const char* suica_history_type_name(uint8_t type) {
    switch(type) {
    case SuicaHistoryTrain:
        return "Train";
    case SuicaHistoryTopUp:
        return "Top-up";
    case SuicaHistoryBus:
        return "Bus";
    case SuicaHistoryPosAndTaxi:
        return "Shop";
    case SuicaHistoryVendingMachine:
        return "Vending";
    case SuicaHistoryHappyBirthday:
        return "Card issued";
    default:
        return "Other";
    }
}

/* Writes the whole history (oldest first) as CSV. Returns true on success and
   puts the file name (without folder) in file_name. */
SUICA_SPLIT static bool
    suica_export_csv(SuicaHistoryViewModel* m, FuriString* file_name, const char* prefix) {
    if(!m->travel_history || m->size == 0) return false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, APP_DATA_PATH());
    storage_simply_mkdir(storage, SUICA_EXPORT_DIR);

    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    furi_string_printf(
        file_name,
        "%s_%04d%02d%02d_%02d%02d%02d.csv",
        prefix,
        now.year,
        now.month,
        now.day,
        now.hour,
        now.minute,
        now.second);
    FuriString* path =
        furi_string_alloc_printf("%s/%s", SUICA_EXPORT_DIR, furi_string_get_cstr(file_name));
    FuriString* line = furi_string_alloc();
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, furi_string_get_cstr(path), FSAM_WRITE, FSOM_CREATE_ALWAYS);
    uint16_t saved_entry = m->entry;
    if(ok) {
        furi_string_set(
            line,
            "n,date,time,exit_time,type,from_line,from_station,from_no,to_line,to_station,to_no,amount_jpy,balance_jpy,raw\n");
        ok = storage_file_write(file, furi_string_get_cstr(line), furi_string_size(line)) ==
             furi_string_size(line);
        size_t n = 1;
        for(size_t e = m->size; ok && e >= 1; e--) {
            m->entry = e;
            suica_parse(m);
            SuicaHistory* h = &m->history;
            furi_string_printf(
                line, "%u,20%02d-%02d-%02d,", (unsigned)n++, h->year, h->month, h->day);
            if(h->history_type == SuicaHistoryPosAndTaxi ||
               h->history_type == SuicaHistoryVendingMachine) {
                furi_string_cat_printf(line, "%02d:%02d", h->hour, h->minute);
            } else if(h->in_time >= 0) {
                furi_string_cat_printf(line, "%02d:%02d", h->in_time / 60, h->in_time % 60);
            }
            furi_string_cat_printf(line, ",");
            if(h->out_time >= 0) {
                furi_string_cat_printf(line, "%02d:%02d", h->out_time / 60, h->out_time % 60);
            }
            furi_string_cat_printf(line, ",%s,", suica_history_type_name(h->history_type));
            if(h->history_type == SuicaHistoryTrain) {
                furi_string_cat_printf(
                    line,
                    "\"%s\",\"%s\",%s,",
                    h->entry_line.long_name,
                    furi_string_get_cstr(h->entry_station.name),
                    m->ja_code[0]);
                if(suica_entry_has_exit(m, e)) {
                    furi_string_cat_printf(
                        line,
                        "\"%s\",\"%s\",%s,",
                        h->exit_line.long_name,
                        furi_string_get_cstr(h->exit_station.name),
                        m->ja_code[1]);
                } else {
                    furi_string_cat_printf(line, ",,,");
                }
            } else {
                furi_string_cat_printf(line, ",,,,,,");
            }
            int32_t delta = 0;
            if(suica_entry_delta(m, e, &delta)) {
                furi_string_cat_printf(line, "%ld", (long)delta);
            }
            furi_string_cat_printf(line, ",%u,", (unsigned)h->balance);
            const uint8_t* raw = &m->travel_history[(e - 1) * FELICA_DATA_BLOCK_SIZE];
            for(size_t j = 0; j < FELICA_DATA_BLOCK_SIZE; j++) {
                furi_string_cat_printf(line, "%02X", raw[j]);
            }
            furi_string_cat_printf(line, "\n");
            ok = storage_file_write(file, furi_string_get_cstr(line), furi_string_size(line)) ==
                 furi_string_size(line);
            if(e == 1) break; // size_t loop guard
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_string_free(line);
    furi_string_free(path);
    furi_record_close(RECORD_STORAGE);

    m->entry = saved_entry ? saved_entry : 1;
    suica_parse(m);
    return ok;
}

static void suica_show_toast(SuicaHistoryViewModel* m, const char* text, uint8_t ticks) {
    strlcpy(m->toast, text, sizeof(m->toast));
    m->toast_ticks = ticks;
}
