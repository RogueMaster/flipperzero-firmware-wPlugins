#include "netatmo_history.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SECONDS_PER_DAY 86400u

uint32_t netatmo_time(int year, int month, int day, int hour, int minute, int second) {
    /* Years are counted from March 1996, so that the leap day comes last.  2000 to
     * 2099 have a leap year every four years. */
    uint32_t y = (uint32_t)(month > 2 ? year - 1996 : year - 1997);
    uint32_t m = (uint32_t)(month > 2 ? month - 3 : month + 9);
    uint32_t days = y * 365 + y / 4 + (153 * m + 2) / 5 + (uint32_t)day - 1;
    days -= 1401; /* 2000-01-01 */
    return days * SECONDS_PER_DAY + (uint32_t)(hour * 3600 + minute * 60 + second);
}

void netatmo_time_format(uint32_t time, char* out, size_t size) {
    uint32_t days = time / SECONDS_PER_DAY;
    uint32_t minutes = time % SECONDS_PER_DAY / 60;
    int year = 2000;
    int month = 1;
    for(;;) {
        uint32_t length = netatmo_time(year + 1, 1, 1, 0, 0, 0) / SECONDS_PER_DAY -
                          netatmo_time(year, 1, 1, 0, 0, 0) / SECONDS_PER_DAY;
        if(days < length || year >= 2099) break;
        days -= length;
        year++;
    }
    while(month < 12) {
        uint32_t length =
            (netatmo_time(year, month + 1, 1, 0, 0, 0) - netatmo_time(year, month, 1, 0, 0, 0)) /
            SECONDS_PER_DAY;
        if(days < length) break;
        days -= length;
        month++;
    }
    snprintf(
        out,
        size,
        "%04d-%02d-%02u %02u:%02u",
        year,
        month,
        (unsigned)(days + 1),
        (unsigned)(minutes / 60),
        (unsigned)(minutes % 60));
}

void netatmo_time_pretty(uint32_t time, bool year, char* out, size_t size) {
    static const char months[12][4] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    char text[24]; /* 2026-12-24 08:15 */
    netatmo_time_format(time, text, sizeof(text));
    uint8_t month = (uint8_t)((text[5] - '0') * 10 + text[6] - '1');
    if(year) {
        snprintf(out, size, "%.2s %s %.4s %s", &text[8], months[month % 12], text, &text[11]);
    } else {
        snprintf(out, size, "%.2s %s %s", &text[8], months[month % 12], &text[11]);
    }
}

bool netatmo_record_time(const char* line, uint32_t* time) {
    static const char pattern[] = "0000-00-00 00:00:00,";
    int part[6] = {0};
    uint8_t index = 0;
    for(uint8_t i = 0; pattern[i]; ++i) {
        if(pattern[i] == '0') {
            if(line[i] < '0' || line[i] > '9') return false;
            part[index] = part[index] * 10 + (line[i] - '0');
        } else {
            if(line[i] != pattern[i]) return false;
            index++;
        }
    }
    if(part[0] < 2000 || part[0] > 2099 || part[1] < 1 || part[1] > 12 || part[2] < 1 ||
       part[2] > 31 || part[3] > 23 || part[4] > 59 || part[5] > 59) {
        return false;
    }
    *time = netatmo_time(part[0], part[1], part[2], part[3], part[4], part[5]);
    return true;
}

/* A number with at most one decimal, in tenths, up to the next comma.  Returns the
 * start of the next field, or NULL if this is not a number.  An empty field is
 * fine and leaves *found alone. */
static const char* parse_tenths(const char* text, int32_t* value, bool* found) {
    if(*text == ',') return text + 1;
    bool negative = *text == '-';
    if(negative) text++;
    int32_t result = 0;
    uint8_t digits = 0;
    while(*text >= '0' && *text <= '9' && digits < 7) {
        result = result * 10 + (*text++ - '0');
        digits++;
    }
    if(!digits) return NULL;
    result *= 10;
    if(*text == '.') {
        text++;
        if(*text < '0' || *text > '9') return NULL;
        result += *text++ - '0';
    }
    if(*text != ',') return NULL;
    *value = negative ? -result : result;
    *found = true;
    return text + 1;
}

