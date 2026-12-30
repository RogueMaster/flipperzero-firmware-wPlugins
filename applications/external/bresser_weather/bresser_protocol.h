/*
 * Bresser 5-in-1 / 6-in-1 868 MHz weather sensor protocol decoding.
 *
 * The sensors transmit FSK-PCM (NRZ) at 8.21 kBaud:
 *   0xAA * 5, 0x2D, 0xD4, 26 payload bytes
 *
 * This module contains no hardware dependencies so it can be unit-tested
 * on a PC.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define BRESSER_PACKET_LEN 26

typedef enum {
    BresserProtocolNone = 0,
    BresserProtocol5in1,
    BresserProtocol6in1,
} BresserProtocol;

typedef enum {
    BresserFieldTemp = (1 << 0),
    BresserFieldHumidity = (1 << 1),
    BresserFieldWind = (1 << 2),
    BresserFieldRain = (1 << 3),
    BresserFieldUv = (1 << 4),
    BresserFieldSoilMoisture = (1 << 5),
    BresserFieldBattery = (1 << 6),
} BresserField;

typedef struct {
    uint32_t id;
    BresserProtocol protocol;
    uint8_t sensor_type;
    uint8_t channel;
    bool startup;
    bool battery_ok;
    uint8_t frame_flags;
    uint8_t fields;

    float temp_c;
    uint8_t humidity;
    float wind_avg_ms;
    float wind_gust_ms;
    float wind_dir_deg;
    float rain_mm;
    float uv;
    uint8_t soil_moisture_pct;
} BresserReading;

/* Decode a 26-byte packet. Returns protocol on success, None on failure. */
BresserProtocol
    bresser_decode_packet(const uint8_t packet[BRESSER_PACKET_LEN], BresserReading* out);

const char* bresser_protocol_name(BresserProtocol protocol);
const char* bresser_sensor_type_name(BresserProtocol protocol, uint8_t sensor_type);
