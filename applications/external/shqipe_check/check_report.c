/*
 * report.txt, written after every finished check:
 *
 *   SHQIPE Device Check
 *   Date: 2026-12-14 09:41
 *   Firmware: <version string>
 *   Result: 6 OK, 1 problems, 0 skipped
 *
 *   Buttons: OK
 *   ... one line per step, then the measured numbers
 *
 * The "Date:" and "Result:" lines are read back at the next start.
 */
#include "shqipe_check.h"

#include <furi_hal_rtc.h>
#include <toolbox/version.h>

#define HEAD_LEN 200 // "Date:" and "Result:" sit well inside the first 200 bytes

static void format_now(char* date, size_t size) {
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    snprintf(
        date, size, "%04u-%02u-%02u %02u:%02u", now.year, now.month, now.day, now.hour, now.minute);
}

static void add_header(FuriString* out, const CheckState* s, const char* date) {
    const char* firmware = version_get_version(version_get());
    furi_string_cat_printf(out, "SHQIPE Device Check\n");
    furi_string_cat_printf(out, "Date: %s\n", date);
    furi_string_cat_printf(out, "Firmware: %s\n", firmware ? firmware : "unknown");
    furi_string_cat_printf(
        out,
        "Result: %u OK, %u problems, %u skipped\n\n",
        check_count_results(s->results, ResultOk),
        check_count_results(s->results, ResultProblem),
        check_count_results(s->results, ResultSkipped));
}

static void add_steps(FuriString* out, const CheckState* s) {
    for(size_t i = 0; i < StepCount; i++) {
        furi_string_cat_printf(
            out, "%s: %s\n", check_step_names[i], check_result_name(s->results[i]));
    }
}

static void add_missing_buttons(FuriString* out, uint8_t keys_seen) {
    if((keys_seen & KEYS_ALL) == KEYS_ALL) return;
    furi_string_cat_printf(out, "Buttons not seen:");
    for(size_t key = 0; key < InputKeyMAX; key++) {
        if(!(keys_seen & (1u << key))) furi_string_cat_printf(out, " %s", check_key_names[key]);
    }
    furi_string_cat_printf(out, "\n");
}

static void add_battery(FuriString* out, const BatteryReading* battery) {
    if(!battery->gauge_ok) {
        furi_string_cat_printf(out, "Battery: the fuel gauge did not answer\n");
        return;
    }
    bool below_zero = battery->temp_tenths < 0;
    unsigned tenths = below_zero ? -battery->temp_tenths : battery->temp_tenths;
    furi_string_cat_printf(
        out,
        "Battery: charge %u %%, %u.%03u V, %s%u.%u C, health %u %%\n",
        battery->charge,
        battery->millivolts / 1000,
        battery->millivolts % 1000,
        below_zero ? "-" : "",
        tenths / 10,
        tenths % 10,
        battery->health);
}

static void add_card(FuriString* out, const CardReading* card) {
    if(card->error != CardErrorNone) {
        furi_string_cat_printf(out, "Card error: %s\n", check_card_error_text(card->error));
    }
    if(card->error == CardErrorNoCard) return;
    furi_string_cat_printf(
        out,
        "Card: total %lu MiB, free %lu MiB\n",
        (unsigned long)card->total_mib,
        (unsigned long)card->free_mib);
    if(card->error != CardErrorNone) return;
    furi_string_cat_printf(
        out,
        "Card speed (64 KiB file, 4 KiB blocks): write %lu KiB/s, read %lu KiB/s\n",
        (unsigned long)card->write_kib_s,
        (unsigned long)card->read_kib_s);
}

static bool write_text(Storage* storage, const char* path, FuriString* text) {
    storage_simply_mkdir(storage, EXT_PATH("apps_data"));
    storage_simply_mkdir(storage, CHECK_DIR);
    File* file = storage_file_alloc(storage);
    size_t size = furi_string_size(text);
    bool ok = storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              storage_file_write(file, furi_string_get_cstr(text), size) == size;
    ok = storage_file_close(file) && ok;
    storage_file_free(file);
    return ok;
}

// Called from the app thread, which is the only writer of the state it reads here
bool check_report_save(CheckApp* app, LastCheck* saved) {
    const CheckState* s = &app->s;
    memset(saved, 0, sizeof(LastCheck));
    format_now(saved->date, sizeof(saved->date));
    saved->ok = check_count_results(s->results, ResultOk);
    saved->problems = check_count_results(s->results, ResultProblem);

    FuriString* out = furi_string_alloc();
    add_header(out, s, saved->date);
    add_steps(out, s);
    furi_string_cat_printf(out, "\n");
    add_missing_buttons(out, s->keys_seen);
    add_battery(out, &s->battery);
    add_card(out, &s->card);
    saved->valid = write_text(app->storage, REPORT_FILE, out);
    furi_string_free(out);
    return saved->valid;
}

// Copies the rest of the line after a label, e.g. "Date: " -> "2026-12-14 09:41"
static bool head_value(const char* head, const char* label, char* value, size_t size) {
    const char* found = strstr(head, label);
    if(!found) return false;
    found += strlen(label);
    size_t len = strcspn(found, "\r\n");
    if(len == 0 || len >= size) return false;
    memcpy(value, found, len);
    value[len] = '\0';
    return true;
}

void check_report_load_last(Storage* storage, LastCheck* last) {
    memset(last, 0, sizeof(LastCheck));
    char head[HEAD_LEN];
    size_t got = 0;
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, REPORT_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        got = storage_file_read(file, head, sizeof(head) - 1);
    }
    storage_file_close(file);
    storage_file_free(file);
    head[got] = '\0';

    char result[32];
    unsigned ok = 0;
    unsigned problems = 0;
    if(head_value(head, "Date: ", last->date, sizeof(last->date)) &&
       head_value(head, "Result: ", result, sizeof(result)) &&
       sscanf(result, "%u OK, %u problems", &ok, &problems) == 2) {
        last->ok = (uint8_t)ok;
        last->problems = (uint8_t)problems;
        last->valid = true;
    }
}
