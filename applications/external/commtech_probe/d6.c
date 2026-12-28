/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/* TI D6 LPC decoding: a C port of tools/d6_lpc.py (parse_frames, synth) and
 * tools/commtech_decode.py (phrases). See d6.h. */
#include "d6.h"
#include "d6_tables.h"

#include <string.h>

enum {
    KindSilent,
    KindStop,
    KindVoiced,
    KindUnvoiced,
    KindRepeat,
    KindEof
};

typedef struct {
    uint8_t kind, e_code, p_code;
    uint8_t kidx[10];
} Frame;

/* Fields are read MSB-first in wire order. */
static bool get(const uint8_t* bits, uint32_t nbits, uint32_t* pos, uint32_t n, uint32_t* v) {
    if(*pos + n > nbits) return false;
    uint32_t x = 0;
    for(uint32_t i = 0; i < n; i++)
        x = (x << 1) | (uint32_t)d6_bit(bits, *pos + i);
    *pos += n;
    *v = x;
    return true;
}

static void parse_frame(const uint8_t* bits, uint32_t nbits, uint32_t* pos, Frame* f) {
    uint32_t e, r, p, k;
    if(!get(bits, nbits, pos, 4, &e)) {
        f->kind = KindEof;
        return;
    }
    if(e == 0) {
        f->kind = KindSilent;
        return;
    }
    if(e == 15) {
        f->kind = KindStop;
        return;
    }
    if(!get(bits, nbits, pos, 1, &r) || !get(bits, nbits, pos, 7, &p)) {
        f->kind = KindEof;
        return;
    }
    f->e_code = (uint8_t)e;
    f->p_code = (uint8_t)p;
    if(r) {
        f->kind = KindRepeat;
        return;
    }
    const uint32_t nk = p ? 10 : 4;
    for(uint32_t i = 0; i < nk; i++) {
        if(!get(bits, nbits, pos, d6_kbits[i], &k)) {
            f->kind = KindEof;
            return;
        }
        f->kidx[i] = (uint8_t)k;
    }
    f->kind = p ? KindVoiced : KindUnvoiced;
}

static int iabs(int x) {
    return x < 0 ? -x : x;
}

#define SMOOTH_RUN 7 /* voiced frames in a row that change pitch gradually where speech starts */
#define SCORE_MAX  35.0f /* loose: Qui-Gon's deep voice scores 11-21, random data ~40+ */

/* True if parsing from bit x gives speech right away: the first frame is voiced and the next
 * SMOOTH_RUN voiced frames (unvoiced ones may sit between) each change pitch by <= 10 codes,
 * with at least 3 different pitch values. */
static bool speech_starts_here(const uint8_t* bits, uint32_t nbits, uint32_t x) {
    uint32_t pos = x, n = 0, distinct = 0;
    uint8_t v[SMOOTH_RUN];
    Frame f;
    for(uint32_t i = 0; i < 16; i++) {
        parse_frame(bits, nbits, &pos, &f);
        if(i == 0 && f.kind != KindVoiced) return false;
        if(f.kind == KindSilent || f.kind == KindStop || f.kind == KindEof) return false;
        if((f.kind == KindVoiced || f.kind == KindRepeat) && f.p_code) {
            if(n && iabs((int)f.p_code - (int)v[n - 1]) > 10) return false;
            bool seen = false;
            for(uint32_t j = 0; j < n; j++)
                if(v[j] == f.p_code) seen = true;
            if(!seen) distinct++;
            v[n++] = f.p_code;
            if(n == SMOOTH_RUN) return distinct >= 3;
        }
    }
    return false;
}

/* Parses from start to the stop frame. Returns the frame count if it's a phrase (>= 20 frames,
 * loose speech-like score), else 0. */