/* A value of the "raw" column by its name, such as "target 21.0 ".  Without the space at the
 * end the line was cut off there. */
static bool named_tenths(const char* text, const char* name, int32_t* result) {
    const char* pos = strstr(text, name);
    if(!pos) return false;
    char* end;
    int32_t value = (int32_t)strtoul(pos + strlen(name), &end, 10) * 10;
    if(*end == '.' && end[1] >= '0' && end[1] <= '9') {
        value += end[1] - '0';
        end += 2;
    }
    if(*end != ' ' || end == pos + strlen(name)) return false;
    *result = value;
    return true;
}

static void
    parse_named(NetatmoRecord* record, const char* text, const char* name, uint8_t metric) {
    if(named_tenths(text, name, &record->value[metric])) record->metrics |= 1 << metric;
}

/* The clock in a frame saved as hex */
static uint32_t parse_clock(const char* text) {
    const char* pos = strstr(text, " data ");
    if(!pos) return 0;
    uint8_t frame[NETATMO_FRAME_MAX];
    size_t digits = 0;
    for(pos += 6; digits < sizeof(frame) * 2; ++pos, ++digits) {
        const uint8_t digit = netatmo_hex_digit(*pos);
        if(digit == NETATMO_NO_DIGIT) break;
        frame[digits / 2] = digits % 2 ? frame[digits / 2] | digit : digit << 4;
    }
    return netatmo_frame_clock(frame, digits / 2);
}

/* Each has a bit; the names are those in the CSV files. */
static const char freq_names[][6] = {
    "869.0",
    "869.4",
    "869.8",
    "916.0",
    "916.4",
    "916.8",
    "922.4",
};
#define FREQ_COUNT (sizeof(freq_names) / sizeof(freq_names[0]))

/* All frequencies in a text with one space between them */
static uint8_t parse_freqs(const char* text) {
    uint8_t freqs = 0;
    for(uint8_t i = 0; i < FREQ_COUNT; ++i) {
        if(strncmp(text, freq_names[i], 5)) continue;
        freqs |= 1 << i;
        text += 5;
        if(*text == ' ') text++;
    }
    return freqs;
}

void netatmo_freqs_format(uint8_t freqs, char* out, size_t size) {
    size_t used = 0;
    if(size) out[0] = '\0';
    for(uint8_t i = 0; i < FREQ_COUNT && used < size; ++i) {
        if(!(freqs & 1 << i)) continue;
        used += snprintf(&out[used], size - used, "%s%s", used ? " " : "", freq_names[i]);
    }
}

uint8_t netatmo_record_listened(const char* line, uint32_t* time) {
    static const char start[] = ",Radio,,,,,,,,,,listening at ";
    if(!netatmo_record_time(line, time) || strncmp(line + 20, start, strlen(start))) return 0;
    return parse_freqs(line + 20 + strlen(start));
}

