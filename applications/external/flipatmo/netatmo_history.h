/*
 * Reads back the CSV files written by the app: statistics for each module and
 * the recent course of its values.  No Flipper dependencies, see tests/.
 */
#pragma once

#include "netatmo_protocol.h"

/* Values are kept in tenths, so that long sums stay exact.  To add one, such as
 * rain, extend netatmo_record_parse() and metric_infos[] in the app. */
typedef enum {
    NetatmoMetricTemp, /* degrees C */
    NetatmoMetricCo2, /* ppm */
    NetatmoMetricHumidity, /* % */
    NetatmoMetricWind, /* km/h */
    NetatmoMetricTarget, /* of a valve or thermostat, degrees C */
    NetatmoMetricOpen, /* how far a valve is open, % */
    NetatmoMetricCount,
} NetatmoMetric;

#define NETATMO_DEMAND_UNKNOWN 255

typedef struct {
    uint32_t time; /* seconds since 2000-01-01 on the Flipper's clock */
    uint32_t id;
    NetatmoKind kind;
    uint8_t metrics; /* bit mask of the values present */
    int32_t value[NetatmoMetricCount];
    uint32_t co2_raw; /* 0 = none */
    int16_t rssi; /* dBm at the Flipper, 0 = unknown */
    uint8_t freqs; /* where it was received, see netatmo_freqs_format(); 0 = unknown */
    uint8_t demand; /* for heat, %, or NETATMO_DEMAND_UNKNOWN */
    uint32_t clock; /* time in the frame of a heating module, 0 = none */
    uint32_t cycle_ms; /* base station: time between its polls, 0 = unknown */
    const char* links; /* base station: "raw" column of the parsed line, or NULL */
} NetatmoRecord;

uint32_t netatmo_time(int year, int month, int day, int hour, int minute, int second);
/* "2026-12-24 08:15" */
void netatmo_time_format(uint32_t time, char* out, size_t size);
/* "24 Dec 08:15", or "24 Dec 2026 08:15" with the year */
void netatmo_time_pretty(uint32_t time, bool year, char* out, size_t size);

/* "2026-12-24 08:15:30,...": only the time.  False if the line starts otherwise. */
bool netatmo_record_time(const char* line, uint32_t* time);
/* Parse one line; of the "raw" column only some values and the clock of a heating module and, for a base
 * station, the cycle and links are used; links points into the line.  False for the header,
 * incomplete and damaged lines, and for heartbeats, which have no values. */
bool netatmo_record_parse(const char* line, NetatmoRecord* record);
/* The frequencies in a row about the settings, 0 for any other line.  Also gives its time. */
uint8_t netatmo_record_listened(const char* line, uint32_t* time);
/* A bit mask of frequencies as text: "869.0 869.4" */
void netatmo_freqs_format(uint8_t freqs, char* out, size_t size);
/* Work out CO2 with the current calibration, so that values from before and after
 * a new calibration can be compared.  Without one, the saved ppm stays. */
void netatmo_record_calibrate(NetatmoRecord* record, const NetatmoCo2Cal* cals, uint8_t count);

/* Finds the lowest CO2 level of a module, i.e. the highest raw signal, that two
 * readings in a row reached.  A single extreme value is ignored that way, while
 * airing a room gives several low ones.  Start with only the ID set, and add the
 * records in order of time. */
typedef struct {
    uint32_t id;
    uint32_t previous;
    uint32_t raw; /* result, 0 = none */
} NetatmoFreshAir;
void netatmo_fresh_air_add(NetatmoFreshAir* search, const NetatmoRecord* record);

/* Splits a file that is read in pieces into lines. */
typedef struct {
    char line[512]; /* longer lines are cut; the longest are those of bases */
    uint16_t length;
} NetatmoLines;
typedef void (*NetatmoLineCallback)(const char* line, void* context);
void netatmo_lines_feed(
    NetatmoLines* lines,
    const char* data,
    size_t size,
    NetatmoLineCallback callback,
    void* context);

/* --- Statistics --- */

typedef struct {
    int32_t min;
    int32_t max;
    uint32_t min_time; /* when it was reached first */
    uint32_t max_time;
    int64_t sum;
    uint32_t count;
} NetatmoStats;

int32_t netatmo_tenths_fahrenheit(int32_t celsius); /* both in tenths */
int32_t netatmo_tenths_round(int32_t tenths); /* to a whole number */
int32_t netatmo_stats_average(const NetatmoStats* stats); /* 0 without values */

#define NETATMO_REPORT_MAX 48 /* each takes about 0.3 KB */

/* What was not heard, out of how many */
typedef struct {
    uint32_t missed;
    uint32_t total;
} NetatmoShare;

typedef struct {
    uint32_t id;
    NetatmoKind kind;
    uint32_t first;
    uint32_t last;
    uint32_t records;
    int16_t strongest; /* dBm, 0 = unknown */
    uint8_t freqs; /* where it was heard; not known from files of older versions */
    uint32_t strongest_time;
    uint32_t cycle_ms; /* the shortest, as others can be a multiple of it; 0 = unknown */
    uint32_t clock_time; /* latest record with a clock, 0 = none */
    int32_t clock_offset; /* how far that clock was ahead of the Flipper, seconds */
    /* Between a module and its base, or of all modules of a base */
    NetatmoShare to_base; /* answers that the base did not hear */
    NetatmoShare to_module; /* frames in which the module had not heard the base */
    NetatmoStats stats[NetatmoMetricCount];
} NetatmoReportModule;

