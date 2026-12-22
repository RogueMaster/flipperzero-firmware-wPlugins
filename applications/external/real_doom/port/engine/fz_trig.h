// Copyright (C) 2026 HedgDifuse
// Copyright (C) 2026 Artur Bieniek (the decoders: DMC100-Doom, port/math/trig.c)
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: Doom's trig tables compressed (fz_trig.c, tools/mktrig.py),
 * 6.6 KB instead of 18.6. Every decoder returns id's value bit for bit, with
 * the integer arithmetic tools/mktrig.py checked it with. The encodings and
 * these decoders are Artur Bieniek's, from DMC100-Doom
 * (github.com/ArturBieniek4/DMC100-Doom).
 */

#ifndef FZ_TRIG_H
#define FZ_TRIG_H

#include <stdint.h>

#define FZ_SINE_FIX_BLOCK 64
#define FZ_SINE_SHIFT     4
#define FZ_TAN_FULL       256
#define FZ_ATAN_BLOCK     32
#define FZ_ATAN_SHIFT     12

extern const uint16_t fz_sine_coarse[129];
extern const uint8_t fz_sine_resid[512];
extern const uint32_t fz_sine_fix_map[5];
extern const uint16_t fz_sine_fix_idx[31];
extern const int32_t fz_sine_fix_val[31];
extern const int32_t fz_tan_full[256];
extern const int32_t fz_tan_coarse[226];
extern const uint8_t fz_tan_resid[896];
extern const uint32_t fz_atan_base[65];
extern const int32_t fz_atan_a[65];
extern const int32_t fz_atan_c[65];
extern const int8_t fz_atan_resid[2049];

// the quarter wave, finesine[j] for j < 2048
static inline int32_t fz_sine_quarter(unsigned j) {
    const uint16_t* c = &fz_sine_coarse[j >> FZ_SINE_SHIFT];
    const int32_t f = j & ((1u << FZ_SINE_SHIFT) - 1);
    return c[0] + (((c[1] - c[0]) * f) >> FZ_SINE_SHIFT) +
           ((fz_sine_resid[j >> 2] >> ((j & 3) * 2)) & 3);
}

// the quarter wave mirrored and negated: finesine[i] but for 31 values
static inline int32_t fz_sine_rule(unsigned i) {
    const unsigned a = i & 8191;
    const int32_t v = fz_sine_quarter(a & 2048 ? 2047 - (a & 2047) : a & 2047);
    return a & 4096 ? -v : v;
}

int32_t fz_finesine(unsigned i); // finesine[i], i < 10240 (fz_trig.c's users: tables.c)

// finetangent[i], i < 4096 (the renderer's texture columns)
static inline int32_t fz_finetangent(unsigned i) {
    const unsigned k = i < 2048 ? i : 4095 - i;
    int32_t v;
    if(k < FZ_TAN_FULL)
        v = fz_tan_full[k];
    else {
        const unsigned n = k - FZ_TAN_FULL;
        const int32_t* c = &fz_tan_coarse[n >> 3];
        const int32_t f = n & 7;
        const int32_t d1 = c[1] - c[0], d2 = c[2] - 2 * c[1] + c[0];
        // the signed residual nibble of entry n
        const int32_t r = (int32_t)((uint32_t)fz_tan_resid[n >> 1] << (28 - 4 * (n & 1))) >> 28;
        v = c[0] + ((d1 * f) >> 3) + ((d2 * f * (f - 8)) >> 7) + r;
    }
    return i < 2048 ? v : -v;
}

// tantoangle[i], i <= 2048
static inline uint32_t fz_tantoangle(unsigned i) {
    const unsigned b = i / FZ_ATAN_BLOCK;
    const int32_t j = i % FZ_ATAN_BLOCK;
    const int64_t t =
        (int64_t)fz_atan_a[b] * j + (int64_t)fz_atan_c[b] * (j * (j - (FZ_ATAN_BLOCK - 1)));
    return fz_atan_base[b] + (uint32_t)(t >> FZ_ATAN_SHIFT) + (uint32_t)(int32_t)fz_atan_resid[i];
}

#endif