bool netatmo_record_parse(const char* line, NetatmoRecord* record) {
    memset(record, 0, sizeof(*record));
    record->demand = NETATMO_DEMAND_UNKNOWN;
    if(!netatmo_record_time(line, &record->time)) return false;

    const char* pos = line + 20;
    for(uint8_t i = 0; i < 8; ++i) {
        const uint8_t digit = netatmo_hex_digit(*pos++);
        if(digit == NETATMO_NO_DIGIT) return false;
        record->id = record->id << 4 | digit;
    }
    if(*pos++ != ',') return false;

    const char* end = strchr(pos, ',');
    if(!end) return false;
    record->kind = NetatmoKindOther;
    for(uint8_t kind = 0; kind <= NetatmoKindOther; ++kind) {
        const char* name = netatmo_kind_info((NetatmoKind)kind)->name;
        if(strlen(name) == (size_t)(end - pos) && !strncmp(name, pos, end - pos)) {
            record->kind = (NetatmoKind)kind;
        }
    }
    if(record->kind == NetatmoKindModule) return false;
    pos = end + 1;

    /* temperature, humidity, CO2 ppm, CO2 raw, wind */
    static const int8_t order[] = {
        NetatmoMetricTemp, NetatmoMetricHumidity, NetatmoMetricCo2, -1, NetatmoMetricWind};
    for(uint8_t i = 0; i < sizeof(order); ++i) {
        int32_t value = 0;
        bool found = false;
        pos = parse_tenths(pos, &value, &found);
        if(!pos) return false;
        if(!found) continue;
        if(order[i] < 0) {
            record->co2_raw = (uint32_t)(value / 10);
        } else {
            record->value[order[i]] = value;
            record->metrics |= 1 << order[i];
        }
    }

    /* wind direction, battery, link, RSSI */
    for(uint8_t i = 0; i < 4 && pos; ++i) {
        int32_t value = 0;
        bool found = false;
        pos = parse_tenths(pos, &value, &found);
        if(i == 3 && pos && value < 0 && value > -2000) record->rssi = (int16_t)(value / 10);
    }
    const char* freq = pos ? strchr(pos, ',') : NULL; /* after the raw column */
    if(freq) record->freqs = parse_freqs(freq + 1);
    if(pos && (record->kind == NetatmoKindValve || record->kind == NetatmoKindThermostat)) {
        parse_named(record, pos, "target ", NetatmoMetricTarget);
        parse_named(record, pos, "open ", NetatmoMetricOpen);
        int32_t demand;
        if(named_tenths(pos, "demand ", &demand) && demand >= 0 && demand <= 1000) {
            record->demand = (uint8_t)(demand / 10);
        }
        record->clock = parse_clock(pos);
    }
    if(pos && record->kind == NetatmoKindBase) {
        record->links = pos;
        const char* cycle = strstr(pos, "cycle ");
        if(cycle) {
            char* end;
            uint32_t ms = strtoul(cycle + 6, &end, 10) * 1000;
            if(*end == '.') ms += strtoul(end + 1, &end, 10);
            if(*end == 's') record->cycle_ms = ms; /* not if the line is cut off */
        }
    }
    return true;
}

void netatmo_record_calibrate(NetatmoRecord* record, const NetatmoCo2Cal* cals, uint8_t count) {
    if(!record->co2_raw) return;
    const NetatmoCo2Cal* cal = netatmo_co2_cal_find(cals, count, record->id);
    if(!cal) return;
    record->value[NetatmoMetricCo2] = netatmo_co2_ppm(cal, record->co2_raw) * 10;
    record->metrics |= 1 << NetatmoMetricCo2;
}

void netatmo_fresh_air_add(NetatmoFreshAir* search, const NetatmoRecord* record) {
    if(record->id != search->id || !record->co2_raw) return;
    uint32_t both = record->co2_raw < search->previous ? record->co2_raw : search->previous;
    if(both > search->raw) search->raw = both;
    search->previous = record->co2_raw;
}

void netatmo_lines_feed(
    NetatmoLines* lines,
    const char* data,
    size_t size,
    NetatmoLineCallback callback,
    void* context) {
    for(size_t i = 0; i < size; ++i) {
        if(data[i] != '\n') {
            if(lines->length < sizeof(lines->line) - 1) lines->line[lines->length++] = data[i];
            continue;
        }
        lines->line[lines->length] = '\0';
        lines->length = 0;
        callback(lines->line, context);
    }
}

/* Rows are out of order if the clock was changed, so the first time of a value is searched, too. */
static void stats_add(NetatmoStats* stats, int32_t value, uint32_t time) {
    if(!stats->count || value < stats->min || (value == stats->min && time < stats->min_time)) {
        stats->min = value;
        stats->min_time = time;
    }
    if(!stats->count || value > stats->max || (value == stats->max && time < stats->max_time)) {
        stats->max = value;
        stats->max_time = time;
    }
    stats->sum += value;
    stats->count++;
}

static int32_t rounded_average(int64_t sum, uint32_t count) {
    if(!count) return 0;
    int64_t half = count / 2;
    return (int32_t)((sum < 0 ? sum - half : sum + half) / (int64_t)count);
}

int32_t netatmo_tenths_round(int32_t tenths) {
    return (tenths + (tenths < 0 ? -5 : 5)) / 10;
}

int32_t netatmo_tenths_fahrenheit(int32_t celsius) {
    return netatmo_tenths_round(celsius * 18) + 320;
}

