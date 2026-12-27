// 433 MHz weather sensors: the cheap outdoor thermometers that send their reading every
// minute or so as on-off pulses. Three common kinds are decoded, each a port of the
// decoder in Flipper's Weather Station app (flipperdevices/flipperzero-good-faps,
// weather_station/protocols, GPL-3.0), which in turn follow rtl_433's descriptions:
//
//   Nexus-TH       Nexus, FreeTec NC-7345, Solight TE82S, TFA 30.3209.02 and many more
//   Acurite 606TX  temperature only
//   GT-WT-02       Globaltronics (ALDI), Lidl Auriol
//
// All three say a bit with the gap after a short pulse. Pure C with no Flipper
// dependencies, so it can be unit-tested on a host.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MT_WX_PROTOCOLS   3
#define MT_WX_NO_CHANNEL  0
#define MT_WX_NO_HUMIDITY 0xFF

typedef struct {
    uint8_t protocol; // an index for mt_wx_protocol_name
    uint8_t id; // the sensor's own, new each time its battery is changed
    uint8_t channel; // 1..3 as its switch says, or MT_WX_NO_CHANNEL
    bool battery_low;
    int16_t temperature_c10; // tenths of a degree Celsius
    uint8_t humidity; // percent, or MT_WX_NO_HUMIDITY
} MtWxReading;

typedef struct {
    uint8_t step;
    uint8_t count;
    uint32_t last_pulse;
    uint64_t data;
} MtWxDecoderState;

typedef struct {
    MtWxDecoderState state[MT_WX_PROTOCOLS];
} MtWxDecoder;

void mt_wx_reset(MtWxDecoder* decoder);

// One edge-to-edge stretch of the radio's output: its level and how long it lasted, in
// microseconds. True when that completed a reading, which is then in *reading. (A sensor
// repeats itself several times: so does this.)
bool mt_wx_feed(MtWxDecoder* decoder, bool level, uint32_t duration_us, MtWxReading* reading);

const char* mt_wx_protocol_name(uint8_t protocol);
