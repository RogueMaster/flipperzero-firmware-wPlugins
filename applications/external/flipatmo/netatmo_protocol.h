/*
 * Netatmo Weather Station module radio protocol (869.0 MHz, 2-FSK).
 *
 * On air:  0xAA preamble | 16-bit sync word | LEN | LEN payload bytes | CRC16
 *
 * The sync word is NOT the same for every station: 0xE712 and 0x8E4B have both
 * been observed.  The stream decoder therefore accepts any sync word that
 * follows a preamble and relies on the CRC to validate the frame.
 *
 * This module contains no hardware dependencies so it can be unit-tested
 * on a PC.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* LEN byte + payload + CRC of the longest frame the decoder accepts. */
#define NETATMO_FRAME_MAX 64
#define NETATMO_LEN_MIN   4
#define NETATMO_LEN_MAX   (NETATMO_FRAME_MAX - 3)

#define NETATMO_LEN_STATUS   0x06
#define NETATMO_LEN_TEMP_HUM 0x19
#define NETATMO_LEN_CO2      0x1e /* temp/hum frame plus raw CO2 signal */
#define NETATMO_LEN_CONST    0x24 /* temp/hum frame plus constants of the module; rare */
#define NETATMO_LEN_CO2_EXT  0x29 /* same, plus a second channel; very rare */
#define NETATMO_LEN_WIND     0x31
#define NETATMO_LEN_RAIN     0x17 /* heating bases have polls of this length */

#define NETATMO_LINKS_MAX  20 /* a heating base has no more */
#define NETATMO_MODULE_MAX 0x20 /* module numbers in a poll are lower */

/* "Signal seen by the peer" value meaning "nothing heard" (0x88). */
#define NETATMO_NO_SIGNAL (-120)

/* Values in a poll: the base heard the module, or not */
#define NETATMO_POLL_HEARD  0xaa
#define NETATMO_POLL_MISSED 0x88

typedef enum {
    NetatmoKindModule = 0, /* module status frame only, type not known yet */
    NetatmoKindOutdoor, /* NAModule1: temperature / humidity */
    NetatmoKindIndoor, /* NAModule4: temperature / humidity / raw CO2 signal */
    NetatmoKindWind, /* NAModule2: ultrasonic anemometer */
    NetatmoKindBase, /* NAMain: polling request from the base station */
    NetatmoKindValve, /* NRV: radiator valve, experimental */
    NetatmoKindThermostat, /* NATherm1, probably; experimental */
    NetatmoKindRain, /* NAModule3: rain gauge; the meaning of its count is not sure */
    NetatmoKindOther, /* valid CRC, undocumented payload */
    NETATMO_KIND_COUNT,
} NetatmoKind;

/* A base polls the modules of one system. */
typedef enum {
    NetatmoSystemUnknown = 0,
    NetatmoSystemWeather,
    NetatmoSystemHeating,
} NetatmoSystem;

/* What is known about a type of device.  A new type needs a line in netatmo_kind_info(), an
 * icon in draw_kind(), and its values in the decoder and on the screens. */
typedef struct {
    const char* name; /* also in the CSV, so it must stay the same */
    char letter; /* before the ID in the list */
    NetatmoSystem system;
    uint8_t cells; /* battery cells */
    bool percent_known; /* otherwise it is not known at which voltage they are empty */
} NetatmoKindInfo;

const NetatmoKindInfo* netatmo_kind_info(NetatmoKind kind);

typedef enum {
    NetatmoFieldTemp = (1 << 0),
    NetatmoFieldHumidity = (1 << 1),
    NetatmoFieldWind = (1 << 2),
    NetatmoFieldBattery = (1 << 3),
    NetatmoFieldFirmware = (1 << 4),
    NetatmoFieldLink = (1 << 5),
    NetatmoFieldCo2 = (1 << 6),
    NetatmoFieldValve = (1 << 7), /* the values in NetatmoValve */
} NetatmoField;

/* Frames with one of these have the main values of a module, unlike its status frames. */
#define NETATMO_FIELDS_READING (NetatmoFieldBattery | NetatmoFieldValve)

/* What a radiator valve sends besides the temperature of its room; a thermostat only target,
 * demand and number.  Worked out from frames received by chance, so nothing of it is
 * confirmed. */
