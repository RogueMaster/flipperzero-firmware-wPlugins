// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#include "radiora_protocol.h"

#include <furi.h>
#include <stdio.h>
#include <string.h>

// 63.65 us chip period represented in hundredths of a microsecond
#define CHIP_US_X100 6365u

// Custom CC1101 OOK Async preset for TX with DRATE=101.6 kBaud (MDMCFG4=0x1C, MDMCFG3=0x00)
const uint8_t radiora_cc1101_preset[] = {
    0x02, 0x0D, // IOCFG0: Async serial data
    0x08, 0x32, // PKTCTRL0: Async serial mode
    0x0B, 0x06, // FSCTRL1
    0x10, 0x1C, // MDMCFG4: RX BW=650kHz, DRATE_E=12 (101.6 kBaud)
    0x11, 0x00, // MDMCFG3: DRATE_M=0
    0x12, 0x30, // MDMCFG2: OOK, no sync
    0x13, 0x00, // MDMCFG1
    0x14, 0xF8, // MDMCFG0
    0x15, 0x00, // DEVIATN
    0x18, 0x18, // MCSM0: Auto-calibrate
    0x19, 0x18, // FOCCFG
    0x1D, 0x91, // AGCCTRL0
    0x1C, 0x00, // AGCCTRL1
    0x1B, 0x07, // AGCCTRL2
    0x20, 0xFB, // WORCTRL
    0x22, 0x11, // FREND0: PA_POWER=1 (OOK)
    0x21, 0xB6, // FREND1
    0x00, 0x00, // End of register pairs
    0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // PATABLE (+10 dBm)
};

// CC1101 OOK Async RX preset tuned to RadioRA's 15.72 kBaud chip rate (63.61 us)
const uint8_t radiora_cc1101_rx_preset[] = {
    0x02, 0x0D, // IOCFG0: Async serial data
    0x03, 0x07, // FIFOTHR: ADC retention
    0x08, 0x32, // PKTCTRL0: Async serial mode
    0x0B, 0x06, // FSCTRL1
    0x10, 0x19, // MDMCFG4: RX BW=650kHz, DRATE_E=9 (15.72 kBaud)
    0x11, 0x3D, // MDMCFG3: DRATE_M=61
    0x12, 0x30, // MDMCFG2: OOK, no sync
    0x13, 0x00, // MDMCFG1
    0x14, 0x00, // MDMCFG0
    0x15, 0x00, // DEVIATN
    0x18, 0x18, // MCSM0: Auto-calibrate
    0x19, 0x18, // FOCCFG
    0x1D, 0x91, // AGCCTRL0
    0x1C, 0x00, // AGCCTRL1
    0x1B, 0x07, // AGCCTRL2
    0x20, 0xFB, // WORCTRL
    0x22, 0x11, // FREND0: PA_POWER=1 (OOK)
    0x21, 0xB6, // FREND1
    0x00, 0x00, // End of register pairs
    0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // PATABLE (+10 dBm)
};

const char* const radiora_cc1101_preset_hex =
    "02 0D 08 32 0B 06 10 1C 11 00 12 30 13 00 14 F8 15 00 "
    "18 18 19 18 1D 91 1C 00 1B 07 20 FB 22 11 21 B6 00 00 "
    "00 C0 00 00 00 00 00 00";

void radiora_compute_checksum(const uint8_t body[8], uint8_t* out_s2, uint8_t* out_s1) {
    uint32_t s1 = 0;
    uint32_t s2 = 0;
    for(uint32_t i = 0; i < 8; i++) {
        s1 += body[i];
        s2 += (i + 1) * body[i];
    }
    // Subtract fixed 0x9 sync nibble in byte 0 (mod 255, 0 encoded as 0xFF)
    uint32_t r1 = (s1 + 255u - 9u) % 255u;
    uint32_t r2 = (s2 + 255u - 9u) % 255u;
    *out_s1 = (r1 == 0) ? 0xFFu : (uint8_t)r1;
    *out_s2 = (r2 == 0) ? 0xFFu : (uint8_t)r2;
}

bool radiora_verify_checksum(const uint8_t pkt[10]) {
    uint8_t s2 = 0, s1 = 0;
    radiora_compute_checksum(pkt, &s2, &s1);
    return (pkt[8] == s2) && (pkt[9] == s1);
}

void radiora_build_packet(uint8_t out[10], const uint8_t header[3], const uint8_t payload[5]) {
    memcpy(out, header, 3);
    memcpy(&out[3], payload, 5);
    radiora_compute_checksum(out, &out[8], &out[9]);
}

