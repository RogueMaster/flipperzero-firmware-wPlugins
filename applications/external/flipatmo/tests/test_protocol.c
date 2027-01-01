#include "../netatmo_protocol.h"

#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Example frames documented in rtl_433's netatmo_thw.c. */
static const uint8_t outdoor[] = {0x19, 0x01, 0x5a, 0x91, 0x02, 0x7d, 0xad, 0x57, 0x0d, 0x00,
                                  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x35, 0x00, 0x00,
                                  0x00, 0x00, 0x76, 0x00, 0x01, 0x58, 0x69, 0x3c};
static const uint8_t status[] = {0x06, 0x01, 0x5a, 0x91, 0x02, 0x7d, 0xad, 0xe5, 0x2a};
static const uint8_t wind[] = {0x31, 0x01, 0x5a, 0x91, 0x03, 0x00, 0xbf, 0x16, 0x18, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1b, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x02, 0x29, 0x00, 0xe4, 0xff, 0xd2, 0xff, 0xf0, 0xff,
                               0x11, 0x8e, 0x1f, 0x2a, 0x00, 0x8e, 0x1f, 0x2a, 0x00, 0x67, 0xae,
                               0x29, 0x00, 0xc4, 0xaf, 0x29, 0x00, 0xa1, 0x52};
static const uint8_t base[] = {0x08, 0x00, 0x5a, 0x90, 0x7e, 0x02, 0xb0, 0x03, 0xb1, 0x80, 0x03};

/* Off-air bits as posted in rtl_433 issue 3649 (not byte aligned there). */
static const uint8_t variant1[] =
    {0x47, 0x25, 0x83, 0x00, 0xff, 0x48, 0x81, 0x3e, 0xc4, 0x6b, 0x8a};
static const uint8_t variant2[] =
    {0x47, 0x25, 0x83, 0x00, 0xff, 0x48, 0x81, 0x3e, 0xd7, 0xeb, 0xe3};

typedef struct {
    int count;
    NetatmoReading last;
    NetatmoReading first;
} Sink;

static void on_frame(const NetatmoReading* reading, void* context) {
    Sink* sink = context;
    if(sink->count++ == 0) sink->first = *reading;
    sink->last = *reading;
}

typedef struct {
    uint8_t data[512];
    size_t bits;
} Bits;

static void put(Bits* b, const uint8_t* src, size_t nbits) {
    for(size_t i = 0; i < nbits; ++i, ++b->bits) {
        if((src[i / 8] >> (7 - i % 8)) & 1) b->data[b->bits / 8] |= 0x80 >> (b->bits % 8);
    }
}

static void put_frame(Bits* b, uint16_t sync, const uint8_t* frame, size_t size) {
    static const uint8_t preamble[4] = {0xaa, 0xaa, 0xaa, 0xaa};
    uint8_t s[2] = {(uint8_t)(sync >> 8), (uint8_t)sync};
    put(b, preamble, 32);
    put(b, s, 16);
    put(b, frame, size * 8);
}

static Sink run(const Bits* b, size_t chunk) {
    Sink sink = {0};
    NetatmoStream stream;
    netatmo_stream_reset(&stream);
    size_t total = b->bits / 8 + 1;
    for(size_t pos = 0; pos < total; pos += chunk) {
        size_t n = total - pos < chunk ? total - pos : chunk;
        netatmo_stream_feed(&stream, b->data + pos, n, on_frame, &sink);
    }
    return sink;
}

static uint32_t rng = 0x12345678;
static uint8_t rnd(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return (uint8_t)(rng >> 11);
}

/* Reference values computed as rtl_433 does, over many wind vectors. */
static void test_wind_math(void) {
    uint8_t f[sizeof(wind)];
    for(int a = -700; a <= 700; a += 37) {
        for(int c = -700; c <= 700; c += 41) {
            memcpy(f, wind, sizeof(f));
            memset(&f[25], 0, 8);
            f[25] = (uint8_t)a;
            f[26] = (uint8_t)(a >> 8);
            f[29] = (uint8_t)c;
            f[30] = (uint8_t)(c >> 8);
            uint16_t crc = netatmo_crc16(f, 50);
            f[50] = (uint8_t)(crc >> 8);
            f[51] = (uint8_t)crc;
            NetatmoReading r;
            assert(netatmo_decode_frame(f, sizeof(f), &r));
            double speed = sqrt((double)a * a + (double)c * c) * 0.05;
            int dir = (int)(atan2(c, a) / 3.14159265358979 * 180 + 315) % 360;
            int diff = abs(dir - r.wind_dir_deg);
            assert(fabs(speed - (double)r.wind_kmh) < 0.01);
            assert(diff <= 1 || diff == 359);
        }
    }
}

/* Decode a copy of a frame with one 16-bit value changed and a valid CRC. */
static bool decode_with(const uint8_t* frame, size_t size, size_t at, int value, bool wide) {
    uint8_t f[NETATMO_FRAME_MAX];
    NetatmoReading r;
    memcpy(f, frame, size);
    f[at] = (uint8_t)value;
    if(wide) f[at + 1] = (uint8_t)(value >> 8);
    uint16_t crc = netatmo_crc16(f, size - 2);
    f[size - 2] = (uint8_t)(crc >> 8);
    f[size - 1] = (uint8_t)crc;
    return netatmo_decode_frame(f, size, &r);
}

/* Frames with a valid CRC but impossible values are noise. */
static void test_impossible_values(const uint8_t* co2, size_t co2_size) {
    const size_t n = sizeof(outdoor);
    /* Battery: 2 mV units below 3500, else 1 mV.  49184 was really received. */
    assert(!decode_with(outdoor, n, 7, 49184, true));
    assert(!decode_with(outdoor, n, 7, 0, true));
    assert(!decode_with(outdoor, n, 7, 1249, true) && decode_with(outdoor, n, 7, 1250, true));
    assert(decode_with(outdoor, n, 7, 3499, true) && decode_with(outdoor, n, 7, 3500, true));
    assert(decode_with(outdoor, n, 7, 8000, true) && !decode_with(outdoor, n, 7, 8001, true));
    assert(
        !decode_with(co2, co2_size, 7, 2499, true) && decode_with(co2, co2_size, 7, 2500, true));
    assert(!decode_with(co2, co2_size, 7, 49184, true));
    assert(!decode_with(wind, sizeof(wind), 7, 49184, true));
    /* Temperature -60..90 C, humidity up to 100 %, wind below 400 km/h. */
    assert(decode_with(outdoor, n, 22, -600, true) && !decode_with(outdoor, n, 22, -601, true));
    assert(decode_with(outdoor, n, 22, 900, true) && !decode_with(outdoor, n, 22, 901, true));
    assert(decode_with(outdoor, n, 25, 100, false) && !decode_with(outdoor, n, 25, 101, false));
    assert(!decode_with(wind, sizeof(wind), 25, 20000, true));
    /* Link level, also in status frames; "nothing heard" stays valid. */
    assert(!decode_with(outdoor, n, 6, 28, false));
    assert(!decode_with(status, sizeof(status), 6, 28, false));
    assert(decode_with(status, sizeof(status), 6, NETATMO_NO_SIGNAL, false));
}

static uint8_t battery_percent(NetatmoKind kind, uint16_t mv) {
    return netatmo_battery_percent(&(NetatmoReading){.kind = kind, .battery_mv = mv});
}

static uint8_t battery_level(NetatmoKind kind, uint16_t mv) {
    return netatmo_battery_level(&(NetatmoReading){.kind = kind, .battery_mv = mv});
}

static void test_fahrenheit(void) {
    assert(fabsf(netatmo_fahrenheit(0.0f) - 32.0f) < 0.01f);
    assert(fabsf(netatmo_fahrenheit(-40.0f) + 40.0f) < 0.01f);
    assert(fabsf(netatmo_fahrenheit(90.0f) - 194.0f) < 0.01f);
    char text[8];
    snprintf(text, sizeof(text), "%.1f", (double)netatmo_fahrenheit(-17.8f));
    assert(strcmp(text, "0.0") == 0); /* not "-0.0" */
}