static uint32_t whole_phrase(const uint8_t* bits, uint32_t nbits, uint32_t start, uint32_t* end) {
    uint32_t pos = start, nv = 0, dp = 0, de = 0;
    int last_p = -1, last_e = -1;
    Frame f;
    for(uint32_t i = 0; i < 400; i++) {
        parse_frame(bits, nbits, &pos, &f);
        if(f.kind == KindEof) return 0;
        if(f.kind == KindStop) {
            const uint32_t n = i + 1;
            if(n < 20 || nv < 6) return 0;
            const float score = ((float)dp + 3.0f * (float)de) / (float)(nv - 1);
            if(score >= SCORE_MAX) return 0;
            *end = pos;
            return n;
        }
        if(f.kind == KindVoiced || f.kind == KindRepeat) {
            if(last_p >= 0) {
                dp += (uint32_t)iabs((int)f.p_code - last_p);
                de += (uint32_t)iabs((int)f.e_code - last_e);
            }
            last_p = f.p_code;
            last_e = f.e_code;
            nv++;
        }
    }
    return 0;
}

uint32_t d6_find_phrases(const uint8_t* bits, uint32_t nbits, D6Phrase* out, uint32_t max_out) {
    uint32_t s = 0, count = 0;
    while(s + 60 < nbits && count < max_out) {
        bool found = false;
        for(uint32_t x = s; x + 60 < nbits; x++) {
            if(!speech_starts_here(bits, nbits, x)) continue;
            uint32_t end;
            const uint32_t n = whole_phrase(bits, nbits, x, &end);
            if(!n) continue;
            out[count].start = x;
            out[count].end = end;
            out[count].frames = (uint16_t)n;
            count++;
            s = end;
            found = true;
            break;
        }
        if(!found) break;
    }
    return count;
}

/* ---------------- synthesis ---------------- */

static float rnd(D6Synth* s) { /* uniform in [-0.5, 0.5) */
#ifdef D6_NO_NOISE
    (void)s;
    return 0.0f;
#endif
    s->rng ^= s->rng << 13;
    s->rng ^= s->rng >> 17;
    s->rng ^= s->rng << 5;
    return (float)(s->rng >> 8) / 16777216.0f - 0.5f;
}

void d6_synth_start(D6Synth* s, const uint8_t* bits, uint32_t nbits, const D6Phrase* p) {
    memset(s, 0, sizeof(*s));
    s->bits = bits;
    s->nbits = nbits;
    s->pos = p->start;
    s->end = p->end;
    s->rng = 0x12345678u;
}

/* Loads the next frame into *_new. Returns false at the stop frame. */
static bool next_frame(D6Synth* s) {
    Frame f;
    parse_frame(s->bits, s->nbits, &s->pos, &f);
    if(f.kind == KindStop || f.kind == KindEof) return false;
    if(f.kind == KindSilent) {
        s->e_new = 0.0f;
        s->per_new = s->per_cur;
        memcpy(s->k_new, s->k_cur, sizeof(s->k_new));
    } else {
        s->e_new = (float)d6_energy[f.e_code] / 127.0f;
        s->per_new = f.p_code ? (float)d6_pitch16[f.p_code] / 16.0f : 0.0f;
        if(f.kind == KindRepeat) {
            memcpy(s->k_new, s->k_cur, sizeof(s->k_new));
        } else {
            const uint32_t nk = (f.kind == KindVoiced) ? 10 : 4;
            for(uint32_t i = 0; i < 10; i++)
                s->k_new[i] = (i < nk) ? (float)d6_k[i][f.kidx[i]] / 2048.0f : 0.0f;
        }
    }
    s->vchange = ((s->per_cur == 0.0f) != (s->per_new == 0.0f)) || (s->e_cur == 0.0f);
    return true;
}