static bool append_packet_timings(
    RadioRaTimingBuf* buf,
    const uint8_t* pkt,
    size_t pkt_len,
    int32_t trailing_gap_us) {
    // Build chip array: 19 preamble chips + 20 * pkt_len data chips (max 219)
    uint8_t chips[224];
    size_t n = 0;

    // Preamble: 9 ON, 1 OFF, 1 ON, 8 OFF
    for(int i = 0; i < 9; i++)
        chips[n++] = 1;
    chips[n++] = 0;
    chips[n++] = 1;
    for(int i = 0; i < 8; i++)
        chips[n++] = 0;

    for(size_t b = 0; b < pkt_len; b++) {
        uint8_t nibs[2] = {(uint8_t)(pkt[b] & 0x0Fu), (uint8_t)((pkt[b] >> 4) & 0x0Fu)};
        for(int ni = 0; ni < 2; ni++) {
            uint8_t nib = nibs[ni];
            uint8_t bits5[5] = {
                1u,
                (uint8_t)((nib >> 0) & 1u),
                (uint8_t)((nib >> 1) & 1u),
                (uint8_t)((nib >> 2) & 1u),
                (uint8_t)((nib >> 3) & 1u),
            };
            for(int bi = 0; bi < 5; bi++) {
                // IEEE 802.3 Manchester: 1 -> 01, 0 -> 10
                if(bits5[bi]) {
                    chips[n++] = 0;
                    chips[n++] = 1;
                } else {
                    chips[n++] = 1;
                    chips[n++] = 0;
                }
            }
        }
    }

    // Trim trailing 0 chip if present (merged into trailing_gap_us)
    while(n > 0 && chips[n - 1] == 0) {
        n--;
    }

    // Convert runs of identical chips to cumulative-rounded microsecond durations
    uint32_t cum_chips = 0;
    uint32_t prev_us = 0;
    size_t i = 0;
    while(i < n) {
        uint8_t state = chips[i];
        uint32_t run = 0;
        while(i < n && chips[i] == state) {
            run++;
            i++;
        }
        cum_chips += run;
        uint32_t cur_us = (cum_chips * CHIP_US_X100 + 50u) / 100u;
        int32_t dur = (int32_t)(cur_us - prev_us);
        if(dur < 1) dur = 1;
        prev_us = cur_us;
        if(buf->count >= RADIORA_MAX_TIMINGS) return false;
        buf->timings[buf->count++] = state ? dur : -dur;
    }

    if(buf->count >= RADIORA_MAX_TIMINGS) return false;
    buf->timings[buf->count++] = -trailing_gap_us;
    return true;
}

bool radiora_encode_packet(RadioRaTimingBuf* buf, const RadioRaPacket* pkt) {
    buf->count = 0;
    if((pkt->len != 3u && pkt->len != 10u) || (pkt->bytes[0] & 0x0Fu) != 9u ||
       (pkt->len == 10u && !radiora_verify_checksum(pkt->bytes))) {
        FURI_LOG_E("RadioRA", "Invalid packet for encoding");
        return false;
    }
    return append_packet_timings(buf, pkt->bytes, pkt->len, 200000);
}

bool radiora_encode_observed_sequence(
    RadioRaTimingBuf* buf,
    const uint8_t header[3],
    const uint8_t payload[5]) {
    buf->count = 0;
    if(header[0] != 0x19u) {
        FURI_LOG_E("RadioRA", "Captured sequence requires header byte 19");
        return false;
    }
    for(uint8_t phase = 0; phase < 2u; phase++) {
        uint8_t link[3] = {(uint8_t)(0x09u + phase * 0x20u), header[1], header[2]};
        uint8_t cmd_header[3] = {(uint8_t)(0x19u + phase * 0x20u), header[1], header[2]};
        uint8_t cmd[10];
        radiora_build_packet(cmd, cmd_header, payload);
        if(!append_packet_timings(buf, link, 3, 112000)) return false;
        if(!append_packet_timings(buf, cmd, 10, phase == 0u ? 660000 : 200000)) return false;
    }
    return true;
}

void radiora_decoder_reset(RadioRaDecoder* dec) {
    dec->state = RadioRaDecIdle;
    dec->chip_count = 0;
}

