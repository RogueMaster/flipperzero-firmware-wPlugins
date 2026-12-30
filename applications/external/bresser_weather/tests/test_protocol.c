#include "../bresser_protocol.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t frame_6in1[BRESSER_PACKET_LEN] = {
    0x5e, 0xaa, 0x18, 0x80, 0x02, 0xc3, 0x18, 0xfa, 0x8f, 0xfb, 0x27, 0x68, 0x11,
    0x84, 0x81, 0xff, 0xf0, 0x72, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t frame_5in1[BRESSER_PACKET_LEN] = {
    0xed, 0xee, 0x46, 0xff, 0xff, 0xff, 0xef, 0x9f, 0xff, 0x8b, 0x7d, 0xeb, 0xff,
    0x12, 0x11, 0xb9, 0x00, 0x00, 0x00, 0x10, 0x60, 0x00, 0x74, 0x82, 0x14, 0x00,
};

static const uint8_t frame_5in1_full[BRESSER_PACKET_LEN] = {
    0xed, 0x93, 0x7f, 0xff, 0x0f, 0xff, 0xef, 0xb8, 0xfe, 0x7d, 0xbf, 0xff, 0xff,
    0x12, 0x6c, 0x80, 0x00, 0xf0, 0x00, 0x10, 0x47, 0x01, 0x82, 0x40, 0x00, 0x00,
};

static uint16_t lfsr_digest16(const uint8_t* message, unsigned bytes, uint16_t gen, uint16_t key) {
    uint16_t sum = 0;
    for(unsigned k = 0; k < bytes; ++k) {
        uint8_t data = message[k];
        for(int i = 7; i >= 0; --i) {
            if((data >> i) & 1) sum ^= key;
            key = (key & 1) ? (uint16_t)((key >> 1) ^ gen) : (uint16_t)(key >> 1);
        }
    }
    return sum;
}

static void build_frame_from_body(uint8_t msg[BRESSER_PACKET_LEN]) {
    uint16_t digest = lfsr_digest16(&msg[2], 15, 0x8810, 0x5412);
    msg[0] = (uint8_t)(digest >> 8);
    msg[1] = (uint8_t)(digest & 0xff);
    unsigned sum = 0;
    for(int i = 2; i <= 16; ++i)
        sum += msg[i];
    msg[17] = (uint8_t)(0xff - (sum & 0xff));
    for(int i = 18; i < BRESSER_PACKET_LEN; ++i)
        msg[i] = 0;
}