int32_t netatmo_stats_average(const NetatmoStats* stats) {
    return rounded_average(stats->sum, stats->count);
}

static bool is_noise(const NetatmoReportModule* module) {
    /* A base station is only saved after a second frame, so it is real.  Noise does not
     * look like a frame of a thermostat or rain gauge, which have few or no values here. */
    if(module->records > 1 || module->kind == NetatmoKindBase ||
       module->kind == NetatmoKindThermostat || module->kind == NetatmoKindRain) {
        return false;
    }
    for(uint8_t i = 0; i < NetatmoMetricCount; ++i) {
        if(module->stats[i].count) return false;
    }
    return true;
}

static void report_remove(NetatmoReport* report, uint8_t pos) {
    report->count--;
    memmove(
        &report->modules[pos],
        &report->modules[pos + 1],
        (report->count - pos) * sizeof(report->modules[0]));
}

/* The same for a base (00 station 90 7E) and its modules (01 station 91 number), -1 for
 * others */
static int station_of(uint32_t id) {
    const uint32_t mask = 0xff00ff00;
    if((id & mask) != 0x00009000 && (id & mask) != 0x01009100) return -1;
    return id >> 16 & 0xff;
}

/* Records of a base and all its modules together */
static uint32_t station_records(const NetatmoReport* report, int station) {
    uint32_t records = 0;
    for(uint8_t i = 0; i < report->count; ++i) {
        if(station_of(report->modules[i].id) == station) records += report->modules[i].records;
    }
    return records;
}

/* Stations with the most records first, each with its base and then its modules by
 * number; others last. */
static bool report_before(const NetatmoReport* report, uint32_t a, uint32_t b) {
    const int station_a = station_of(a);
    const int station_b = station_of(b);
    if(station_a == station_b) return a < b;
    if(station_a < 0 || station_b < 0) return station_b < 0;
    const uint32_t records_a = station_records(report, station_a);
    const uint32_t records_b = station_records(report, station_b);
    return records_a != records_b ? records_a > records_b : station_a < station_b;
}

static void report_sort(NetatmoReport* report) {
    for(uint8_t i = 0; i + 1 < report->count; ++i) {
        uint8_t first = i;
        for(uint8_t j = i + 1; j < report->count; ++j) {
            if(report_before(report, report->modules[j].id, report->modules[first].id)) first = j;
        }
        if(first == i) continue;
        const NetatmoReportModule module = report->modules[i];
        report->modules[i] = report->modules[first];
        report->modules[first] = module;
    }
}

void netatmo_report_finish(NetatmoReport* report) {
    for(uint8_t i = report->count; i > 0; --i) {
        if(is_noise(&report->modules[i - 1])) report_remove(report, i - 1);
    }
    report_sort(report);
}

void netatmo_report_overview(const NetatmoReport* report, NetatmoOverview* overview) {
    memset(overview, 0, sizeof(*overview));
    for(uint8_t i = 0; i < report->count; ++i) {
        const NetatmoReportModule* module = &report->modules[i];
        if(!i || module->first < overview->first) overview->first = module->first;
        if(module->last > overview->last) overview->last = module->last;
        overview->records += module->records;
        if(module->kind == NetatmoKindBase) {
            overview->bases++;
        } else if(module->kind == NetatmoKindOther) {
            overview->unknown++;
        } else {
            overview->modules++;
        }
    }
}

static void share_add(NetatmoShare* share, uint32_t missed, uint32_t total) {
    if(missed > total) return;
    share->missed += missed;
    share->total += total;
}

/* NULL if the device has no entry */
static NetatmoReportModule* report_find(NetatmoReport* report, uint32_t id) {
    for(uint8_t i = 0; i < report->count; ++i) {
        if(report->modules[i].id == id) return &report->modules[i];
    }
    return NULL;
}

/* The entry of a device, a new one without records if it has none.  Noise makes room for it if
 * needed; NULL if there is none.  Entries move, so pointers to others are not valid after this. */
