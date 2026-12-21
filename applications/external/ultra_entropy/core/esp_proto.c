/* UART protocol with the ESP32-S2 board. No platform dependencies.
 * SPDX-License-Identifier: MIT */
#include "esp_proto.h"

#include <string.h>

static void put_u16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_u32(uint8_t* p, uint32_t v) {
    for(int i = 0; i < 4; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

static uint16_t get_u16(const uint8_t* p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t get_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

uint16_t esp_crc16(const uint8_t* data, size_t len, uint16_t crc) {
    for(size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for(int b = 0; b < 8; b++) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

size_t esp_frame_encode(uint8_t type, uint8_t seq, const void* payload, size_t len, uint8_t* out) {
    if(len > ESP_PROTO_MAX_PAYLOAD) return 0;
    out[0] = ESP_PROTO_SYNC0;
    out[1] = ESP_PROTO_SYNC1;
    out[2] = type;
    out[3] = seq;
    put_u16(out + 4, (uint16_t)len);
    if(len) memcpy(out + ESP_PROTO_HEADER, payload, len);
    const uint16_t crc = esp_crc16(out + 2, ESP_PROTO_HEADER - 2u + len, 0xFFFFu);
    put_u16(out + ESP_PROTO_HEADER + len, crc);
    return ESP_PROTO_HEADER + len + 2u;
}

/* ---- Parser -------------------------------------------------------------- */

void esp_parser_init(EspParser* p) {
    memset(p, 0, sizeof(*p));
}

/* Drop the first n bytes of the buffer. */
static void consume(EspParser* p, size_t n) {
    if(n >= p->have) {
        p->have = 0;
        return;
    }
    memmove(p->buf, p->buf + n, p->have - n);
    p->have -= n;
}

/* Skip to the next possible sync at or after offset `from`. */
static void resync(EspParser* p, size_t from) {
    size_t i = from;
    while(i < p->have) {
        if(p->buf[i] == ESP_PROTO_SYNC0 &&
           (i + 1 >= p->have || p->buf[i + 1] == ESP_PROTO_SYNC1)) {
            break;
        }
        i++;
    }
    p->skipped += (uint32_t)i;
    consume(p, i);
}

/* Try to take one frame off the front of the buffer. Returns 1 on a frame,
 * 0 if more bytes are needed, -1 if the front was rejected. */
static int try_frame(EspParser* p, EspFrame* f) {
    if(p->have < 2) {
        if(p->have == 1 && p->buf[0] != ESP_PROTO_SYNC0) {
            resync(p, 0);
            return -1;
        }
        return 0;
    }
    if(p->buf[0] != ESP_PROTO_SYNC0 || p->buf[1] != ESP_PROTO_SYNC1) {
        resync(p, 1);
        return -1;
    }
    if(p->have < ESP_PROTO_HEADER) return 0;
    const uint16_t len = get_u16(p->buf + 4);
    if(len > ESP_PROTO_MAX_PAYLOAD) {
        p->bad_len++;
        resync(p, 1);
        return -1;
    }
    const size_t total = ESP_PROTO_HEADER + len + 2u;
    if(p->have < total) return 0;
    const uint16_t crc = esp_crc16(p->buf + 2, ESP_PROTO_HEADER - 2u + len, 0xFFFFu);
    if(crc != get_u16(p->buf + ESP_PROTO_HEADER + len)) {
        p->bad_crc++;
        resync(p, 1);
        return -1;
    }
    f->type = p->buf[2];
    f->seq = p->buf[3];
    f->len = len;
    memcpy(f->payload, p->buf + ESP_PROTO_HEADER, len);
    consume(p, total);
    p->frames++;
    return 1;
}

uint32_t esp_parser_feed(
    EspParser* p,
    const uint8_t* data,
    size_t len,
    EspFrameCallback on_frame,
    void* context) {
    uint32_t found = 0;
    EspFrame f;
    while(len) {
        size_t n = sizeof(p->buf) - p->have;
        if(n > len) n = len;
        memcpy(p->buf + p->have, data, n);
        p->have += n;
        data += n;
        len -= n;
        for(;;) {
            const int r = try_frame(p, &f);
            if(r == 0) break;
            if(r == 1) {
                found++;
                if(on_frame) on_frame(&f, context);
            }
        }
    }
    memset(&f, 0, sizeof(f));
    return found;
}

/* ---- Payloads --------------------------------------------------------------- */

size_t esp_hello_ack_encode(const EspHelloInfo* h, uint8_t* out) {
    out[0] = h->proto;
    out[1] = h->chip;
    out[2] = h->caps;
    put_u16(out + 3, h->fw_version);
    return 5;
}

bool esp_hello_ack_decode(const EspFrame* f, EspHelloInfo* h) {
    if(f->type != EspHelloAck || f->len < 5) return false;
    h->proto = f->payload[0];
    h->chip = f->payload[1];
    h->caps = f->payload[2];
    h->fw_version = get_u16(f->payload + 3);
    return true;
}

size_t esp_status_encode(const EspStatusInfo* s, uint8_t* out) {
    out[0] = s->noise;
    out[1] = s->channel;
    put_u32(out + 2, s->free_heap);
    put_u32(out + 6, s->frames_seen);
    put_u32(out + 10, s->errors);
    return 14;
}

bool esp_status_decode(const EspFrame* f, EspStatusInfo* s) {
    if(f->type != EspStatus || f->len < 14) return false;
    s->noise = f->payload[0];
    s->channel = f->payload[1];
    s->free_heap = get_u32(f->payload + 2);
    s->frames_seen = get_u32(f->payload + 6);
    s->errors = get_u32(f->payload + 10);
    return true;
}

bool esp_start_decode(const EspFrame* f, EspStartCmd* c) {
    if(f->type != EspStart || f->len < 2) return false;
    c->mask = f->payload[0];
    c->mode = f->payload[1];
    return c->mode < EspModeCount;
}

bool esp_rng_decode(const EspFrame* f, EspRngView* v) {
    if(f->type != EspRng || f->len < 5) return false;
    v->noise = f->payload[0];
    v->counter = get_u32(f->payload + 1);
    v->bytes = f->payload + 5;
    v->len = f->len - 5u;
    return true;
}

/* ---- Credit gate ------------------------------------------------------------- */

static bool noise_on(uint8_t noise) {
    return noise == EspNoiseWifi || noise == EspNoiseAdc;
}

void esp_rng_gate_reset(EspRngGate* g) {
    g->have_prev = false;
    g->prev_noise = EspNoiseNone;
    g->prev_counter = 0;
}

bool esp_rng_gate(EspRngGate* g, uint8_t noise, uint32_t counter) {
    const bool ok = g->have_prev && noise_on(g->prev_noise) && noise_on(noise) &&
                    counter == g->prev_counter + 1u;
    g->have_prev = true;
    g->prev_noise = noise;
    g->prev_counter = counter;
    return ok;
}

const char* esp_noise_name(uint8_t noise) {
    switch(noise) {
    case EspNoiseNone:
        return "none";
    case EspNoiseWifi:
        return "Wi-Fi";
    case EspNoiseAdc:
        return "ADC";
    default:
        return "?";
    }
}
