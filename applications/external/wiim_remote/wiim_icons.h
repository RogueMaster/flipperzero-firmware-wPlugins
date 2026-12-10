#pragma once

#include <stdint.h>

/*
 * Zero-dependency monochrome bitmap assets for the 128x64 ST7567 canvas.
 *
 * Conventions:
 * - DIGITS_3X5: 3x5 micro-digits, MSB-at-bit-2 per row (bit 2 = col 0 .. bit 0 = col 2).
 * - XBM_* arrays: standard XBM row-major, LSB-first per byte, stride = (w + 7) / 8,
 *   compatible with canvas_draw_xbm() and per-pixel radial inverse loops:
 *     bit = (xbm[ry * stride + (rx >> 3)] >> (rx & 7)) & 1u
 *
 * Include only from wiim_ui.c so every static const array is referenced (zero -Werror warnings).
 */

/* 3x5 micro-digits (0..9) for anti-split battery gauge and compact preset grid */
static const uint8_t DIGITS_3X5[10][5] = {
    {0x07, 0x05, 0x05, 0x05, 0x07}, /* 0 */
    {0x02, 0x06, 0x02, 0x02, 0x07}, /* 1 */
    {0x07, 0x01, 0x07, 0x04, 0x07}, /* 2 */
    {0x07, 0x01, 0x07, 0x01, 0x07}, /* 3 */
    {0x05, 0x05, 0x07, 0x01, 0x01}, /* 4 */
    {0x07, 0x04, 0x07, 0x01, 0x07}, /* 5 */
    {0x07, 0x04, 0x07, 0x05, 0x07}, /* 6 */
    {0x07, 0x01, 0x02, 0x02, 0x02}, /* 7 */
    {0x07, 0x05, 0x07, 0x05, 0x07}, /* 8 */
    {0x07, 0x05, 0x07, 0x01, 0x07}, /* 9 */
};

/* 3x5 battery power-state micro-glyphs (MSB-at-bit-2 per row, col 0 = bit 2 .. col 2 = bit 0) */
static const uint8_t GLYPH_POWER_CHARGING_3X5[5] = {
    0x02, /* . # .  top bolt tip */
    0x04, /* # . .  upper-left knee */
    0x07, /* # # #  horizontal bolt bar */
    0x01, /* . . #  lower-right knee */
    0x02, /* . # .  bottom bolt tip */
};

static const uint8_t GLYPH_POWER_FULL_3X5[5] = {
    0x05, /* # . #  two AC plug prongs */
    0x07, /* # # #  plug body top */
    0x07, /* # # #  plug body bottom */
    0x02, /* . # .  power cord */
    0x02, /* . # .  power cord */
};

/* Bluetooth status pill rune (5x9, stride 1) */
#define XBM_BT_W 5
#define XBM_BT_H 9
static const uint8_t XBM_BT_5X9[9] = {
    0x04,
    0x0C,
    0x15,
    0x0E,
    0x04,
    0x0E,
    0x15,
    0x0C,
    0x04,
};

/* Media wheel sector glyphs */
#define XBM_VOL_UP_W 7
#define XBM_VOL_UP_H 7
static const uint8_t XBM_VOL_UP_7X7[7] = {
    0x08,
    0x08,
    0x08,
    0x7F,
    0x08,
    0x08,
    0x08,
};

#define XBM_VOL_DN_W 7
#define XBM_VOL_DN_H 3
static const uint8_t XBM_VOL_DN_7X3[3] = {
    0x7F,
    0x7F,
    0x00,
};

#define XBM_PREV_W 9
#define XBM_PREV_H 7
static const uint8_t XBM_PREV_9X7[14] = {
    0x01,
    0x01,
    0xC1,
    0x01,
    0xF1,
    0x01,
    0xFD,
    0x01,
    0xF1,
    0x01,
    0xC1,
    0x01,
    0x01,
    0x01,
};

#define XBM_NEXT_W 9
#define XBM_NEXT_H 7
static const uint8_t XBM_NEXT_9X7[14] = {
    0x01,
    0x01,
    0x07,
    0x01,
    0x1F,
    0x01,
    0x7F,
    0x01,
    0x1F,
    0x01,
    0x07,
    0x01,
    0x01,
    0x01,
};

#define XBM_PLAY_PAUSE_W 9
#define XBM_PLAY_PAUSE_H 7
static const uint8_t XBM_PLAY_PAUSE_9X7[14] = {
    0x41,
    0x01,
    0x43,
    0x01,
    0x47,
    0x01,
    0x4F,
    0x01,
    0x47,
    0x01,
    0x43,
    0x01,
    0x41,
    0x01,
};

