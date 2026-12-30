// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#pragma once

#include "radiora_protocol.h"

#define RADIORA_EVENT_HISTORY  24u
#define RADIORA_EVENT_VARIANTS 32u

typedef struct {
    RadioRaPacket pkt;
    RadioRaPacket variants[RADIORA_EVENT_VARIANTS];
    uint16_t variant_seen[RADIORA_EVENT_VARIANTS];
    uint8_t variant_count;
    uint16_t seen_count;
    uint16_t overflow_count;
    uint32_t first_tick;
} RadioRaEvent;

typedef struct {
    RadioRaEvent events[RADIORA_EVENT_HISTORY];
    uint8_t count;
    uint8_t head;
    uint32_t total_pkts;
    bool raw;
} RadioRaCapture;

// Returns true only when a new list entry is added.
bool radiora_capture_feed(
    RadioRaCapture* capture,
    const RadioRaPacket* packet,
    uint32_t now,
    uint32_t window_ticks);
const RadioRaEvent* radiora_capture_get(const RadioRaCapture* capture, uint8_t offset);
// Build an ON/OFF 4-frame command (header + payload) from any captured status packet
// (01/11/21/31 -> direct 45/55), direct command (45/55), or master command (91/A1).
bool radiora_build_command_variant(
    const RadioRaPacket* source,
    bool turn_on,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
// Lutron dim level byte is nibble-swapped relative to our low-nibble-first byte packing.
static inline uint8_t radiora_level_from_wire(uint8_t wire) {
    return (uint8_t)(((wire & 0x0Fu) << 4) | ((wire >> 4) & 0x0Fu));
}

static inline uint8_t radiora_level_to_wire(uint8_t linear) {
    return (uint8_t)(((linear & 0x0Fu) << 4) | ((linear >> 4) & 0x0Fu));
}

// Build a direct-to-dimmer level command (linear 0=OFF 0x55, 1..255=ON/Dim 0x45) from a status or 45/55/99 packet.
bool radiora_build_dim_command(
    const RadioRaPacket* source,
    uint8_t level,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
// Build a 0x99 timed Fade (is_delay=false) or Delay (is_delay=true) command (seconds 0..255, linear level 0..255).
bool radiora_build_timed_command(
    const RadioRaPacket* source,
    bool is_delay,
    uint8_t seconds,
    uint8_t linear_level,
    uint8_t out_header[3],
    uint8_t out_payload[5]);
// Returns true for observed switch status report payloads (01/11/21/31).
bool radiora_is_status_packet(const RadioRaPacket* pkt);
// Returns true if the packet represents an ON state (used to pick initial Toggle direction).
bool radiora_packet_is_on(const RadioRaPacket* pkt);