int main(void) {
    BresserReading reading;

    /* Known 6-in-1 temperature/humidity frame. */
    BresserProtocol proto = bresser_decode_packet(frame_6in1, &reading);
    printf(
        "6in1: proto=%s id=%08lx type=%u ch=%u T=%.1f H=%u wind=%.1f/%.1f dir=%.1f UV=%.1f fields=0x%02x\n",
        bresser_protocol_name(proto),
        (unsigned long)reading.id,
        reading.sensor_type,
        reading.channel,
        (double)reading.temp_c,
        reading.humidity,
        (double)reading.wind_avg_ms,
        (double)reading.wind_gust_ms,
        (double)reading.wind_dir_deg,
        (double)reading.uv,
        reading.fields);
    assert(proto == BresserProtocol6in1);
    assert(reading.id == 0x188002c3);
    assert(reading.sensor_type == 1);
    assert(reading.channel == 0);
    assert(reading.temp_c > 11.7f && reading.temp_c < 11.9f);
    assert(reading.humidity == 81);
    assert(reading.fields & BresserFieldTemp);
    assert(reading.fields & BresserFieldHumidity);
    assert(reading.fields & BresserFieldWind);
    assert(reading.wind_gust_ms > 5.6f && reading.wind_gust_ms < 5.8f);
    assert(reading.wind_avg_ms > 3.9f && reading.wind_avg_ms < 4.1f);
    assert(reading.wind_dir_deg == 276.0f);

    /* This station has no UV sensor: 0xff/0xf0 must not become UV 0.0. */
    assert(!(reading.fields & BresserFieldUv));

    /* Same frame with UV = 1.2 (inverted BCD: 0xFE/0xD0). */
    uint8_t uv_frame[BRESSER_PACKET_LEN];
    memcpy(uv_frame, frame_6in1, sizeof(uv_frame));
    uv_frame[15] = 0xFE; /* ~0x01 -> tens */
    uv_frame[16] = 0xD0; /* ~0x2x -> ones, flags 0 */
    build_frame_from_body(uv_frame);
    proto = bresser_decode_packet(uv_frame, &reading);
    assert(proto == BresserProtocol6in1);
    assert(reading.fields & BresserFieldUv);
    assert(reading.uv > 1.19f && reading.uv < 1.21f);
    printf("uv frame: UV=%.1f fields=0x%02x\n", (double)reading.uv, reading.fields);

    /* Newer UV-less stations send 0xBB/0xB0 (~0x44/~0x4x -> bogus 44.4). */
    memcpy(uv_frame, frame_6in1, sizeof(uv_frame));
    uv_frame[15] = 0xBB;
    uv_frame[16] = 0xB0;
    build_frame_from_body(uv_frame);
    proto = bresser_decode_packet(uv_frame, &reading);
    assert(proto == BresserProtocol6in1);
    assert(!(reading.fields & BresserFieldUv));

    /* Invalid low BCD nibble in UV (0x70 -> ~0x8F) must be rejected. */
    memcpy(uv_frame, frame_6in1, sizeof(uv_frame));
    uv_frame[15] = 0x70;
    uv_frame[16] = 0xF0;
    build_frame_from_body(uv_frame);
    proto = bresser_decode_packet(uv_frame, &reading);
    assert(proto == BresserProtocol6in1);
    assert(!(reading.fields & BresserFieldUv));

    /* Invalid BCD nibble in wind speed must not set the wind field. */
    uint8_t bad_wind[BRESSER_PACKET_LEN];
    memcpy(bad_wind, frame_6in1, sizeof(bad_wind));
    bad_wind[7] = 0x70; /* ~0x8F has an invalid low nibble */
    build_frame_from_body(bad_wind);
    proto = bresser_decode_packet(bad_wind, &reading);
    assert(proto == BresserProtocol6in1);
    assert(!(reading.fields & BresserFieldWind));
    assert(reading.fields & BresserFieldTemp);

    /* Invalid BCD nibble in wind direction must not set the wind field. */
    memcpy(bad_wind, frame_6in1, sizeof(bad_wind));
    bad_wind[10] = 0xAA;
    build_frame_from_body(bad_wind);
    proto = bresser_decode_packet(bad_wind, &reading);
    assert(proto == BresserProtocol6in1);
    assert(!(reading.fields & BresserFieldWind));

    /* Invalid BCD nibble in rain must not set the rain field. */
    uint8_t bad_rain[BRESSER_PACKET_LEN];
    memcpy(bad_rain, frame_6in1, sizeof(bad_rain));
    bad_rain[16] = 0xF1; /* rain frame flag */
    bad_rain[12] = 0x70; /* ~0x8F has an invalid low nibble */
    build_frame_from_body(bad_rain);
    proto = bresser_decode_packet(bad_rain, &reading);
    assert(proto == BresserProtocol6in1);
    assert(!(reading.fields & BresserFieldRain));
    assert(reading.fields & BresserFieldWind);

    /* Rain frames carry rain digits where the battery flag otherwise is: a rain
     * total of 23.6 mm must not be reported as a low battery. */
    uint8_t rain[BRESSER_PACKET_LEN];
    memcpy(rain, frame_6in1, sizeof(rain));
    rain[12] = 0xFF;
    rain[13] = (uint8_t)~0x02;
    rain[14] = (uint8_t)~0x36;
    rain[15] = 0xFF;
    rain[16] = 0xF1;
    build_frame_from_body(rain);
    proto = bresser_decode_packet(rain, &reading);
    assert(proto == BresserProtocol6in1);
    assert(reading.fields == (BresserFieldWind | BresserFieldRain));
    assert(reading.rain_mm > 23.5f && reading.rain_mm < 23.7f);

    /* Temperature frames do carry it: set means OK, clear means low. */
    memcpy(rain, frame_6in1, sizeof(rain));
    rain[13] |= 0x02;
    build_frame_from_body(rain);
    assert(bresser_decode_packet(rain, &reading) == BresserProtocol6in1);
    assert((reading.fields & BresserFieldBattery) && reading.battery_ok);
    rain[13] &= (uint8_t)~0x02;
    build_frame_from_body(rain);
    assert(bresser_decode_packet(rain, &reading) == BresserProtocol6in1);
    assert((reading.fields & BresserFieldBattery) && !reading.battery_ok);

    /* 6-in-1 sensor-type variants: temp/humidity data with type-specific flags. */
    uint8_t type_frame[BRESSER_PACKET_LEN];

    memcpy(type_frame, frame_6in1, sizeof(type_frame));
    type_frame[6] = 0x20; /* thermo/hygro, channel 0, startup bit clear */
    build_frame_from_body(type_frame);
    proto = bresser_decode_packet(type_frame, &reading);
    assert(proto == BresserProtocol6in1);
    assert(reading.sensor_type == 2);
    assert(
        (reading.fields & (BresserFieldTemp | BresserFieldHumidity)) ==
        (BresserFieldTemp | BresserFieldHumidity));
    assert(!(reading.fields & (BresserFieldWind | BresserFieldUv)));

    memcpy(type_frame, frame_6in1, sizeof(type_frame));
    type_frame[6] = 0x30; /* pool thermometer, channel 0 */
    build_frame_from_body(type_frame);
    proto = bresser_decode_packet(type_frame, &reading);
    assert(proto == BresserProtocol6in1);
    assert(reading.sensor_type == 3);
    assert(reading.fields & BresserFieldTemp);
    assert(!(reading.fields & (BresserFieldHumidity | BresserFieldWind)));

    memcpy(type_frame, frame_6in1, sizeof(type_frame));
    type_frame[6] = 0x40; /* soil sensor, channel 0 */
    type_frame[14] = 0x08; /* moisture index 8 -> 47% */
    build_frame_from_body(type_frame);
    proto = bresser_decode_packet(type_frame, &reading);
    assert(proto == BresserProtocol6in1);
    assert(reading.sensor_type == 4);
    assert(reading.fields & BresserFieldSoilMoisture);
    assert(reading.soil_moisture_pct == 47);
    assert(!(reading.fields & (BresserFieldHumidity | BresserFieldWind | BresserFieldUv)));

    memcpy(type_frame, frame_6in1, sizeof(type_frame));
    type_frame[6] = 0x50; /* leak sensor, channel 0 */
    build_frame_from_body(type_frame);
    proto = bresser_decode_packet(type_frame, &reading);
    assert(proto == BresserProtocol6in1);
    assert(reading.sensor_type == 5);
    assert(reading.fields & (BresserFieldTemp | BresserFieldHumidity));
    assert(!(reading.fields & BresserFieldWind));

    /* A valid-digest 6-in-1 frame with no usable fields is rejected. */
    uint8_t zero_fields[BRESSER_PACKET_LEN];
    memcpy(zero_fields, frame_6in1, sizeof(zero_fields));
    zero_fields[7] = 0x00;
    zero_fields[8] = 0x00;
    zero_fields[9] = 0x00;
    zero_fields[10] = 0xAA;
    zero_fields[11] = 0x00;
    zero_fields[12] = 0xFF;
    zero_fields[13] = 0x8F;
    zero_fields[14] = 0xFF;
    zero_fields[15] = 0x00;
    zero_fields[16] = 0xF0;
    build_frame_from_body(zero_fields);
    assert(bresser_decode_packet(zero_fields, &reading) == BresserProtocolNone);

    /* Known normal 5-in-1 weather station frame (rtl_433 reference). */
    proto = bresser_decode_packet(frame_5in1_full, &reading);
    assert(proto == BresserProtocol5in1);
    assert(reading.id == 0x6c);
    assert(reading.sensor_type == 0);
    assert(reading.temp_c > 14.6f && reading.temp_c < 14.8f);
    assert(reading.humidity == 82);
    assert(reading.rain_mm > 3.9f && reading.rain_mm < 4.1f);
    assert(reading.fields & BresserFieldWind);
    assert(reading.wind_dir_deg > 337.4f && reading.wind_dir_deg < 337.6f);

    /* Known 5-in-1 professional rain gauge frame. */
    proto = bresser_decode_packet(frame_5in1, &reading);
    printf(
        "5in1: proto=%s id=%02lx type=0x%02x T=%.1f rain=%.1f fields=0x%02x\n",
        bresser_protocol_name(proto),
        (unsigned long)reading.id,
        reading.sensor_type,
        (double)reading.temp_c,
        (double)reading.rain_mm,
        reading.fields);
    assert(proto == BresserProtocol5in1);
    assert(reading.id == 0x11);
    assert(reading.sensor_type == 0x39);
    assert(reading.temp_c > 5.9f && reading.temp_c < 6.1f);
    assert(reading.rain_mm > 370.4f && reading.rain_mm < 370.6f);
    assert(!(reading.fields & BresserFieldWind));
    assert(!(reading.fields & BresserFieldHumidity));

    /* Corrupted frames must be rejected. */
    uint8_t broken[BRESSER_PACKET_LEN];
    memcpy(broken, frame_6in1, sizeof(broken));
    broken[3] ^= 1;
    assert(bresser_decode_packet(broken, &reading) == BresserProtocolNone);
    memcpy(broken, frame_5in1, sizeof(broken));
    broken[20] ^= 1;
    assert(bresser_decode_packet(broken, &reading) == BresserProtocolNone);

    printf("All protocol tests passed.\n");
    return 0;
}