static bool
    decode_manchester_bytes(const uint8_t* chips, uint16_t start, uint8_t n_bytes, uint8_t* out) {
    for(uint8_t b = 0; b < n_bytes; b++) {
        uint8_t val = 0;
        for(uint8_t ni = 0; ni < 2u; ni++) {
            uint8_t nib = 0;
            uint16_t nib_base = (uint16_t)(start + (b * 2u + ni) * 10u);
            for(uint8_t bi = 0; bi < 5u; bi++) {
                uint8_t c0 = chips[nib_base + bi * 2u];
                uint8_t c1 = chips[nib_base + bi * 2u + 1u];
                uint8_t bit_val;
                if(c0 == 0u && c1 == 1u)
                    bit_val = 1u;
                else if(c0 == 1u && c1 == 0u)
                    bit_val = 0u;
                else
                    return false;
                if(bi == 0u) {
                    if(bit_val != 1u) return false;
                } else {
                    nib |= (uint8_t)(bit_val << (bi - 1u));
                }
            }
            val |= (uint8_t)(nib << (ni * 4u));
        }
        out[b] = val;
    }
    return true;
}

static bool decode_status_bitmap(const uint8_t* chips, uint16_t n, RadioRaPacket* out_pkt) {
    // Repeater status bit map: 200 chips total:
    //   chips[0..79]: 4 standard 5-bit Manchester bytes -> 79 <HOUSE> <RPTR> 12
    //   chips[80..159]: 8 x 10-chip chunks, each '01' start + 4 dimmers x 2 chips (10=ON, 01=OFF)
    //   chips[160..199]: 2 standard 5-bit Manchester checksum bytes (12-byte Fletcher mod 255)
    if(n < 199u || n > 202u) return false;
    uint8_t padded[200];
    memcpy(padded, chips, n < 200u ? n : 200u);
    if(n == 199u) padded[199] = 0u;

    uint8_t body[12];
    if(!decode_manchester_bytes(padded, 0u, 4u, body)) return false;
    if(body[0] != 0x79u || body[3] != 0x12u) return false;

    uint8_t tail[2];
    if(!decode_manchester_bytes(padded, 160u, 2u, tail)) return false;

    uint32_t on_mask = 0u;
    uint32_t off_mask = 0u;
    for(uint8_t chunk = 0; chunk < 8u; chunk++) {
        uint16_t base = (uint16_t)(80u + chunk * 10u);
        // Verify 2-chip Manchester '1' start bit ('01')
        if(padded[base] != 0u || padded[base + 1u] != 1u) return false;
        const uint8_t* c = &padded[base + 2u];
        uint8_t hi =
            (uint8_t)(((1u - c[3]) << 3) | ((1u - c[2]) << 2) | ((1u - c[1]) << 1) | (1u - c[0]));
        uint8_t lo =
            (uint8_t)(((1u - c[7]) << 3) | ((1u - c[6]) << 2) | ((1u - c[5]) << 1) | (1u - c[4]));
        body[4u + chunk] = (uint8_t)((hi << 4) | lo);
        for(uint8_t k = 0; k < 4u; k++) {
            uint8_t c0 = c[k * 2u];
            uint8_t c1 = c[k * 2u + 1u];
            uint8_t id = (uint8_t)(chunk * 4u + k);
            if(c0 == 1u && c1 == 0u) {
                on_mask |= (1u << id);
            } else if(c0 == 0u && c1 == 1u) {
                off_mask |= (1u << id);
            }
        }
    }

    uint32_t s1 = 0u, s2 = 0u;
    for(uint32_t i = 0; i < 12u; i++) {
        s1 += body[i];
        s2 += (i + 1u) * body[i];
    }
    uint32_t r1 = (s1 + 255u - 9u) % 255u;
    uint32_t r2 = (s2 + 255u - 9u) % 255u;
    uint8_t exp_s1 = (r1 == 0u) ? 0xFFu : (uint8_t)r1;
    uint8_t exp_s2 = (r2 == 0u) ? 0xFFu : (uint8_t)r2;
    if(tail[0] != exp_s2 || tail[1] != exp_s1) return false;

    memset(out_pkt, 0, sizeof(*out_pkt));
    memcpy(out_pkt->bytes, body, 4);
    out_pkt->bytes[4] = (uint8_t)(on_mask & 0xFFu);
    out_pkt->bytes[5] = (uint8_t)((on_mask >> 8) & 0xFFu);
    out_pkt->bytes[6] = (uint8_t)((on_mask >> 16) & 0xFFu);
    out_pkt->bytes[7] = (uint8_t)((on_mask >> 24) & 0xFFu);
    out_pkt->bytes[8] = (uint8_t)(off_mask & 0xFFu);
    out_pkt->bytes[9] = (uint8_t)((off_mask >> 8) & 0xFFu);
    out_pkt->bytes[10] = (uint8_t)((off_mask >> 16) & 0xFFu);
    out_pkt->bytes[11] = (uint8_t)((off_mask >> 24) & 0xFFu);
    out_pkt->len = 12u;
    out_pkt->pkt_type = 7u;
    out_pkt->checksum_ok = true;
    return true;
}

