#include "meter.h"
#include <datetime/datetime.h>
#include <flipper_format/flipper_format.h>
#include <furi_hal_rtc.h>

#define METER_DIR      APP_DATA_PATH("meters")
#define HISTORY_DIR    APP_DATA_PATH("history")
#define SELECTED_PATH  APP_DATA_PATH("selected.txt")
#define LANG_PATH      APP_DATA_PATH("language.txt")
#define METER_EXT      ".txt"
#define METER_FILETYPE "EverBlu Meter"
#define HISTORY_HEADER "time;liters;battery_months;rssi_dbm\n"
#define HISTORY_TAIL   2048
#define HISTORY_SHOW   40

static void meter_path(FuriString* path, const char* name) {
    furi_string_printf(path, "%s/%s%s", METER_DIR, name, METER_EXT);
}

static void history_path(FuriString* path, const char* name) {
    furi_string_printf(path, "%s/%s.csv", HISTORY_DIR, name);
}

void meter_defaults(Meter* m) {
    memset(m, 0, sizeof(*m));
    strlcpy(m->name, "Wasser", sizeof(m->name));
    m->year = 20;
    m->frequency = EVERBLU_FREQ_DEFAULT;
}

void meter_storage_init(Storage* storage) {
    storage_simply_mkdir(storage, METER_DIR);
    storage_simply_mkdir(storage, HISTORY_DIR);
}

size_t meter_list(Storage* storage, char names[][METER_NAME_MAX], size_t max) {
    size_t count = 0;
    File* dir = storage_file_alloc(storage);
    if(storage_dir_open(dir, METER_DIR)) {
        FileInfo info;
        char file[64];
        while(count < max && storage_dir_read(dir, &info, file, sizeof(file))) {
            size_t len = strlen(file), ext = strlen(METER_EXT);
            if(file_info_is_dir(&info) || file[0] == '.' || len <= ext) continue;
            if(strcmp(file + len - ext, METER_EXT) != 0) continue;
            file[len - ext] = 0;
            if(len - ext >= METER_NAME_MAX) continue;
            strlcpy(names[count++], file, METER_NAME_MAX);
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    return count;
}

bool meter_exists(Storage* storage, const char* name) {
    FuriString* path = furi_string_alloc();
    meter_path(path, name);
    bool exists = storage_file_exists(storage, furi_string_get_cstr(path));
    furi_string_free(path);
    return exists;
}

bool meter_load(Storage* storage, const char* name, Meter* m) {
    /* Der Dateiname bestimmt den Namen, Frequency ist optional */
    meter_defaults(m);
    strlcpy(m->name, name, sizeof(m->name));
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    FuriString* str = furi_string_alloc();
    bool ok = false;
    do {
        uint32_t value;
        meter_path(str, name);
        if(!flipper_format_file_open_existing(ff, furi_string_get_cstr(str))) break;
        if(!flipper_format_read_header(ff, str, &value)) break;
        if(!furi_string_equal_str(str, METER_FILETYPE)) break;
        if(!flipper_format_rewind(ff)) break;
        if(!flipper_format_read_uint32(ff, "Year", &value, 1)) break;
        m->year = value % 100; /* 2015 und 15 sind beide in Ordnung */
        if(!flipper_format_rewind(ff)) break;
        if(!flipper_format_read_uint32(ff, "Serial", &value, 1)) break;
        if(value < 1 || value > METER_SERIAL_MAX) break;
        m->serial = value;
        if(flipper_format_rewind(ff) && flipper_format_read_uint32(ff, "Frequency", &value, 1) &&
           value >= EVERBLU_FREQ_MIN && value <= EVERBLU_FREQ_MAX)
            m->frequency = value;
        ok = true;
    } while(false);
    furi_string_free(str);
    flipper_format_free(ff);
    return ok;
}

bool meter_save(Storage* storage, const Meter* m) {
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    FuriString* path = furi_string_alloc();
    meter_path(path, m->name);
    uint32_t year = m->year;
    bool ok = flipper_format_file_open_always(ff, furi_string_get_cstr(path)) &&
              flipper_format_write_header_cstr(ff, METER_FILETYPE, 1) &&
              flipper_format_write_string_cstr(ff, "Name", m->name) &&
              flipper_format_write_uint32(ff, "Year", &year, 1) &&
              flipper_format_write_uint32(ff, "Serial", &m->serial, 1) &&
              flipper_format_write_uint32(ff, "Frequency", &m->frequency, 1);
    furi_string_free(path);
    flipper_format_free(ff);
    return ok;
}

bool meter_delete(Storage* storage, const char* name) {
    FuriString* path = furi_string_alloc();
    meter_path(path, name);
    bool ok = storage_simply_remove(storage, furi_string_get_cstr(path));
    furi_string_free(path);
    return ok;
}

void meter_rename_history(Storage* storage, const char* from, const char* to) {
    FuriString* a = furi_string_alloc();
    FuriString* b = furi_string_alloc();
    history_path(a, from);
    history_path(b, to);
    if(storage_file_exists(storage, furi_string_get_cstr(a)) &&
       !storage_file_exists(storage, furi_string_get_cstr(b)))
        storage_common_rename(storage, furi_string_get_cstr(a), furi_string_get_cstr(b));
    furi_string_free(a);
    furi_string_free(b);
}

Lang meter_get_lang(Storage* storage) {
    File* file = storage_file_alloc(storage);
    char buf[4] = {0};
    size_t n = 0;
    if(storage_file_open(file, LANG_PATH, FSAM_READ, FSOM_OPEN_EXISTING))
        n = storage_file_read(file, buf, 2);
    storage_file_close(file);
    storage_file_free(file);
    return (n >= 2 && buf[0] == 'd' && buf[1] == 'e') ? LangDe : LangEn;
}

void meter_set_lang(Storage* storage, Lang lang) {
    File* file = storage_file_alloc(storage);
    const char* s = lang == LangDe ? "de" : "en";
    if(storage_file_open(file, LANG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS))
        storage_file_write(file, s, 2);
    storage_file_close(file);
    storage_file_free(file);
}

bool meter_get_selected(Storage* storage, char name[METER_NAME_MAX]) {
    File* file = storage_file_alloc(storage);
    size_t n = 0;
    if(storage_file_open(file, SELECTED_PATH, FSAM_READ, FSOM_OPEN_EXISTING))
        n = storage_file_read(file, name, METER_NAME_MAX - 1);
    name[n] = 0;
    storage_file_close(file);
    storage_file_free(file);
    return n > 0;
}

void meter_set_selected(Storage* storage, const char* name) {
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SELECTED_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS))
        storage_file_write(file, name, strlen(name));
    storage_file_close(file);
    storage_file_free(file);
}

