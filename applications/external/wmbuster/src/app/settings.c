/* settings.txt codec. One `key=value` per line; values are names, not enum
 * numbers, so reordering an enum can never change a saved choice. */

#include "settings.h"

#include <stdio.h>
#include <string.h>

/* Index = enum value. Matching on parse is case-insensitive. */
static const char* const k_mode[WmbusMode_Count] = {"T1", "C1", "CT", "S1"};
static const char* const k_filter[WmbusFilter_Count] = {"All", "Top10", "Top5", "Top3", "Mine"};
static const char* const k_type[WmbusType_Count] =
    {"All", "Water", "Heat", "HCA", "Electricity", "Gas", "Other"};
static const char* const k_sort[WmbusSort_Count] = {"Signal", "Recent", "ID", "Packets"};
static const char* const k_module[WmbusModule_Count] = {"Auto", "Internal", "External"};

static const char* const k_column[2] = {"Type", "Brand"};
static const char* const k_onoff[2] = {"Off", "On"};

void wmbus_settings_defaults(WmbusSettings* s) {
    memset(s, 0, sizeof(*s));
    /* Combined T+C is the broadest single-config receiver in the EU. */
    s->mode = WmbusModeCT;
    s->freq_hz = wmbus_settings_freq_for_mode(WmbusModeCT);
    s->logging = false;
    s->auto_decrypt = true;
    s->filter = WmbusFilterAll;
    s->type = WmbusTypeAll;
    s->sort = WmbusSortRssi;
    s->show_brand = false;
    s->module = WmbusModuleAuto;
    s->sound = true;
    s->vibration = true;
    s->scan_led = true;
    s->history = false;
}

uint32_t wmbus_settings_freq_for_mode(WmbusMode m) {
    return (m == WmbusModeS1) ? 868300000u : 868950000u;
}

size_t wmbus_settings_format(const WmbusSettings* s, char* buf, size_t n) {
    if(!buf || n == 0) return 0;
    if((unsigned)s->mode >= WmbusMode_Count || (unsigned)s->filter >= WmbusFilter_Count ||
       (unsigned)s->type >= WmbusType_Count || (unsigned)s->sort >= WmbusSort_Count ||
       (unsigned)s->module >= WmbusModule_Count) {
        buf[0] = 0;
        return 0;
    }
    /* Log to SD is deliberately not stored: it always starts Off, so a
     * forgotten switch can't keep writing every packet to SD on every launch.
     * auto_decrypt has no UI and is not stored either. */
    int w = snprintf(
        buf,
        n,
        "# wM-Buster settings\n"
        "mode=%s\nfilter=%s\ntype=%s\nsort=%s\nmodule=%s\ncolumn=%s\n"
        "sound=%s\nvibration=%s\nled=%s\nhistory=%s\n",
        k_mode[s->mode],
        k_filter[s->filter],
        k_type[s->type],
        k_sort[s->sort],
        k_module[s->module],
        k_column[s->show_brand ? 1 : 0],
        k_onoff[s->sound ? 1 : 0],
        k_onoff[s->vibration ? 1 : 0],
        k_onoff[s->scan_led ? 1 : 0],
        k_onoff[s->history ? 1 : 0]);
    if(w < 0 || (size_t)w >= n) {
        buf[0] = 0;
        return 0;
    }
    return (size_t)w;
}

static char lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

/* Case-insensitive compare of [a, a+len) with NUL-terminated b. */
static bool eq(const char* a, size_t len, const char* b) {
    size_t i = 0;
    for(; i < len; i++) {
        if(b[i] == 0 || lower(a[i]) != lower(b[i])) return false;
    }
    return b[i] == 0;
}

static bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\r';
}

/* Index of [v, v+len) in names[0..count), or -1. */
static int lookup(const char* v, size_t len, const char* const* names, int count) {
    for(int i = 0; i < count; i++)
        if(eq(v, len, names[i])) return i;
    return -1;
}

static void apply(const char* k, size_t klen, const char* v, size_t vlen, WmbusSettings* s) {
    int i;
    if(eq(k, klen, "mode")) {
        if((i = lookup(v, vlen, k_mode, WmbusMode_Count)) >= 0) s->mode = (WmbusMode)i;
    } else if(eq(k, klen, "filter")) {
        if((i = lookup(v, vlen, k_filter, WmbusFilter_Count)) >= 0) s->filter = (WmbusFilter)i;
    } else if(eq(k, klen, "type")) {
        if((i = lookup(v, vlen, k_type, WmbusType_Count)) >= 0) s->type = (WmbusTypeFilter)i;
    } else if(eq(k, klen, "sort")) {
        if((i = lookup(v, vlen, k_sort, WmbusSort_Count)) >= 0) s->sort = (WmbusSort)i;
    } else if(eq(k, klen, "module")) {
        if((i = lookup(v, vlen, k_module, WmbusModule_Count)) >= 0)
            s->module = (WmbusModuleSetting)i;
    } else if(eq(k, klen, "column")) {
        if((i = lookup(v, vlen, k_column, 2)) >= 0) s->show_brand = i == 1;
    } else if(eq(k, klen, "sound")) {
        if((i = lookup(v, vlen, k_onoff, 2)) >= 0) s->sound = i == 1;
    } else if(eq(k, klen, "vibration")) {
        if((i = lookup(v, vlen, k_onoff, 2)) >= 0) s->vibration = i == 1;
    } else if(eq(k, klen, "led")) {
        if((i = lookup(v, vlen, k_onoff, 2)) >= 0) s->scan_led = i == 1;
    } else if(eq(k, klen, "history")) {
        if((i = lookup(v, vlen, k_onoff, 2)) >= 0) s->history = i == 1;
    }
}

void wmbus_settings_parse(const char* text, size_t len, WmbusSettings* s) {
    size_t pos = 0;
    while(text && pos < len) {
        size_t start = pos;
        while(pos < len && text[pos] != '\n' && text[pos] != 0)
            pos++;
        size_t end = pos;
        if(pos < len && text[pos] == 0) len = pos; /* stop at a NUL */
        pos++;

        while(start < end && is_space(text[start]))
            start++;
        while(end > start && is_space(text[end - 1]))
            end--;
        if(start == end || text[start] == '#') continue;

        const char* eqs = memchr(text + start, '=', end - start);
        if(!eqs) continue;
        size_t ks = start, ke = (size_t)(eqs - text);
        size_t vs = ke + 1, ve = end;
        while(ke > ks && is_space(text[ke - 1]))
            ke--;
        while(vs < ve && is_space(text[vs]))
            vs++;
        apply(text + ks, ke - ks, text + vs, ve - vs, s);
    }
    s->freq_hz = wmbus_settings_freq_for_mode(s->mode);
}