typedef struct {
    int16_t target; /* 0.1 degrees C */
    int16_t at_valve; /* temperature there, 0.1 degrees C */
    uint16_t number; /* from the base, meaning unknown */
    uint8_t state; /* meaning unknown */
    uint8_t demand; /* of heat, % */
    uint8_t open; /* %, only in every third frame */
} NetatmoValve;

#define NETATMO_OPEN_UNKNOWN 255

typedef struct {
    uint8_t module; /* low byte of the module ID */
    /* rtl_433 calls this the module's signal level (signed dB), but on the test
     * station it never changed and was the same for all modules. */
    uint8_t value;
} NetatmoLink;

typedef struct {
    uint32_t id;
    NetatmoKind kind;
    uint16_t sync;
    uint8_t fields;

    float temp_c;
    uint8_t humidity;
    /* Raw infrared signal, NOT ppm: it falls as CO2 rises.  See
     * netatmo_co2_ppm(). */
    uint32_t co2_raw;
    float wind_kmh;
    uint16_t wind_dir_deg; /* direction the wind comes from */
    uint16_t rain_count; /* of a rain gauge: meaning unknown, 0 after a dry time */
    uint16_t battery_mv;
    uint8_t firmware;
    NetatmoValve valve;
    uint32_t clock; /* of a heating module, see netatmo_frame_clock(); 0 = none */
    int8_t link_db; /* probably the base's signal as heard by the module */

    NetatmoLink links[NETATMO_LINKS_MAX];
    uint8_t link_count;
    uint8_t poll_data; /* where a poll has data after the modules in raw, 0 if none */

    uint8_t raw[NETATMO_FRAME_MAX]; /* LEN, payload, CRC */
    uint8_t raw_size;
    bool raw_only; /* from a stream that takes frames as they are, see there */
} NetatmoReading;

/* Local time in the frame of a heating module, in seconds since 2000-01-01, 0 if there is none.
 * Local, as the Flipper does not know its time zone.  Does not check the CRC. */
uint32_t netatmo_frame_clock(const uint8_t* frame, size_t size);
/* How far a clock is ahead, such as "+3s", "-12m" or "+1h" */
void netatmo_offset_format(int32_t seconds, char* out, size_t size);

/*
 * CO2 calibration of one indoor module.  The modules send the raw signal of
 * their infrared sensor, which falls as CO2 rises:
 *     ppm = (known_ppm + OFFSET) * exp(-RATE * (raw - known_raw)) - OFFSET
 * The curve is the same for the modules measured, the level is not, so each
 * module needs one known point.
 */
typedef struct {
    uint32_t id;
    uint32_t raw; /* raw signal at the known point */
    uint16_t ppm; /* CO2 at the known point */
    uint32_t date; /* of the calibration, e.g. 20261224; 0 = unknown */
    uint32_t checked; /* last failed automatic recalibration, 0 = none */
} NetatmoCo2Cal;

/* Two modules fitted together against Netatmo's own values, 500-1560 ppm;
 * later readings up to 1900 ppm agree. */
#define NETATMO_CO2_RATE      451e-7f /* per count */
#define NETATMO_CO2_OFFSET    2000.0f /* ppm */
#define NETATMO_FRESH_AIR_PPM 430 /* global average of winter 2026/27 */
#define NETATMO_CO2_STEP_PPM  20 /* most that a weekly calibration lowers the values */
/* The signal rises by 23500 counts from 5000 ppm, the most a module measures, to 430. */
#define NETATMO_CO2_RISE_MAX  25000

/* Estimated CO2 in ppm, clamped to 300..5000. */
uint16_t netatmo_co2_ppm(const NetatmoCo2Cal* cal, uint32_t raw);

/* True if a signal gives less CO2 than fresh air has, so the calibration is too low.
 * False if the signal is too far off to be real. */
bool netatmo_co2_below_fresh_air(const NetatmoCo2Cal* cal, uint32_t raw);

/* The new calibration signal if two successive signals are below fresh air, otherwise 0.
 * It is the lower one of both, so that a single wrong signal cannot spoil a
 * calibration. */