bool history_append(Storage* storage, const Meter* m, const RadioReading* r) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    FuriString* str = furi_string_alloc();
    history_path(str, m->name);
    File* file = storage_file_alloc(storage);
    bool ok = false;
    if(storage_file_open(file, furi_string_get_cstr(str), FSAM_WRITE, FSOM_OPEN_APPEND)) {
        furi_string_reset(str);
        if(storage_file_size(file) == 0) furi_string_set(str, HISTORY_HEADER);
        furi_string_cat_printf(
            str,
            "%04u-%02u-%02u %02u:%02u;%lu;%u;%d\n",
            dt.year,
            dt.month,
            dt.day,
            dt.hour,
            dt.minute,
            r->reading.liters,
            r->reading.battery_months,
            r->rssi_dbm);
        size_t len = furi_string_size(str);
        ok = storage_file_write(file, furi_string_get_cstr(str), len) == len;
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_string_free(str);
    return ok;
}

/* "2026-12-23 11:40;467404;..." */
static bool history_parse_line(const char* line, char time[17], uint32_t* liters) {
    const char* sep = strchr(line, ';');
    if(!sep || sep - line != 16 || line[0] < '0' || line[0] > '9') return false;
    memcpy(time, line, 16);
    time[16] = 0;
    *liters = strtoul(sep + 1, NULL, 10);
    return true;
}

void history_format(Storage* storage, const char* name, Lang lang, FuriString* out) {
    typedef struct {
        char time[17];
        uint32_t liters;
    } Entry;

    furi_string_reset(out);
    FuriString* path = furi_string_alloc();
    history_path(path, name);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, furi_string_get_cstr(path), FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(file);
        if(size > HISTORY_TAIL) storage_file_seek(file, size - HISTORY_TAIL, true);
        char* buf = malloc(HISTORY_TAIL + 1);
        size_t len = storage_file_read(file, buf, HISTORY_TAIL);
        buf[len] = 0;

        Entry* entries = malloc(sizeof(Entry) * HISTORY_SHOW);
        size_t total = 0;
        char* line = buf;
        while(line && *line) {
            char* end = strchr(line, '\n');
            if(end) *end = 0;
            Entry* e = &entries[total % HISTORY_SHOW];
            if(history_parse_line(line, e->time, &e->liters)) total++;
            line = end ? end + 1 : NULL;
        }
        size_t count = MIN(total, (size_t)HISTORY_SHOW);
        for(size_t i = 0; i < count; i++) {
            Entry* e = &entries[(total - 1 - i) % HISTORY_SHOW];
            furi_string_cat_printf(
                out, "%s\n %lu.%03lu m3", e->time, e->liters / 1000, e->liters % 1000);
            if(i + 1 < count) {
                uint32_t prev = entries[(total - 2 - i) % HISTORY_SHOW].liters;
                if(e->liters >= prev) furi_string_cat_printf(out, "  +%lu L", e->liters - prev);
            }
            furi_string_cat_str(out, "\n");
        }
        free(entries);
        free(buf);
    }
    if(furi_string_empty(out))
        furi_string_printf(
            out,
            lang == LangDe ? "%s\n\nNoch keine Ablesung\ngespeichert." :
                             "%s\n\nNo reading saved yet.",
            name);
    storage_file_close(file);
    storage_file_free(file);
    furi_string_free(path);
}
