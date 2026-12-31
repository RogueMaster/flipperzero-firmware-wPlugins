#include "card_fields.h"

#include <locale/locale.h>
#include <storage/storage.h>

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

// The lists are read in pieces of this size
#define BLOCK_SIZE 1024

/* What comes after the comma if the line begins with the id, or else NULL. With is_start, it can also
 * begin with only the first characters of the id. */
static const char* match_line(const char* line, const char* id, bool is_start) {
    size_t size = 0;
    while(id[size] && line[size] == id[size])
        size++;
    bool is_match = size && line[size] == ',' && (is_start || id[size] == '\0');
    return is_match ? &line[size + 1] : NULL;
}

// Some lists are long and the cards have many trips, so this has to be fast
static bool find_name(const char* list, const char* id, bool is_start, FuriString* name) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    char* block = malloc(BLOCK_SIZE + 1);
    const char* found = NULL;

    if(storage_file_open(file, list, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t size = 0; // the beginning of a line can be left from the block before
        bool is_end = false;
        while(!found && !is_end) {
            size_t count = storage_file_read(file, &block[size], BLOCK_SIZE - size);
            size += count;
            is_end = count == 0;
            if(is_end) block[size++] = '\n';

            char* line = block;
            char* line_end;
            while(!found && (line_end = memchr(line, '\n', &block[size] - line))) {
                *line_end = '\0';
                found = match_line(line, id, is_start);
                line = line_end + 1;
            }
            if(!found) {
                size = &block[size] - line;
                memmove(block, line, size);
            }
        }
    }
    if(found) {
        furi_string_set(name, found);
        furi_string_trim(name);
    }

    free(block);
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return found != NULL;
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
