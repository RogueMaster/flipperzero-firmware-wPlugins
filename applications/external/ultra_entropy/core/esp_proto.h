/*
 * UART protocol between the Flipper and the ESP32-S2 Wi-Fi board.
 * Shared by the Flipper app and the board's firmware (esp32/), and tested
 * on the host on corrupted and truncated input.
 *
 *   frame: A5 5A | type (1) | seq (1) | len (2, LE) | payload | crc (2, LE)
 *
 * The CRC is CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) over type, seq,
 * len and payload. The parser takes a byte stream, finds frames, drops
 * anything with a bad length or CRC and resynchronises on the next A5 5A,
 * including one that sat inside a rejected frame.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ESP_PROTO_VERSION     1u
#define ESP_PROTO_SYNC0       0xA5u
#define ESP_PROTO_SYNC1       0x5Au
#define ESP_PROTO_HEADER      6u /* sync, type, seq, len */
#define ESP_PROTO_MAX_PAYLOAD 160u
#define ESP_PROTO_MAX_FRAME   (ESP_PROTO_HEADER + ESP_PROTO_MAX_PAYLOAD + 2u)

#define ESP_BAUD_MAIN     230400u
#define ESP_BAUD_FALLBACK 115200u

typedef enum {
    EspHello = 0x01, /* Flipper -> ESP: u8 protocol version */
    EspHelloAck = 0x02, /* ESP -> Flipper: EspHelloInfo */
    EspStart = 0x03, /* Flipper -> ESP: EspStartCmd */
    EspStop = 0x04, /* Flipper -> ESP: empty */
    EspRng = 0x10, /* ESP -> Flipper: noise (1), counter (4, LE), random bytes */
    EspRaw = 0x11, /* ESP -> Flipper: channel (1), samples of ESP_RAW_SAMPLE bytes */
    EspStatus = 0x12, /* ESP -> Flipper: EspStatusInfo */
} EspFrameType;

/* What feeds the ESP32-S2 hardware RNG right now. Without either, its
 * output is pseudo-random and must not be credited. */
typedef enum {
    EspNoiseNone = 0,
    EspNoiseWifi = 1, /* Wi-Fi receiving (promiscuous, no transmit) */
    EspNoiseAdc = 2, /* bootloader_random_enable(): SAR ADC noise */
    EspNoiseCount,
} EspNoise;

/* Which noise source the Flipper asks the board to run. */
typedef enum {
    EspModeWifi = 0,
    EspModeAdc = 1,
    EspModeCount,
} EspMode;

#define ESP_START_RNG 0x01u /* send RNG frames */
#define ESP_START_RAW 0x02u /* send RAW frames (Wi-Fi mode only) */

#define ESP_CAP_RNG 0x01u
#define ESP_CAP_RAW 0x02u
#define ESP_CAP_ADC 0x04u
#define ESP_CHIP_S2 2u

/* RNG frame: random bytes per frame */
#define ESP_RNG_BYTES       32u
/* RAW frame: rssi (i8), noise floor (i8), arrival time in us (u16, LE) */
#define ESP_RAW_SAMPLE      4u
#define ESP_RAW_MAX_SAMPLES ((ESP_PROTO_MAX_PAYLOAD - 1u) / ESP_RAW_SAMPLE)

typedef struct {
    uint8_t proto;
    uint8_t chip;
    uint8_t caps;
    uint16_t fw_version; /* major << 8 | minor */
} EspHelloInfo;

typedef struct {
    uint8_t mask; /* ESP_START_* */
    uint8_t mode; /* EspMode */
} EspStartCmd;

typedef struct {
    uint8_t noise; /* EspNoise */
    uint8_t channel; /* Wi-Fi channel, 0 if off */
    uint32_t free_heap;
    uint32_t frames_seen; /* Wi-Fi frames received since START */
    uint32_t errors;
} EspStatusInfo;

typedef struct {
    uint8_t type;
    uint8_t seq;
    uint16_t len;
    uint8_t payload[ESP_PROTO_MAX_PAYLOAD];
} EspFrame;

uint16_t esp_crc16(const uint8_t* data, size_t len, uint16_t crc);

/* Encode a frame into out (at least ESP_PROTO_MAX_FRAME bytes). Returns
 * the frame length, 0 if the payload is too long. */
size_t esp_frame_encode(uint8_t type, uint8_t seq, const void* payload, size_t len, uint8_t* out);

/* ---- Streaming parser ------------------------------------------------- */

typedef struct {
    uint8_t buf[ESP_PROTO_MAX_FRAME];
    size_t have;
    uint32_t frames;
    uint32_t bad_crc;
    uint32_t bad_len;
    uint32_t skipped; /* bytes dropped looking for a sync */
} EspParser;

void esp_parser_init(EspParser* p);

/* Feed bytes. Calls on_frame for every valid frame. Returns the number of
 * frames found. */
typedef void (*EspFrameCallback)(const EspFrame* frame, void* context);
uint32_t esp_parser_feed(
    EspParser* p,
    const uint8_t* data,
    size_t len,
    EspFrameCallback on_frame,
    void* context);

/* ---- Payloads --------------------------------------------------------- */

size_t esp_hello_ack_encode(const EspHelloInfo* h, uint8_t* out);
bool esp_hello_ack_decode(const EspFrame* f, EspHelloInfo* h);
size_t esp_status_encode(const EspStatusInfo* s, uint8_t* out);
bool esp_status_decode(const EspFrame* f, EspStatusInfo* s);
bool esp_start_decode(const EspFrame* f, EspStartCmd* c);

/* RNG frame payload: noise, counter, bytes. */
typedef struct {
    uint8_t noise;
    uint32_t counter;
    const uint8_t* bytes;
    size_t len;
} EspRngView;
bool esp_rng_decode(const EspFrame* f, EspRngView* v);

/* ---- Credit gate for S8 ------------------------------------------------ */

/* The board's RNG output is creditable only while a noise source runs,
 * and only if it has run without a gap: this frame and the previous one
 * both carry WIFI or ADC, and the counter advanced by exactly one (no
 * frame lost, no reboot in between). */
typedef struct {
    bool have_prev;
    uint8_t prev_noise;
    uint32_t prev_counter;
} EspRngGate;

void esp_rng_gate_reset(EspRngGate* g);
bool esp_rng_gate(EspRngGate* g, uint8_t noise, uint32_t counter);

const char* esp_noise_name(uint8_t noise);
