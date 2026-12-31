#include "card_fields.h"

#include <locale/locale.h>
#include <storage/storage.h>
#include <toolbox/stream/buffered_file_stream.h>

void card_add(View* view, uint8_t page, const char* label, const char* format, ...) {
    char value[METROFLIP_CARD_VIEW_VALUE_LEN];
    va_list args;
    va_start(args, format);
    vsnprintf(value, sizeof(value), format, args);
    va_end(args);
    metroflip_card_view_add_field(view, page, label, value, false);
}

void card_add_money(
    View* view,
    uint8_t page,
    const char* label,
    const char* currency,
    int32_t cents) {
    char value[METROFLIP_CARD_VIEW_VALUE_LEN];
    uint32_t amount = labs(cents);
    bool is_after = currency[0] == ' ';
    snprintf(
        value,
        sizeof(value),
        "%s%s%lu.%02lu%s",
        cents < 0 ? "-" : "",
        is_after ? "" : currency,
        amount / 100,
        amount % 100,
        is_after ? currency : "");
    metroflip_card_view_add_field(view, page, label, value, true);
}

void card_add_date(View* view, uint8_t page, const char* label, const DateTime* date, bool time) {
    FuriString* text = furi_string_alloc();
    locale_format_datetime_cat(text, date, time);
    metroflip_card_view_add_field(view, page, label, furi_string_get_cstr(text), false);
    furi_string_free(text);
}

void card_add_minutes(View* view, uint8_t page, const char* label, uint32_t minutes, bool time) {
    const uint32_t start = 852076800; // 1.1.1997
    if(minutes == 0) return;
    DateTime date;
    datetime_timestamp_to_datetime(start + minutes * 60, &date);
    card_add_date(view, page, label, &date, time);
}

void card_add_station(
    View* view,
    uint8_t page,
    const char* label,
    const char* list,
    uint32_t number) {
    char id[11];
    snprintf(id, sizeof(id), "%lu", number);
    card_add_name(view, page, label, list, id);
}

static bool find_name(const char* list, const char* id, bool is_start, FuriString* name) {
    size_t size = 0;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = buffered_file_stream_alloc(storage);
    bool found = false;

    if(buffered_file_stream_open(stream, list, FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(!found && stream_read_line(stream, name)) {
            const char* text = furi_string_get_cstr(name);
            size = strcspn(text, ",");
            found = size && !strncmp(text, id, size) && (is_start || id[size] == '\0');
        }
    }
    if(found) {
        furi_string_right(name, size + 1);
        furi_string_trim(name);
    }

    buffered_file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
    return found;
}

bool card_find_name(const char* list, const char* id, FuriString* name) {
    return find_name(list, id, false, name);
}

bool card_find_start(const char* list, const char* number, FuriString* name) {
    return find_name(list, number, true, name);
}

void card_add_name(View* view, uint8_t page, const char* label, const char* list, const char* id) {
    FuriString* name = furi_string_alloc();
    if(!card_find_name(list, id, name)) furi_string_set(name, id);
    metroflip_card_view_add_field(view, page, label, furi_string_get_cstr(name), false);
    furi_string_free(name);
}

void card_add_line(View* view, uint8_t page, const FuriString* text) {
    const char* line = furi_string_get_cstr(text);
    size_t size = strcspn(line, ",");
    card_add(view, page, "Line", "%.*s", (int)size, line);
    card_add(view, page, "Station", "%s", line[size] ? &line[size + 1] : "");
}

uint8_t card_luhn_digit(const char* number) {
    uint8_t sum = 0;
    bool twice = true; // from the last digit, every other one
    for(size_t i = strlen(number); i > 0; i--) {
        if(number[i - 1] == ' ') continue;
        uint8_t digit = number[i - 1] - '0';
        if(twice) digit *= 2;
        sum += digit / 10 + digit % 10;
        twice = !twice;
    }
    return (10 - sum % 10) % 10;
}
