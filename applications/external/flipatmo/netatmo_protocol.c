#include "netatmo_protocol.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SYNC_A 0xE712 /* rtl_433 PR 3396 */
#define SYNC_B 0x8E4B /* rtl_433 issue 3649, recovered from the posted frames */

/* CRC-16, poly 0x8005, init 0xFFFF, MSB first (same as the CC11xx CRC). */
uint16_t netatmo_crc16(const uint8_t* data, size_t size) {
    uint16_t crc = 0xffff;
    for(size_t i = 0; i < size; ++i) {
        crc ^= (uint16_t)(data[i] << 8);
        for(int bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x8005) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static int16_t le16(const uint8_t* p) {
    return (int16_t)(uint16_t)(p[0] | (p[1] << 8));
}

/* sqrtf()/atan2f()/expf() are not exported to Flipper apps. */
static float sqrt_approx(float value) {
    if(value <= 0.0f) return 0.0f;
    float x = value > 1.0f ? value : 1.0f;
    for(int i = 0; i < 24; ++i) {
        float next = 0.5f * (x + value / x);
        if(next >= x) break;
        x = next;
    }
    return x;
}

/* e^x for |x| <= 10 (limited to that range), accurate to about 0.01%. */
static float exp_approx(float x) {
    if(x > 10.0f) x = 10.0f;
    if(x < -10.0f) x = -10.0f;
    float t = x / 64.0f;
    float y = 1.0f + t * (1.0f + t * (0.5f + t * (1.0f / 6.0f + t / 24.0f)));
    for(int i = 0; i < 6; ++i)
        y *= y;
    return y;
}

/* Angle in degrees, -180..180, accurate to about 0.001 degree. */
static float atan2_deg(float y, float x) {
    float ax = x < 0.0f ? -x : x;
    float ay = y < 0.0f ? -y : y;
    if(ax == 0.0f && ay == 0.0f) return 0.0f;
    bool swap = ay > ax;
    float z = swap ? ax / ay : ay / ax;
    float z2 = z * z;
    float a = z * (0.9998660f +
                   z2 * (-0.3302995f + z2 * (0.1801410f + z2 * (-0.0851330f + z2 * 0.0208351f))));
    a *= 57.2957795f;
    if(swap) a = 90.0f - a;
    if(x < 0.0f) a = 180.0f - a;
    return y < 0.0f ? -a : a;
}

float netatmo_fahrenheit(float celsius) {
    float value = celsius * 1.8f + 32.0f;
    /* -17.8 C is -0.04 F, which would be printed as "-0.0" */
    return (value > -0.05f && value < 0.0f) ? 0.0f : value;
}

const NetatmoKindInfo* netatmo_kind_info(NetatmoKind kind) {
    static const NetatmoKindInfo kinds[NETATMO_KIND_COUNT] = {
        [NetatmoKindModule] = {"Module", 'M', NetatmoSystemUnknown, 4, true},
        [NetatmoKindOutdoor] = {"Outdoor", 'O', NetatmoSystemWeather, 2, true},
        [NetatmoKindIndoor] = {"Indoor", 'I', NetatmoSystemWeather, 4, true},
        [NetatmoKindWind] = {"Wind", 'W', NetatmoSystemWeather, 4, true},
        [NetatmoKindBase] = {"Base", 'B', NetatmoSystemUnknown, 4, true},
        [NetatmoKindValve] = {"Valve", 'V', NetatmoSystemHeating, 2, false},
        [NetatmoKindThermostat] = {"Thermostat", 'T', NetatmoSystemHeating, 3, false},
        [NetatmoKindRain] = {"Rain gauge", 'R', NetatmoSystemWeather, 2, false},
        [NetatmoKindOther] = {"Unknown", '?', NetatmoSystemUnknown, 4, true},
    };
    return &kinds[kind < NETATMO_KIND_COUNT ? kind : NetatmoKindOther];
}

/* The voltage of four battery cells, so that the same limits fit all */
static uint32_t battery_four_cells(const NetatmoReading* reading) {
    return reading->battery_mv * 4u / netatmo_kind_info(reading->kind)->cells;
}

/* Noise passes the 16-bit CRC now and then.  These limits are far outside what
 * the batteries can deliver, so they only stop frames that cannot be real. */
static bool battery_plausible(const NetatmoReading* reading) {
    uint32_t mv = battery_four_cells(reading);
    return mv >= 2500 && mv <= 8000;
}

/* Returns false if a value is impossible, as in all decoders below. */
static bool decode_temp_hum(const uint8_t* b, NetatmoReading* out) {
    /*
     * Outdoor and indoor modules share this frame, but the outdoor module has
     * two AAA cells and the indoor one four.  Their voltages do not overlap
     * (below and above 3.5 V), which is the only known way to tell the two apart.
     */
    out->battery_mv = (uint16_t)(b[7] | (b[8] << 8));
    out->kind = out->battery_mv < 3500 ? NetatmoKindOutdoor : NetatmoKindIndoor;
    out->firmware = b[17];
    out->fields |= NetatmoFieldBattery | NetatmoFieldFirmware;

    int16_t temp_raw = le16(&b[22]);
    if(temp_raw < -600 || temp_raw > 900 || b[25] > 100) return false;
    out->temp_c = temp_raw * 0.1f;
    out->humidity = b[25];
    out->fields |= NetatmoFieldTemp | NetatmoFieldHumidity;
    return true;
}

/* Only a few frames of two rain gauges are known, so all that was the same in them has to fit.
 * False if it does not; then the frame is an unknown one. */
static bool decode_rain(const uint8_t* b, NetatmoReading* out) {
    if(b[5] != 0x7d || b[21] != 0x04) return false;
    for(uint8_t i = 9; i < 21; ++i) {
        if(b[i] && i != 17) return false;
    }
    out->kind = NetatmoKindRain;
    out->battery_mv = (uint16_t)(b[7] | (b[8] << 8));
    out->firmware = b[17];
    out->rain_count = (uint16_t)(b[22] | (b[23] << 8));
    out->fields |= NetatmoFieldBattery | NetatmoFieldFirmware;
    return true;
}

/*
 * A poll lists the modules, each with a value.  Heating bases sometimes add data
 * for their modules, which starts with a block type (0x20 or 0x25 seen).  Module
 * numbers are far lower: up to 0x0c seen.
 */
static bool decode_poll(const uint8_t* b, NetatmoReading* out) {
    uint8_t len = b[0], pos = 5;
    while(pos < len && b[pos] < NETATMO_MODULE_MAX && out->link_count < NETATMO_LINKS_MAX) {
        out->links[out->link_count].module = b[pos];
        out->links[out->link_count].value = b[pos + 1];
        out->link_count++;
        pos += 2;
    }
    if(pos <= len) {
        if(!out->link_count || b[pos] < NETATMO_MODULE_MAX) {
            out->link_count = 0;
            return false;
        }
        out->poll_data = pos;
    }
    out->kind = NetatmoKindBase;
    return true;
}

static bool decode_wind(const uint8_t* b, NetatmoReading* out) {
    out->kind = NetatmoKindWind;
    out->battery_mv = (uint16_t)(b[7] | (b[8] << 8));
    out->firmware = b[17];
    out->fields |= NetatmoFieldBattery | NetatmoFieldFirmware;

    /* Two measurements on each of the two diagonal ultrasonic paths, in
     * 0.1 km/h; averaging the pair gives the 0.05 factor below. */
    float w315 = (float)(le16(&b[25]) + le16(&b[27]));
    float w45 = (float)(le16(&b[29]) + le16(&b[31]));
    float speed = sqrt_approx(w315 * w315 + w45 * w45) * 0.05f;
    if(speed >= 400.0f) return false;
    out->wind_kmh = speed;
    out->wind_dir_deg = (uint16_t)((int)(atan2_deg(w45, w315) + 315.0f) % 360);
    out->fields |= NetatmoFieldWind;
    return true;
}

#define DAY  (24 * 60 * 60)
#define HOUR (60 * 60)

uint32_t netatmo_frame_clock(const uint8_t* frame, size_t size) {
    if(size < 11 || size < (size_t)frame[0] + 3) return 0;
    if(frame[5] != 0x7d || frame[7] != 0xff || frame[8] != 0x00) return 0;
    const size_t end = (size_t)frame[0] + 1;
    for(size_t pos = 9; pos + 2 <= end; pos += 2 + frame[pos + 1]) {
        const uint8_t* d = &frame[pos + 2];
        if(frame[pos] != 0x0d || frame[pos + 1] != 8) continue;
        if(pos + 10 > end) return 0;
        /* Unix time, then second, minute and hour in local time */
        uint32_t utc = d[0] | (d[1] << 8) | (d[2] << 16) | ((uint32_t)d[3] << 24);
        if(utc < 946684800u + DAY || d[4] > 59 || d[5] > 59 || d[6] > 23) return 0; /* not set */
        utc -= 946684800u;
        int32_t zone = d[6] * HOUR + d[5] * 60 + d[4] - (int32_t)(utc % DAY);
        if(zone < -11 * HOUR) zone += DAY; /* the next day there */
        if(zone > 13 * HOUR) zone -= DAY;
        return utc + zone;
    }
    return 0;
}

void netatmo_offset_format(int32_t seconds, char* out, size_t size) {
    const char sign = seconds < 0 ? '-' : '+';
    const uint32_t s = seconds < 0 ? 0u - (uint32_t)seconds : (uint32_t)seconds;
    const uint32_t minutes = (s + 30) / 60;
    if(!s) {
        snprintf(out, size, "0s");
    } else if(s < 100) {
        snprintf(out, size, "%c%lus", sign, (unsigned long)s);
    } else if(minutes < 60) {
        snprintf(out, size, "%c%lum", sign, (unsigned long)minutes);
    } else if(minutes >= 24 * 60) {
        snprintf(out, size, "%c%lud", sign, (unsigned long)(minutes / (24 * 60)));
    } else if(minutes % 60) {
        snprintf(
            out,
            size,
            "%c%luh%lum",
            sign,
            (unsigned long)(minutes / 60),
            (unsigned long)(minutes % 60));
    } else {
        snprintf(out, size, "%c%luh", sign, (unsigned long)(minutes / 60));
    }
}

/*
 * Heating modules: 7D, link, FF 00 where others have the battery, then blocks of type,
 * length and data.  All have a clock (0D) and main values (0E), whose length tells valves
 * from thermostats.  The other blocks take turns.  Returns false for any other frame,
 * and if a value is impossible.
 */
static bool decode_heating(const uint8_t* b, NetatmoReading* out) {
    const uint8_t len = b[0];
    if(len < 11 || b[5] != 0x7d || b[7] != 0xff || b[8] != 0x00) return false;
    NetatmoKind kind = NetatmoKindOther;
    NetatmoValve valve = {.open = NETATMO_OPEN_UNKNOWN};
    int32_t room = 0; /* 0.01 degrees C */
    uint16_t battery_mv = 0;
    bool clock = false;
    uint8_t pos = 9;
    while(pos < len) {
        const uint8_t type = b[pos], size = b[pos + 1];
        const uint8_t* d = &b[pos + 2];
        if(size > len - pos - 1) return false;
        if(type == 0x0d && size == 8) {
            clock = true;
        } else if(type == 0x0e && size == 19) {
            kind = NetatmoKindValve;
            valve.target = le16(&d[9]);
            valve.at_valve = le16(&d[11]);
            valve.demand = d[13];
            valve.state = d[14];
            valve.number = (uint16_t)le16(&d[15]);
            room = le16(&d[17]);
        } else if(type == 0x0e && size == 16) {
            /* A list of type and value: 00 room, 12 target, 15 demand, 14 unknown, 16 number */
            kind = NetatmoKindThermostat;
            room = le16(&d[1]) * 10;
            valve.target = le16(&d[4]);
            valve.demand = d[7];
            valve.number = (uint16_t)le16(&d[14]);
        } else if(type == 0x29 && size == 13) {
            /* Motor: the open end, the closed end, and where it is */
            int32_t range = le16(&d[3]) - le16(&d[1]);
            int32_t way = le16(&d[3]) - le16(&d[5]);
            if(range > 0) {
                valve.open = way <= 0 ? 0 : way >= range ? 100 : (way * 100 + range / 2) / range;
            }
        } else if((type == 0x30 && size == 6) || (type == 0x22 && size == 8)) {
            battery_mv = (uint16_t)le16(&d[type == 0x30 ? 1 : 3]);
        }
        pos += 2 + size;
    }
    if(pos != len + 1 || !clock || kind == NetatmoKindOther) return false;

    NetatmoReading check = {.kind = kind, .battery_mv = battery_mv};
    if(battery_mv && !battery_plausible(&check)) return false;
    if(valve.target < 0 || valve.target > 400 || room < -2000 || room > 6000 ||
       valve.at_valve < -200 || valve.at_valve > 900 || valve.demand > 100) {
        return false;
    }
    out->temp_c = room * 0.01f;
    out->fields |= NetatmoFieldTemp | NetatmoFieldValve;
    if(battery_mv) out->fields |= NetatmoFieldBattery;
    out->battery_mv = battery_mv;
    out->valve = valve;
    out->clock = netatmo_frame_clock(b, (size_t)len + 3);
    out->kind = kind;
    return true;
}

void netatmo_valve_merge(NetatmoReading* reading, const NetatmoReading* previous) {
    if(reading->kind != NetatmoKindValve || previous->kind != NetatmoKindValve) return;
    if(reading->valve.open == NETATMO_OPEN_UNKNOWN) reading->valve.open = previous->valve.open;
    if(!(reading->fields & NetatmoFieldBattery)) {
        reading->battery_mv = previous->battery_mv;
        reading->fields |= previous->fields & NetatmoFieldBattery;
    }
}

/* Checks length and CRC, and takes the frame as it is. */
static bool take_frame(const uint8_t* b, size_t size, NetatmoReading* out) {
    if(size < 1) return false;
    uint8_t len = b[0];
    if(len < NETATMO_LEN_MIN || len > NETATMO_LEN_MAX) return false;
    size_t total = (size_t)len + 3;
    if(size < total) return false;
    if(netatmo_crc16(b, (size_t)len + 1) != (uint16_t)((b[len + 1] << 8) | b[len + 2])) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    memcpy(out->raw, b, total);
    out->raw_size = (uint8_t)total;
    out->id = ((uint32_t)b[1] << 24) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 8) | b[4];
    return true;
}

/* Of a device that may not be from a weather station or heating system */
static bool decode_unknown(const uint8_t* b, size_t size, NetatmoReading* out) {
    if(!take_frame(b, size, out)) return false;
    if(b[1] == 0x00 && decode_poll(b, out)) return true;
    out->kind = NetatmoKindOther;
    out->fields = 0;
    return true;
}

bool netatmo_decode_frame(const uint8_t* b, size_t size, NetatmoReading* out) {
    if(!take_frame(b, size, out)) return false;
    uint8_t len = b[0];

    /*
     * The known base ID starts with 0x00 and known module IDs with 0x01.  A
     * base with a single module sends a 6-byte request, the same length as a
     * module status frame, so the length alone cannot tell them apart.
     */
    if(b[1] == 0x00 && decode_poll(b, out)) return true;

    if(len >= NETATMO_LEN_STATUS) {
        out->link_db = (int8_t)b[6];
        out->fields |= NetatmoFieldLink;
    }

    if(decode_heating(b, out)) return out->link_db <= 0;

    /* Its extra block never changes, so only temperature and humidity are read.
     * Any other frame of this length is unknown. */
    if(len == NETATMO_LEN_CONST && b[26] == 0x11) len = NETATMO_LEN_TEMP_HUM;
    if(len == NETATMO_LEN_RAIN && !decode_rain(b, out)) len = 0;

    switch(len) {
    case NETATMO_LEN_STATUS:
        out->kind = NetatmoKindModule;
        break;
    case NETATMO_LEN_TEMP_HUM:
        if(!decode_temp_hum(b, out)) return false;
        break;
    case NETATMO_LEN_CO2:
    case NETATMO_LEN_CO2_EXT:
        if(!decode_temp_hum(b, out)) return false;
        out->kind = NetatmoKindIndoor;
        out->battery_mv = (uint16_t)(b[7] | (b[8] << 8));
        if(b[26] == 0x0e) {
            out->co2_raw = (uint32_t)b[27] | ((uint32_t)b[28] << 8) | ((uint32_t)b[29] << 16) |
                           ((uint32_t)b[30] << 24);
            out->fields |= NetatmoFieldCo2;
        }
        break;
    case NETATMO_LEN_WIND:
        if(!decode_wind(b, out)) return false;
        break;
    case NETATMO_LEN_RAIN:
        break; /* done above */
    default:
        out->kind = NetatmoKindOther;
        /* Byte 6 is only known to be a signal level in the documented frames. */
        out->fields = 0;
        break;
    }
    /* A received signal is always below 0 dB. */
    if((out->fields & NetatmoFieldLink) && out->link_db > 0) return false;
    if((out->fields & NetatmoFieldBattery) && !battery_plausible(out)) return false;
    return true;
}

void netatmo_as_indoor(NetatmoReading* reading) {
    if(reading->kind == NetatmoKindOutdoor) reading->kind = NetatmoKindIndoor;
}

/* The group of an item: when its first device was heard, and whether any was heard lately */
static uint32_t
    list_group(const NetatmoListItem* items, uint8_t count, uint16_t sync, bool* active) {
    uint32_t first = UINT32_MAX;
    *active = false;
    for(uint8_t i = 0; i < count; ++i) {
        if(items[i].sync != sync) continue;
        if(items[i].first < first) first = items[i].first;
        *active |= items[i].active;
    }
    return first;
}

static bool list_before(
    const NetatmoListItem* items,
    uint8_t count,
    const NetatmoListItem* a,
    const NetatmoListItem* b) {
    if(a->sync != b->sync) {
        bool a_active, b_active;
        uint32_t a_first = list_group(items, count, a->sync, &a_active);
        uint32_t b_first = list_group(items, count, b->sync, &b_active);
        return a_active != b_active ? a_active : a_first < b_first;
    }
    if(a->base != b->base) return a->base;
    if(a->place != b->place) return a->place && (!b->place || a->place < b->place);
    return a->id < b->id;
}

void netatmo_list_order(const NetatmoListItem* items, uint8_t count, uint8_t* order) {
    for(uint8_t i = 0; i < count; ++i) {
        uint8_t pos = i;
        for(; pos > 0 && list_before(items, count, &items[i], &items[order[pos - 1]]); --pos)
            order[pos] = order[pos - 1];
        order[pos] = i;
    }
}

#define CYCLE_GAP_MIN 1000
#define CYCLE_GAP_MAX (10 * 60 * 1000) /* beyond, small errors add up */

void netatmo_cycle_add(NetatmoCycle* cycle, uint32_t time) {
    uint32_t gap = time - cycle->last;
    bool first = !cycle->last;
    if(!first && gap < CYCLE_GAP_MIN) return; /* the same poll twice */
    cycle->last = time ? time : 1;
    if(first || gap > CYCLE_GAP_MAX) return;

    uint32_t length = cycle->cycles ? cycle->sum / cycle->cycles : gap;
    uint32_t count = (gap + length / 2) / length;
    uint32_t expected = count * length;
    uint32_t error = gap > expected ? gap - expected : expected - gap;
    if(!count || error > 20 + 2 * count) {
        /* No multiple of the cycle: start again with this gap. */
        cycle->sum = 0;
        cycle->cycles = 0;
        cycle->gaps = 0;
        count = 1;
    }
    cycle->sum += gap;
    cycle->cycles += count;
    if(cycle->gaps < NETATMO_CYCLE_GAPS) cycle->gaps++;
}

uint32_t netatmo_cycle_ms(const NetatmoCycle* cycle) {
    if(cycle->gaps < NETATMO_CYCLE_GAPS) return 0;
    return (cycle->sum + cycle->cycles / 2) / cycle->cycles;
}

NetatmoSystem netatmo_reading_system(const NetatmoReading* reading) {
    if(reading->kind == NetatmoKindBase && reading->poll_data) return NetatmoSystemHeating;
    return netatmo_kind_info(reading->kind)->system;
}

NetatmoSystem netatmo_cycle_system(uint32_t cycle_ms) {
    for(uint32_t n = 1; n <= 4; ++n) {
        const uint32_t margin = 20 * n;
        if(cycle_ms + margin >= 6409 * n && cycle_ms <= 6409 * n + margin) {
            return NetatmoSystemWeather;
        }
        if(cycle_ms + margin >= 10758 * n && cycle_ms <= 10758 * n + margin) {
            return NetatmoSystemHeating;
        }
    }
    return NetatmoSystemUnknown;
}

bool netatmo_poll_repeat_due(const NetatmoPollRows* rows, uint32_t time) {
    return time - rows->last >= 5 * 60 * 1000;
}

/* FNV-1a */
static uint32_t hash_add(uint32_t hash, int32_t value) {
    for(uint8_t i = 0; i < 4; ++i, value >>= 8)
        hash = (hash ^ (value & 0xff)) * 16777619u;
    return hash;
}

bool netatmo_heating_row_due(NetatmoPollRows* rows, const NetatmoReading* reading, uint32_t time) {
    uint32_t hash = hash_add(2166136261u, reading->battery_mv / 10);
    if(reading->kind == NetatmoKindValve) {
        const NetatmoValve* valve = &reading->valve;
        /* what the row shows, so tenths */
        hash = hash_add(hash, (int32_t)(reading->temp_c * 10 + 1000.5f));
        hash = hash_add(hash, valve->target);
        hash = hash_add(hash, valve->at_valve);
        hash = hash_add(hash, valve->demand | valve->open << 8 | valve->state << 16);
        hash = hash_add(hash, valve->number);
    } else if(reading->kind == NetatmoKindRain) {
        hash = hash_add(hash, reading->rain_count);
    } else {
        /* The main values, most of them unknown, are always the first block. */
        for(uint8_t i = 11; i < 11 + 16; ++i)
            hash = hash_add(hash, reading->raw[i]);
    }
    /* Now and then a row is saved without a change, so that averages of the rows make sense. */
    bool repeat = netatmo_poll_repeat_due(rows, time);
    if(rows->count < NETATMO_POLL_ROWS || repeat) rows->data = ~hash; /* counts as a change */
    return netatmo_poll_row_due(rows, hash, time);
}

bool netatmo_raw_row_due(NetatmoPollRows* rows, const NetatmoReading* reading, uint32_t time) {
    uint32_t hash = 2166136261u;
    for(uint8_t i = 0; i <= reading->raw[0]; ++i)
        if(i != 6) hash = hash_add(hash, reading->raw[i]);
    if(rows->count && hash == rows->data && !netatmo_poll_repeat_due(rows, time)) return false;
    rows->count = 1;
    rows->data = hash;
    rows->last = time;
    return true;
}

bool netatmo_status_row_due(
    uint8_t* saved,
    NetatmoPollRows* rows,
    const NetatmoReading* reading,
    bool full,
    uint32_t time) {
    if(!full && *saved < NETATMO_STATUS_ROWS) {
        ++*saved;
        return true;
    }
    const uint8_t byte = reading->raw[5];
    return byte != 0x7d && netatmo_poll_row_due(rows, 0x100 | byte, time);
}

uint32_t netatmo_poll_hash(const NetatmoReading* base) {
    if(!base->poll_data) return 0;
    uint32_t hash = 2166136261u; /* FNV-1a */
    for(uint8_t i = base->poll_data; i <= base->raw[0]; ++i)
        hash = (hash ^ base->raw[i]) * 16777619u;
    return hash ? hash : 1;
}

bool netatmo_poll_row_due(NetatmoPollRows* rows, uint32_t data, uint32_t time) {
    if(data == rows->data) return false;
    const uint32_t minute = 60 * 1000;
    if(rows->count < NETATMO_POLL_ROWS) {
        rows->count++;
        rows->start = time;
    } else {
        uint32_t wait = time - rows->start <= 5 * minute ? minute : 5 * minute;
        if(time - rows->last < wait) return false;
        /* stays in the past when the clock starts again at 0 */
        if(wait > minute) rows->start = time - 5 * minute - 1;
    }
    rows->last = time;
    rows->data = data;
    return true;
}

void netatmo_poll_count(NetatmoPollCounts* counts, const NetatmoReading* base) {
    if(counts->polls == UINT8_MAX) return;
    counts->polls++;
    for(uint8_t i = 0; i < base->link_count; ++i) {
        uint8_t module = base->links[i].module, value = base->links[i].value;
        if(value == NETATMO_POLL_MISSED) {
            counts->missed[module]++;
        } else if(value != NETATMO_POLL_HEARD) {
            counts->other[module] = value;
        }
    }
}

void netatmo_answer_add(NetatmoAnswers* answers, uint8_t value) {
    if(value != NETATMO_POLL_MISSED && value != NETATMO_POLL_HEARD) return;
    answers->missed = answers->missed << 1 | (value == NETATMO_POLL_MISSED);
    if(answers->polls < 64) answers->polls++;
}

uint8_t netatmo_missed_percent(const NetatmoAnswers* answers) {
    if(answers->polls < NETATMO_ANSWERS_MIN) return 0;
    uint32_t missed = 0;
    for(uint64_t bits = answers->missed; bits; bits &= bits - 1)
        missed++;
    return (uint8_t)((missed * 100 + answers->polls / 2) / answers->polls);
}

void netatmo_frame_count(NetatmoPollCounts* counts, const NetatmoReading* module) {
    const uint8_t number = module->id & 0xff;
    if(!(module->fields & NetatmoFieldLink) || number >= NETATMO_MODULE_MAX) return;
    if(counts->frames[number] == UINT8_MAX) return;
    counts->frames[number]++;
    if(module->link_db <= NETATMO_NO_SIGNAL) counts->unheard[number]++;
}

/* " M>B 02:12 03:1 of 94 B>M 02:3/80 03:0/85 value 04:B0": what the base did not hear, in
 * how many polls, and what each module did not hear, in how many of its frames */
static size_t poll_counts_text(const NetatmoPollCounts* counts, char* out, size_t size) {
    size_t used = 0;
    if(counts->polls) {
        bool any = false;
        used += snprintf(out, size, " M>B");
        for(uint8_t i = 0; i < NETATMO_MODULE_MAX && used < size; ++i) {
            if(!counts->missed[i]) continue;
            used += snprintf(out + used, size - used, " %02X:%u", i, counts->missed[i]);
            any = true;
        }
        if(used < size) {
            used +=
                snprintf(out + used, size - used, "%s of %u", any ? "" : " none", counts->polls);
        }
    }
    bool first = true;
    for(uint8_t i = 0; i < NETATMO_MODULE_MAX && used < size; ++i) {
        if(!counts->frames[i]) continue;
        used += snprintf(
            out + used,
            size - used,
            "%s %02X:%u/%u",
            first ? " B>M" : "",
            i,
            counts->unheard[i],
            counts->frames[i]);
        first = false;
    }
    first = true;
    for(uint8_t i = 0; i < NETATMO_MODULE_MAX && used < size; ++i) {
        if(!counts->other[i]) continue;
        used += snprintf(
            out + used, size - used, "%s%02X:%02X", first ? " value " : " ", i, counts->other[i]);
        first = false;
    }
    return used < size ? used : size - 1;
}

bool netatmo_csv_row(
    const NetatmoReading* reading,
    const char* time,
    uint16_t co2_ppm,
    uint32_t cycle_ms,
    const NetatmoPollCounts* counts,
    int rssi,
    const char* mhz,
    char* out,
    size_t size) {
    char temp[12] = "", humidity[8] = "", ppm[8] = "", co2[12] = "";
    char wind[12] = "", wind_dir[8] = "", battery[8] = "", link[8] = "";
    char raw[688] = ""; /* the most: a poll with all that can be added */
    uint8_t fields = reading->fields;

    if(fields & NetatmoFieldTemp) {
        snprintf(temp, sizeof(temp), "%.1f", (double)reading->temp_c);
    }
    if(fields & NetatmoFieldHumidity) {
        snprintf(humidity, sizeof(humidity), "%u", reading->humidity);
    }
    if(fields & NetatmoFieldCo2) {
        snprintf(co2, sizeof(co2), "%lu", (unsigned long)reading->co2_raw);
        if(co2_ppm) snprintf(ppm, sizeof(ppm), "%u", co2_ppm);
    }
    if(fields & NetatmoFieldWind) {
        snprintf(wind, sizeof(wind), "%.1f", (double)reading->wind_kmh);
        snprintf(wind_dir, sizeof(wind_dir), "%u", reading->wind_dir_deg);
    }
    if(fields & NetatmoFieldBattery) {
        snprintf(battery, sizeof(battery), "%u", reading->battery_mv);
    }
    if((fields & NetatmoFieldLink) && reading->link_db > NETATMO_NO_SIGNAL) {
        snprintf(link, sizeof(link), "%d", reading->link_db);
    }
    const NetatmoValve* valve = &reading->valve;
    size_t text = 0;
    if(reading->kind == NetatmoKindValve || reading->kind == NetatmoKindThermostat) {
        text = snprintf(raw, sizeof(raw), "target %.1f ", (double)(valve->target * 0.1f));
    }
    if(reading->kind == NetatmoKindValve) {
        if(valve->open != NETATMO_OPEN_UNKNOWN) {
            text += snprintf(&raw[text], sizeof(raw) - text, "open %u ", valve->open);
        }
        text += snprintf(
            &raw[text],
            sizeof(raw) - text,
            "valve %.1f demand %u state %02X ",
            (double)(valve->at_valve * 0.1f),
            valve->demand,
            valve->state);
    } else if(reading->kind == NetatmoKindThermostat) {
        text += snprintf(&raw[text], sizeof(raw) - text, "demand %u ", valve->demand);
    }
    if(reading->kind == NetatmoKindValve || reading->kind == NetatmoKindThermostat) {
        text += snprintf(&raw[text], sizeof(raw) - text, "number %u data ", valve->number);
    }
    if(reading->kind == NetatmoKindRain) {
        text = snprintf(raw, sizeof(raw), "count %u data ", reading->rain_count);
    }
    /* TODO: remove when it is known how gusts are sent; the frames are only saved for that. */
    if(reading->kind == NetatmoKindWind) text = snprintf(raw, sizeof(raw), "data ");
    if(reading->kind == NetatmoKindModule) text = snprintf(raw, sizeof(raw), "data ");
    if(reading->raw_only && reading->kind == NetatmoKindOther) {
        text = snprintf(raw, sizeof(raw), "sync %04X data ", reading->sync);
    }
    if(text || reading->kind == NetatmoKindOther) {
        for(uint8_t i = 0; i < reading->raw_size && i < NETATMO_FRAME_MAX; ++i) {
            snprintf(&raw[text + i * 2], 3, "%02X", reading->raw[i]);
        }
    } else if(reading->raw[0] == NETATMO_LEN_CONST) {
        /* only the block of unknown meaning, without the CRC */
        for(uint8_t i = 26; i <= NETATMO_LEN_CONST; ++i) {
            snprintf(&raw[(i - 26) * 2], 3, "%02X", reading->raw[i]);
        }
    }
    if(reading->kind == NetatmoKindBase) {
        for(uint8_t i = 0; i < reading->link_count; ++i) {
            if(i) raw[i * 3 - 1] = ' ';
            snprintf(&raw[i * 3], 3, "%02X", reading->links[i].module);
        }
        if(cycle_ms) {
            size_t used = strlen(raw);
            snprintf(
                &raw[used],
                sizeof(raw) - used,
                "%scycle %lu.%03lus",
                used ? " " : "",
                (unsigned long)(cycle_ms / 1000),
                (unsigned long)(cycle_ms % 1000));
        }
        if(counts) {
            size_t used = strlen(raw);
            poll_counts_text(counts, &raw[used], sizeof(raw) - used);
        }
        if(reading->poll_data) {
            size_t used = strlen(raw);
            used += snprintf(&raw[used], sizeof(raw) - used, " data ");
            for(uint8_t i = reading->poll_data; i <= reading->raw[0] && used + 3 <= sizeof(raw);
                ++i, used += 2) {
                snprintf(&raw[used], 3, "%02X", reading->raw[i]);
            }
        }
    }

    int length = snprintf(
        out,
        size,
        "%s,%08lX,%s,%s,%s,%s,%s,%s,%s,%s,%s,%d,%s,%s\n",
        time,
        (unsigned long)reading->id,
        netatmo_kind_info(reading->kind)->name,
        temp,
        humidity,
        ppm,
        co2,
        wind,
        wind_dir,
        battery,
        link,
        rssi,
        raw,
        mhz);
    return length > 0 && (size_t)length < size;
}

/* Four cells are empty at 4.2 V and full at 6.0 V: this gives the same percentages as another
 * Netatmo app for two indoor modules and an outdoor one.  Not checked with a wind gauge. */
uint8_t netatmo_battery_percent(const NetatmoReading* reading) {
    uint16_t battery_mv = battery_four_cells(reading);
    if(battery_mv <= 4200) return 0;
    if(battery_mv >= 6000) return 100;
    return (uint8_t)((battery_mv - 4200 + 9) / 18);
}

uint8_t netatmo_battery_level(const NetatmoReading* reading) {
    uint8_t level = netatmo_battery_percent(reading) / 20;
    return level < NETATMO_BATTERY_FULL ? level : NETATMO_BATTERY_FULL;
}

/* Limits published for the Netatmo cloud API's rf_status values */
uint8_t netatmo_link_level(int link_db) {
    if(link_db <= NETATMO_NO_SIGNAL) return 0;
    if(link_db <= -90) return 1;
    return link_db <= -76 ? 2 : NETATMO_LINK_FULL;
}

uint16_t netatmo_co2_ppm(const NetatmoCo2Cal* cal, uint32_t raw) {
    float delta = (float)cal->raw - (float)raw; /* in float: 64-bit code is large */
    float ppm = ((float)cal->ppm + NETATMO_CO2_OFFSET) * exp_approx(delta * NETATMO_CO2_RATE) -
                NETATMO_CO2_OFFSET;
    if(ppm < 300.0f) return 300;
    if(ppm > 5000.0f) return 5000;
    return (uint16_t)(ppm + 0.5f);
}

bool netatmo_co2_below_fresh_air(const NetatmoCo2Cal* cal, uint32_t raw) {
    if((int64_t)raw - (int64_t)cal->raw > NETATMO_CO2_RISE_MAX) return false;
    return netatmo_co2_ppm(cal, raw) < NETATMO_FRESH_AIR_PPM;
}

uint32_t netatmo_co2_new_fresh_air(const NetatmoCo2Cal* cal, uint32_t previous, uint32_t raw) {
    if(!netatmo_co2_below_fresh_air(cal, previous) || !netatmo_co2_below_fresh_air(cal, raw)) {
        return 0;
    }
    return previous < raw ? previous : raw;
}

uint16_t netatmo_co2_weekly_ppm(uint16_t lowest_ppm) {
    if(lowest_ppm <= NETATMO_FRESH_AIR_PPM + NETATMO_CO2_STEP_PPM) return NETATMO_FRESH_AIR_PPM;
    return lowest_ppm - NETATMO_CO2_STEP_PPM;
}

const NetatmoCo2Cal* netatmo_co2_cal_find(const NetatmoCo2Cal* cals, uint8_t count, uint32_t id) {
    for(uint8_t i = 0; i < count; ++i) {
        if(cals[i].id == id) return &cals[i];
    }
    return NULL;
}

bool netatmo_co2_match(
    const NetatmoCo2Sample* samples,
    uint8_t count,
    uint32_t now,
    NetatmoCo2Match* match) {
    const uint32_t minute = 60 * 1000;
    uint32_t newest = 20 * minute + 1;
    uint32_t late = 0;
    uint64_t sum = 0;
    uint8_t used = 0;
    memset(match, 0, sizeof(*match));
    for(uint8_t i = 0; i < count; ++i) {
        uint32_t raw = samples[i].raw;
        if(!raw) continue;
        uint32_t age = now - samples[i].time;
        if(age < newest) {
            newest = age;
            late = raw;
        }
        if(age > 10 * minute) continue;
        if(!used || raw < match->lowest) match->lowest = raw;
        if(raw > match->highest) match->highest = raw;
        sum += raw;
        used++;
    }
    if(used) {
        match->raw = (uint32_t)((sum + used / 2) / used);
    } else {
        match->raw = match->lowest = match->highest = late;
    }
    return match->raw != 0;
}

/* "2026-12-24" as 20261224, or 0 if there is no valid date.  Moves *pos behind
 * a valid one. */
static uint32_t parse_date(const char** pos) {
    const char* text = *pos;
    unsigned long part[3];
    for(uint8_t i = 0; i < 3; ++i) {
        while(i == 0 && *text == ' ')
            text++;
        if(*text < '0' || *text > '9') return 0;
        char* end;
        part[i] = strtoul(text, &end, 10);
        if(i < 2 && *end != '-') return 0;
        text = i < 2 ? end + 1 : end;
    }
    if(part[0] < 2000 || part[0] > 2099 || part[1] < 1 || part[1] > 12 || part[2] < 1 ||
       part[2] > 31) {
        return 0;
    }
    *pos = text;
    return (uint32_t)(part[0] * 10000 + part[1] * 100 + part[2]);
}

uint8_t netatmo_co2_cal_parse(const char* text, NetatmoCo2Cal* cals, uint8_t max) {
    uint8_t count = 0;
    while(*text && count < max) {
        /* Copy one line, so that strtoul() cannot run on into the next one. */
        char line[64];
        size_t length = strcspn(text, "\n");
        size_t used = length < sizeof(line) ? length : sizeof(line) - 1;
        memcpy(line, text, used);
        line[used] = '\0';
        text += length;
        if(*text) text++;

        char* pos = line;
        unsigned long id = strtoul(pos, &pos, 16);
        unsigned long raw = strtoul(pos, &pos, 10);
        unsigned long ppm = strtoul(pos, &pos, 10);
        if(!id || !raw || !ppm || ppm > 5000) continue;
        cals[count].id = (uint32_t)id;
        cals[count].raw = (uint32_t)raw;
        cals[count].ppm = (uint16_t)ppm;
        const char* dates = pos;
        cals[count].date = parse_date(&dates);
        cals[count].checked = cals[count].date ? parse_date(&dates) : 0;
        count++;
    }
    return count;
}

uint32_t netatmo_csv_date(const char* name) {
    /* Strict, because files are deleted by this date. */
    static const char pattern[] = "0000-00-00.csv";
    if(strlen(name) != sizeof(pattern) - 1) return 0;
    for(uint8_t i = 0; pattern[i]; ++i) {
        bool digit = name[i] >= '0' && name[i] <= '9';
        if(pattern[i] == '0' ? !digit : name[i] != pattern[i]) return 0;
    }
    return parse_date(&name);
}

void netatmo_stream_reset(NetatmoStream* stream) {
    memset(stream, 0, sizeof(*stream));
}

void netatmo_stream_restart(NetatmoStream* stream) {
    stream->history = 0;
    stream->active = 0;
}

static bool length_is_known(uint8_t len) {
    return len == NETATMO_LEN_STATUS || len == 0x08 || len == NETATMO_LEN_TEMP_HUM ||
           len == NETATMO_LEN_CO2 || len == NETATMO_LEN_CO2_EXT || len == NETATMO_LEN_WIND ||
           len == NETATMO_LEN_RAIN;
}

/*
 * Decide whether the last 40 bits look like preamble(16) | sync(16) | LEN(8).
 * The less certain the match, the more preamble is demanded, which keeps the
 * rate of random 16-bit CRC hits on noise down to about one a day.
 */
static bool is_frame_start(uint64_t history, uint16_t learned_sync) {
    uint8_t len = (uint8_t)history;
    if(len < NETATMO_LEN_MIN || len > NETATMO_LEN_MAX) return false;

    uint16_t sync = (uint16_t)(history >> 8);
    uint16_t preamble = (uint16_t)(history >> 24);
    /* This station's sync word is known: accept every length behind it. */
    if(learned_sync && sync == learned_sync) return true;
    if(!length_is_known(len)) return preamble == 0xaaaa || preamble == 0x5555;
    if(sync == SYNC_A || sync == SYNC_B) return true;
    preamble &= 0x0fff;
    return preamble == 0x0aaa || preamble == 0x0555;
}

/*
 * The CC1101's bit clock has nothing to follow during the long runs of zero
 * bytes in the reading frames and sometimes loses a bit there.  Put one zero
 * bit back into each long run in turn and let the CRC decide.  At most a few
 * variants are tried, and only for frames behind the station's own sync word.
 */
static bool repair_lost_zero(const uint8_t* data, uint8_t size, NetatmoReading* out) {
    uint16_t bits = (uint16_t)(size * 8);
    uint16_t run = 0;
    for(uint16_t pos = 0; pos < bits; ++pos) {
        if((data[pos / 8] >> (7 - pos % 8)) & 1) {
            run = 0;
            continue;
        }
        if(++run != 24) continue;

        uint8_t fixed[NETATMO_FRAME_MAX];
        uint8_t at = (uint8_t)(pos / 8);
        uint8_t keep = (uint8_t)(0xff << (7 - pos % 8)); /* bits up to pos */
        memcpy(fixed, data, size);
        for(uint8_t i = size - 1; i > at; --i) {
            fixed[i] = (uint8_t)((data[i] >> 1) | (data[i - 1] << 7));
        }
        fixed[at] = (uint8_t)((data[at] & keep) | ((data[at] >> 1) & (uint8_t)~keep));
        /* The bit following pos is now the inserted zero. */
        if(pos % 8 != 7) {
            fixed[at] &= (uint8_t) ~(0x80 >> (pos % 8 + 1));
        } else {
            fixed[at + 1] &= 0x7f;
        }
        if(netatmo_decode_frame(fixed, size, out)) return true;
    }
    return false;
}

static void open_slot(NetatmoStream* stream) {
    uint8_t len = (uint8_t)stream->history;
    uint16_t sync = (uint16_t)(stream->history >> 8);
    bool strong = length_is_known(len) || (stream->learned_sync && sync == stream->learned_sync);
    int free_slot = -1;
    for(int i = 0; i < NETATMO_SLOTS; ++i) {
        if(!(stream->active & (1u << i))) {
            free_slot = i;
            break;
        }
        if(strong && !stream->slots[i].strong) free_slot = i;
    }
    if(free_slot < 0) return;

    NetatmoSlot* slot = &stream->slots[free_slot];
    stream->active |= (uint16_t)(1u << free_slot);
    slot->strong = strong;
    slot->size = (uint8_t)(len + 3);
    slot->sync = sync;
    slot->data[0] = len;
    slot->count = 1;
    slot->bits = 0;
    slot->acc = 0;
}

uint32_t netatmo_home(uint32_t id) {
    const uint32_t base = (id & 0x00FF0000) | 0x0000907E;
    return id == base || (id & 0xFF00FF00) == 0x01009100 ? base : 0;
}

bool netatmo_is_base(uint32_t id) {
    return id && netatmo_home(id) == id;
}

uint32_t netatmo_module_id(uint32_t base, uint8_t number) {
    return 0x01009100 | (base & 0x00FF0000) | number;
}

uint8_t netatmo_hex_digit(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    return NETATMO_NO_DIGIT;
}

bool netatmo_is_chosen(uint32_t only, uint32_t id) {
    return !only || id == only || netatmo_home(id) == only;
}

bool netatmo_is_blocked(const volatile uint32_t* blocked, uint8_t max, uint32_t id) {
    if(!id) return false;
    for(uint8_t i = 0; i < max; ++i) {
        if(blocked[i] == id) return true;
    }
    return false;
}

/* ID of eight hex digits with a space or the end of the line behind it, otherwise 0 */
static uint32_t parse_id(const char* text) {
    uint32_t id = 0;
    for(uint8_t i = 0; i < 8; ++i) {
        const uint8_t digit = netatmo_hex_digit(text[i]);
        if(digit == NETATMO_NO_DIGIT) return 0;
        id = id << 4 | digit;
    }
    return !text[8] || strchr(" \t\r\n", text[8]) ? id : 0;
}

uint8_t netatmo_blocklist_parse(const char* text, volatile uint32_t* blocked, uint8_t max) {
    uint8_t count = 0;
    for(uint8_t i = 0; i < max; ++i)
        blocked[i] = 0;
    while(*text && count < max) {
        uint32_t id = parse_id(text);
        if(id && !netatmo_is_blocked(blocked, max, id)) blocked[count++] = id;
        text += strcspn(text, "\n");
        if(*text) text++;
    }
    return count;
}

void netatmo_name_copy(const char* text, char* out) {
    uint8_t length = 0;
    for(; *text && *text != '\n' && length < NETATMO_NAME_SIZE - 1; ++text) {
        if(*text < ' ' || *text > '~' || (*text == ' ' && !length)) continue;
        out[length++] = *text;
    }
    while(length && out[length - 1] == ' ')
        length--;
    out[length] = '\0';
}

uint8_t netatmo_names_parse(const char* text, NetatmoName* names, uint8_t max) {
    uint8_t count = 0;
    memset(names, 0, max * sizeof(NetatmoName));
    while(*text && count < max) {
        uint32_t id = parse_id(text);
        for(uint8_t i = 0; i < count; ++i) {
            if(names[i].id == id) id = 0; /* the first one counts */
        }
        if(id && text[8]) {
            netatmo_name_copy(text + 8, names[count].name);
            if(names[count].name[0]) names[count++].id = id;
        }
        text += strcspn(text, "\n");
        if(*text) text++;
    }
    return count;
}

void netatmo_stream_feed(
    NetatmoStream* stream,
    const uint8_t* data,
    size_t size,
    NetatmoFrameCallback callback,
    void* context) {
    for(size_t n = 0; n < size; ++n) {
        for(int shift = 7; shift >= 0; --shift) {
            uint8_t bit = (data[n] >> shift) & 1;

            uint16_t pending = stream->active;
            for(int i = 0; pending; ++i, pending >>= 1) {
                if(!(pending & 1)) continue;
                NetatmoSlot* slot = &stream->slots[i];
                slot->acc = (uint8_t)((slot->acc << 1) | bit);
                if(++slot->bits < 8) continue;
                slot->bits = 0;
                slot->data[slot->count++] = slot->acc;
                if(slot->count < slot->size) continue;
                stream->active &= (uint16_t) ~(1u << i);
                const uint8_t* b = slot->data;
                uint32_t id = (uint32_t)b[1] << 24 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 8 |
                              b[4];
                if(netatmo_is_blocked(stream->blocked, stream->blocked_max, id)) {
                    stream->active = 0;
                    break;
                }
                NetatmoReading reading;
                bool valid = stream->raw_only ?
                                 decode_unknown(slot->data, slot->size, &reading) :
                                 netatmo_decode_frame(slot->data, slot->size, &reading);
                if(!valid && !stream->raw_only && stream->learned_sync &&
                   slot->sync == stream->learned_sync &&
                   (slot->data[0] == NETATMO_LEN_TEMP_HUM || slot->data[0] == NETATMO_LEN_CO2 ||
                    slot->data[0] == NETATMO_LEN_CONST || slot->data[0] == NETATMO_LEN_CO2_EXT)) {
                    valid = repair_lost_zero(slot->data, slot->size, &reading) &&
                            !netatmo_is_blocked(stream->blocked, stream->blocked_max, reading.id);
                }
                if(valid) {
                    reading.sync = slot->sync;
                    reading.raw_only = stream->raw_only;
                    callback(&reading, context);
                    if(reading.kind == NetatmoKindOther) continue;
                    stream->learned_sync = slot->sync;
                    /* What else started before the end of this frame is a shifted copy of it,
                     * which could pass the CRC by chance and look like an unknown device. */
                    stream->active = 0;
                    break;
                }
            }

            stream->history = (stream->history << 1) | bit;
            if(is_frame_start(stream->history, stream->learned_sync)) open_slot(stream);
        }
    }
}
