#include "cepas_text.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define RAW_BYTES_PER_ROW 8

typedef struct {
    char* out;
    size_t size;
    size_t len;
} Text;

static void add(Text* t, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(&t->out[t->len], t->size - t->len, fmt, args);
    va_end(args);
    if(n > 0) t->len += (size_t)n;
    if(t->len >= t->size) t->len = t->size - 1;
}

typedef struct {
    unsigned year;
    unsigned month; /* 0 = January */
    unsigned day;
} Date;

static Date split_date(uint32_t wallclock) {
    /* Days since 1 March 1600: a leap day is then the last day of its year. */
    uint32_t days = wallclock / 86400 + 135080;
    uint32_t day = days % 146097;
    uint32_t year = (day - day / 1460 + day / 36524 - day / 146096) / 365;
    day -= 365 * year + year / 4 - year / 100;
    uint32_t month = (5 * day + 2) / 153;
    day -= (153 * month + 2) / 5;
    year += 1600 + days / 146097 * 400 + (month >= 10);
    return (Date){.year = year, .month = (month + 2) % 12, .day = day + 1};
}

void cepas_format_date(uint32_t wallclock, char* out, size_t out_size) {
    static const char* const months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    Date d = split_date(wallclock);
    snprintf(out, out_size, "%u %s %u", d.day, months[d.month], d.year);
}

void cepas_format_time(uint32_t wallclock, char* out, size_t out_size) {
    unsigned minutes = wallclock / 60 % 1440;
    snprintf(out, out_size, "%02u:%02u", minutes / 60, minutes % 60);
}

static void add_date(Text* t, uint32_t wallclock) {
    Date d = split_date(wallclock);
    add(t, "%04u-%02u-%02u", d.year, d.month + 1, d.day);
}

static void add_days(Text* t, const char* label, uint16_t days) {
    add(t, "%s: ", label);
    add_date(t, cepas_days_to_wallclock(days));
    add(t, "\n");
}

static void add_amount(Text* t, const char* format, int32_t cents) {
    char amount[16];
    cepas_format_amount(cents, false, amount, sizeof(amount));
    add(t, format, amount);
}

static void add_id(Text* t, const char* label, const uint8_t* data, size_t len, const char* gap) {
    add(t, "%s:\n\e*", label);
    for(size_t i = 0; i < len; i++)
        add(t, "%s%02X", i ? gap : "", data[i]);
    add(t, "\n");
}

static void add_history(Text* t, const CepasCard* card) {
    if(card->history == CepasHistoryMissing) {
        add(t, "History: not read\n");
    } else if(card->history == CepasHistoryPartial) {
        add(t, "History: %u (partial)\n", (unsigned)card->txn_count);
    } else {
        add(t,
            "History: %u record%s\n",
            (unsigned)card->txn_count,
            card->txn_count == 1 ? "" : "s");
    }
}

static void add_last_txn(Text* t, const CepasPurse* p) {
    if(!p->has_last_txn) {
        add(t, "Last: none\n");
        return;
    }
    CepasTxnText text;
    char time[8];
    cepas_txn_describe(&p->last_txn, &text);
    add(t, "Last: %s ", text.kind);
    add_amount(t, "%s\n", p->last_txn.amount);
    uint32_t when = cepas_time_to_wallclock(p->last_txn.time);
    add_date(t, when);
    cepas_format_time(when, time, sizeof(time));
    add(t, " %s\n", time);
}

void cepas_format_info(
    const CepasCard* card,
    bool expired,
    const char* saved,
    char* out,
    size_t out_size) {
    const CepasPurse* p = &card->purse;
    Text t = {.out = out, .size = out_size};
    char can[20];

    cepas_format_can(p->can, can, sizeof(can));
    add(&t, "\e#%s\nCAN:\n\e*%s\n", cepas_issuer_name(card->issuer), can);
    add_amount(&t, "Balance: %s\n", p->balance);
    add(&t, "Purse: %s\n", p->status & CEPAS_STATUS_ENABLED ? "enabled" : "disabled");
    if(p->status & CEPAS_STATUS_AUTOLOAD) {
        add_amount(&t, "Auto-load: %s\n", p->autoload);
    } else {
        add(&t, "Auto-load: off\n");
        if(p->autoload) add_amount(&t, "(amount %s)\n", p->autoload);
    }
    add_days(&t, expired ? "Expired" : "Expires", p->expiry_days);
    add_days(&t, "Issued", p->creation_days);
    add_history(&t, card);
    add(&t, "Log records: %u\n", p->log_count);
    add_last_txn(&t, p);

    if(card->nfc_type) add(&t, "Read over Type %c\n", card->nfc_type);
    if(card->read_ms >= 1000) {
        add(&t,
            "Read in %u.%us\n",
            (unsigned)(card->read_ms / 1000),
            (unsigned)(card->read_ms % 1000 / 100));
    } else if(card->read_ms) {
        add(&t, "Read in %u ms\n", (unsigned)card->read_ms);
    }
    if(saved[0]) add(&t, "Saved: %.10s\n", saved);

    add_id(&t, "UID", card->uid, card->uid_len, " ");
    add_id(&t, "CSN", p->csn, sizeof(p->csn), "");
    add(&t, "CEPAS version: %u\nStatus byte: 0x%02X", p->version, p->status);
    if(card->raw_purse_len >= CEPAS_PURSE_MIN_LEN + 20)
        add(&t, "\nIssuer data: %u B", card->raw_purse[CEPAS_PURSE_MIN_LEN - 1]);
}

static void add_rows(Text* t, const uint8_t* data, size_t len) {
    for(size_t i = 0; i < len; i++) {
        bool row_ends = i % RAW_BYTES_PER_ROW == RAW_BYTES_PER_ROW - 1 || i == len - 1;
        add(t, "%02X%s", data[i], row_ends ? "\n" : i % 2 ? " " : "");
    }
}

void cepas_format_raw(const CepasCard* card, char* out, size_t out_size) {
    Text t = {.out = out, .size = out_size};
    add(&t, "Purse (%u bytes):\n", (unsigned)card->raw_purse_len);
    add_rows(&t, card->raw_purse, card->raw_purse_len);
    if(card->history == CepasHistoryMissing) {
        add(&t, "\nHistory: not read\n");
    } else {
        add(&t, "\nHistory (%u bytes):\n", (unsigned)card->raw_history_len);
        add_rows(&t, card->raw_history, card->raw_history_len);
    }
    add(&t, "\nUID:\n");
    add_rows(&t, card->uid, card->uid_len);
}

void cepas_default_name(const CepasCard* card, unsigned suffix, char* out, size_t out_size) {
    const uint8_t* can = card->purse.can;
    if(suffix) {
        snprintf(out, out_size, "CEPAS_%02X%02X_%u", can[6], can[7], suffix);
    } else {
        snprintf(out, out_size, "CEPAS_%02X%02X", can[6], can[7]);
    }
}

const char* cepas_name_error(const char* name) {
    size_t len = strlen(name);
    if(len == 0) return "Enter\na name";
    for(size_t i = 0; i < len; i++) {
        if(!isalnum((unsigned char)name[i]) && !strchr("_-. ", name[i]))
            return "Invalid\ncharacter";
    }
    if(strchr(". ", name[0])) return "No . or\nspace at\nstart";
    if(strchr(". ", name[len - 1])) return "No . or\nspace at\nend";
    return NULL;
}