typedef struct {
    NetatmoReportModule modules[NETATMO_REPORT_MAX]; /* by ID, in the end by station */
    uint8_t count;
    bool full; /* there were more modules */
    uint8_t freqs; /* listened to */
} NetatmoReport;

/* About all devices of a finished report together */
typedef struct {
    uint32_t first;
    uint32_t last;
    uint32_t records;
    uint8_t modules;
    uint8_t bases;
    uint8_t unknown;
} NetatmoOverview;

void netatmo_report_add(NetatmoReport* report, const NetatmoRecord* record);
/* Call at the end.  Removes modules with a single record that has no values:
 * these are mostly noise that passed the checksum by chance.  Puts each base before its
 * modules, the station with the most records first.  Nothing can be added after that. */
void netatmo_report_finish(NetatmoReport* report);
void netatmo_report_overview(const NetatmoReport* report, NetatmoOverview* overview);

/* --- Trend --- */

#define NETATMO_TREND_COLUMNS 90

typedef struct {
    NetatmoStats stats;
    int32_t last;
    uint32_t last_time;
    int32_t before; /* latest value from the period of the same length before */
    uint32_t before_time; /* 0 = none */
    int32_t sum[NETATMO_TREND_COLUMNS];
    uint16_t count[NETATMO_TREND_COLUMNS];
} NetatmoTrendMetric;

/* What a module of a base station missed, both directions together: polls that it did not
 * hear, and its answers that the base did not hear */
typedef struct {
    uint8_t number; /* last byte of its ID */
    NetatmoShare all;
    NetatmoShare before; /* the last half hour before the period */
    uint32_t before_time;
    /* Small, as the app has little memory left; both are halved if they do not fit. */
    uint8_t missed[NETATMO_TREND_COLUMNS];
    uint8_t total[NETATMO_TREND_COLUMNS];
} NetatmoTrendLink;

/* Average demand for heat of all modules of a heating base.  A module keeps its last value until its next
 * row, for up to 15 minutes.  Worked out on the way, in order of time. */
typedef struct {
    uint8_t columns[NETATMO_TREND_COLUMNS]; /* %, or NETATMO_DEMAND_UNKNOWN */
    uint8_t demand[NETATMO_MODULE_MAX]; /* of each valve */
    uint32_t heard[NETATMO_MODULE_MAX]; /* when, 0 = never */
    uint32_t time; /* done up to here, 0 = nothing yet */
    uint32_t sum; /* of the current column */
    uint32_t seconds;
} NetatmoTrendHeat;

typedef struct {
    uint32_t id;
    uint32_t start; /* covers start <= time < start + span */
    uint32_t span; /* seconds */
    uint8_t link_count; /* only a base station has links, and then no metrics */
    union {
        NetatmoTrendMetric metrics[NetatmoMetricCount];
        struct {
            NetatmoTrendLink links[NETATMO_LINKS_MAX]; /* by number */
            NetatmoTrendHeat heat;
        };
    };
} NetatmoTrend;

void netatmo_trend_init(NetatmoTrend* trend, uint32_t id, uint32_t start, uint32_t span);
void netatmo_trend_add(NetatmoTrend* trend, const NetatmoRecord* record);
/* A share of only a few answers says little, e.g. 1 of 1 missed: columns with less than this
 * are joined with the next ones. */
#define NETATMO_TREND_ANSWERS_MIN 50
/* For a base station.  Call after the records of the period.  Only the last 15 minutes before
 * it can be added first, for the demand at its start; earlier ones after this.  Removes
 * modules with too little data. */
void netatmo_trend_join(NetatmoTrend* trend);
bool netatmo_trend_is_base(const NetatmoTrend* trend);
/* Average demand for heat over the period and the last known value, in %.  False if no valve
 * was heard, or not for a base. */
bool netatmo_trend_heat(const NetatmoTrend* trend, uint8_t* average, uint8_t* last);
/* In tenths of a percent, 0 if the total is */
int32_t netatmo_share_tenths(uint32_t missed, uint32_t total);
/* The highest share in a column */
int32_t netatmo_trend_link_max(const NetatmoTrendLink* link);
/* As netatmo_trend_edge(), for a module of a base station */
bool netatmo_trend_link_edge(
    const NetatmoTrend* trend,
    const NetatmoTrendLink* link,
    int32_t* value,
    bool* gap);
/* Average of one column.  False if it is empty. */
bool netatmo_trend_column(const NetatmoTrendMetric* metric, uint8_t column, int32_t* value);
/* The target of a valve in a column.  It stays until the next saved change, so other than
 * for measured values there is nothing in between.  False before the first one. */
bool netatmo_trend_target(const NetatmoTrend* trend, uint8_t column, int32_t* value);
/* How many columns apart two values may be to belong together: 15 minutes, since
 * CO2 comes every 5 minutes or so and a frame can get lost. */
uint8_t netatmo_trend_max_gap(const NetatmoTrend* trend);
/* True if a graph does not start at the left edge and no value from before is known. */
bool netatmo_trend_needs_earlier(const NetatmoTrend* trend);
/* The value at the left edge, on the line from the value before to the first one.
 * gap: these two are too far apart to belong together.  False if there is none, or
 * if it is not needed. */
bool netatmo_trend_edge(
    const NetatmoTrend* trend,
    const NetatmoTrendMetric* metric,
    int32_t* value,
    bool* gap);