uint32_t netatmo_co2_new_fresh_air(const NetatmoCo2Cal* cal, uint32_t previous, uint32_t raw);

/* The level to set in a weekly calibration for the lowest level of the last days: nearer to
 * fresh air, but only by one step, as the app may have missed the airings. */
uint16_t netatmo_co2_weekly_ppm(uint16_t lowest_ppm);

/* Received CO2 signals, to compare with a value from the Netatmo app */
typedef struct {
    uint32_t time; /* ms */
    uint32_t raw; /* 0 = none */
} NetatmoCo2Sample;

typedef struct {
    uint32_t raw; /* average */
    uint32_t lowest;
    uint32_t highest;
} NetatmoCo2Match;

/*
 * The Netatmo app shows a value that is up to 10 minutes old, so this takes the
 * average of the samples of that time.  Without any, as frames get lost, the newest
 * one counts if it is up to 20 minutes old.  False if there is none.
 */
bool netatmo_co2_match(
    const NetatmoCo2Sample* samples,
    uint8_t count,
    uint32_t now,
    NetatmoCo2Match* match);

/*
 * Parse calibration text, one module per line: ID (hex), raw signal, ppm and
 * optionally two dates as 2026-12-24: of the calibration and of the last failed
 * try to repeat it.  Anything else after the ppm is ignored, such as the rate
 * that older versions stored.
 * Lines that are not valid are skipped.  Returns the number of entries.
 */
uint8_t netatmo_co2_cal_parse(const char* text, NetatmoCo2Cal* cals, uint8_t max);

/* The calibration of a module, NULL if it has none */
const NetatmoCo2Cal* netatmo_co2_cal_find(const NetatmoCo2Cal* cals, uint8_t count, uint32_t id);

uint16_t netatmo_crc16(const uint8_t* data, size_t size);

float netatmo_fahrenheit(float celsius);

/* Decode one byte-aligned frame that starts at the LEN byte.  Returns false if
 * the CRC is wrong or a value is impossible, e.g. a battery at 49 V. */
bool netatmo_decode_frame(const uint8_t* frame, size_t size, NetatmoReading* out);

/* For a frame from a module known to be an indoor one.  With nearly empty batteries
 * (below 3.5 V) its frames without CO2 look like those of an outdoor module. */
void netatmo_as_indoor(NetatmoReading* reading);

/* What the order of the list depends on, for one device */
typedef struct {
    uint32_t id;
    uint32_t first; /* number in the order of the first frames, unique */
    uint16_t sync; /* the same for a base and its modules */
    uint8_t place; /* among the modules in the polls of the base, from 1; 0 = not known */
    bool base;
    bool active; /* heard lately */
} NetatmoListItem;

/*
 * The order of the list: a base and its modules form a group, and the group heard first
 * is on top.  Groups of which no device was heard lately come last.  In a group, the base
 * comes first, then the modules as in its polls, then the others by ID.
 * order: gets the index of the item for each row.
 */
void netatmo_list_order(const NetatmoListItem* items, uint8_t count, uint8_t* order);

/* How often a base station polls its modules, from the times of the polls heard.  Weather
 * stations: 6.41 s, heating systems: 10.76 s. */
typedef struct {
    uint32_t last; /* ms, 0 = none yet */
    uint32_t sum; /* of the gaps in ms */
    uint32_t cycles; /* in these gaps: more than one if polls were missed */
    uint8_t gaps; /* up to NETATMO_CYCLE_GAPS */
} NetatmoCycle;

#define NETATMO_CYCLE_GAPS 3 /* needed for a result */

void netatmo_cycle_add(NetatmoCycle* cycle, uint32_t time);

/* The average in ms, or 0 if not known yet.  It is a multiple of the real cycle if two polls
 * in a row were never heard. */
uint32_t netatmo_cycle_ms(const NetatmoCycle* cycle);

/* What a base belongs to.  Both kinds send the same polls. */

/* From the type of a module, or from the data that only heating bases put into a poll */
NetatmoSystem netatmo_reading_system(const NetatmoReading* reading);
/* From the cycle of a base, also if only every second to fourth poll was heard */
NetatmoSystem netatmo_cycle_system(uint32_t cycle_ms);

