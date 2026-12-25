/* RADIAN-Protokoll: Abfrage bauen, Antwort dekodieren. Ohne Flipper-Abhaengigkeiten.
 * Portiert aus genestealer/everblu-meters-esp8266-improved (MIT), siehe LICENSE. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RADIAN_REQUEST_LEN    39
#define RADIAN_ACK_LEN        18
#define RADIAN_DATA_LEN       124
#define RADIAN_HISTORY_MONTHS 13
/* 12 Bit pro Byte in der Luft (1 Start, 8 Daten, 3 Stop), 4-fach ueberabgetastet */
#define RADIAN_RAW_LEN(bytes) ((((bytes) * 12) / 8 + 1) * 4)

typedef struct {
    uint32_t liters;
    uint8_t battery_months;
    uint8_t read_counter;
    uint8_t hour_start;
    uint8_t hour_end;
    bool clock_valid;
    uint8_t day, month, year, hour, minute, second;
    char type[12];
    bool history_valid;
    uint32_t history[RADIAN_HISTORY_MONTHS]; /* aeltester Monat zuerst */
} RadianReading;

typedef enum {
    RadianParseOk,
    RadianParseCrc,
    RadianParseWrongMeter,
} RadianParseResult;

uint16_t radian_crc(const uint8_t* data, size_t len);
void radian_build_request(uint8_t out[RADIAN_REQUEST_LEN], uint8_t year, uint32_t serial);
size_t radian_decode(const uint8_t* raw, size_t raw_len, uint8_t* out, size_t out_max);
RadianParseResult radian_parse(
    const uint8_t* frame,
    size_t len,
    uint8_t year,
    uint32_t serial,
    RadianReading* out);