static bool finalize_chips(const uint8_t* chips, uint16_t count, RadioRaPacket* out_pkt) {
    // Allow trailing 0 to be implicit (ended by long silence)
    uint16_t n = count;
    if(n < 59u || n > 202u) return false;
    uint16_t nbits = (n + 1u) / 2u;
    if(nbits != 30u && nbits != 100u) return false;

    uint8_t n_nibbles = (uint8_t)(nbits / 5u);
    uint8_t nibbles[20];
    bool manchester_ok = true;
    for(uint8_t ni = 0; ni < n_nibbles && manchester_ok; ni++) {
        uint8_t nib = 0;
        for(uint8_t bi = 0; bi < 5u; bi++) {
            uint16_t bit_idx = (uint16_t)(ni * 5u + bi);
            uint8_t c0 = chips[bit_idx * 2u];
            uint8_t c1 = ((bit_idx * 2u + 1u) < n) ? chips[bit_idx * 2u + 1u] : 0u;
            uint8_t bit_val;
            if(c0 == 0 && c1 == 1) {
                bit_val = 1u;
            } else if(c0 == 1 && c1 == 0) {
                bit_val = 0u;
            } else {
                manchester_ok = false;
                break;
            }
            if(bi == 0) {
                if(bit_val != 1u) {
                    manchester_ok = false;
                    break;
                }
            } else {
                nib |= (uint8_t)(bit_val << (bi - 1u));
            }
        }
        nibbles[ni] = nib;
    }

    if(!manchester_ok) {
        return (nbits == 100u) ? decode_status_bitmap(chips, n, out_pkt) : false;
    }

    uint8_t n_bytes = n_nibbles / 2u;
    memset(out_pkt, 0, sizeof(*out_pkt));
    out_pkt->len = n_bytes;
    for(uint8_t i = 0; i < n_bytes; i++) {
        out_pkt->bytes[i] = (uint8_t)((nibbles[i * 2u + 1u] << 4) | nibbles[i * 2u]);
    }
    // Low nibble of byte 0 is fixed 0x9 sync nibble
    if((out_pkt->bytes[0] & 0x0Fu) != 0x09u) return false;

    out_pkt->pkt_type = (uint8_t)((out_pkt->bytes[0] >> 4) & 0x0Fu);
    out_pkt->checksum_ok = (n_bytes == 10u) ? radiora_verify_checksum(out_pkt->bytes) : true;
    return out_pkt->checksum_ok;
}

bool radiora_decoder_feed(
    RadioRaDecoder* dec,
    bool level,
    uint32_t duration_us,
    RadioRaPacket* out_pkt) {
    switch(dec->state) {
    case RadioRaDecIdle:
        // Preamble starts with 9 ON chips (~573 us)
        if(level && duration_us >= 350u && duration_us <= 850u) {
            dec->state = RadioRaDecPreOff1;
        }
        return false;

    case RadioRaDecPreOff1:
        // 1 OFF chip (~64 us)
        if(!level && duration_us >= 20u && duration_us <= 120u) {
            dec->state = RadioRaDecPreOn1;
        } else {
            dec->state = RadioRaDecIdle;
        }
        return false;

    case RadioRaDecPreOn1:
        // 1 ON chip (~64 us)
        if(level && duration_us >= 20u && duration_us <= 120u) {
            dec->state = RadioRaDecPreOff8;
        } else if(level && duration_us >= 350u && duration_us <= 850u) {
            dec->state = RadioRaDecPreOff1;
        } else {
            dec->state = RadioRaDecIdle;
        }
        return false;

    case RadioRaDecPreOff8:
        // 8 OFF preamble chips + 1st chip of first Manchester '1' ('01') = 9 OFF chips (~573 us)
        if(!level && duration_us >= 350u && duration_us <= 850u) {
            dec->chip_count = 0;
            // The 9th OFF chip is the leading '0' of the first '01' bit
            dec->chips[dec->chip_count++] = 0;
            dec->state = RadioRaDecData;
        } else {
            dec->state = RadioRaDecIdle;
        }
        return false;

    case RadioRaDecData: {
        // End-of-packet long silence (> 4 chips = ~255 us; use 330 us threshold)
        if(!level && duration_us > 330u) {
            bool ok = finalize_chips(dec->chips, dec->chip_count, out_pkt);
            dec->state = RadioRaDecIdle;
            dec->chip_count = 0;
            return ok;
        }

        // Convert pulse to 1..4 chips (63.65 us per chip; 3-4 chips occur in repeater status bitmaps)
        uint8_t nchips = 0;
        if(duration_us >= 20u && duration_us < 96u) {
            nchips = 1;
        } else if(duration_us >= 96u && duration_us < 160u) {
            nchips = 2;
        } else if(duration_us >= 160u && duration_us < 225u) {
            nchips = 3;
        } else if(duration_us >= 225u && duration_us <= 310u) {
            nchips = 4;
        } else {
            // Invalid pulse width; check if we already collected a full packet
            bool ok = finalize_chips(dec->chips, dec->chip_count, out_pkt);
            dec->state = RadioRaDecIdle;
            dec->chip_count = 0;
            // Could this be a new preamble ON pulse?
            if(level && duration_us >= 350u && duration_us <= 850u) {
                dec->state = RadioRaDecPreOff1;
            }
            return ok;
        }

        uint8_t bit_val = level ? 1u : 0u;
        for(uint8_t i = 0; i < nchips; i++) {
            if(dec->chip_count < sizeof(dec->chips)) {
                dec->chips[dec->chip_count++] = bit_val;
            }
        }

        // Finalize immediately at 200 chips (10-byte standard packet or 200-chip status bitmap)
        if(dec->chip_count >= 200u) {
            bool ok = finalize_chips(dec->chips, 200u, out_pkt);
            dec->state = RadioRaDecIdle;
            dec->chip_count = 0;
            return ok;
        }
        return false;
    }
    }
    dec->state = RadioRaDecIdle;
    return false;
}