/* Polls with data of a base are saved when the data differs from the last saved one: the first
 * five changes, then at most one per minute for 5 minutes, then one every 5 minutes. */
typedef struct {
    uint8_t count; /* up to NETATMO_POLL_ROWS */
    uint32_t start; /* time of the last one of the first five, in ms */
    uint32_t last;
    uint32_t data; /* netatmo_poll_hash() of the last saved one */
} NetatmoPollRows;

#define NETATMO_POLL_ROWS 5

/* Stands for the data in a poll, 0 if it has none */
uint32_t netatmo_poll_hash(const NetatmoReading* base);

/* True if the last row is 5 minutes old, so that the same data is worth another one. */
bool netatmo_poll_repeat_due(const NetatmoPollRows* rows, uint32_t time);
/* True if a poll with this data is to be saved, which is then taken as done. */
bool netatmo_poll_row_due(NetatmoPollRows* rows, uint32_t data, uint32_t time);
/* A frame that is not decoded: due when it differs from the last row, so that no event is
 * missed, and without a change after 5 minutes.  The signal level in it does not count. */
bool netatmo_raw_row_due(NetatmoPollRows* rows, const NetatmoReading* reading, uint32_t time);

/* The same for the frames of heating modules and rain gauges, but the first five are always saved,
 * and one at least every 5 minutes. */
bool netatmo_heating_row_due(NetatmoPollRows* rows, const NetatmoReading* reading, uint32_t time);

/* A status frame, the heartbeat of a module, only tells that the module exists.  So the first ones
 * are saved, until a full frame comes, which has all of it.  More than one, as the signal level of
 * such a short frame is often far too low.  Later only with an unusual byte 5, as often as a poll. */
#define NETATMO_STATUS_ROWS 3
bool netatmo_status_row_due(
    uint8_t* saved, /* status frames so far */
    NetatmoPollRows* rows,
    const NetatmoReading* reading,
    bool full, /* there was a full frame */
    uint32_t time);

/* Complete a frame of a valve with values that only come in its other frames */
void netatmo_valve_merge(NetatmoReading* reading, const NetatmoReading* previous);

/* What a base says about its modules in several polls, by module number */
typedef struct {
    uint8_t polls; /* counting stops at 255 */
    uint8_t missed[NETATMO_MODULE_MAX];
    uint8_t other[NETATMO_MODULE_MAX]; /* last value of unknown meaning, 0 if none */
    /* The other direction: frames of each module, and how many said "base not heard" */
    uint8_t frames[NETATMO_MODULE_MAX];
    uint8_t unheard[NETATMO_MODULE_MAX];
} NetatmoPollCounts;

void netatmo_poll_count(NetatmoPollCounts* counts, const NetatmoReading* base);
/* Add a frame of a module to the counts of its base */
void netatmo_frame_count(NetatmoPollCounts* counts, const NetatmoReading* module);

/* Whether the base heard one module in the last polls, up to 64 (7 minutes), or the module
 * its base in its last frames */
typedef struct {
    uint64_t missed; /* one bit per poll, the latest is the lowest */
    uint8_t polls;
} NetatmoAnswers;

/* value: what the poll says about the module; only heard and missed count */
void netatmo_answer_add(NetatmoAnswers* answers, uint8_t value);

#define NETATMO_ANSWERS_MIN 10
/* 0 to 100, at least 1 if any was missed; 0 also in the first minute, with too few polls */
uint8_t netatmo_missed_percent(const NetatmoAnswers* answers);

#define NETATMO_CSV_HEADER                                              \
    "time,id,type,temperature_c,humidity_pct,co2_ppm,co2_raw,wind_kmh," \
    "wind_dir_deg,battery_mv,link_db,rssi_dbm,raw,freq_mhz\n"

/*
 * One CSV line for a received frame.  Values the frame does not contain stay
 * empty; "raw" has the raw bytes of an undocumented frame or block, the other values
 * of a heating module with its raw bytes, or the numbers of
 * the modules that a base station polls and its cycle, if known (not 0).  co2_ppm is 0
 * for a module without calibration.  Returns false if the line does not fit.
 */
bool netatmo_csv_row(
    const NetatmoReading* reading,
    const char* time,
    uint16_t co2_ppm,
    uint32_t cycle_ms,
    const NetatmoPollCounts* counts, /* only for a base, or NULL */
    int rssi,
    const char* mhz, /* where it was received */
    char* out,
    size_t size);

