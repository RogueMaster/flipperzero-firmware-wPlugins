/* LoRa SF8 / BW 62.5 kHz packet decoder for a 1-bit FSK pulse capture. Plain C, no Flipper code. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One word per pulse: bit 15 = level, bits 0..14 = duration in us. */
#define PULSE_LEVEL 0x8000u
#define PULSE_MAX   0x7FFFu

#define LORA_SYMBOL_US 4096u

typedef enum {
    LoraNeedMore, /* capture until need_us, then call again */
    LoraNone, /* no LoRa header after this preamble */
    LoraBadCrc,
    LoraOk,
} LoraStatus;

typedef struct {
    uint8_t data[255];
    uint8_t len;
    uint8_t cr; /* 1..4 = CR 4/5..4/8 */
    uint32_t need_us; /* only for LoraNeedMore */
} LoraPacket;

/* The capture must start inside the preamble. It may still be growing. */
LoraStatus lora_decode(const uint16_t* pulses, size_t count, LoraPacket* out);