static inline uint8_t nibble_swap_u8(uint8_t v) {
    return (uint8_t)(((v & 0x0Fu) << 4) | (v >> 4));
}

void radiora_sanitize_device_name(const char* src, char out[RADIORA_DEVICE_NAME_MAX]) {
    size_t j = 0;
    if(src) {
        for(size_t i = 0; src[i] != '\0' && j + 1u < RADIORA_DEVICE_NAME_MAX; i++) {
            char c = src[i];
            if(c == '\r' || c == '\n' || c == ',') c = ' ';
            out[j++] = c;
        }
    }
    while(j > 0 && out[j - 1] == ' ')
        j--;
    out[j] = '\0';
}

bool radiora_device_from_packet(const RadioRaPacket* pkt, const char* name, RadioRaDevice* out_dev) {
    if(pkt->len != 10u || !pkt->checksum_ok) return false;
    uint8_t op = pkt->bytes[3];
    memset(out_dev, 0, sizeof(*out_dev));
    out_dev->house = pkt->bytes[1];

    if(op == 0x01u || op == 0x11u || op == 0x21u || op == 0x31u) {
        out_dev->is_btn = false;
        out_dev->addr = pkt->bytes[7];
        out_dev->last_level = (op == 0x01u || op == 0x21u) ? nibble_swap_u8(pkt->bytes[4]) : 0u;
    } else if(op == 0x45u || op == 0x55u) {
        out_dev->is_btn = false;
        out_dev->addr = pkt->bytes[4];
        out_dev->last_level = (op == 0x45u) ? nibble_swap_u8(pkt->bytes[5]) : 0u;
    } else if(op == 0x99u) {
        out_dev->is_btn = false;
        out_dev->addr = (uint8_t)(pkt->bytes[4] & 0xF3u); // strip 0x08 fade / 0x04 delay flags
        out_dev->last_level = nibble_swap_u8(pkt->bytes[7]);
    } else if(op == 0x91u || op == 0xA1u) {
        out_dev->is_btn = true;
        out_dev->addr = pkt->bytes[7];
        memcpy(out_dev->btn_pay, &pkt->bytes[4], 4);
        out_dev->last_level = (op == 0x91u) ? 0xFFu : 0u;
    } else if(
        op == 0x71u || op == 0x81u || op == 0x02u || op == 0xA0u || op == 0xF0u || op == 0x06u ||
        op == 0x16u || op == 0x26u || op == 0x36u || op == 0x69u) {
        uint8_t mid = (op == 0x69u) ? pkt->bytes[4] : pkt->bytes[7];
        if((mid & 0x0Fu) != 0x06u) return false;
        out_dev->is_master = true;
        out_dev->addr = mid;
    } else {
        return false;
    }
    out_dev->state_known = true;

    radiora_sanitize_device_name(name, out_dev->name);
    if(out_dev->name[0] == '\0') {
        snprintf(
            out_dev->name,
            sizeof(out_dev->name),
            "%s %02X",
            out_dev->is_btn ? "Btn" : "Dim",
            (unsigned)out_dev->addr);
    }
    return true;
}