/* Decodes a frame of a base: these payload bytes behind the ID, with a new CRC */
static bool decode_base(const uint8_t* payload, uint8_t size, NetatmoReading* r) {
    uint8_t frame[NETATMO_FRAME_MAX] = {(uint8_t)(size + 4), 0x00, 0x12, 0x90, 0x7e};
    memcpy(frame + 5, payload, size);
    uint16_t crc = netatmo_crc16(frame, size + 5u);
    frame[size + 5] = (uint8_t)(crc >> 8);
    frame[size + 6] = (uint8_t)crc;
    return netatmo_decode_frame(frame, size + 7u, r);
}

/* Heating modules, made up from the structure in docs/protocol.md.  Returns the size. */
static uint8_t heating_frame(uint8_t* frame, const uint8_t* blocks, uint8_t size) {
    static const uint8_t head[] = {0, 0x01, 0x12, 0x91, 0x03, 0x7d, 0xb0, 0xff, 0x00};
    static const uint8_t clock[] = {0x0d, 8, 0x40, 0x5a, 0x2d, 0x6b, 0x24, 0x2d, 0x12, 4};
    memcpy(frame, head, sizeof(head));
    memcpy(frame + 9, blocks, size);
    memcpy(frame + 9 + size, clock, sizeof(clock));
    uint8_t length = (uint8_t)(9 + size + sizeof(clock));
    frame[0] = (uint8_t)(length - 1);
    uint16_t crc = netatmo_crc16(frame, length);
    frame[length] = (uint8_t)(crc >> 8);
    frame[length + 1] = (uint8_t)crc;
    return (uint8_t)(length + 2);
}

static void test_heating(void) {
    uint8_t frame[NETATMO_FRAME_MAX];
    NetatmoReading r, before;
    char row[384];
    /* room 20.56 (own 20.46), target 21.0, at the valve 24.0, demand 100 % */
    uint8_t motor[] = {0x0e, 19,   3,    0,    0,    0,    0, 200,  0,    0xfe, 0x07, 210,
                       0,    240,  0,    100,  0x10, 87,   0, 0x08, 0x08, 0x29, 13,   0,
                       0xe8, 0x03, 0xd0, 0x07, 0x08, 0x07, 1, 0,    0,    0,    0,    0};
    assert(netatmo_decode_frame(frame, heating_frame(frame, motor, sizeof(motor)), &r));
    assert(r.kind == NetatmoKindValve && fabsf(r.temp_c - 20.56f) < 0.001f && r.link_db == -80);
    assert(r.valve.target == 210 && r.valve.at_valve == 240 && r.valve.demand == 100);
    assert(r.valve.open == 20 && r.valve.number == 87 && r.valve.state == 0x10);
    assert(
        !(r.fields & NetatmoFieldBattery) && netatmo_reading_system(&r) == NetatmoSystemHeating);
    before = r;

    /* Its clock: 2026-12-31 23:30:00 UTC is the next year in local time. */
    uint8_t size = heating_frame(frame, motor, sizeof(motor));
    uint8_t* clock = &frame[size - 2 - 8];
    const uint32_t utc = 1798759800u;
    memcpy(
        clock,
        (const uint8_t[]){
            (uint8_t)utc, (uint8_t)(utc >> 8), (uint8_t)(utc >> 16), utc >> 24, 5, 30, 0},
        7);
    assert(netatmo_frame_clock(frame, size) == utc - 946684800u + 3600 + 5);
    clock[6] = 18; /* five hours behind */
    assert(netatmo_frame_clock(frame, size) == utc - 946684800u - 5 * 3600 + 5);
    assert(!netatmo_frame_clock(frame, size - 1u)); /* cut off */
    clock[6] = 24;
    assert(!netatmo_frame_clock(frame, size));
    assert(r.clock);
    static const struct {
        int32_t seconds;
        const char* text;
    } offsets[] = {
        {0, "0s"},
        {3, "+3s"},
        {-9, "-9s"},
        {-130, "-2m"},
        {3602, "+1h"},
        {-3597, "-1h"},
        {19800, "+5h30m"},
        {-864000, "-10d"},
        {INT32_MIN, "-24855d"}};
    for(size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        netatmo_offset_format(offsets[i].seconds, row, sizeof(row));
        assert(!strcmp(row, offsets[i].text));
    }

    /* The battery comes in another frame. */
    uint8_t battery[21 + 8];
    memcpy(battery, motor, 21);
    memcpy(battery + 21, (const uint8_t[]){0x30, 6, 0, 0xb8, 0x0b, 0xd0, 0x07, 77}, 8);
    assert(netatmo_decode_frame(frame, heating_frame(frame, battery, sizeof(battery)), &r));
    assert(r.battery_mv == 3000 && r.valve.open == NETATMO_OPEN_UNKNOWN);
    assert(!netatmo_kind_info(r.kind)->percent_known);
    assert(netatmo_csv_row(&r, "t", 0, 0, NULL, -90, "869.0", row, sizeof(row)));
    assert(strstr(
        row,
        "t,01129103,Valve,20.6,,,,,,3000,-80,-90,target 21.0 valve 24.0 demand 100 "
        "state 10 number 87 data 2F011291037DB0FF000E13"));
    netatmo_valve_merge(&r, &before);
    assert(r.valve.open == 20 && r.battery_mv == 3000);
    assert(
        netatmo_csv_row(&r, "t", 0, 0, NULL, -90, "869.0", row, sizeof(row)) &&
        strstr(row, ",target 21.0 open 20 valve 24.0 "));
    netatmo_valve_merge(&before, &r);
    assert(before.battery_mv == 3000 && (before.fields & NetatmoFieldBattery));

    /* Rows: the first five frames, then changes, at most one per minute */
    NetatmoPollRows rows = {0};
    uint32_t saved = 0;
    for(uint32_t t = 0; t < 60 * 60 * 1000; t += 10758)
        saved += netatmo_heating_row_due(&rows, &r, t);
    assert(saved == 5 + 11); /* one every 5 minutes without a change */
    r.valve.demand = 0;
    assert(netatmo_heating_row_due(&rows, &r, 4000000));
    r.valve.demand = 50;
    assert(!netatmo_heating_row_due(&rows, &r, 4100000));
    assert(netatmo_heating_row_due(&rows, &r, 4300000));
    rows = (NetatmoPollRows){0};
    saved = 0;
    for(uint32_t t = 0; t < 65 * 60 * 1000; t += 10760, ++r.valve.target)
        saved += netatmo_heating_row_due(&rows, &r, t);
    assert(saved == 5 + 4 + 11);

    /* Impossible values, blocks that do not fit, and no clock: not decoded, but kept */
    motor[11] = 0xff; /* target */
    motor[12] = 0x7f;
    assert(netatmo_decode_frame(frame, heating_frame(frame, motor, sizeof(motor)), &r));
    assert(r.kind == NetatmoKindOther && !r.fields);
    battery[22] = 7;
    assert(netatmo_decode_frame(frame, heating_frame(frame, battery, sizeof(battery)), &r));
    assert(r.kind == NetatmoKindOther);
    battery[22] = 200;
    assert(netatmo_decode_frame(frame, heating_frame(frame, battery, sizeof(battery)), &r));
    assert(r.kind == NetatmoKindOther);

    static uint8_t thermostat[] = {0x0e, 16, 0,  130, 0,    18, 130, 0,  21, 0,    20,   0,  0, 0,
                                   0,    22, 81, 0,   0x22, 8,  2,   80, 2,  0x3a, 0x10, 27, 0, 0};
    assert(netatmo_decode_frame(frame, heating_frame(frame, thermostat, sizeof(thermostat)), &r));
    assert(r.kind == NetatmoKindThermostat && r.battery_mv == 4154 && r.valve.number == 81);
    assert(r.valve.target == 130 && r.valve.demand == 0);
    assert((r.fields & NetatmoFieldTemp) && fabsf(r.temp_c - 13.0f) < 0.001f);
    assert(netatmo_csv_row(&r, "t", 0, 0, NULL, -90, "869.0", row, sizeof(row)));
    assert(strstr(
        row, ",Thermostat,13.0,,,,,,4154,-80,-90,target 13.0 demand 0 number 81 data 2E0112"));
    /* Colder than its target, so it asks for heat */
    thermostat[3] = 124;
    thermostat[9] = 100;
    assert(netatmo_decode_frame(frame, heating_frame(frame, thermostat, sizeof(thermostat)), &r));
    assert(r.valve.target == 130 && r.valve.demand == 100 && fabsf(r.temp_c - 12.4f) < 0.001f);
    assert(netatmo_csv_row(&r, "t", 0, 0, NULL, -90, "869.0", row, sizeof(row)));
    assert(
        strstr(row, ",Thermostat,12.4,,,,,,4154,-80,-90,target 13.0 demand 100 number 81 data"));
    thermostat[9] = 101;
    assert(netatmo_decode_frame(frame, heating_frame(frame, thermostat, sizeof(thermostat)), &r));
    assert(r.kind == NetatmoKindOther);
    thermostat[9] = 100;
    assert(netatmo_decode_frame(frame, heating_frame(frame, thermostat, sizeof(thermostat)), &r));
    rows = (NetatmoPollRows){0};
    for(uint32_t i = 0; i < 20; ++i) /* once a minute */
        assert(netatmo_heating_row_due(&rows, &r, 60000 * i) == (i < 5 || i % 5 == 4));

    /* Weather station or heating system */
    assert(netatmo_cycle_system(6409) == NetatmoSystemWeather);
    assert(netatmo_cycle_system(12817) == NetatmoSystemWeather);
    assert(netatmo_cycle_system(10757) == NetatmoSystemHeating);
    assert(netatmo_cycle_system(32280) == NetatmoSystemHeating);
    assert(!netatmo_cycle_system(0) && !netatmo_cycle_system(8000));
}

