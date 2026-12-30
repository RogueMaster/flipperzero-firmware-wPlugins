#include "bresser_protocol.h"

#include <string.h>

static uint16_t lfsr_digest16(const uint8_t* message, unsigned bytes, uint16_t gen, uint16_t key) {
    uint16_t sum = 0;
    for(unsigned k = 0; k < bytes; ++k) {
        uint8_t data = message[k];
        for(int i = 7; i >= 0; --i) {
            if((data >> i) & 1) sum ^= key;
            if(key & 1) {
                key = (key >> 1) ^ gen;
            } else {
                key = (key >> 1);
            }
        }
    }
    return sum;
}

static unsigned add_bytes(const uint8_t* message, unsigned num_bytes) {
    unsigned result = 0;
    for(unsigned i = 0; i < num_bytes; ++i)
        result += message[i];
    return result;
}

static bool bcd_nibbles_valid(uint8_t value, uint8_t count) {
    for(uint8_t i = 0; i < count; ++i) {
        if(((value >> (i * 4)) & 0x0f) > 9) return false;
    }
    return true;
}

static uint8_t bcd_to_u8(uint8_t value) {
    return ((value >> 4) & 0x0f) * 10 + (value & 0x0f);
}

static bool decode_6in1(const uint8_t* msg, BresserReading* out) {
    uint16_t digest_stored = (uint16_t)((msg[0] << 8) | msg[1]);
    uint16_t digest_calc = lfsr_digest16(&msg[2], 15, 0x8810, 0x5412);
    if(digest_stored != digest_calc) return false;
    if((add_bytes(&msg[2], 16) & 0xff) != 0xff) return false;

    memset(out, 0, sizeof(*out));
    out->protocol = BresserProtocol6in1;
    out->id = ((uint32_t)msg[2] << 24) | ((uint32_t)msg[3] << 16) | ((uint32_t)msg[4] << 8) |
              msg[5];
    out->sensor_type = msg[6] >> 4;
    out->channel = msg[6] & 0x07;
    out->startup = (msg[6] & 0x08) == 0;
    out->frame_flags = msg[16] & 0x0f;
    /* In rain frames msg[13] holds rain digits, not the battery flag. */
    if(!(out->frame_flags & 1)) {
        out->battery_ok = (msg[13] >> 1) & 1;
        out->fields |= BresserFieldBattery;
    }

    uint8_t type = out->sensor_type;

    /* Temperature / humidity / UV frame */
    if(out->frame_flags == 0) {
        bool temp_bcd_ok = bcd_nibbles_valid(msg[12], 2) && ((msg[13] >> 4) & 0x0f) <= 9;
        bool hum_bcd_ok = bcd_nibbles_valid(msg[14], 2);
        if(temp_bcd_ok) {
            bool negative = (msg[13] >> 3) & 1;
            int temp_raw = (msg[12] >> 4) * 100 + (msg[12] & 0x0f) * 10 + (msg[13] >> 4);
            float temp = (negative ? (temp_raw - 1000) : temp_raw) * 0.1f;
            /* 3-in-1 Professional Wind Gauge temperature sign quirk. */
            if(temp < -50.0f) temp = -(float)temp_raw * 0.1f;
            out->temp_c = temp;
            out->fields |= BresserFieldTemp;
        }
        if(hum_bcd_ok) {
            out->humidity = (msg[14] >> 4) * 10 + (msg[14] & 0x0f);
            out->fields |= BresserFieldHumidity;
        }

        /* UV: inverted BCD.  Sensors without a UV sensor send either 0xff/0xf0
         * (all-zero inverted BCD) or 0xbb/0xb0 (newer hardware revisions, which
         * otherwise decodes as 44.4).  Do not report either as a real reading. */
        uint8_t uv_a = (uint8_t)~msg[15];
        uint8_t uv_b = (uint8_t)~msg[16];
        bool uv_absent = ((uv_a == 0x00) && ((uv_b & 0xf0) == 0x00)) ||
                         ((uv_a == 0x44) && ((uv_b & 0xf0) == 0x40));
        bool uv_ok = !uv_absent && bcd_nibbles_valid(uv_a, 2) && ((uv_b & 0xf0) <= 0x90);
        if(uv_ok) {
            int uv_raw = ((uv_a & 0xf0) >> 4) * 100 + (uv_a & 0x0f) * 10 + ((uv_b & 0xf0) >> 4);
            out->uv = uv_raw * 0.1f;
            out->fields |= BresserFieldUv;
        }
    }

    /* Wind speed is inverted BCD spread over msg[7..9]. */
    uint8_t i7 = (uint8_t)~msg[7];
    uint8_t i8 = (uint8_t)~msg[8];
    uint8_t i9 = (uint8_t)~msg[9];
    bool wind_ok = bcd_nibbles_valid(i7, 2) && bcd_nibbles_valid(i8, 2) &&
                   bcd_nibbles_valid(i9, 2) && bcd_nibbles_valid(msg[10], 2) &&
                   ((msg[11] >> 4) & 0x0f) <= 9;
    if(wind_ok && (type == 0 || type == 1)) {
        int gust_raw = (i7 >> 4) * 100 + (i7 & 0x0f) * 10 + (i8 >> 4);
        int avg_raw = (i9 >> 4) * 100 + (i9 & 0x0f) * 10 + (i8 & 0x0f);
        int dir_raw =
            ((msg[10] & 0xf0) >> 4) * 100 + (msg[10] & 0x0f) * 10 + ((msg[11] & 0xf0) >> 4);
        out->wind_gust_ms = gust_raw * 0.1f;
        out->wind_avg_ms = avg_raw * 0.1f;
        out->wind_dir_deg = (float)dir_raw;
        out->fields |= BresserFieldWind;
    }

    /* Rain counter, inverted BCD msg[12..14], only in rain frames. */
    if(out->frame_flags == 1 && type == 1) {
        uint8_t i12 = (uint8_t)~msg[12];
        uint8_t i13 = (uint8_t)~msg[13];
        uint8_t i14 = (uint8_t)~msg[14];
        if(bcd_nibbles_valid(i12, 2) && bcd_nibbles_valid(i13, 2) && bcd_nibbles_valid(i14, 2)) {
            int rain_raw = (i12 >> 4) * 100000 + (i12 & 0x0f) * 10000 + (i13 >> 4) * 1000 +
                           (i13 & 0x0f) * 100 + (i14 >> 4) * 10 + (i14 & 0x0f);
            out->rain_mm = rain_raw * 0.1f;
            out->fields |= BresserFieldRain;
        }
    }

    if(type == 3) { /* pool thermometer has no humidity */
        out->fields &= (uint8_t)~BresserFieldHumidity;
    }
    if(type == 2 || type == 4) { /* thermo/hygro and soil have no wind/UV */
        out->fields &= (uint8_t) ~(BresserFieldWind | BresserFieldUv);
    }
    if(type == 4 && (out->fields & BresserFieldHumidity)) {
        static const uint8_t moisture_map[16] = {
            0, 7, 13, 20, 27, 33, 40, 47, 53, 60, 67, 73, 80, 87, 93, 99};
        if(out->humidity >= 1 && out->humidity <= 16) {
            out->soil_moisture_pct = moisture_map[out->humidity - 1];
            out->fields &= (uint8_t)~BresserFieldHumidity;
            out->fields |= BresserFieldSoilMoisture;
        }
    }

    return (out->fields & ~BresserFieldBattery) != 0;
}