#define XBM_MUTE_W 9
#define XBM_MUTE_H 7
static const uint8_t XBM_MUTE_9X7[14] = {
    0x08,
    0x00,
    0x0C,
    0x00,
    0x4F,
    0x01,
    0x8F,
    0x00,
    0x4F,
    0x01,
    0x0C,
    0x00,
    0x08,
    0x00,
};

#define XBM_SOURCE_W 9
#define XBM_SOURCE_H 7
static const uint8_t XBM_SOURCE_9X7[14] = {
    0x80,
    0x00,
    0xFE,
    0x01,
    0x80,
    0x00,
    0x00,
    0x00,
    0x02,
    0x00,
    0xFF,
    0x00,
    0x02,
    0x00,
};

/* Media wheel secondary-action micro sub-icons (7x5, stride 1) */
#define XBM_MICRO_SUB_W 7
#define XBM_MICRO_SUB_H 5
static const uint8_t XBM_MICRO_MUTE_7X5[5] = {
    0x04,
    0x57,
    0x27,
    0x57,
    0x04,
};

static const uint8_t XBM_MICRO_SOURCE_7X5[5] = {
    0x20,
    0x7E,
    0x00,
    0x3F,
    0x02,
};

/* Preset wheel sector numerals 1..8 (5x7, stride 1) */
#define XBM_PRESET_NUM_W 5
#define XBM_PRESET_NUM_H 7
static const uint8_t XBM_PRESET_NUM[8][7] = {
    {0x04, 0x06, 0x04, 0x04, 0x04, 0x04, 0x1F}, /* 1 */
    {0x0E, 0x11, 0x10, 0x0C, 0x02, 0x01, 0x1F}, /* 2 */
    {0x0E, 0x11, 0x10, 0x0C, 0x10, 0x11, 0x0E}, /* 3 */
    {0x08, 0x0C, 0x0A, 0x09, 0x1F, 0x08, 0x08}, /* 4 */
    {0x1F, 0x01, 0x0F, 0x10, 0x10, 0x11, 0x0E}, /* 5 */
    {0x0E, 0x01, 0x0F, 0x11, 0x11, 0x11, 0x0E}, /* 6 */
    {0x1F, 0x10, 0x08, 0x04, 0x02, 0x02, 0x02}, /* 7 */
    {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}, /* 8 */
};

/* Preset wheel center bank labels "1-4" and "5-8" (11x5, stride 2) */
#define XBM_BANK_W 11
#define XBM_BANK_H 5
static const uint8_t XBM_BANK_1_4[10] = {
    0x02,
    0x05,
    0x03,
    0x05,
    0x72,
    0x07,
    0x02,
    0x04,
    0x07,
    0x04,
};

static const uint8_t XBM_BANK_5_8[10] = {
    0x07,
    0x07,
    0x01,
    0x05,
    0x77,
    0x07,
    0x04,
    0x05,
    0x07,
    0x07,
};

/* Standby / sleep crescent moon + star (9x9, stride 2) */
#define XBM_SLEEP_W 9
#define XBM_SLEEP_H 9
static const uint8_t XBM_SLEEP_9X9[18] = {
    0x1C,
    0x00,
    0x8E,
    0x00,
    0xC3,
    0x01,
    0x83,
    0x00,
    0x03,
    0x00,
    0x03,
    0x00,
    0x47,
    0x00,
    0x7E,
    0x00,
    0x3C,
    0x00,
};

/* System & Settings list row micro-icons (7x7, stride 1) */
#define XBM_SYS_ICON_W 7
#define XBM_SYS_ICON_H 7
static const uint8_t XBM_SYS_POWER_7X7[7] = {
    0x08,
    0x2A,
    0x49,
    0x49,
    0x41,
    0x22,
    0x1C,
};

static const uint8_t XBM_SYS_BT_7X7[7] = {
    0x08,
    0x18,
    0x2A,
    0x1C,
    0x2A,
    0x18,
    0x08,
};

static const uint8_t XBM_SYS_MOON_7X7[7] = {
    0x1C,
    0x06,
    0x03,
    0x03,
    0x43,
    0x3E,
    0x1C,
};

static const uint8_t XBM_SYS_TIMER_7X7[7] = {
    0x1C,
    0x22,
    0x49,
    0x59,
    0x41,
    0x22,
    0x1C,
};

static const uint8_t XBM_SYS_TRASH_7X7[7] = {
    0x1C,
    0x7F,
    0x22,
    0x2A,
    0x2A,
    0x2A,
    0x3E,
};