/* Polls of heating bases: many modules, and data behind the list */
static void test_long_polls(void) {
    NetatmoReading r;
    char row[256];
    static const uint8_t data[] = {0x1b, 0x00, 0x12, 0x90, 0x7e, 0x02, 0xaa, 0x03, 0x88, 0x04,
                                   0xaa, 0x06, 0xaa, 0x25, 0x09, 0x01, 0x03, 0x1b, 0x02, 0x9e,
                                   0x07, 0x09, 0x01, 0x04, 0x1b, 0x02, 0x9e, 0x07, 0x45, 0x0b};
    assert(netatmo_decode_frame(data, sizeof(data), &r));
    assert(r.kind == NetatmoKindBase && r.link_count == 4 && r.links[3].module == 6);
    assert(netatmo_csv_row(&r, "t", 0, 10757, NULL, -90, "869.0", row, sizeof(row)));
    assert(!strcmp(
        row,
        "t,0012907E,Base,,,,,,,,,-90,02 03 04 06 cycle 10.757s data "
        "250901031B029E070901041B029E07,869.0\n"));

    uint8_t payload[NETATMO_LEN_MAX - 4];
    for(uint8_t i = 0; i < NETATMO_LINKS_MAX; ++i) {
        payload[2 * i] = (uint8_t)(i + 2);
        payload[2 * i + 1] = 0xaa;
    }
    assert(decode_base(payload, 18, &r) && r.kind == NetatmoKindBase);
    assert(r.link_count == 9 && !r.poll_data);
    assert(decode_base(payload, 2 * NETATMO_LINKS_MAX, &r) && r.kind == NetatmoKindBase);
    assert(r.link_count == NETATMO_LINKS_MAX && !r.poll_data);
    /* the longest row */
    memset(payload + 2 * NETATMO_LINKS_MAX, 0x25, sizeof(payload) - 2 * NETATMO_LINKS_MAX);
    assert(decode_base(payload, sizeof(payload), &r) && r.kind == NetatmoKindBase);
    assert(netatmo_csv_row(
        &r, "2026-12-28 12:00:00", 0, 10757, NULL, -100, "869.0", row, sizeof(row)));
    assert(!strcmp(row + strlen(row) - 11, "2525,869.0\n"));
    assert(strlen(strstr(row, "data ")) == 12 + 2 * (sizeof(payload) - 2 * NETATMO_LINKS_MAX));

    /* A base that sends other data in each poll, also when the clock starts again at 0 */
    for(uint32_t start = 0; start < 2; ++start) {
        NetatmoPollRows rows = {0};
        uint32_t begin = start ? 0u - 1000 * 1000 : 5, first = 0, minutes = 0, later = 0;
        for(uint32_t t = 0; t < 65 * 60 * 1000; t += 10760) {
            if(!netatmo_poll_row_due(&rows, t + 1, begin + t)) continue;
            assert(!netatmo_poll_row_due(&rows, t + 1, begin + t + 600000)); /* the same */
            if(t <= 4 * 10760) {
                first++;
            } else if(t <= 4 * 10760 + 5 * 60 * 1000) {
                minutes++;
            } else {
                later++;
            }
        }
        assert(first == 5 && minutes == 4 && later == 11);
    }

    /* A change that comes too early is saved later, if it is still there. */
    NetatmoPollRows rows = {0};
    for(uint32_t i = 1; i <= NETATMO_POLL_ROWS; ++i)
        assert(netatmo_poll_row_due(&rows, i, i * 1000));
    assert(!netatmo_poll_row_due(&rows, 9, 20000));
    assert(netatmo_poll_row_due(&rows, 9, 66000));
    assert(!netatmo_poll_row_due(&rows, 9, 900000));

    assert(!netatmo_poll_repeat_due(&rows, 365999) && netatmo_poll_repeat_due(&rows, 366000));

    /* The same data with another list of modules is not a change. */
    uint8_t same[] = {0x02, 0xaa, 0x03, 0x88, 0x25, 0x09, 0x01, 0x02};
    assert(decode_base(same, sizeof(same), &r));
    uint32_t hash = netatmo_poll_hash(&r);
    same[3] = 0xaa;
    assert(decode_base(same, sizeof(same), &r) && hash && netatmo_poll_hash(&r) == hash);
    same[7] = 0x03;
    assert(decode_base(same, sizeof(same), &r) && netatmo_poll_hash(&r) != hash);
    assert(decode_base(same, 4, &r) && !netatmo_poll_hash(&r));

    /* Modules that the base missed, and values of unknown meaning */
    NetatmoPollCounts counts = {0};
    uint8_t values[] = {0x02, 0xaa, 0x03, 0xaa, 0x04, 0xaa};
    for(uint8_t i = 0; i < 94; ++i) {
        values[1] = i < 12 ? 0x88 : 0xaa;
        values[5] = i == 50 ? 0x88 : 0xaa;
        assert(decode_base(values, sizeof(values), &r));
        netatmo_poll_count(&counts, &r);
    }
    assert(netatmo_csv_row(&r, "t", 0, 6409, &counts, -90, "869.0", row, sizeof(row)));
    assert(!strcmp(
        row, "t,0012907E,Base,,,,,,,,,-90,02 03 04 cycle 6.409s M>B 02:12 04:1 of 94,869.0\n"));
    memset(&counts, 0, sizeof(counts));
    values[3] = 0xb1;
    assert(decode_base(values, sizeof(values), &r));
    netatmo_poll_count(&counts, &r);
    assert(netatmo_csv_row(&r, "t", 0, 0, &counts, -90, "869.0", row, sizeof(row)));
    assert(!strcmp(row, "t,0012907E,Base,,,,,,,,,-90,02 03 04 M>B none of 1 value 03:B1,869.0\n"));
    /* and polls that a module missed */
    NetatmoReading status = {.id = 0x01129103, .fields = NetatmoFieldLink, .link_db = -120};
    netatmo_frame_count(&counts, &status);
    status.link_db = -80;
    netatmo_frame_count(&counts, &status);
    status.id = 0x01129102;
    netatmo_frame_count(&counts, &status);
    assert(netatmo_csv_row(&r, "t", 0, 0, &counts, -90, "869.0", row, sizeof(row)));
    assert(strstr(row, ",02 03 04 M>B none of 1 B>M 02:0/1 03:1/2 value 03:B1,869.0\n"));
    /* the most there can be: all modules missed and with other values, and data */
    char longest_row[800];
    memset(&counts, 0, sizeof(counts));
    assert(decode_base(payload, sizeof(payload), &r));
    for(uint32_t i = 0; i < 300; ++i) {
        for(uint8_t j = 0; j < r.link_count; ++j)
            r.links[j].value = i == 200 ? 0xb0 : 0x88;
        netatmo_poll_count(&counts, &r);
    }
    status.link_db = -120;
    for(uint32_t i = 0; i < 300 * r.link_count; ++i) {
        status.id = r.links[i % r.link_count].module;
        netatmo_frame_count(&counts, &status);
    }
    assert(counts.polls == 255 && counts.missed[2] == 254);
    assert(netatmo_csv_row(
        &r,
        "2026-12-28 12:00:00",
        0,
        4294967295u,
        &counts,
        -100,
        "869.0",
        longest_row,
        sizeof(longest_row)));
    assert(strstr(longest_row, " 15:254 of 255 B>M 02:255/255 "));
    assert(strlen(strstr(longest_row, "data ")) == 12 + 34); /* not cut off */
    assert(strstr(longest_row, " value 02:B0 ") - longest_row < 511); /* read by the history */

    /* Missed answers of a module in the last 64 polls */
    NetatmoAnswers answers = {0};
    for(uint8_t i = 0; i < 9; ++i)
        netatmo_answer_add(&answers, NETATMO_POLL_MISSED);
    assert(netatmo_missed_percent(&answers) == 0); /* too few */
    netatmo_answer_add(&answers, 0xb0); /* unknown: does not count */
    assert(answers.polls == 9);
    netatmo_answer_add(&answers, NETATMO_POLL_HEARD);
    assert(netatmo_missed_percent(&answers) == 90);
    for(uint8_t i = 0; i < 54; ++i)
        netatmo_answer_add(&answers, NETATMO_POLL_HEARD);
    assert(answers.polls == 64 && netatmo_missed_percent(&answers) == 14);
    for(uint8_t i = 0; i < 8; ++i)
        netatmo_answer_add(&answers, NETATMO_POLL_HEARD);
    assert(netatmo_missed_percent(&answers) == 2);
    netatmo_answer_add(&answers, NETATMO_POLL_HEARD);
    assert(netatmo_missed_percent(&answers) == 0);
    for(uint8_t i = 0; i < 64; ++i)
        netatmo_answer_add(&answers, NETATMO_POLL_MISSED);
    assert(netatmo_missed_percent(&answers) == 100);

    /* something else: a low number that cannot be a module, or no module at all */
    static const uint8_t odd[] = {0x02, 0xaa, 0x03};
    assert(decode_base(odd, sizeof(odd), &r) && r.kind == NetatmoKindOther && !r.link_count);
    static const uint8_t none[] = {0x25, 0x09, 0x01};
    assert(decode_base(none, sizeof(none), &r) && r.kind == NetatmoKindOther);
}

