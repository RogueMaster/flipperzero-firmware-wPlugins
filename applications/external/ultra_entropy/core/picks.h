/*
 * Screen outputs: keys, passwords, dice, yes/no, diceware word indices.
 * Random bytes come from a callback (the generator in the app, a test
 * source on the host). Every pick in a range uses the Atomic Oracle
 * sampler, so there is no modulo bias. No platform dependencies.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Fill buf with len random bytes. Returns the bytes written; fewer means
 * no entropy right now, and the pick fails. */
typedef size_t (*PickFill)(void* ctx, uint8_t* buf, size_t len);

typedef struct {
    PickFill fill;
    void* ctx;
    uint8_t buf[32];
    size_t pos;
    size_t len;
    uint32_t bytes_used;
} PickSource;

void pick_source_init(PickSource* src, PickFill fill, void* ctx);
void pick_source_wipe(PickSource* src);

/* Uniform value in [0, range). Returns false if the source ran dry. */
bool pick_uniform(PickSource* src, uint32_t range, uint32_t* out);

/* ---- Keys ---------------------------------------------------------- */

typedef enum {
    KeyHex256 = 0,
    KeyHex128,
    KeyBase32_256,
    KeyBase64_256,
    KeyFormatCount,
} KeyFormat;

const char* key_format_name(KeyFormat f);
/* Text length of a key, without the terminating zero */
size_t key_text_len(KeyFormat f);
/* Encode raw bytes: hex lower case, Base32 (RFC 4648, no padding),
 * Base64 (RFC 4648, with padding). out must hold key_text_len + 1. */
void key_encode(KeyFormat f, const uint8_t* raw, char* out);
bool pick_key(PickSource* src, KeyFormat f, char* out, size_t out_size);

/* ---- Passwords ------------------------------------------------------ */

/* 94 printable ASCII characters, '!' to '~': about 6.55 bits each */
#define PASSWORD_ALPHABET_SIZE 94u
#define PASSWORD_MAX_LEN       32u

extern const uint8_t password_lengths[];
#define PASSWORD_LENGTHS 5u
bool pick_password(PickSource* src, uint32_t len, char* out, size_t out_size);

/* ---- Dice and diceware ---------------------------------------------- */

extern const uint8_t dice_sides[];
#define DICE_COUNT 8u

extern const uint8_t diceware_word_counts[];
#define DICEWARE_COUNTS 5u

/* Security of a pick in tenths of a bit, for the screen: n * log2(k) */
uint32_t pick_strength_decibits(uint32_t choices, uint32_t count);

/* Word list line: "11111<tab>abacus" (EFF) or just "abacus". Copies the
 * word, without a leading dice number and spaces and without the line
 * end. Returns false for a line with no word. */
bool diceware_parse_line(const char* line, char* word, size_t size);