bool radiora_device_build_command(
    const RadioRaDevice* dev,
    uint8_t linear_level,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    out_header[0] = 0x19u;
    out_header[1] = dev->house;
    out_header[2] = 0x04u;
    if(dev->is_btn) {
        out_payload[0] = linear_level > 0u ? 0x91u : 0xA1u;
        memcpy(&out_payload[1], dev->btn_pay, 4);
    } else {
        out_payload[0] = linear_level > 0u ? 0x45u : 0x55u;
        out_payload[1] = dev->addr;
        out_payload[2] = nibble_swap_u8(linear_level);
        out_payload[3] = 0x10u;
        out_payload[4] = 0x46u;
    }
    return true;
}

bool radiora_device_build_timed_command(
    const RadioRaDevice* dev,
    bool is_delay,
    uint8_t seconds,
    uint8_t linear_level,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    out_header[0] = 0x19u;
    out_header[1] = dev->house;
    out_header[2] = 0x04u;
    if(dev->is_btn) {
        out_payload[0] = (linear_level > 0u) ? 0x91u : 0xA1u;
        out_payload[1] = (uint8_t)((dev->btn_pay[0] & 0xF0u) | (is_delay ? 0x04u : 0x08u));
        out_payload[2] = nibble_swap_u8(seconds);
        out_payload[3] = 0x10u;
        out_payload[4] = dev->btn_pay[3];
        return true;
    }
    out_payload[0] = 0x99u;
    out_payload[1] = (uint8_t)((dev->addr & 0xF3u) | (is_delay ? 0x04u : 0x08u));
    out_payload[2] = nibble_swap_u8(seconds);
    out_payload[3] = 0x10u;
    out_payload[4] = nibble_swap_u8(linear_level);
    return true;
}

bool radiora_device_build_status_spoof(
    const RadioRaDevice* dev,
    uint8_t linear_level,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    if(dev->is_btn) return false;
    out_header[0] = 0x19u;
    out_header[1] = dev->house;
    out_header[2] = 0x04u;
    out_payload[0] = linear_level > 0u ? 0x01u : 0x11u;
    out_payload[1] = nibble_swap_u8(linear_level);
    out_payload[2] = 0xFFu;
    out_payload[3] = 0x00u;
    out_payload[4] = (uint8_t)(dev->addr & 0xF3u);
    return true;
}

bool radiora_build_all_command(
    uint8_t house,
    bool turn_on,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    out_header[0] = 0x19u;
    out_header[1] = house;
    out_header[2] = 0x04u;
    out_payload[0] = turn_on ? 0x71u : 0x81u;
    out_payload[1] = turn_on ? 0xF0u : 0x01u;
    out_payload[2] = 0x00u;
    out_payload[3] = 0x02u;
    out_payload[4] = 0x46u;
    return true;
}

bool radiora_build_lockout_command(
    uint8_t house,
    bool lock,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    out_header[0] = 0x19u;
    out_header[1] = house;
    out_header[2] = 0x04u;
    out_payload[0] = lock ? 0xA0u : 0xF0u;
    out_payload[1] = 0x00u;
    out_payload[2] = 0x00u;
    out_payload[3] = lock ? 0x00u : 0x02u;
    out_payload[4] = 0x16u;
    return true;
}

bool radiora_build_flash_command(
    uint8_t house,
    bool enable,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    out_header[0] = 0x19u;
    out_header[1] = house;
    out_header[2] = 0x04u;
    out_payload[0] = enable ? 0x62u : 0x72u;
    out_payload[1] = 0xFFu;
    out_payload[2] = 0xFFu;
    out_payload[3] = 0x00u;
    out_payload[4] = 0x07u;
    return true;
}

bool radiora_build_security_command(
    uint8_t house,
    bool flash_mode,
    bool enable,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    out_header[0] = 0x19u;
    out_header[1] = house;
    out_header[2] = 0x04u;
    if(flash_mode) {
        out_payload[0] = enable ? 0x26u : 0x36u;
    } else {
        out_payload[0] = enable ? 0x06u : 0x16u;
    }
    out_payload[1] = 0xF0u;
    out_payload[2] = 0x00u;
    out_payload[3] = 0x02u;
    out_payload[4] = 0x46u;
    return true;
}