static NetatmoReportModule* report_entry(NetatmoReport* report, uint32_t id) {
    NetatmoReportModule* module = report_find(report, id);
    if(module) return module;
    if(report->count == NETATMO_REPORT_MAX) {
        uint8_t noise = 0;
        while(noise < report->count && !is_noise(&report->modules[noise]))
            noise++;
        if(noise == report->count) return NULL;
        report_remove(report, noise);
    }
    uint8_t pos = 0;
    while(pos < report->count && report->modules[pos].id < id)
        pos++;
    module = &report->modules[pos];
    memmove(module + 1, module, (report->count - pos) * sizeof(*module));
    memset(module, 0, sizeof(*module));
    module->id = id;
    report->count++;
    return module;
}

/* "02 03 04 cycle 6.409s M>B 02:12 of 94 B>M 02:3/80 03:0/85", see netatmo_csv_row().
 * Older rows ("missed 02:12 of 94") only tell the number of polls if something was
 * missed, which would give too high a share. */
typedef void (
    *LinkCallback)(void* context, uint8_t number, bool to_base, uint32_t missed, uint32_t total);

static void read_links(const char* links, LinkCallback callback, void* context) {
    const char* missed = strstr(links, "M>B ");
    const char* of = missed ? strstr(missed, " of ") : NULL;
    if(of) {
        const uint32_t polls = strtoul(of + 4, NULL, 10);
        char* end;
        for(const char* pos = links;; pos = end + 1) {
            const uint32_t number = strtoul(pos, &end, 16);
            if(end != pos + 2 || *end != ' ') break;
            char name[8];
            snprintf(name, sizeof(name), " %02X:", (unsigned)(number & 0xff));
            const char* found = strstr(missed, name);
            const uint32_t count = found && found < of ? strtoul(found + 4, NULL, 10) : 0;
            callback(context, (uint8_t)number, true, count, polls);
        }
    }
    const char* pos = strstr(links, "B>M ");
    if(!pos) return;
    for(pos += 4;;) {
        char* end;
        const uint32_t number = strtoul(pos, &end, 16);
        if(end != pos + 2 || *end != ':') break;
        const uint32_t count = strtoul(end + 1, &end, 10);
        if(*end != '/') break;
        const uint32_t frames = strtoul(end + 1, &end, 10);
        callback(context, (uint8_t)number, false, count, frames);
        if(*end != ' ') break;
        pos = end + 1;
    }
}

typedef struct {
    NetatmoReport* report;
    uint32_t base_id;
} ReportLinks;

static void
    report_add_link(void* context, uint8_t number, bool to_base, uint32_t missed, uint32_t total) {
    const ReportLinks* links = context;
    NetatmoReportModule* base = report_find(links->report, links->base_id);
    share_add(to_base ? &base->to_base : &base->to_module, missed, total);
    /* A base and its modules have the same station byte; the last byte is the module number.
     * The first row of a module can come later, so it gets its entry now, if there is room.
     * Without any row it is removed at the end. */
    const uint32_t id = netatmo_module_id(links->base_id, number);
    NetatmoReportModule* module = report_find(links->report, id);
    if(!module && links->report->count < NETATMO_REPORT_MAX) {
        module = report_entry(links->report, id);
    }
    if(module) share_add(to_base ? &module->to_base : &module->to_module, missed, total);
}

void netatmo_report_add(NetatmoReport* report, const NetatmoRecord* record) {
    NetatmoReportModule* module = report_entry(report, record->id);
    if(!module) {
        report->full = true;
        return;
    }
    /* Rows can be out of order, see above.  An undocumented frame says nothing about the kind of a
     * known module. */
    const bool latest = record->time >= module->last;
    if(!module->records ||
       (record->kind != NetatmoKindOther && (latest || module->kind == NetatmoKindOther))) {
        module->kind = record->kind;
    }
    if(!module->records || record->time < module->first) module->first = record->time;
    if(latest) module->last = record->time;
    if(record->cycle_ms && (!module->cycle_ms || record->cycle_ms < module->cycle_ms)) {
        module->cycle_ms = record->cycle_ms;
    }
    if(record->clock && record->time >= module->clock_time) {
        module->clock_time = record->time;
        module->clock_offset = (int32_t)(record->clock - record->time);
    }
    module->records++;
    module->freqs |= record->freqs;
    report->freqs |= record->freqs;
    if(record->rssi &&
       (!module->strongest || record->rssi > module->strongest ||
        (record->rssi == module->strongest && record->time < module->strongest_time))) {
        module->strongest = record->rssi;
        module->strongest_time = record->time;
    }
    for(uint8_t i = 0; i < NetatmoMetricCount; ++i) {
        if(record->metrics & (1 << i))
            stats_add(&module->stats[i], record->value[i], record->time);
    }
    if(record->links) {
        ReportLinks links = {.report = report, .base_id = record->id};
        read_links(record->links, report_add_link, &links);
    }
}