/* A frame read one bit late: twice the length, and by chance a right CRC over what follows. */
static void test_shifted_copy(void) {
    uint8_t status[9] = {0x06, 0x01, 0x12, 0x91, 0x02, 0x7d, 0xac};
    uint16_t crc = netatmo_crc16(status, 7);
    status[7] = (uint8_t)(crc >> 8);
    status[8] = (uint8_t)crc;
    uint8_t copy[15] = {0};
    for(uint8_t i = 0; i < 9; ++i)
        copy[i] = (uint8_t)(status[i] << 1 | (i < 8 ? status[i + 1] >> 7 : 0));
    crc = netatmo_crc16(copy, 13);
    copy[13] = (uint8_t)(crc >> 8);
    copy[14] = (uint8_t)crc;
    NetatmoReading r;
    assert(netatmo_decode_frame(copy, sizeof(copy), &r) && r.id == 0x02252204);

    Bits b = {0};
    put_frame(&b, 0x8e4b, status, 0);
    put(&b, status, 1);
    put(&b, copy, sizeof(copy) * 8);
    put_frame(&b, 0x8e4b, base, sizeof(base));
    Sink sink = run(&b, 1);
    assert(sink.count == 2 && sink.first.id == 0x01129102 && sink.last.id == 0x005a907e);

    /* nor does it appear when the device itself is blocked */
    uint32_t blocked[1] = {0x01129102};
    NetatmoStream stream;
    netatmo_stream_reset(&stream);
    stream.blocked = blocked;
    stream.blocked_max = 1;
    memset(&sink, 0, sizeof(sink));
    netatmo_stream_feed(&stream, b.data, b.bits / 8 + 1, on_frame, &sink);
    assert(sink.count == 1 && sink.last.id == 0x005a907e);
}

/* Frequencies of devices with unknown frames: nothing is decoded or dropped but polls. */
static void test_raw_band(void) {
    uint8_t odd[sizeof(outdoor)];
    memcpy(odd, outdoor, sizeof(odd));
    odd[7] = 0; /* impossible voltage */
    odd[8] = 0;
    uint16_t crc = netatmo_crc16(odd, sizeof(odd) - 2);
    odd[sizeof(odd) - 2] = (uint8_t)(crc >> 8);
    odd[sizeof(odd) - 1] = (uint8_t)crc;

    Bits b = {0};
    put_frame(&b, 0x1234, odd, sizeof(odd));
    assert(run(&b, 1).count == 0);
    put_frame(&b, 0x1234, base, sizeof(base));
    Sink sink = {0};
    NetatmoStream stream;
    netatmo_stream_reset(&stream);
    stream.raw_only = true;
    netatmo_stream_feed(&stream, b.data, b.bits / 8 + 1, on_frame, &sink);
    assert(sink.count == 2 && sink.first.kind == NetatmoKindOther && !sink.first.fields);
    assert(sink.first.id == 0x015a9102 && sink.last.kind == NetatmoKindBase);
    char row[800];
    assert(netatmo_csv_row(&sink.first, "t", 0, 0, NULL, -90, "869.0", row, sizeof(row)));
    assert(strstr(row, ",Unknown,,,,,,,,,-90,sync 1234 data 19015A91027DAD0000"));
    assert(netatmo_csv_row(&sink.last, "t", 0, 0, NULL, -90, "869.4", row, sizeof(row)));
    assert(strstr(row, ",02 03,869.4\n"));

    /* A row for each change, but not for another signal level, and one after 5 minutes */
    NetatmoPollRows rows = {0};
    NetatmoReading r = sink.first;
    assert(netatmo_raw_row_due(&rows, &r, 1000) && !netatmo_raw_row_due(&rows, &r, 7000));
    r.raw[6]++;
    assert(!netatmo_raw_row_due(&rows, &r, 13000));
    r.raw[9]++;
    assert(netatmo_raw_row_due(&rows, &r, 14000));
    r.raw[9]--;
    assert(netatmo_raw_row_due(&rows, &r, 15000) && !netatmo_raw_row_due(&rows, &r, 314000));
    assert(netatmo_raw_row_due(&rows, &r, 315000));
}