bool radiora_build_master_button_command(
    uint8_t house,
    uint8_t master_id,
    uint8_t btn_zero_idx,
    bool turn_on,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    if(btn_zero_idx >= 16u || (master_id & 0x0Fu) != 0x06u) return false;
    out_header[0] = 0x19u;
    out_header[1] = house;
    out_header[2] = 0x04u;
    out_payload[0] = turn_on ? 0x91u : 0xA1u;
    out_payload[1] = nibble_swap_u8(btn_zero_idx);
    out_payload[2] = 0x00u;
    out_payload[3] = 0x10u;
    out_payload[4] = master_id;
    return true;
}

bool radiora_build_master_raise_lower(
    uint8_t house,
    uint8_t master_id,
    uint8_t btn_zero_idx,
    bool raise,
    bool repeat,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    if(btn_zero_idx >= 16u || (master_id & 0x0Fu) != 0x06u) return false;
    out_header[0] = 0x39u;
    out_header[1] = house;
    out_header[2] = 0x00u;
    out_payload[0] = 0x02u;
    out_payload[1] = nibble_swap_u8(btn_zero_idx);
    out_payload[2] = raise ? (repeat ? 0x03u : 0x01u) : (repeat ? 0xDCu : 0xFEu);
    out_payload[3] = 0x00u;
    out_payload[4] = master_id;
    return true;
}

bool radiora_build_master_led_command(
    uint8_t house,
    uint8_t target_master_id,
    uint8_t btn_zero_idx,
    bool led_on,
    uint8_t out_header[3],
    uint8_t out_payload[5]) {
    if(btn_zero_idx >= 16u || (target_master_id & 0x0Fu) != 0x06u) return false;
    out_header[0] = 0x19u;
    out_header[1] = house;
    out_header[2] = 0x04u;
    out_payload[0] = 0x69u;
    out_payload[1] = target_master_id;
    out_payload[2] = (uint8_t)(nibble_swap_u8(btn_zero_idx) | (led_on ? 0x02u : 0x00u));
    out_payload[3] = 0x10u;
    out_payload[4] = 0x46u;
    return true;
}

bool radiora_devices_upsert(RadioRaDeviceList* list, const RadioRaDevice* dev) {
    RadioRaDevice clean = *dev;
    radiora_sanitize_device_name(dev->name, clean.name);
    if(clean.name[0] == '\0') {
        snprintf(
            clean.name,
            sizeof(clean.name),
            "%s %02X",
            clean.is_repeater ? "Rptr" :
                                (clean.is_master ? "Master" : (clean.is_btn ? "Btn" : "Dim")),
            (unsigned)clean.addr);
    }
    for(uint8_t i = 0; i < list->count; i++) {
        RadioRaDevice* cur = &list->items[i];
        if(cur->is_repeater == clean.is_repeater && cur->is_master == clean.is_master &&
           cur->is_btn == clean.is_btn && cur->house == clean.house && cur->addr == clean.addr &&
           (!clean.is_btn || memcmp(cur->btn_pay, clean.btn_pay, 4) == 0)) {
            *cur = clean;
            return true;
        }
    }
    if(list->count >= RADIORA_MAX_DEVICES) return false;
    list->items[list->count++] = clean;
    return true;
}

bool radiora_devices_remove(RadioRaDeviceList* list, uint8_t index) {
    if(index >= list->count) return false;
    for(uint8_t i = index; (uint8_t)(i + 1u) < list->count; i++) {
        list->items[i] = list->items[i + 1u];
    }
    list->count--;
    return true;
}

void radiora_house_get_name(const RadioRaDeviceList* list, uint8_t house, char* out, size_t out_sz) {
    if(list) {
        for(uint8_t i = 0; i < list->house_count; i++) {
            if(list->houses[i].house == house && list->houses[i].name[0] != '\0') {
                snprintf(out, out_sz, "%s", list->houses[i].name);
                return;
            }
        }
    }
    snprintf(out, out_sz, "House %02X", (unsigned)house);
}

bool radiora_house_set_name(RadioRaDeviceList* list, uint8_t house, const char* name) {
    char clean[RADIORA_DEVICE_NAME_MAX];
    radiora_sanitize_device_name(name, clean);
    for(uint8_t i = 0; i < list->house_count; i++) {
        if(list->houses[i].house == house) {
            snprintf(list->houses[i].name, sizeof(list->houses[i].name), "%s", clean);
            return true;
        }
    }
    if(list->house_count >= RADIORA_MAX_HOUSES) return false;
    RadioRaHouse* h = &list->houses[list->house_count++];
    h->house = house;
    snprintf(h->name, sizeof(h->name), "%s", clean);
    return true;
}