/* TI-style synthesis, see D6Synth. */
static uint32_t synth_run_ti(D6Synth* s, float* out, uint32_t n) {
    uint32_t w = 0;
    while(w < n && !s->done) {
        if(s->n == 0) {
            const bool was_unvoiced = s->per_cur == 0.0f, was_silent = s->e_cur == 0.0f;
            if(s->tail) {
                s->done = true;
                break;
            }
            if(!next_frame(s)) { /* stop frame: fade to silence over one more frame */
                s->tail = true;
                s->e_new = 0.0f;
                s->per_new = s->per_cur;
                memcpy(s->k_new, s->k_cur, sizeof(s->k_new));
            }
            const bool unvoiced = s->per_new == 0.0f;
            /* No smoothing across voiced <-> unvoiced, or into unvoiced sound from silence
             * (plosives start abruptly). Voiced sound from silence is smoothed. */
            s->vchange = !s->tail && ((was_unvoiced != unvoiced) || (was_silent && unvoiced) ||
                                      (was_silent && s->e_cur == 0.0f && s->per_cur == 0.0f));
            if(s->vchange) {
                s->e_w = s->e_new;
                s->per_w = s->per_new;
                memcpy(s->k_w, s->k_new, sizeof(s->k_w));
            }
        }
        bool update = false;
        float x;
        if(s->per_w > 0.0f) {
            const float before = s->phase, th = s->per_w > 7.0f ? s->per_w - 6.0f : 1.0f;
            s->phase += 1.0f;
            if(s->phase >= s->per_w) s->phase -= s->per_w;
            update = (before < th && (s->phase >= th || s->phase < before));
            x = (s->phase < 10.0f) ? 1.0f - s->phase / 10.0f : 0.0f;
        } else {
            update = (s->n & 15) == 0;
            x = rnd(s);
        }
        if(update && !s->vchange) {
            /* the timer gives 128 steps per frame */
            const float a = (float)((uint32_t)s->n * 128u / D6_SAMPLES_PER_FRAME) / 128.0f;
            s->e_w = s->e_cur + (s->e_new - s->e_cur) * a;
            s->per_w = s->per_cur + (s->per_new - s->per_cur) * a;
            for(uint32_t i = 0; i < 10; i++)
                s->k_w[i] = s->k_cur[i] + (s->k_new[i] - s->k_cur[i]) * a;
        }
        float u = x * s->e_w;
        for(int i = 9; i >= 0; i--) {
            u = u - s->k_w[i] * s->b[i];
            s->b[i + 1] = s->b[i] + s->k_w[i] * u;
        }
        s->b[0] = u;
        out[w++] = u > 1.0f ? 1.0f : (u < -1.0f ? -1.0f : u);
        if(++s->n == D6_SAMPLES_PER_FRAME) {
            s->n = 0;
            s->e_cur = s->e_new;
            s->per_cur = s->per_new;
            memcpy(s->k_cur, s->k_new, sizeof(s->k_cur));
        }
    }
    return w;
}

uint32_t d6_synth_run(D6Synth* s, float* out, uint32_t n) {
    if(s->ti) return synth_run_ti(s, out, n);
    uint32_t w = 0;
    while(w < n && !s->done) {
        if(s->n == 0 && !next_frame(s)) {
            s->done = true;
            break;
        }
        const float a = s->vchange ? 1.0f : (float)s->n / (float)D6_SAMPLES_PER_FRAME;
        const float e = s->e_cur + (s->e_new - s->e_cur) * a;
        const float per = s->per_cur + (s->per_new - s->per_cur) * a;
        float x;
        if(per > 0.0f) {
            s->phase += 1.0f;
            if(s->phase >= per) s->phase -= per;
            x = (s->phase < 10.0f) ? 1.0f - s->phase / 10.0f : 0.0f;
        } else {
            x = rnd(s);
        }
        float u = x * e;
        for(int i = 9; i >= 0; i--) {
            const float k = s->k_cur[i] + (s->k_new[i] - s->k_cur[i]) * a;
            u = u - k * s->b[i];
            s->b[i + 1] = s->b[i] + k * u;
        }
        s->b[0] = u;
        out[w++] = u > 1.0f ? 1.0f : (u < -1.0f ? -1.0f : u);
        if(++s->n == D6_SAMPLES_PER_FRAME) {
            s->n = 0;
            s->e_cur = s->e_new;
            s->per_cur = s->per_new;
            memcpy(s->k_cur, s->k_new, sizeof(s->k_cur));
        }
    }
    return w;
}
