#include "radian.h"
#include <string.h>

/* CRC-16/KERMIT, Bytes getauscht (High-Byte zuerst im Frame) */
uint16_t radian_crc(const uint8_t* data, size_t len) {
    uint16_t crc = 0;
    for(size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for(int b = 0; b < 8; b++)
            crc = (crc & 1) ? (crc >> 1) ^ 0x8408 : crc >> 1;
    }
    return (uint16_t)((crc >> 8) | (crc << 8));
}

static void put_bit(uint8_t* buf, size_t* pos, bool bit) {
    if(bit) buf[*pos / 8] |= 0x80 >> (*pos % 8);
    (*pos)++;
}

void radian_build_request(uint8_t out[RADIAN_REQUEST_LEN], uint8_t year, uint32_t serial) {
    static const uint8_t preamble[] = {0x50, 0x00, 0x00, 0x00, 0x03, 0xFF, 0xFF, 0xFF, 0xFF};
    uint8_t msg[19] = {
        0x13,
        0x10,
        0x00,
        0x45,
        0,
        0,
        0,
        0,
        0x00,
        0x45,
        0x20,
        0x0A,
        0x50,
        0x14,
        0x00,
        0x0A,
        0x40,
        0,
        0};
    msg[4] = year;
    msg[5] = serial >> 16;
    msg[6] = serial >> 8;
    msg[7] = serial;
    uint16_t crc = radian_crc(msg, 17);
    msg[17] = crc >> 8;
    msg[18] = crc;

    memset(out, 0, RADIAN_REQUEST_LEN);
    memcpy(out, preamble, sizeof(preamble));
    size_t pos = sizeof(preamble) * 8;
    for(size_t i = 0; i < sizeof(msg); i++) {
        put_bit(out, &pos, false);
        for(int b = 0; b < 8; b++)
            put_bit(out, &pos, (msg[i] >> b) & 1);
        for(int b = 0; b < 3; b++)
            put_bit(out, &pos, true);
    }
    /* Rest mit Ruhepegel auffuellen */
    while(pos < RADIAN_REQUEST_LEN * 8)
        put_bit(out, &pos, true);
}

size_t radian_decode(const uint8_t* raw, size_t raw_len, uint8_t* out, size_t out_max) {
    if(!raw_len || !out_max) return 0;
    memset(out, 0, out_max);
    bool level = raw[0] & 0x80;
    int run = 0, residue = 0;
    int bit_idx = 0;
    size_t n = 0, framing_errors = 0;

    for(size_t s = 0; s < raw_len * 8; s++) {
        bool sample = (raw[s / 8] << (s % 8)) & 0x80;
        if(sample == level) {
            run++;
            continue;
        }
        if(run == 1) {
            /* Einzelner Ausreisser: vorigen Lauf fortsetzen */
            level = sample;
            run = residue + 1;
            continue;
        }
        int bits = (run + 2) / 4;
        residue = run - bits * 4;
        for(int k = 0; k < bits; k++) {
            if(bit_idx < 8) out[n] = (out[n] >> 1) | (level ? 0x80 : 0);
            bit_idx++;
            bool next = false;
            if(bit_idx == 10 && !level) {
                framing_errors++;
                next = true;
            } else if(bit_idx >= 11 && !level) {
                next = true;
            }
            if(next) {
                bit_idx = 0;
                if(++n >= out_max) goto done;
            }
        }
        level = sample;
        run = 1;
    }
done:
    return framing_errors > n / 2 ? 0 : n;
}

static uint32_t le32(const uint8_t* p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

RadianParseResult
    radian_parse(const uint8_t* f, size_t len, uint8_t year, uint32_t serial, RadianReading* out) {
    memset(out, 0, sizeof(*out));
    /* Laenge steht im ersten Byte, CRC deckt alles davor ab */
    if(len < 49 || f[0] < 49 || f[0] > len) return RadianParseCrc;
    len = f[0];
    if(radian_crc(f, len - 2) != ((f[len - 2] << 8) | f[len - 1])) return RadianParseCrc;

    uint32_t got = ((uint32_t)f[11] << 16) | ((uint32_t)f[12] << 8) | f[13];
    if(f[10] != year || got != serial) return RadianParseWrongMeter;

    out->liters = le32(&f[18]);
    out->battery_months = f[31];
    out->hour_start = f[44];
    out->hour_end = f[45];
    out->read_counter = f[48];

    out->day = f[24];
    out->month = f[25];
    out->year = f[26];
    out->hour = f[28];
    out->minute = f[29];
    out->second = f[30];
    out->clock_valid = out->day >= 1 && out->day <= 31 && out->month >= 1 && out->month <= 12 &&
                       out->hour < 24 && out->minute < 60 && out->second < 60;

    for(size_t i = 0; i < 11; i++) {
        uint8_t c = f[32 + i];
        if(!c) break;
        if(c < 0x20 || c > 0x7E) {
            out->type[0] = 0;
            break;
        }
        out->type[i] = c;
    }

    if(len >= 124) {
        out->history_valid = true;
        for(size_t i = 0; i < RADIAN_HISTORY_MONTHS; i++) {
            out->history[i] = le32(&f[70 + i * 4]);
            if(out->history[i] > out->liters || (i && out->history[i] < out->history[i - 1]))
                out->history_valid = false;
        }
    }
    return RadianParseOk;
}
