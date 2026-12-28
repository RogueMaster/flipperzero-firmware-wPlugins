// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#include "radiora_capture.h"

#include <string.h>

static uint8_t event_family(uint8_t type) {
    return type == 3u ? 1u : type;
}

static bool same_event(const RadioRaPacket* a, const RadioRaPacket* b) {
    // Capture-list heuristic, not a verified address or retry interpretation.
    return a->len == 10u && b->len == 10u &&
           event_family(a->pkt_type) == event_family(b->pkt_type) &&
           a->bytes[1] == b->bytes[1] &&
           (a->bytes[2] & 0x0Fu) == (b->bytes[2] & 0x0Fu) &&
           memcmp(&a->bytes[3], &b->bytes[3], 5) == 0;
}

static void increment_count(uint16_t* count) {
    if(*count < UINT16_MAX) (*count)++;
}

static void add_variant(RadioRaEvent* event, const RadioRaPacket* packet) {
    increment_count(&event->seen_count);
    for(uint8_t i = 0; i < event->variant_count; i++) {
        if(event->variants[i].len == packet->len &&
           memcmp(event->variants[i].bytes, packet->bytes, packet->len) == 0) {
            increment_count(&event->variant_seen[i]);
            return;
        }
    }
    if(event->variant_count == RADIORA_EVENT_VARIANTS) {
        increment_count(&event->overflow_count);
        return;
    }
    uint8_t index = event->variant_count++;
    event->variants[index] = *packet;
    event->variant_seen[index] = 1u;
}

bool radiora_capture_feed(
    RadioRaCapture* capture,
    const RadioRaPacket* packet,
    uint32_t now,
    uint32_t window_ticks) {
    capture->total_pkts++;
    if(!capture->raw && packet->len == 3u) return false;

    if(!capture->raw) {
        for(uint8_t offset = 0; offset < capture->count; offset++) {
            uint8_t index = (capture->head + RADIORA_EVENT_HISTORY - offset) %
                            RADIORA_EVENT_HISTORY;
            RadioRaEvent* event = &capture->events[index];
            if(now - event->first_tick <= window_ticks && same_event(&event->pkt, packet)) {
                add_variant(event, packet);
                return false;
            }
        }
    }

    uint8_t index = capture->count == 0 ? 0u :
                    (uint8_t)((capture->head + 1u) % RADIORA_EVENT_HISTORY);
    RadioRaEvent* event = &capture->events[index];
    memset(event, 0, sizeof(*event));
    event->pkt = *packet;
    event->first_tick = now;
    add_variant(event, packet);
    capture->head = index;
    if(capture->count < RADIORA_EVENT_HISTORY) capture->count++;
    return true;
}

const RadioRaEvent* radiora_capture_get(const RadioRaCapture* capture, uint8_t offset) {
    if(offset >= capture->count) return NULL;
    uint8_t index = (capture->head + RADIORA_EVENT_HISTORY - offset) % RADIORA_EVENT_HISTORY;
    return &capture->events[index];
}

bool radiora_is_status_packet(const RadioRaPacket* pkt) {
    if(pkt->len != 10u) return false;
    uint8_t op = pkt->bytes[3];
    return op == 0x01u || op == 0x11u || op == 0x21u || op == 0x31u;
}

bool radiora_packet_is_on(const RadioRaPacket* pkt) {
    if(pkt->len != 10u) return false;
    uint8_t op = pkt->bytes[3];
    if(op == 0x01u || op == 0x21u || op == 0x91u) return true;
    if(op == 0x45u) return pkt->bytes[5] > 0u;
    if(op == 0x99u) return pkt->bytes[7] > 0u;
    return false;
}

bool radiora_build_dim_command(
    const RadioRaPacket* source,
    uint8_t level,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    if(source->len != 10u || !source->checksum_ok) return false;
    uint8_t op = source->bytes[3];
    uint8_t wire_level = radiora_level_to_wire(level);

    if(radiora_is_status_packet(source)) {
        out_header[0] = 0x19u;
        out_header[1] = source->bytes[1];
        out_header[2] = 0x04u;
        out_payload[0] = level > 0u ? 0x45u : 0x55u;
        out_payload[1] = source->bytes[7]; // dimmer address from Pay[4]
        out_payload[2] = wire_level;
        out_payload[3] = 0x10u;
        out_payload[4] = 0x46u;
        return true;
    }

    if((source->pkt_type == 1u || source->pkt_type == 3u) && (op == 0x45u || op == 0x55u)) {
        out_header[0] = 0x19u;
        out_header[1] = source->bytes[1];
        out_header[2] = (uint8_t)(source->bytes[2] & 0x0Fu);
        out_payload[0] = level > 0u ? 0x45u : 0x55u;
        out_payload[1] = source->bytes[4];
        out_payload[2] = wire_level;
        out_payload[3] = source->bytes[6];
        out_payload[4] = source->bytes[7];
        return true;
    }

    if((source->pkt_type == 1u || source->pkt_type == 3u) && op == 0x99u) {
        out_header[0] = 0x19u;
        out_header[1] = source->bytes[1];
        out_header[2] = 0x04u;
        out_payload[0] = level > 0u ? 0x45u : 0x55u;
        out_payload[1] = (uint8_t)(source->bytes[4] & 0xF3u);
        out_payload[2] = wire_level;
        out_payload[3] = 0x10u;
        out_payload[4] = 0x46u;
        return true;
    }

    return false;
}

bool radiora_build_timed_command(
    const RadioRaPacket* source,
    bool is_delay,
    uint8_t seconds,
    uint8_t linear_level,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    RadioRaDevice dev;
    if(!radiora_device_from_packet(source, NULL, &dev) || dev.is_btn) return false;
    return radiora_device_build_timed_command(
        &dev, is_delay, seconds, linear_level, out_header, out_payload);
}

bool radiora_build_command_variant(
    const RadioRaPacket* source,
    bool turn_on,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    if(radiora_build_dim_command(source, turn_on ? 0xFFu : 0x00u, out_header, out_payload)) {
        return true;
    }
    if(source->len != 10u || !source->checksum_ok) return false;
    if(source->pkt_type != 1u && source->pkt_type != 3u) return false;
    uint8_t op = source->bytes[3];

    // Master control-panel button command (91/A1) -> toggle ON (91) / OFF (A1)
    if(op == 0x91u || op == 0xA1u) {
        out_header[0] = 0x19u;
        out_header[1] = source->bytes[1];
        out_header[2] = (uint8_t)(source->bytes[2] & 0x0Fu);
        out_payload[0] = turn_on ? 0x91u : 0xA1u;
        memcpy(&out_payload[1], &source->bytes[4], 4);
        return true;
    }

    return false;
}