void netatmo_trend_init(NetatmoTrend* trend, uint32_t id, uint32_t start, uint32_t span) {
    memset(trend, 0, sizeof(*trend));
    trend->id = id;
    trend->start = start;
    trend->span = span;
    if(netatmo_trend_is_base(trend)) {
        memset(trend->heat.columns, NETATMO_DEMAND_UNKNOWN, sizeof(trend->heat.columns));
    }
}

bool netatmo_trend_is_base(const NetatmoTrend* trend) {
    return netatmo_is_base(trend->id);
}

static uint8_t trend_column(const NetatmoTrend* trend, uint32_t time) {
    return (uint8_t)((uint64_t)(time - trend->start) * NETATMO_TREND_COLUMNS / trend->span);
}

/* The demand of all valves from the time done so far up to this one */
static void heat_advance(NetatmoTrend* trend, uint32_t end) {
    NetatmoTrendHeat* heat = &trend->heat;
    if(!heat->time) return;
    if(heat->time < trend->start) heat->time = end < trend->start ? end : trend->start;
    while(heat->time < end) {
        uint32_t next = heat->time + 60;
        if(next > end) next = end;
        const uint8_t column = trend_column(trend, heat->time);
        const uint32_t column_end =
            trend->start +
            (uint32_t)(((uint64_t)(column + 1) * trend->span + NETATMO_TREND_COLUMNS - 1) /
                       NETATMO_TREND_COLUMNS);
        if(next > column_end) next = column_end;
        uint32_t sum = 0;
        uint8_t valves = 0;
        for(uint8_t i = 0; i < NETATMO_MODULE_MAX; ++i) {
            if(!heat->heard[i] || heat->time - heat->heard[i] > 15 * 60) continue;
            sum += heat->demand[i];
            valves++;
        }
        if(valves) {
            heat->sum += (next - heat->time) * sum / valves;
            heat->seconds += next - heat->time;
        }
        heat->time = next;
        if(next < column_end && next < trend->start + trend->span) continue;
        if(heat->seconds) {
            heat->columns[column] = (uint8_t)((heat->sum + heat->seconds / 2) / heat->seconds);
        }
        heat->sum = 0;
        heat->seconds = 0;
    }
}

static void trend_add_heat(NetatmoTrend* trend, const NetatmoRecord* record) {
    NetatmoTrendHeat* heat = &trend->heat;
    const uint8_t number = record->id & 0xff;
    if(record->demand == NETATMO_DEMAND_UNKNOWN || number >= NETATMO_MODULE_MAX) return;
    if(record->id != netatmo_module_id(trend->id, number)) return;
    if(record->time < heat->time || record->time >= trend->start + trend->span) return;
    if(!heat->time) heat->time = record->time;
    heat_advance(trend, record->time);
    heat->demand[number] = record->demand;
    heat->heard[number] = record->time;
}

bool netatmo_trend_heat(const NetatmoTrend* trend, uint8_t* average, uint8_t* last) {
    if(!netatmo_trend_is_base(trend)) return false;
    uint32_t sum = 0;
    uint8_t count = 0;
    for(uint8_t x = 0; x < NETATMO_TREND_COLUMNS; ++x) {
        if(trend->heat.columns[x] == NETATMO_DEMAND_UNKNOWN) continue;
        *last = trend->heat.columns[x];
        sum += *last;
        count++;
    }
    if(count) *average = (uint8_t)((sum + count / 2) / count);
    return count > 0;
}

int32_t netatmo_share_tenths(uint32_t missed, uint32_t total) {
    return total ? rounded_average((int64_t)missed * 1000, total) : 0;
}