int main(void) {
    NetatmoReading r;

    test_shifted_copy();
    test_raw_band();

    test_fahrenheit();

    assert(netatmo_decode_frame(outdoor, sizeof(outdoor), &r));
    assert(r.kind == NetatmoKindOutdoor && r.id == 0x015a9102);
    assert(fabsf(r.temp_c - 11.8f) < 0.01f && r.humidity == 88);
    assert(r.battery_mv == 3415 && r.link_db == -83 && r.firmware == 53);

    /* Negative temperature: -5.3 C = 0xFFCB. */
    uint8_t cold[sizeof(outdoor)];
    memcpy(cold, outdoor, sizeof(cold));
    cold[22] = 0xcb;
    cold[23] = 0xff;
    uint16_t crc = netatmo_crc16(cold, 26);
    cold[26] = (uint8_t)(crc >> 8);
    cold[27] = (uint8_t)crc;
    assert(netatmo_decode_frame(cold, sizeof(cold), &r));
    assert(fabsf(r.temp_c + 5.3f) < 0.01f);

    /* Indoor module received by the app (ID altered, CRC recomputed): same
     * layout, four battery cells instead of two.  Values confirmed by the owner. */
    uint8_t indoor[28] = {0x19, 0x01, 0x12, 0x34, 0x03, 0x7d, 0xb7, 0xa2, 0x15};
    indoor[17] = 0x35;
    indoor[22] = 0xce;
    indoor[24] = 0x01;
    indoor[25] = 0x38;
    crc = netatmo_crc16(indoor, 26);
    indoor[26] = (uint8_t)(crc >> 8);
    indoor[27] = (uint8_t)crc;
    assert(netatmo_decode_frame(indoor, sizeof(indoor), &r));
    assert(r.kind == NetatmoKindIndoor && r.battery_mv == 5538);
    assert(fabsf(r.temp_c - 20.6f) < 0.01f && r.humidity == 56);

    /* Rare indoor frame with CO2, received by the app (ID altered). */
    uint8_t co2[33] = {0x1e, 0x01, 0x12, 0x34, 0x04, 0x7d, 0xba, 0xdf, 0x13};
    co2[17] = 0x35;
    co2[22] = 0xbe;
    co2[24] = 0x01;
    co2[25] = 0x35;
    co2[26] = 0x0e;
    co2[27] = 0x41;
    co2[28] = 0x3b;
    co2[29] = 0x02;
    crc = netatmo_crc16(co2, 31);
    co2[31] = (uint8_t)(crc >> 8);
    co2[32] = (uint8_t)crc;
    assert(netatmo_decode_frame(co2, sizeof(co2), &r));
    assert(r.kind == NetatmoKindIndoor && (r.fields & NetatmoFieldCo2) && r.co2_raw == 146241);
    assert(fabsf(r.temp_c - 19.0f) < 0.01f && r.humidity == 53 && r.battery_mv == 5087);

    test_impossible_values(co2, sizeof(co2));

    /* Same with block 0x11 instead of the CO2 signal; made-up values there. */
    uint8_t constants[39] = {0x24};
    memcpy(&constants[1], &co2[1], 25);
    constants[26] = 0x11;
    for(uint8_t i = 27; i < 37; ++i)
        constants[i] = i;
    crc = netatmo_crc16(constants, 37);
    constants[37] = (uint8_t)(crc >> 8);
    constants[38] = (uint8_t)crc;
    assert(netatmo_decode_frame(constants, sizeof(constants), &r));
    assert(r.kind == NetatmoKindIndoor && !(r.fields & NetatmoFieldCo2));
    assert(fabsf(r.temp_c - 19.0f) < 0.01f && r.humidity == 53 && r.battery_mv == 5087);
    char line[256];
    assert(netatmo_csv_row(&r, "t", 0, 0, NULL, -90, "869.0", line, sizeof(line)));
    assert(!strcmp(
        line, "t,01123404,Indoor,19.0,53,,,,,5087,-70,-90,111B1C1D1E1F2021222324,869.0\n"));
    /* Another block there: not a known frame. */
    constants[26] = 0x12;
    crc = netatmo_crc16(constants, 37);
    constants[37] = (uint8_t)(crc >> 8);
    constants[38] = (uint8_t)crc;
    assert(netatmo_decode_frame(constants, sizeof(constants), &r));
    assert(r.kind == NetatmoKindOther && !r.fields);

    /* Raw CO2 signal against what the Netatmo app showed for that moment.
     * The last 10 were received after the formula had been fitted. */
    static const struct {
        int module;
        uint32_t raw;
        int ppm;
    } co2_ref[] = {
        {0, 155660, 715},  {0, 156162, 679},  {0, 156190, 700},  {0, 156424, 658},
        {0, 157739, 515},  {0, 157821, 515},  {0, 153550, 1040}, {0, 153791, 1022},
        {0, 154106, 1001}, {1, 145736, 828},  {1, 146241, 785},  {1, 146546, 746},
        {1, 146705, 724},  {1, 148557, 519},  {1, 148715, 502},  {1, 148477, 506},
        {1, 148476, 507},  {1, 147903, 541},  {1, 147902, 561},  {1, 147998, 571},
        {1, 147663, 589},  {0, 152130, 1249}, {0, 151969, 1257}, {0, 152209, 1260},
        {0, 151969, 1265}, {0, 149755, 1527}, {0, 150389, 1556}, {0, 150309, 1537},
        {1, 145429, 874},  {1, 144488, 977},  {1, 144073, 1038}, {1, 144005, 1063},
        {0, 149522, 1577}, {0, 149123, 1748}, {0, 149108, 1752}, {0, 149363, 1740},
        {0, 149520, 1717}, {1, 139445, 1724}, {1, 139365, 1778}, {1, 139046, 1820},
        {1, 138726, 1872}, {1, 138647, 1889},
    };
    NetatmoCo2Cal cals[2] = {{0, 154000, 977, 0, 0}, {1, 147000, 675, 0, 0}};
    /* Like a fresh air calibration: only the lowest reading of each module. */
    NetatmoCo2Cal fresh[2] = {{0, 157821, 515, 0, 0}, {1, 148715, 502, 0, 0}};
    for(size_t i = 0; i < sizeof(co2_ref) / sizeof(co2_ref[0]); ++i) {
        int module = co2_ref[i].module;
        assert(abs((int)netatmo_co2_ppm(&cals[module], co2_ref[i].raw) - co2_ref[i].ppm) <= 80);
        assert(abs((int)netatmo_co2_ppm(&fresh[module], co2_ref[i].raw) - co2_ref[i].ppm) <= 95);
    }
    for(int delta = -9000; delta <= 25000; delta += 500) {
        double exact = 2977.0 * exp(delta * 451e-7) - 2000.0;
        double got = netatmo_co2_ppm(&cals[0], (uint32_t)(154000 - delta));
        assert(exact < 300 || exact > 5000 || fabs(got - exact) <= 1.0);
    }
    assert(netatmo_co2_ppm(&cals[0], 0) == 5000);
    assert(netatmo_co2_ppm(&cals[0], 0xffffffff) == 300);

    /* Rain gauge: a published frame, with its bit errors undone.  Any other content of this
     * length is unknown. */
    uint8_t rain[] = {0x17, 0x01, 0x84, 0x91, 0x03, 0x7d, 0xb9, 0x09, 0x09,
                      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0e,
                      0x00, 0x00, 0x00, 0x04, 0x22, 0x01, 0xb4, 0x47};
    assert(netatmo_decode_frame(rain, sizeof(rain), &r) && r.kind == NetatmoKindRain);
    assert(r.rain_count == 290 && r.battery_mv == 2313 && r.firmware == 14 && r.link_db == -71);
    assert(!netatmo_kind_info(r.kind)->percent_known);
    assert(netatmo_reading_system(&r) == NetatmoSystemWeather);
    assert(netatmo_csv_row(&r, "t", 0, 0, NULL, -97, "869.0", line, sizeof(line)));
    assert(!strcmp(
        line,
        "t,01849103,Rain gauge,,,,,,,2313,-71,-97,"
        "count 290 data 17018491037DB9090900000000000000000E000000042201B447,869.0\n"));
    NetatmoPollRows rain_rows = {0};
    int rain_saved = 0;
    for(uint32_t s = 0; s < 3600; s += 13)
        rain_saved += netatmo_heating_row_due(&rain_rows, &r, 1000 + s * 1000);
    assert(rain_saved >= 16 && rain_saved <= 17); /* five, then one in 5 minutes */
    static const uint8_t rain_fixed[] = {5, 9, 18, 21};
    for(size_t i = 0; i < sizeof(rain_fixed); ++i) {
        rain[rain_fixed[i]] ^= 0x10;
        crc = netatmo_crc16(rain, 24);
        rain[24] = (uint8_t)(crc >> 8);
        rain[25] = (uint8_t)crc;
        assert(netatmo_decode_frame(rain, sizeof(rain), &r));
        assert(r.kind == NetatmoKindOther && !r.fields);
        rain[rain_fixed[i]] ^= 0x10;
    }

    /* Below fresh air: only until that signal is the new calibration. */
    NetatmoCo2Cal low = {0, 157000, NETATMO_FRESH_AIR_PPM, 0, 0};
    assert(!netatmo_co2_below_fresh_air(&low, 157000));
    assert(!netatmo_co2_below_fresh_air(&low, 156000));
    assert(netatmo_co2_below_fresh_air(&low, 157100));
    assert(netatmo_co2_below_fresh_air(&low, 157000 + 23500)); /* was set at 5000 ppm */
    assert(!netatmo_co2_below_fresh_air(&low, 0));
    assert(!netatmo_co2_below_fresh_air(&low, 0xffffffff));
    for(uint32_t raw = 100000; raw < 200000; raw += 7) {
        low.raw = raw;
        assert(!netatmo_co2_below_fresh_air(&low, raw));
    }

    /* A new calibration takes two signals in a row; the lower one counts. */
    low.raw = 157000;
    assert(netatmo_co2_new_fresh_air(&low, 157100, 157300) == 157100);
    assert(netatmo_co2_new_fresh_air(&low, 157300, 157100) == 157100);
    assert(netatmo_co2_new_fresh_air(&low, 0, 157300) == 0);
    assert(netatmo_co2_new_fresh_air(&low, 156000, 164500) == 0);
    assert(netatmo_co2_new_fresh_air(&low, 164500, 156000) == 0);
    /* Weekly calibration: one step at most, and never below fresh air */
    assert(netatmo_co2_weekly_ppm(500) == 480 && netatmo_co2_weekly_ppm(451) == 431);
    assert(netatmo_co2_weekly_ppm(450) == 430 && netatmo_co2_weekly_ppm(440) == 430);
    assert(netatmo_co2_weekly_ppm(400) == 430 && netatmo_co2_weekly_ppm(300) == 430);
    NetatmoCo2Cal two[] = {{1, 5, 420, 0, 0}, {2, 6, 420, 0, 0}};
    assert(netatmo_co2_cal_find(two, 2, 2) == &two[1]);
    assert(!netatmo_co2_cal_find(two, 1, 2) && !netatmo_co2_cal_find(two, 0, 1));

    /* Calibration file: bad or short lines must not swallow the next one. */
    NetatmoCo2Cal parsed[3];
    const char* text = "01123403 155716 736 1706\r\n\n# note\n01123404 147083\n"
                       "01123405 1 99999\n01123406 5 420";
    assert(netatmo_co2_cal_parse(text, parsed, 3) == 2);
    assert(parsed[0].id == 0x01123403 && parsed[0].raw == 155716 && parsed[0].ppm == 736);
    assert(parsed[1].id == 0x01123406 && parsed[1].ppm == 420);
    assert(parsed[0].date == 0 && parsed[1].date == 0); /* 1706 is an old rate */
    assert(netatmo_co2_cal_parse(text, parsed, 1) == 1);
    text = "01123403 155716 736 2026-12-24\n01123404 1 420 2026-13-24\n01123405 1 420 2026-12";
    assert(netatmo_co2_cal_parse(text, parsed, 3) == 3);
    assert(parsed[0].date == 20261224 && parsed[1].date == 0 && parsed[2].date == 0);
    assert(parsed[0].checked == 0);
    text = "01123403 4294967295 5000 2026-12-16 2026-12-24\r\n01123404 1 420 2026-12-16 x\n"
           "01123405 1 420 x 2026-12-24";
    assert(netatmo_co2_cal_parse(text, parsed, 3) == 3);
    assert(parsed[0].date == 20261216 && parsed[0].checked == 20261224);
    assert(parsed[1].date == 20261216 && parsed[1].checked == 0);
    assert(parsed[2].date == 0 && parsed[2].checked == 0);
    assert(netatmo_co2_cal_parse("", parsed, 3) == 0);

    /* CSV lines: always 13 columns, empty where the frame has no value. */
    char row[256];
    assert(netatmo_decode_frame(co2, sizeof(co2), &r));
    assert(
        netatmo_csv_row(&r, "2026-12-23 17:45:02", 785, 0, NULL, -84, "869.0", row, sizeof(row)));
    assert(!strcmp(
        row, "2026-12-23 17:45:02,01123404,Indoor,19.0,53,785,146241,,,5087,-70,-84,,869.0\n"));
    assert(netatmo_csv_date("2026-12-24.csv") == 20261224);

    /* CO2 samples to compare with an entered value; the clock may wrap around */
    {
        const uint32_t minute = 60000;
        uint32_t now = 3 * minute;
        NetatmoCo2Sample samples[4] = {
            {now - 2 * minute, 150000},
            {now - 7 * minute, 150301},
            {now - 12 * minute, 170000},
            {0, 0}};
        NetatmoCo2Match match;
        assert(netatmo_co2_match(samples, 4, now, &match) && match.raw == 150151);
        assert(match.lowest == 150000 && match.highest == 150301);
        now += 10 * minute; /* only older ones: the newest */
        assert(netatmo_co2_match(samples, 4, now, &match) && match.raw == 150000);
        assert(match.lowest == 150000 && match.highest == 150000);
        now += 9 * minute;
        assert(!netatmo_co2_match(samples, 4, now, &match));
        assert(!netatmo_co2_match(samples + 3, 1, 5, &match));
    }
    const char* other[] = {
        "",
        "co2.txt",
        "2026-12-24.csv.bak",
        "2026-12-24.txt",
        "a2026-12-24.csv",
        "2026-13-24.csv",
        "2026-12-00.csv",
        "2026-1-024.csv",
        " 026-12-24.csv",
        "1999-12-24.csv",
        "2026_12_24.csv",
        "2026-12-24"};
    for(size_t i = 0; i < sizeof(other) / sizeof(other[0]); ++i)
        assert(netatmo_csv_date(other[i]) == 0);
    assert(netatmo_decode_frame(cold, sizeof(cold), &r));
    assert(netatmo_csv_row(&r, "t", 0, 0, NULL, -90, "869.0", row, sizeof(row)));
    assert(!strcmp(row, "t,015A9102,Outdoor,-5.3,88,,,,,3415,-83,-90,,869.0\n"));
    assert(netatmo_decode_frame(wind, sizeof(wind), &r));
    assert(netatmo_csv_row(&r, "t", 0, 0, NULL, -90, "869.0", row, sizeof(row)));
    static const char wind_row[] =
        "t,015A9103,Wind,,,,,3.2,236,6166,-65,-90,data 31015A910300BF1618";
    assert(!strncmp(row, wind_row, strlen(wind_row)));
    assert(strlen(row) == strlen(wind_row) - 18 + 2 * sizeof(wind) + 7);
    assert(!netatmo_csv_row(&r, "t", 0, 0, NULL, -90, "869.0", row, 20));
    assert(netatmo_decode_frame(base, sizeof(base), &r));
    assert(netatmo_csv_row(&r, "t", 0, 0, NULL, -61, "869.0", row, sizeof(row)));
    assert(!strcmp(row, "t,005A907E,Base,,,,,,,,,-61,02 03,869.0\n"));
    assert(netatmo_csv_row(&r, "t", 0, 6409, NULL, -61, "869.0", row, sizeof(row)));
    assert(!strcmp(row, "t,005A907E,Base,,,,,,,,,-61,02 03 cycle 6.409s,869.0\n"));
    test_long_polls();
    test_heating();

    /* Cycle: known after three gaps, also with missed polls and a wrong start */
    NetatmoCycle cycle = {0};
    static const uint32_t polls[] = {0, 2, 3, 3, 4, 7, 8, 60};
    for(size_t i = 0; i < sizeof(polls) / sizeof(polls[0]); ++i) {
        netatmo_cycle_add(&cycle, 5000 + (uint32_t)(polls[i] * 6408.665) + i % 2);
        /* The gap of two cycles does not count: only 2-3, 3-4 and 4-7 make three. */
        assert((netatmo_cycle_ms(&cycle) != 0) == (i >= 5));
    }
    assert(netatmo_cycle_ms(&cycle) == 6409);
    netatmo_cycle_add(&cycle, 5000000); /* after a long time */
    assert(netatmo_cycle_ms(&cycle) == 6409);
    for(uint32_t i = 1; i <= 4; ++i)
        netatmo_cycle_add(&cycle, 5000000 + i * 10760); /* another rhythm */
    assert(netatmo_cycle_ms(&cycle) == 10760);
    cycle = (NetatmoCycle){0};
    for(uint32_t i = 0; i < 4; ++i)
        netatmo_cycle_add(&cycle, UINT32_MAX - 10000 + i * 6409); /* the clock wraps */
    assert(netatmo_cycle_ms(&cycle) == 6409);
    uint8_t longest[NETATMO_FRAME_MAX] = {NETATMO_LEN_MAX, 0x01};
    crc = netatmo_crc16(longest, NETATMO_LEN_MAX + 1);
    longest[NETATMO_LEN_MAX + 1] = (uint8_t)(crc >> 8);
    longest[NETATMO_LEN_MAX + 2] = (uint8_t)crc;
    assert(netatmo_decode_frame(longest, sizeof(longest), &r) && r.kind == NetatmoKindOther);
    assert(
        netatmo_csv_row(&r, "2026-12-23 17:45:02", 0, 0, NULL, -100, "869.0", row, sizeof(row)));
    assert(strstr(row, ",,,,,,,,,-100,3D01") && strlen(row) > 150);

    /* A zero bit lost in either long run is put back. */
    for(size_t lost = 75; lost < 170; lost += 5) {
        bool in_run = lost < 138 || lost > 144;
        Bits slip = {0};
        put_frame(&slip, 0xe9c8, status, sizeof(status));
        static const uint8_t lead[6] = {0xaa, 0xaa, 0xaa, 0xaa, 0xe9, 0xc8};
        put(&slip, lead, 48);
        for(size_t bit = 0; bit < sizeof(co2) * 8; ++bit) {
            if(bit == lost) continue;
            uint8_t value = (uint8_t)(co2[bit / 8] << (bit % 8));
            put(&slip, &value, 1);
        }
        static const uint8_t after[2] = {0x9b, 0x53};
        put(&slip, after, 16);
        Sink repaired = run(&slip, 38);
        if(in_run) assert(repaired.count == 2 && repaired.last.co2_raw == 146241);
    }

    /* The same after the radio was restarted in the middle of a frame */
    {
        NetatmoStream restarted;
        netatmo_stream_reset(&restarted);
        restarted.learned_sync = 0xe9c8;
        restarted.active = 5;
        restarted.history = 0xaaaa;
        netatmo_stream_restart(&restarted);
        assert(restarted.learned_sync == 0xe9c8 && !restarted.active && !restarted.history);
    }

    /* An indoor module with nearly empty batteries */
    r = (NetatmoReading){.kind = NetatmoKindOutdoor, .battery_mv = 3400};
    netatmo_as_indoor(&r);
    assert(r.kind == NetatmoKindIndoor && r.battery_mv == 3400);
    netatmo_as_indoor(&r);
    assert(r.kind == NetatmoKindIndoor && r.battery_mv == 3400);

    assert(netatmo_decode_frame(status, sizeof(status), &r));
    assert(r.kind == NetatmoKindModule && r.id == 0x015a9102 && r.link_db == -83);
    char heartbeat[200];
    assert(netatmo_csv_row(&r, "t", 0, 0, NULL, -90, "869.0", heartbeat, sizeof(heartbeat)));
    assert(!strncmp(heartbeat, "t,015A9102,Module,,,,,,,,-83,-90,data 06015A91027DAD", 51));
    /* Saved three times at most, and not at all after a full frame, unless byte 5 is unusual */
    uint8_t saved = 0;
    NetatmoPollRows status_rows = {0};
    for(uint32_t i = 0; i < 100; ++i)
        assert(netatmo_status_row_due(&saved, &status_rows, &r, false, i * 6409) == (i < 3));
    saved = 1;
    assert(!netatmo_status_row_due(&saved, &status_rows, &r, true, 0) && saved == 1);
    NetatmoReading unusual = r;
    unusual.raw[5] = 0;
    assert(netatmo_status_row_due(&saved, &status_rows, &unusual, true, 1000));
    assert(!netatmo_status_row_due(&saved, &status_rows, &unusual, true, 7000));
    assert(!netatmo_status_row_due(&saved, &status_rows, &r, true, 14000));

    /* rtl_433 reports 3.167 km/h from 236 degrees for this frame. */
    assert(netatmo_decode_frame(wind, sizeof(wind), &r));
    assert(r.kind == NetatmoKindWind && r.battery_mv == 6166 && r.firmware == 27);
    assert(fabsf(r.wind_kmh - 3.167f) < 0.001f && r.wind_dir_deg == 236);
    test_wind_math();

    assert(netatmo_decode_frame(base, sizeof(base), &r));
    assert(r.kind == NetatmoKindBase && r.link_count == 2);
    assert(r.links[0].module == 2 && r.links[0].value == 0xb0);
    assert(r.links[1].module == 3 && r.links[1].value == 0xb1);

    /* Any single bit error must be rejected; so must truncated frames. */
    for(size_t bit = 0; bit < sizeof(outdoor) * 8; ++bit) {
        uint8_t broken[NETATMO_FRAME_MAX] = {0};
        memcpy(broken, outdoor, sizeof(outdoor));
        broken[bit / 8] ^= 0x80 >> (bit % 8);
        assert(!netatmo_decode_frame(broken, sizeof(broken), &r));
    }
    assert(!netatmo_decode_frame(outdoor, sizeof(outdoor) - 1, &r));

    /* Every bit alignment, several read sizes, known and unknown sync words,
     * and two frames following each other closely (request, then reply). */
    static const uint16_t syncs[] = {0xe712, 0x8e4b, 0xd391};
    static const uint8_t gap[3] = {0x3c, 0x91, 0x5e};
    for(size_t offset = 0; offset < 8; ++offset) {
        for(size_t s = 0; s < 3; ++s) {
            for(size_t chunk = 1; chunk <= 63; chunk += 31) {
                Bits b = {0};
                put(&b, gap, 8 + offset);
                put_frame(&b, syncs[s], base, sizeof(base));
                put(&b, gap, 11);
                put_frame(&b, syncs[s], wind, sizeof(wind));
                Sink sink = run(&b, chunk);
                assert(sink.count == 2);
                assert(sink.first.kind == NetatmoKindBase && sink.first.sync == syncs[s]);
                assert(sink.last.kind == NetatmoKindWind && sink.last.wind_dir_deg == 236);
            }
        }
    }

    /* Real received bits of the 0x8E4B station. */
    const uint8_t* variants[] = {variant1, variant2};
    const int8_t links[] = {-120, -81};
    for(int i = 0; i < 2; ++i) {
        static const uint8_t preamble[4] = {0xaa, 0xaa, 0xaa, 0xaa};
        Bits b = {0};
        put(&b, preamble, 31);
        put(&b, variants[i], 88);
        Sink sink = run(&b, 16);
        assert(sink.count == 1);
        assert(sink.last.id == 0x01fe9102 && sink.last.sync == 0x8e4b);
        assert(sink.last.kind == NetatmoKindModule && sink.last.link_db == links[i]);
    }

    /* Request of a base with three modules, received by the app itself
     * (sync word 0xE9C8; IDs altered, CRC recomputed). */
    static const uint8_t base3[] = {
        0x0a, 0x00, 0x12, 0x34, 0x7e, 0x02, 0xaa, 0x03, 0xaa, 0x04, 0xaa, 0x00, 0x00};
    uint8_t request[sizeof(base3)];
    memcpy(request, base3, sizeof(request));
    crc = netatmo_crc16(request, 11);
    request[11] = (uint8_t)(crc >> 8);
    request[12] = (uint8_t)crc;
    Bits air = {0};
    put_frame(&air, 0xe9c8, request, sizeof(request));
    Sink heard = run(&air, 38);
    assert(heard.count == 1 && heard.last.kind == NetatmoKindBase);
    assert(heard.last.link_count == 3 && heard.last.links[2].module == 4);
    assert(heard.last.links[2].value == 0xaa);

    /* Undocumented length without a clean preamble: only accepted once the
     * station's sync word has been learned from a normal frame. */
    uint8_t odd[24] = {21, 0x01, 0x12, 0x34, 0x03};
    crc = netatmo_crc16(odd, 22);
    odd[22] = (uint8_t)(crc >> 8);
    odd[23] = (uint8_t)crc;
    static const uint8_t odd_sync[2] = {0xe9, 0xc8};
    for(int learned = 0; learned < 2; ++learned) {
        Bits mix = {0};
        if(learned) put_frame(&mix, 0xe9c8, request, sizeof(request));
        put(&mix, gap, 24);
        put(&mix, odd_sync, 16);
        put(&mix, odd, sizeof(odd) * 8);
        heard = run(&mix, 38);
        assert(heard.count == learned * 2);
        assert(!learned || heard.last.kind == NetatmoKindOther);
    }

    /* Two stations with different sync words taking turns. */
    Bits both = {0};
    for(int turn = 0; turn < 3; ++turn) {
        put_frame(&both, 0xe9c8, request, sizeof(request));
        put(&both, gap, 13);
        put_frame(&both, 0xd391, outdoor, sizeof(outdoor));
        put(&both, gap, 18);
    }
    heard = run(&both, 38);
    assert(heard.count == 6);
    assert(heard.first.id == 0x0012347e && heard.first.sync == 0xe9c8);
    assert(heard.last.id == 0x015a9102 && heard.last.sync == 0xd391);

    /* List grouped by station, whatever order the devices are stored in. */
    {
        static const NetatmoListItem station[8] = {
            {.id = 1, .sync = 0x5678, .first = 5, .base = true},
            {.id = 0x01000009, .sync = 0x5678, .first = 7, .place = 1},
            {.id = 0x01000002, .sync = 0x5678, .first = 2, .place = 2, .active = true},
            {.id = 0x01000001, .sync = 0x5678, .first = 6},
            {.id = 0x01000003, .sync = 0x5678, .first = 3},
            {.id = 9, .sync = 0xd391, .first = 4, .base = true, .active = true},
            {.id = 0x01000005, .sync = 0xd391, .first = 8},
            {.id = 0x01000004, .sync = 0x1234, .first = 1},
        };
        for(int round = 0; round < 2000; ++round) {
            NetatmoListItem items[8];
            memcpy(items, station, sizeof(items));
            bool silent = round % 2; /* the first station */
            items[2].active = !silent;
            for(int i = 7; i > 0; --i) {
                int k = rnd() % (i + 1);
                NetatmoListItem swap = items[i];
                items[i] = items[k];
                items[k] = swap;
            }
            uint8_t order[8];
            netatmo_list_order(items, 8, order);
            static const uint8_t rows[2][8] = {{0, 1, 2, 3, 4, 5, 6, 7}, {5, 6, 7, 0, 1, 2, 3, 4}};
            for(int i = 0; i < 8; ++i)
                assert(items[order[i]].id == station[rows[silent][i]].id);
        }
    }

    /* Names: bad lines are skipped, the first name of a device counts. */
    {
        NetatmoName names[3];
        assert(
            netatmo_names_parse(
                "015A9102  Garden \r\n015A9102 Other\n015A910 short\n015A9103\n00000000 zero\n"
                "015A9104x bad\n015a9105 Living room 12\n015A9106 L\xc5\xbe\tb",
                names,
                3) == 3);
        assert(names[0].id == 0x015A9102 && !strcmp(names[0].name, "Garden"));
        assert(names[1].id == 0x015A9105 && !strcmp(names[1].name, "Living room"));
        assert(names[2].id == 0x015A9106 && !strcmp(names[2].name, "Lb"));
        assert(netatmo_names_parse("", names, 3) == 0 && !names[0].id);
        assert(netatmo_names_parse("015A9102 a\n015A9103 b\n", names, 1) == 1);
        char name[NETATMO_NAME_SIZE];
        netatmo_name_copy("   ", name);
        assert(!name[0]);
        netatmo_name_copy("123456789012345", name);
        assert(!strcmp(name, "123456789012"));
    }

    /* Only one home or one device */
    assert(netatmo_home(0x015A9102) == 0x005A907E && netatmo_home(0x005A907E) == 0x005A907E);
    assert(!netatmo_home(0x025A9102) && !netatmo_home(0x015A9002) && !netatmo_home(0));
    assert(netatmo_is_chosen(0, 0x015A9102) && netatmo_is_chosen(0, 0x12345678));
    assert(netatmo_is_chosen(0x005A907E, 0x005A907E) && netatmo_is_chosen(0x005A907E, 0x015A9102));
    assert(
        !netatmo_is_chosen(0x005A907E, 0x015B9102) && !netatmo_is_chosen(0x005A907E, 0x12345678));
    assert(
        netatmo_is_chosen(0x015A9102, 0x015A9102) && !netatmo_is_chosen(0x015A9102, 0x015A9103));
    assert(!netatmo_is_chosen(0x015A9102, 0x005A907E));

    /* Blocked devices */
    {
        volatile uint32_t blocked[4];
        assert(
            netatmo_blocklist_parse(
                "015A9102\r\n# note\n015a9103 garden\n015A91\n015A91044\n00000000\n015A9102\n005A907E",
                blocked,
                4) == 3);
        assert(blocked[0] == 0x015A9102 && blocked[1] == 0x015A9103);
        assert(blocked[2] == 0x005A907E && blocked[3] == 0);
        assert(!netatmo_is_blocked(blocked, 4, 0) && !netatmo_is_blocked(blocked, 4, 1));
        assert(netatmo_blocklist_parse("015A9102\n015A9103\n", blocked, 1) == 1);
        assert(netatmo_blocklist_parse("", blocked, 4) == 0 && blocked[0] == 0);

        Bits b = {0};
        put_frame(&b, 0x1234, base, sizeof(base));
        put_frame(&b, 0x1234, wind, sizeof(wind));
        for(int round = 0; round < 3; ++round) {
            /* none, the base station, the wind gauge */
            blocked[2] = round == 1 ? 0x005A907E : round == 2 ? 0x015A9103 : 0;
            NetatmoStream s;
            netatmo_stream_reset(&s);
            s.blocked = blocked;
            s.blocked_max = 4;
            netatmo_stream_restart(&s);
            Sink sink = {0};
            netatmo_stream_feed(&s, b.data, b.bits / 8 + 1, on_frame, &sink);
            assert(sink.count == (round ? 1 : 2));
            assert(sink.last.kind == (round == 2 ? NetatmoKindBase : NetatmoKindWind));
        }
    }

    /* 10 minutes of noise at 100 kbit/s. */
    Sink ghosts = {0};
    NetatmoStream stream;
    netatmo_stream_reset(&stream);
    for(int i = 0; i < 7500000 / 64; ++i) {
        uint8_t noise[64];
        for(size_t k = 0; k < sizeof(noise); ++k)
            noise[k] = rnd();
        netatmo_stream_feed(&stream, noise, sizeof(noise), on_frame, &ghosts);
    }
    printf("ghost frames in 10 min of noise: %d\n", ghosts.count);
    assert(ghosts.count <= 1);

    /* Battery: the first three as shown by another Netatmo app */
    /* the outdoor module has two cells */
    assert(battery_percent(NetatmoKindOutdoor, 2655) == 62);
    assert(battery_percent(NetatmoKindOutdoor, 2100) == 0);
    assert(battery_percent(NetatmoKindOutdoor, 3000) == 100);
    assert(battery_level(NetatmoKindOutdoor, 2655) == 3);
    assert(battery_percent(NetatmoKindIndoor, 5522) == 73);
    assert(battery_percent(NetatmoKindIndoor, 5082) == 49);
    assert(battery_percent(NetatmoKindIndoor, 3900) == 0);
    assert(battery_percent(NetatmoKindIndoor, 4200) == 0);
    assert(battery_percent(NetatmoKindIndoor, 6000) == 100);
    assert(battery_percent(NetatmoKindIndoor, 6830) == 100);

    /* Levels for the icons */
    assert(battery_level(NetatmoKindIndoor, 4500) == 0);
    assert(battery_level(NetatmoKindIndoor, 4920) == 2);
    assert(battery_level(NetatmoKindIndoor, 5600) == 3);
    assert(battery_level(NetatmoKindIndoor, 5640) == 4);
    assert(battery_level(NetatmoKindIndoor, 6500) == 4);
    assert(netatmo_link_level(NETATMO_NO_SIGNAL) == 0);
    assert(netatmo_link_level(-90) == 1);
    assert(netatmo_link_level(-89) == 2);
    assert(netatmo_link_level(-76) == 2);
    assert(netatmo_link_level(-75) == 3);

    printf("All protocol tests passed.\n");
    return 0;
}