/* The day of a CSV file from its name: "2026-12-24.csv" gives 20261224, any other
 * name 0. */
uint32_t netatmo_csv_date(const char* name);

uint8_t netatmo_battery_percent(const NetatmoReading* reading);

/* For icons: 0 (nearly empty) to 4, and 0 (no signal) to 3 */
#define NETATMO_BATTERY_FULL 4
#define NETATMO_LINK_FULL    3
uint8_t netatmo_battery_level(const NetatmoReading* reading);
uint8_t netatmo_link_level(int link_db);

/* --- Bit stream decoder ------------------------------------------------- */

/* Shifted views of preamble + sync also look like frame starts, so one burst
 * can open half a dozen candidates; only the right one passes the CRC. */
#define NETATMO_SLOTS 16

typedef struct {
    bool strong; /* known frame length, must not be evicted */
    uint8_t size; /* expected bytes: LEN + payload + CRC */
    uint8_t count; /* bytes collected */
    uint8_t bits; /* bits in the current byte */
    uint8_t acc;
    uint16_t sync;
    uint8_t data[NETATMO_FRAME_MAX];
} NetatmoSlot;

typedef struct {
    uint64_t history;
    uint16_t learned_sync; /* from the last valid frame, 0 = none yet */
    uint16_t active; /* bit mask of slots in use */
    NetatmoSlot slots[NETATMO_SLOTS];
    /* Frames of these IDs are dropped before they are decoded.  Another thread may
     * change an entry at any time; 0 = unused.  Set after netatmo_stream_reset(). */
    const volatile uint32_t* blocked;
    uint8_t blocked_max;
    /* On a frequency of devices with unknown frames: only the polls of a base are decoded,
     * any other frame with a valid CRC is NetatmoKindOther. */
    bool raw_only;
} NetatmoStream;

/* The base station (00 <station> 90 7E) of a module (01 <station> 91 <number>), or the base
 * itself.  0 for any other ID. */
uint32_t netatmo_home(uint32_t id);
bool netatmo_is_base(uint32_t id);
/* The ID of a module of this base */
uint32_t netatmo_module_id(uint32_t base, uint8_t number);

#define NETATMO_NO_DIGIT 16
uint8_t netatmo_hex_digit(char c);
/* Whether a device passes the choice of the user: 0 = all, the ID of a base station = that
 * base with all its modules, any other ID = only that device. */
bool netatmo_is_chosen(uint32_t only, uint32_t id);

bool netatmo_is_blocked(const volatile uint32_t* blocked, uint8_t max, uint32_t id);
/* Parse a blocklist, one ID of eight hex digits per line; anything after it is
 * ignored, as are other lines.  Unused entries become 0.  Returns the number of IDs. */
uint8_t netatmo_blocklist_parse(const char* text, volatile uint32_t* blocked, uint8_t max);

/* Name that the user gave a device */
#define NETATMO_NAME_SIZE 13 /* with the final zero */
typedef struct {
    uint32_t id; /* 0 = unused */
    char name[NETATMO_NAME_SIZE];
} NetatmoName;

/* Parse names, one device per line: ID of eight hex digits, a space and the name.  Only
 * printable ASCII is kept, as the fonts have nothing else, and a longer name is cut.
 * Unused entries become 0.  Returns the number of names. */
uint8_t netatmo_names_parse(const char* text, NetatmoName* names, uint8_t max);
/* Same rules for a typed name.  Also removes spaces around it, so it can become empty. */
void netatmo_name_copy(const char* text, char* out);

typedef void (*NetatmoFrameCallback)(const NetatmoReading* reading, void* context);

void netatmo_stream_reset(NetatmoStream* stream);
/* After a gap in the data: drops incomplete frames, keeps the learned sync word
 * and the blocklist. */
void netatmo_stream_restart(NetatmoStream* stream);

/* Feed demodulated bytes at any bit alignment (MSB first). */
void netatmo_stream_feed(
    NetatmoStream* stream,
    const uint8_t* data,
    size_t size,
    NetatmoFrameCallback callback,
    void* context);
