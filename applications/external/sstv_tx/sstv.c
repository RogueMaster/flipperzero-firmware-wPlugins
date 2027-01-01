#include "sstv.h"
#include <string.h>

#define HALF 500000000ULL /* one half cycle: Hz * ns, where 1e9 is a full cycle */

const SstvMode sstv_modes[SSTV_MODE_COUNT] = {
    {"Robot36", SstvRobot36, 8, 320, 240, 37, 0},
    {"Martin M1", SstvMartin, 44, 320, 256, 115, 457600},
    {"Martin M2", SstvMartin, 40, 320, 256, 59, 228800},
    {"Scottie S1", SstvScottie, 60, 320, 256, 111, 432000},
    {"Scottie S2", SstvScottie, 56, 320, 256, 72, 275200},
    {"PD90", SstvPd, 99, 320, 256, 91, 532000},
    {"PD120", SstvPd, 95, 640, 496, 127, 190000},
};

void sstv_init(Sstv* s, const SstvMode* mode, SstvRowCb cb, void* ctx) {
    memset(s, 0, sizeof(*s));
    s->mode = mode;
    s->row_cb = cb;
    s->ctx = ctx;
}

static int clamp(int v) {
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

static uint32_t level_freq(int v) {
    return 1500 + (uint32_t)clamp(v) * 800 / 255;
}

static int luma(const uint8_t* p) {
    return 16 + (65738 * p[0] + 129057 * p[1] + 25064 * p[2]) / 256000;
}

/* Chroma averaged over the two rows of the pair and n pixels. */
static int chroma(const Sstv* s, int x, int n, bool red) {
    int r = 0, g = 0, b = 0;
    for(int row = 0; row < 2; row++) {
        const uint8_t* p = &s->rgb[row][x * n * 3];
        for(int i = 0; i < n; i++, p += 3) {
            r += p[0];
            g += p[1];
            b += p[2];
        }
    }
    r /= 2 * n;
    g /= 2 * n;
    b /= 2 * n;
    if(red) return 128 + (112439 * r - 94154 * g - 18285 * b) / 256000;
    return 128 + (-37945 * r - 74494 * g + 112439 * b) / 256000;
}

#define VIS_COUNT 13

/* VIS header: leader, start bit, 7 data bits (LSB first), even parity, stop bit. */
static void vis_segment(const Sstv* s, uint32_t* freq, uint32_t* ns) {
    static const uint16_t leader[4][2] = {{1900, 300}, {1200, 10}, {1900, 300}, {1200, 30}};
    int i = s->vis;
    if(i < 4) {
        *freq = leader[i][0];
        *ns = leader[i][1] * 1000000UL;
        return;
    }
    *ns = 30000000;
    if(i == VIS_COUNT - 1) {
        *freq = 1200;
        return;
    }
    int bit = i < 11 ? (s->mode->vis >> (i - 4)) & 1 : __builtin_popcount(s->mode->vis) & 1;
    *freq = bit ? 1100 : 1300;
}

/* Line layout of the RGB modes. ns == 0 marks a colour scan, freq is then the RGB index. */
typedef struct {
    uint16_t freq;
    uint32_t ns;
} RgbStep;

#define RGB_STEPS 8

static const RgbStep martin_steps[RGB_STEPS] = {
    {1200, 4862000},
    {1500, 572000},
    {1, 0},
    {1500, 572000},
    {2, 0},
    {1500, 572000},
    {0, 0},
    {1500, 572000},
};
/* The leading sync is only sent before the first line. */
static const RgbStep scottie_steps[RGB_STEPS] = {
    {1200, 9000000},
    {1500, 1500000},
    {1, 0},
    {1500, 1500000},
    {2, 0},
    {1200, 9000000},
    {1500, 1500000},
    {0, 0},
};

static bool rgb_segment(Sstv* s, uint32_t* freq, uint32_t* ns) {
    bool scottie = s->mode->family == SstvScottie;
    if(s->step == 0) {
        if(!s->row_cb(s->ctx, s->line, s->rgb[0])) {
            s->error = true;
            return false;
        }
        if(scottie && s->line > 0) s->step++;
    }
    const RgbStep* step = &(scottie ? scottie_steps : martin_steps)[s->step];
    if(step->ns) {
        *freq = step->freq;
        *ns = step->ns;
        s->step++;
    } else {
        *freq = level_freq(s->rgb[0][s->px * 3 + step->freq]);
        *ns = s->mode->pixel_ns;
        if(++s->px == s->mode->width) s->px = 0, s->step++;
    }
    if(s->step == RGB_STEPS) s->step = 0, s->line++;
    return true;
}

static bool load_pair(Sstv* s) {
    if(s->row_cb(s->ctx, s->line, s->rgb[0]) && s->row_cb(s->ctx, s->line + 1, s->rgb[1]))
        return true;
    s->error = true;
    return false;
}

/* One sync for two lines, chroma at full width. */
static bool pd_segment(Sstv* s, uint32_t* freq, uint32_t* ns) {
    if(s->step == 0) {
        if(!load_pair(s)) return false;
        *freq = 1200, *ns = 20000000, s->step++;
        return true;
    }
    if(s->step == 1) {
        *freq = 1500, *ns = 2080000, s->step++;
        return true;
    }
    int value;
    if(s->step == 2 || s->step == 5)
        value = luma(&s->rgb[s->step == 5][s->px * 3]);
    else
        value = chroma(s, s->px, 1, s->step == 3);
    *freq = level_freq(value);
    *ns = s->mode->pixel_ns;
    if(++s->px == s->mode->width) s->px = 0, s->step++;
    if(s->step == 6) s->step = 0, s->line += 2;
    return true;
}

static bool next_segment(Sstv* s, uint32_t* freq, uint32_t* ns) {
    if(s->vis < VIS_COUNT) {
        vis_segment(s, freq, ns);
        s->vis++;
        return true;
    }
    if(s->line >= s->mode->height) return false;
    if(s->mode->family == SstvPd) return pd_segment(s, freq, ns);
    if(s->mode->family != SstvRobot36) return rgb_segment(s, freq, ns);
    bool odd = s->line & 1;
    switch(s->step) {
    case 0: /* sync, loading the row pair on even lines */
        if(!odd && !load_pair(s)) return false;
        *freq = 1200, *ns = 9000000, s->step++;
        break;
    case 1:
        *freq = 1500, *ns = 3000000, s->step++, s->px = 0;
        break;
    case 2: /* Y: 88 ms */
        *freq = level_freq(luma(&s->rgb[odd][s->px * 3])), *ns = 88000000 / s->mode->width;
        if(++s->px == s->mode->width) s->step++;
        break;
    case 3:
        *freq = odd ? 2300 : 1500, *ns = 4500000, s->step++;
        break;
    case 4:
        *freq = 1900, *ns = 1500000, s->step++, s->px = 0;
        break;
    default: /* R-Y (even) or B-Y (odd): 44 ms */
        *freq = level_freq(chroma(s, s->px, 2, !odd)), *ns = 44000000 / (s->mode->width / 2);
        if(++s->px == s->mode->width / 2) s->step = 0, s->line++;
        break;
    }
    return true;
}

uint32_t sstv_next(Sstv* s) {
    while(true) {
        if(s->left_ns == 0) {
            if(!next_segment(s, &s->freq, &s->left_ns)) return 0;
        }
        uint64_t to_edge = (HALF - s->phase + s->freq - 1) / s->freq;
        if(to_edge > s->left_ns) {
            /* segment ends before the edge: keep the phase */
            s->phase += (uint64_t)s->freq * s->left_ns;
            s->pending_ns += s->left_ns;
            s->left_ns = 0;
            continue;
        }
        s->left_ns -= to_edge;
        s->phase += (uint64_t)s->freq * to_edge - HALF;
        uint64_t total = s->pending_ns + to_edge + s->carry_ns;
        s->pending_ns = 0;
        s->carry_ns = total % 1000;
        return total / 1000;
    }
}