static bool decode_5in1(const uint8_t* msg, BresserReading* out) {
    for(unsigned col = 0; col < BRESSER_PACKET_LEN / 2; ++col) {
        if((msg[col] ^ msg[col + 13]) != 0xff) return false;
    }

    uint8_t bits_set = 0;
    for(uint8_t p = 14; p < BRESSER_PACKET_LEN; ++p) {
        uint8_t value = msg[p];
        while(value) {
            bits_set += value & 1;
            value >>= 1;
        }
    }
    if(bits_set != msg[13]) return false;

    memset(out, 0, sizeof(*out));
    out->protocol = BresserProtocol5in1;
    out->id = msg[14];
    out->sensor_type = msg[15] & 0x7f;
    out->channel = 0;
    out->startup = (msg[15] & 0x80) == 0;
    out->battery_ok = (msg[25] & 0x80) == 0;
    out->fields |= BresserFieldBattery;
    out->frame_flags = 0;

    if(bcd_nibbles_valid(msg[20], 2) && (msg[21] & 0x0f) <= 9) {
        int temp_raw = (msg[20] & 0x0f) + ((msg[20] & 0xf0) >> 4) * 10 + (msg[21] & 0x0f) * 100;
        if(msg[25] & 0x0f) temp_raw = -temp_raw;
        out->temp_c = temp_raw * 0.1f;
        out->fields |= BresserFieldTemp;
    }

    if(bcd_nibbles_valid(msg[22], 2)) {
        out->humidity = bcd_to_u8(msg[22]);
        out->fields |= BresserFieldHumidity;
    }

    int wind_dir_raw = ((msg[17] & 0xf0) >> 4) * 225;
    int gust_raw = ((msg[17] & 0x0f) << 8) + msg[16];
    int avg_raw = (msg[18] & 0x0f) + ((msg[18] & 0xf0) >> 4) * 10 + (msg[19] & 0x0f) * 100;
    out->wind_dir_deg = wind_dir_raw * 0.1f;
    out->wind_gust_ms = gust_raw * 0.1f;
    out->wind_avg_ms = avg_raw * 0.1f;
    out->fields |= BresserFieldWind;

    if(bcd_nibbles_valid(msg[23], 2) && bcd_nibbles_valid(msg[24], 2)) {
        int rain_raw = (msg[23] & 0x0f) + ((msg[23] & 0xf0) >> 4) * 10 + (msg[24] & 0x0f) * 100 +
                       ((msg[24] & 0xf0) >> 4) * 1000;
        out->rain_mm = rain_raw * 0.1f;
        out->fields |= BresserFieldRain;
    }

    /* Professional rain gauge (type 0x39..0x3b): rain counts are 2.5 mm. */
    if(out->sensor_type >= 0x39 && out->sensor_type <= 0x3b) {
        out->rain_mm *= 2.5f;
        out->fields &= (uint8_t) ~(BresserFieldHumidity | BresserFieldWind);
    }

    return (out->fields & ~BresserFieldBattery) != 0;
}

BresserProtocol
    bresser_decode_packet(const uint8_t packet[BRESSER_PACKET_LEN], BresserReading* out) {
    if(decode_6in1(packet, out)) return BresserProtocol6in1;
    if(decode_5in1(packet, out)) return BresserProtocol5in1;
    memset(out, 0, sizeof(*out));
    return BresserProtocolNone;
}

const char* bresser_protocol_name(BresserProtocol protocol) {
    switch(protocol) {
    case BresserProtocol5in1:
        return "5-in-1";
    case BresserProtocol6in1:
        return "6-in-1";
    default:
        return "?";
    }
}

const char* bresser_sensor_type_name(BresserProtocol protocol, uint8_t sensor_type) {
    if(protocol == BresserProtocol5in1) {
        if(sensor_type >= 0x39 && sensor_type <= 0x3b) return "Rain gauge";
        return "Weather station";
    }
    switch(sensor_type) {
    case 0:
        return "Weather station";
    case 1:
        return "Weather station";
    case 2:
        return "Thermo/hygro";
    case 3:
        return "Pool sensor";
    case 4:
        return "Soil sensor";
    case 5:
        return "Leak sensor";
    default:
        return "Unknown";
    }
}