static int find_device_index_for_packet(
    const RadioRaDeviceList* list,
    const RadioRaPacket* pkt,
    uint8_t* out_level) {
    if(!list || !pkt || pkt->len != 10u || !pkt->checksum_ok) return -1;
    uint8_t op = pkt->bytes[3];
    uint8_t house = pkt->bytes[1];
    bool is_btn = false;
    uint8_t addr = 0;
    uint8_t level = 0;

    if(op == 0x01u || op == 0x11u || op == 0x21u || op == 0x31u) {
        is_btn = false;
        addr = pkt->bytes[7];
        level = (op == 0x01u || op == 0x21u) ? nibble_swap_u8(pkt->bytes[4]) : 0u;
    } else if(op == 0x45u || op == 0x55u) {
        is_btn = false;
        addr = pkt->bytes[4];
        level = (op == 0x45u) ? nibble_swap_u8(pkt->bytes[5]) : 0u;
    } else if(op == 0x99u) {
        is_btn = false;
        addr = (uint8_t)(pkt->bytes[4] & 0xF3u);
        level = nibble_swap_u8(pkt->bytes[7]);
    } else if(op == 0x91u || op == 0xA1u) {
        is_btn = true;
        addr = pkt->bytes[7];
        level = (op == 0x91u) ? 0xFFu : 0u;
    } else {
        return -1;
    }

    for(uint8_t i = 0; i < list->count; i++) {
        const RadioRaDevice* d = &list->items[i];
        if(d->is_btn == is_btn && d->house == house && d->addr == addr &&
           (!is_btn || memcmp(d->btn_pay, &pkt->bytes[4], 4) == 0)) {
            if(out_level) *out_level = level;
            return (int)i;
        }
    }
    return -1;
}

const RadioRaDevice*
    radiora_devices_find_for_packet(const RadioRaDeviceList* list, const RadioRaPacket* pkt) {
    int idx = find_device_index_for_packet(list, pkt, NULL);
    return idx >= 0 ? &list->items[idx] : NULL;
}

bool radiora_devices_update_from_packet(RadioRaDeviceList* list, const RadioRaPacket* pkt) {
    if(radiora_packet_is_status_map(pkt)) {
        uint8_t house = pkt->bytes[1];
        uint32_t on_mask = radiora_status_map_on_mask(pkt);
        uint32_t off_mask = radiora_status_map_off_mask(pkt);
        bool updated = false;
        for(uint8_t i = 0; i < list->count; i++) {
            RadioRaDevice* d = &list->items[i];
            if(d->is_btn || d->house != house) continue;
            // Reverse radiora_addr_from_id: addr = ((id & 0xF) << 4) | ((id >> 4) & 1)
            uint8_t id = (uint8_t)(((d->addr >> 4) & 0x0Fu) | ((d->addr & 0x01u) << 4));
            if(id >= 32u) continue;
            if((on_mask & (1u << id)) != 0u) {
                if(!d->state_known || d->last_level == 0u) d->last_level = 0xFFu;
                d->state_known = true;
                updated = true;
            } else if((off_mask & (1u << id)) != 0u) {
                d->last_level = 0u;
                d->state_known = true;
                updated = true;
            }
        }
        return updated;
    }
    uint8_t level = 0;
    int idx = find_device_index_for_packet(list, pkt, &level);
    if(idx < 0) return false;
    list->items[idx].last_level = level;
    list->items[idx].state_known = true;
    return true;
}

uint8_t radiora_devices_list_houses(
    const RadioRaDeviceList* list,
    uint8_t* out_houses,
    uint8_t max_houses) {
    if(!list || !out_houses || max_houses == 0u) return 0u;
    uint8_t n = 0u;
    for(uint8_t i = 0u; i < list->house_count && n < max_houses; i++) {
        uint8_t h = list->houses[i].house;
        bool seen = false;
        for(uint8_t j = 0u; j < n; j++) {
            if(out_houses[j] == h) {
                seen = true;
                break;
            }
        }
        if(!seen) out_houses[n++] = h;
    }
    for(uint8_t i = 0u; i < list->count && n < max_houses; i++) {
        uint8_t h = list->items[i].house;
        bool seen = false;
        for(uint8_t j = 0u; j < n; j++) {
            if(out_houses[j] == h) {
                seen = true;
                break;
            }
        }
        if(!seen) out_houses[n++] = h;
    }
    return n;
}
