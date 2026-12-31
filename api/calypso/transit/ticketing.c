#include "ticketing.h"
#include "../../metroflip/metroflip_api.h"

void ticketing_add_number(
    FuriString* text,
    const char* label,
    const CalypsoRecord* record,
    CalypsoKey key) {
    int value;
    calypso_get(record, key, &value);
    if(value != 0) furi_string_cat_printf(text, "%s: %u\n", label, value);
}

void ticketing_add_day(FuriString* text, const char* label, uint32_t days) {
    if(days == 0) return;

    DateTime date;
    calypso_days_to_date(days, &date);
    furi_string_cat_printf(text, "%s: ", label);
    locale_format_datetime_cat(text, &date, false);
    furi_string_cat(text, "\n");
}

void ticketing_add_date(
    FuriString* text,
    const char* label,
    const CalypsoRecord* record,
    CalypsoKey key) {
    int days;
    calypso_get(record, key, &days);
    ticketing_add_day(text, label, days);
}

void ticketing_add_price(FuriString* text, const CalypsoRecord* record, CalypsoKey key) {
    int cents;
    calypso_get(record, key, &cents);
    if(cents != 0) {
        furi_string_cat_printf(text, "Amount: %d.%02d EUR\n", cents / 100, cents % 100);
    }
}

void ticketing_add_name(
    FuriString* text,
    const char* label,
    const char* list,
    int number,
    const char* id_format,
    ...) {
    FuriString* id = furi_string_alloc();
    va_list args;
    va_start(args, id_format);
    furi_string_vprintf(id, id_format, args);
    va_end(args);

    furi_string_cat_printf(text, "%s: ", label);
    if(!calypso_cat_name(text, list, furi_string_get_cstr(id))) {
        furi_string_cat_printf(text, "%d", number);
    }
    furi_string_cat(text, "\n");
    furi_string_free(id);
}

void ticketing_add_time(FuriString* text, const char* label, uint32_t minutes) {
    if(minutes == 0) return;

    DateTime date;
    calypso_days_to_date(minutes / (24 * 60), &date);
    date.hour = minutes / 60 % 24;
    date.minute = minutes % 60;
    furi_string_cat_printf(text, "%s: ", label);
    locale_format_datetime_cat(text, &date, true);
    furi_string_cat(text, "\n");
}

void ticketing_add_date_time(
    FuriString* text,
    const char* label,
    const CalypsoRecord* record,
    CalypsoKey date_key,
    CalypsoKey time_key) {
    int days, minutes;
    calypso_get(record, date_key, &days);
    calypso_get(record, time_key, &minutes);
    if(days != 0) ticketing_add_time(text, label, days * 24 * 60 + minutes);
}