/* Joining values more than 15 minutes apart would only be dotted, and a base has a row at
 * least every 10 minutes. */
#define LINK_BEFORE (30 * 60)

static void
    link_column_add(NetatmoTrendLink* link, uint8_t column, uint32_t missed, uint32_t total) {
    missed += link->missed[column];
    total += link->total[column];
    while(total > UINT8_MAX) {
        missed = (missed + 1) / 2;
        total = (total + 1) / 2;
    }
    link->missed[column] = (uint8_t)missed;
    link->total[column] = (uint8_t)total;
}

static void link_column_move(NetatmoTrendLink* link, uint8_t from, uint8_t to) {
    link_column_add(link, to, link->missed[from], link->total[from]);
    link->missed[from] = 0;
    link->total[from] = 0;
}

typedef struct {
    NetatmoTrend* trend;
    uint32_t time;
} TrendLinks;

static void
    trend_add_link(void* context, uint8_t number, bool to_base, uint32_t missed, uint32_t total) {
    (void)to_base;
    const TrendLinks* links = context;
    NetatmoTrend* trend = links->trend;
    if(missed > total || !total) return;
    uint8_t pos = 0;
    while(pos < trend->link_count && trend->links[pos].number < number)
        pos++;
    NetatmoTrendLink* link = &trend->links[pos];
    bool found = pos < trend->link_count && link->number == number;
    if(links->time < trend->start) {
        if(!found || trend->start - links->time > LINK_BEFORE) return;
        share_add(&link->before, missed, total);
        if(links->time > link->before_time) link->before_time = links->time;
        return;
    }
    if(!found) {
        if(trend->link_count == NETATMO_LINKS_MAX) return;
        memmove(link + 1, link, (trend->link_count - pos) * sizeof(*link));
        memset(link, 0, sizeof(*link));
        link->number = number;
        trend->link_count++;
    }
    uint8_t column = trend_column(trend, links->time);
    link_column_add(link, column, missed, total);
    share_add(&link->all, missed, total);
}

void netatmo_trend_join(NetatmoTrend* trend) {
    if(!netatmo_trend_is_base(trend)) return;
    heat_advance(trend, trend->start + trend->span);
    trend->heat.time = UINT32_MAX; /* nothing more */
    uint8_t kept = 0;
    for(uint8_t i = 0; i < trend->link_count; ++i) {
        NetatmoTrendLink* link = &trend->links[i];
        if(link->all.total < NETATMO_TREND_ANSWERS_MIN) continue;
        int16_t last = -1; /* column with enough */
        int16_t open = -1; /* a later one without */
        for(uint8_t x = 0; x < NETATMO_TREND_COLUMNS; ++x) {
            if(!link->total[x]) continue;
            if(open >= 0) link_column_move(link, (uint8_t)open, x);
            open = x;
            if(link->total[x] < NETATMO_TREND_ANSWERS_MIN) continue;
            last = x;
            open = -1;
        }
        /* What is left at the end belongs to the last one. */
        if(open >= 0 && last >= 0) link_column_move(link, (uint8_t)open, (uint8_t)last);
        if(kept != i) trend->links[kept] = *link;
        kept++;
    }
    trend->link_count = kept;
}

int32_t netatmo_trend_link_max(const NetatmoTrendLink* link) {
    int32_t max = 0;
    for(uint8_t x = 0; x < NETATMO_TREND_COLUMNS; ++x) {
        int32_t value = netatmo_share_tenths(link->missed[x], link->total[x]);
        if(value > max) max = value;
    }
    return max;
}

