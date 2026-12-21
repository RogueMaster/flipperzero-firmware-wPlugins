#include "lbj_log.h"

#include "protocol/loco_types.h"

#include <furi.h>
#include <furi_hal.h>

#define TAG "LbjLog"

#define LOG_HEADER                                                                 \
    "date,time,direction,train,class,speed_kmh,km,loco,loco_type,loco_end,route,"  \
    "route_gb2312,longitude,latitude,rssi_dbm,fixed_bits,bad_codewords,rail_time," \
    "raw_info,raw_info2,train_fixed_bits\n"

struct LbjLog {
    Storage* storage;
    LbjFont* font;
    File* file;
    FuriString* path;
    FuriString* checked; /**< the file whose header is known to be this version's */
    FuriString* line;
    FuriString* route;
};

LbjLog* lbj_log_alloc(Storage* storage, LbjFont* font) {
    LbjLog* log = malloc(sizeof(LbjLog));
    log->storage = storage;
    log->font = font;
    log->file = storage_file_alloc(storage);
    log->path = furi_string_alloc();
    log->checked = furi_string_alloc();
    log->line = furi_string_alloc();
    log->route = furi_string_alloc();
    return log;
}

void lbj_log_free(LbjLog* log) {
    furi_check(log);
    furi_string_free(log->route);
    furi_string_free(log->line);
    furi_string_free(log->checked);
    furi_string_free(log->path);
    storage_file_free(log->file);
    free(log);
}

static void lbj_log_position(FuriString* line, const char* text, uint8_t degree_digits) {
    uint32_t value = lbj_position_e5(text, degree_digits);
    furi_string_cat_printf(
        line, "%lu.%05lu,", (unsigned long)(value / 100000), (unsigned long)(value % 100000));
}

static void lbj_log_format(LbjLog* log, const LbjFrame* frame, int16_t rssi, const DateTime* now) {
    FuriString* line = log->line;

    furi_string_printf(
        line,
        "%04u-%02u-%02u,%02u:%02u:%02u,",
        now->year,
        now->month,
        now->day,
        now->hour,
        now->minute,
        now->second);

    if(!(frame->flags & LbjHasDirection)) {
        furi_string_cat(line, ",");
    } else if(frame->function == LBJ_FUNC_UP) {
        furi_string_cat(line, "up,");
    } else if(frame->function == LBJ_FUNC_DOWN) {
        furi_string_cat(line, "down,");
    } else {
        furi_string_cat_printf(line, "f%u,", frame->function);
    }

    furi_string_cat_printf(line, "%s,", (frame->flags & LbjHasTrain) ? frame->train : "");
    furi_string_cat_printf(line, "%s,", (frame->flags & LbjHasClass) ? frame->train_class : "");
    if(frame->flags & LbjHasSpeed) furi_string_cat_printf(line, "%u", frame->speed);
    furi_string_cat(line, ",");
    if(frame->flags & LbjHasKm) {
        furi_string_cat_printf(
            line,
            "%lu.%lu",
            (unsigned long)(frame->km_x10 / 10),
            (unsigned long)(frame->km_x10 % 10));
    }
    furi_string_cat(line, ",");

    if(frame->flags & LbjHasLoco) {
        char loco[16];
        lbj_loco_format(frame->loco, loco, sizeof(loco));
        furi_string_cat_printf(line, "%s,%s,", frame->loco, loco);
        if(frame->loco_end) furi_string_cat_printf(line, "%u", frame->loco_end);
        furi_string_cat(line, ",");
    } else {
        furi_string_cat(line, ",,,");
    }

    if(frame->flags & LbjHasRoute) {
        /* Readable when the font file is there, and the bytes as sent in any case */
        lbj_font_route_utf8(log->font, frame->route, log->route);
        furi_string_replace_all(log->route, "\"", "\"\"");
        furi_string_cat_printf(line, "\"%s\",", furi_string_get_cstr(log->route));
        for(size_t i = 0; i < LBJ_ROUTE_BYTES; i++)
            furi_string_cat_printf(line, "%02X", frame->route[i]);
        furi_string_cat(line, ",");
    } else {
        furi_string_cat(line, ",,");
    }

    if(frame->flags & LbjHasPosition) {
        lbj_log_position(line, frame->longitude, 3);
        lbj_log_position(line, frame->latitude, 2);
    } else {
        furi_string_cat(line, ",,");
    }

    furi_string_cat_printf(line, "%d,%u,%u,", rssi, frame->fixed_bits, frame->bad_codewords);
    if(frame->flags & LbjHasTime) {
        furi_string_cat_printf(line, "%02u:%02u", frame->hour, frame->minute);
    }
    furi_string_cat_printf(line, ",\"%s\",\"%s\",", frame->raw_info, frame->raw_info2);
    if(frame->flags & LbjHasTrain) furi_string_cat_printf(line, "%u", frame->train_fixed);
    furi_string_cat(line, "\n");
}

/* A file begun by another version of the app has other columns */
static bool lbj_log_header_matches(LbjLog* log) {
    char begin[sizeof(LOG_HEADER)] = {0};
    bool matches = false;
    if(storage_file_open(
           log->file, furi_string_get_cstr(log->path), FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t size = storage_file_read(log->file, begin, strlen(LOG_HEADER));
        matches = size == strlen(LOG_HEADER) && memcmp(begin, LOG_HEADER, size) == 0;
    }
    storage_file_close(log->file);
    return matches;
}

bool lbj_log_write(LbjLog* log, const LbjFrame* frame, int16_t rssi) {
    furi_check(log);

    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    furi_string_printf(
        log->path, APP_DATA_PATH("lbj_%04u-%02u-%02u.csv"), now.year, now.month, now.day);
    lbj_log_format(log, frame, rssi, &now);

    /* The first frame for a file writes the header, also into a file that has
     * another one: the columns below it are then named correctly */
    const char* path = furi_string_get_cstr(log->path);
    bool header = false;
    if(strcmp(path, furi_string_get_cstr(log->checked)) != 0) {
        header = !lbj_log_header_matches(log);
    }

    /* Opened and closed for every frame: nothing is lost when the app is killed */
    bool ok = false;
    if(storage_file_open(log->file, path, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        ok = true;
        if(header) {
            ok = storage_file_write(log->file, LOG_HEADER, strlen(LOG_HEADER)) ==
                 strlen(LOG_HEADER);
        }
        size_t size = furi_string_size(log->line);
        ok = ok && storage_file_write(log->file, furi_string_get_cstr(log->line), size) == size;
    }
    storage_file_close(log->file);

    if(ok) {
        furi_string_printf(log->checked, "%s", path);
    } else {
        FURI_LOG_W(TAG, "Could not write to %s", path);
    }
    return ok;
}