void netatmo_trend_add(NetatmoTrend* trend, const NetatmoRecord* record) {
    const bool base = netatmo_trend_is_base(trend);
    if(base) trend_add_heat(trend, record);
    if(record->id != trend->id) return;
    if(base && record->links) {
        if(record->time >= trend->start && record->time - trend->start >= trend->span) return;
        TrendLinks links = {.trend = trend, .time = record->time};
        read_links(record->links, trend_add_link, &links);
        return;
    }
    if(base) return;
    if(record->time < trend->start) {
        if(trend->start - record->time > trend->span) return;
        for(uint8_t i = 0; i < NetatmoMetricCount; ++i) {
            NetatmoTrendMetric* metric = &trend->metrics[i];
            if(!(record->metrics & (1 << i)) || record->time < metric->before_time) continue;
            metric->before_time = record->time;
            metric->before = record->value[i];
        }
        return;
    }
    uint32_t offset = record->time - trend->start;
    if(offset >= trend->span) return;
    uint8_t column = (uint8_t)((uint64_t)offset * NETATMO_TREND_COLUMNS / trend->span);
    for(uint8_t i = 0; i < NetatmoMetricCount; ++i) {
        if(!(record->metrics & (1 << i))) continue;
        NetatmoTrendMetric* metric = &trend->metrics[i];
        stats_add(&metric->stats, record->value[i], record->time);
        if(record->time >= metric->last_time) {
            metric->last_time = record->time;
            metric->last = record->value[i];
        }
        if(metric->count[column] == UINT16_MAX) continue;
        metric->sum[column] += record->value[i];
        metric->count[column]++;
    }
}

bool netatmo_trend_column(const NetatmoTrendMetric* metric, uint8_t column, int32_t* value) {
    if(!metric->count[column]) return false;
    *value = rounded_average(metric->sum[column], metric->count[column]);
    return true;
}

bool netatmo_trend_target(const NetatmoTrend* trend, uint8_t column, int32_t* value) {
    const NetatmoTrendMetric* target = &trend->metrics[NetatmoMetricTarget];
    for(uint8_t i = column + 1; i > 0; --i) {
        if(netatmo_trend_column(target, i - 1, value)) return true;
    }
    *value = target->before;
    return target->before_time != 0;
}

uint8_t netatmo_trend_max_gap(const NetatmoTrend* trend) {
    uint32_t gap = (15 * 60 * NETATMO_TREND_COLUMNS + trend->span - 1) / trend->span;
    return gap ? gap : 1;
}

bool netatmo_trend_needs_earlier(const NetatmoTrend* trend) {
    for(uint8_t i = 0; i < trend->link_count; ++i) {
        if(!trend->links[i].total[0] && !trend->links[i].before_time) return true;
    }
    if(netatmo_trend_is_base(trend)) return false;
    for(uint8_t i = 0; i < NetatmoMetricCount; ++i) {
        const NetatmoTrendMetric* metric = &trend->metrics[i];
        if(metric->stats.count && !metric->count[0] && !metric->before_time) return true;
    }
    return false;
}

/* Where the line from a value before to the first one, in a later column, meets the edge */
static int32_t edge_value(
    const NetatmoTrend* trend,
    int32_t before,
    uint32_t before_time,
    int32_t first,
    uint8_t column,
    bool* gap) {
    /* Seconds from the value before to the edge, and to the first value */
    int64_t edge = trend->start - before_time;
    int64_t distance = edge + (int64_t)column * trend->span / NETATMO_TREND_COLUMNS;
    *gap = distance * NETATMO_TREND_COLUMNS > (int64_t)netatmo_trend_max_gap(trend) * trend->span;
    return before + (int32_t)((first - before) * edge / distance);
}

bool netatmo_trend_link_edge(
    const NetatmoTrend* trend,
    const NetatmoTrendLink* link,
    int32_t* value,
    bool* gap) {
    if(link->before.total < NETATMO_TREND_ANSWERS_MIN || link->total[0]) return false;
    uint8_t column = 1;
    while(!link->total[column]) {
        if(++column == NETATMO_TREND_COLUMNS) return false;
    }
    *value = edge_value(
        trend,
        netatmo_share_tenths(link->before.missed, link->before.total),
        link->before_time,
        netatmo_share_tenths(link->missed[column], link->total[column]),
        column,
        gap);
    return true;
}

bool netatmo_trend_edge(
    const NetatmoTrend* trend,
    const NetatmoTrendMetric* metric,
    int32_t* value,
    bool* gap) {
    if(!metric->before_time || metric->count[0]) return false;
    uint8_t column = 1;
    int32_t first;
    while(!netatmo_trend_column(metric, column, &first)) {
        if(++column == NETATMO_TREND_COLUMNS) return false;
    }
    *value = edge_value(trend, metric->before, metric->before_time, first, column, gap);
    return true;
}
