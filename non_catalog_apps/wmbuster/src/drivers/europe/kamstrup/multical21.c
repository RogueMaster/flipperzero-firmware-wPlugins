/* Kamstrup MULTICAL 21 / flowIQ 2200 / KWM water meters.
 *
 * These meters send an ELL (CI 0x8D) frame encrypted with AES-128-CTR;
 * wmbus_app.c unwraps and decrypts it and hands us the inner CI:
 *
 *   0x78  full frame: ordinary DIF/VIF records.
 *   0x79  compact frame. The app expands it into a full frame from the
 *         kamwater formats in protocol/wmbus_compact.c before it gets here,
 *         so this driver sees 0x78.
 *
 * MVTs, field keys and status bits come from wmbusmeters
 * `drivers/src/kamwater.xmq` (detect, fields).
 */

#include "../../engine/driver.h"

#include <stdio.h>
#include <string.h>

/* Data bytes for a DIF; -1 for what these meters never send
 * (variable length, special functions). */
static int dif_data_len(uint8_t dif) {
    static const int8_t k_len[16] = {0, 1, 2, 3, 4, 4, 6, 8, 0, 1, 2, 3, 4, -1, 6, -1};
    return k_len[dif & 0x0F];
}

/* Length of the DIF/DIFE/VIF/VIFE header at p, 0 if malformed. */
static size_t header_len(const uint8_t* p, size_t n) {
    size_t i = 0;
    if(i >= n) return 0;
    while(p[i++] & 0x80)
        if(i >= n) return 0; /* DIF + DIFEs */
    if(i >= n) return 0;
    uint8_t vif = p[i++];
    if((vif & 0x7F) == 0x7C) return 0; /* plain-text VIF */
    if(vif & 0x80) {
        do {
            if(i >= n) return 0;
        } while(p[i++] & 0x80); /* VIFEs */
    }
    return i;
}

typedef struct {
    bool have_total, have_target, have_date, have_flow;
    bool have_status16, have_status32, status_hot;
    int32_t total, target, flow;
    uint16_t date;
    uint32_t status;
    /* temperatures and max flow: value + period ('d' day, 'm' month) */
    bool have_wmin, have_wmax, have_amin, have_amax, have_fmax;
    int32_t wmin, wmax, amin, amax, fmax;
    char wmin_p, wmax_p, amin_p, amax_p, fmax_p;
} Mc21;

static int32_t read_le(const uint8_t* d, int len) {
    uint32_t v = 0;
    for(int k = len - 1; k >= 0; k--)
        v = (v << 8) | d[k];
    if(len < 4 && (v & (1u << (8 * len - 1)))) v |= ~0u << (8 * len); /* sign */
    return (int32_t)v;
}

static bool key_is(const uint8_t* h, size_t hl, const char* key, size_t kl) {
    return hl == kl && memcmp(h, key, kl) == 0;
}
#define KEY(h, hl, s) key_is((h), (hl), (s), sizeof(s) - 1)

static void take(Mc21* m, const uint8_t* h, size_t hl, const uint8_t* d, int dl) {
    int32_t v = read_le(d, dl);
    if(KEY(h, hl, "\x04\x13")) {
        m->total = v;
        m->have_total = true;
    } else if(KEY(h, hl, "\x44\x13")) {
        m->target = v;
        m->have_target = true;
    } else if(KEY(h, hl, "\x42\x6C")) {
        m->date = (uint16_t)v;
        m->have_date = true;
    } else if(KEY(h, hl, "\x02\x3B")) {
        m->flow = v;
        m->have_flow = true;
    } else if(KEY(h, hl, "\x02\xFF\x20")) {
        m->status = (uint16_t)v;
        m->have_status16 = true;
    } else if(KEY(h, hl, "\x04\xFF\x23")) {
        m->status = (uint32_t)v;
        m->have_status32 = true;
    } else if(KEY(h, hl, "\x04\xFF\x24")) {
        m->status = (uint32_t)v;
        m->have_status32 = true;
        m->status_hot = true;
    } else if(KEY(h, hl, "\x52\x3B")) {
        m->fmax = v;
        m->fmax_p = 'm';
        m->have_fmax = true;
    } else if(KEY(h, hl, "\x92\x01\x3B")) {
        m->fmax = v;
        m->fmax_p = 'd';
        m->have_fmax = true;
    } else if(KEY(h, hl, "\x61\x5B")) {
        m->wmin = v;
        m->wmin_p = 'm';
        m->have_wmin = true;
    } else if(KEY(h, hl, "\xA1\x01\x5B")) {
        m->wmin = v;
        m->wmin_p = 'd';
        m->have_wmin = true;
    } else if(KEY(h, hl, "\x51\x5B")) {
        m->wmax = v;
        m->wmax_p = 'm';
        m->have_wmax = true;
    } else if(KEY(h, hl, "\x91\x01\x5B")) {
        m->wmax = v;
        m->wmax_p = 'd';
        m->have_wmax = true;
    } else if(KEY(h, hl, "\x61\x67")) {
        m->amin = v;
        m->amin_p = 'm';
        m->have_amin = true;
    } else if(KEY(h, hl, "\xA1\x01\x67")) {
        m->amin = v;
        m->amin_p = 'd';
        m->have_amin = true;
    } else if(KEY(h, hl, "\x51\x67")) {
        m->amax = v;
        m->amax_p = 'm';
        m->have_amax = true;
    } else if(KEY(h, hl, "\x91\x01\x67")) {
        m->amax = v;
        m->amax_p = 'd';
        m->have_amax = true;
    }
}

/* Walk full-frame records. False if a record is malformed. */
static bool walk(Mc21* m, const uint8_t* a, size_t n) {
    size_t i = 0;
    while(i < n) {
        if(a[i] == 0x2F) {
            i++;
            continue;
        }
        if(a[i] == 0x0F || a[i] == 0x1F) break; /* manufacturer data */
        size_t hl = header_len(a + i, n - i);
        if(!hl) return false;
        int dl = dif_data_len(a[i]);
        if(dl < 0 || i + hl + (size_t)dl > n) return false;
        if(dl > 0 && dl <= 4) take(m, a + i, hl, a + i + hl, dl);
        i += hl + (size_t)dl;
    }
    return true;
}

static const char* duration(uint32_t bucket) {
    static const char* const k[8] = {
        "",
        "1-8 hours",
        "9-24 hours",
        "2-3 days",
        "4-7 days",
        "8-14 days",
        "15-21 days",
        "22-31 days",
    };
    return k[bucket & 7];
}

#define OUT(...)                                                                  \
    do {                                                                          \
        if(pos < cap) pos += (size_t)snprintf(out + pos, cap - pos, __VA_ARGS__); \
    } while(0)

static const char* period(char p) {
    return p == 'd' ? "day" : "month";
}

/* "-1.234" from -1234 (values scaled by 10^-3). */
static const char* milli(int32_t v, char buf[16]) {
    uint32_t u = v < 0 ? (uint32_t)(-(int64_t)v) : (uint32_t)v;
    snprintf(
        buf,
        16,
        "%s%lu.%03lu",
        v < 0 ? "-" : "",
        (unsigned long)(u / 1000),
        (unsigned long)(u % 1000));
    return buf;
}

static size_t render(const Mc21* m, const char* title, char* out, size_t cap) {
    size_t pos = 0;
    char nb[16];
    OUT("%s\n", title);
    if(m->have_total) OUT("Total  %s m3\n", milli(m->total, nb));
    if(m->have_target) OUT("Target  %s m3\n", milli(m->target, nb));
    if(m->have_date) {
        /* Type G date: day b0[4:0], month b1[3:0], year b0[7:5] | b1[7:4]<<3 */
        unsigned day = m->date & 0x1F, mon = (m->date >> 8) & 0x0F;
        unsigned yr = ((m->date >> 5) & 0x07) | ((m->date >> 9) & 0x78);
        OUT("Target on  20%02u-%02u-%02u\n", yr, mon, day);
    }

    if(m->have_status16 || m->have_status32) {
        /* Bits 0..3 are common; the 32-bit word (04FF23/04FF24) adds
         * 4..9 and moves the duration buckets up (kamwater.xmq). */
        static const char* const k_flag[10] = {
            "DRY",
            "REVERSE",
            "LEAK",
            "BURST",
            "TAMPER",
            "LOW_BAT",
            NULL,
            "Q4",
            NULL,
            "NO_USE",
        };
        uint32_t mask = m->have_status32 ? 0x3FFu : 0x00Fu;
        char st[48];
        size_t sp = 0;
        st[0] = 0;
        for(int b = 0; b < 10; b++) {
            if(!(m->status & mask & (1u << b))) continue;
            const char* f = k_flag[b];
            if(b == 6) f = m->status_hot ? "AMB_HIGH" : "AMB_LOW";
            if(!f) continue;
            sp += (size_t)snprintf(st + sp, sizeof(st) - sp, "%s%s", sp ? " " : "", f);
            if(sp >= sizeof(st)) break;
        }
        OUT("Status  %s\n", st[0] ? st : "OK");

        static const char* const k_dur_label[] = {"Dry", "Reversed", "Leaking", "Bursting"};
        static const uint8_t k_shift16[] = {4, 7, 10, 13};
        static const uint8_t k_shift32[] = {11, 14, 17, 20};
        for(int k = 0; k < 4; k++) {
            uint32_t b = (m->status >> (m->have_status32 ? k_shift32[k] : k_shift16[k])) & 7;
            if(b) OUT("%s  %s\n", k_dur_label[k], duration(b));
        }
        if(m->have_status32) {
            uint32_t b = (m->status >> 23) & 7;
            if(b) OUT("%s  %s\n", m->status_hot ? "Amb. high" : "Amb. low", duration(b));
            b = (m->status >> 26) & 7;
            if(b) OUT("Above Q4  %s\n", duration(b));
        }
    }

    if(m->have_flow) OUT("Flow  %s m3/h\n", milli(m->flow, nb));
    if(m->have_fmax) OUT("Flow max  %s m3/h (%s)\n", milli(m->fmax, nb), period(m->fmax_p));
    if(m->have_wmin) OUT("Water min  %ld C (%s)\n", (long)m->wmin, period(m->wmin_p));
    if(m->have_wmax) OUT("Water max  %ld C (%s)\n", (long)m->wmax, period(m->wmax_p));
    if(m->have_amin) OUT("Ambient min  %ld C (%s)\n", (long)m->amin, period(m->amin_p));
    if(m->have_amax) OUT("Ambient max  %ld C (%s)\n", (long)m->amax, period(m->amax_p));
    return pos < cap ? pos : cap - 1;
}

static size_t mc21_decode(const WmbusDecodeCtx* ctx, char* out, size_t cap) {
    static const char* const title = "Kamstrup MULTICAL 21";
    size_t pos = 0;
    Mc21 m;
    memset(&m, 0, sizeof(m));

    if(ctx->ci == 0x78) {
        if(walk(&m, ctx->apdu, ctx->apdu_len)) return render(&m, title, out, cap);
        OUT("%s\nFrame  malformed\n", title);
        return pos;
    }

    if(ctx->ci == 0x79) {
        /* Only reached when the caller didn't expand it (see above). */
        OUT("%s\nCompact  not expanded\n", title);
        return pos;
    }

    return wmbus_engine_render_oms(title, ctx->apdu, ctx->apdu_len, out, cap);
}

static const WmbusMVT k_mvt_mc21[] = {
    {"KAM", 0x1B, 0x06}, /* MULTICAL 21, warm */
    {"KAM", 0x1B, 0x16}, /* MULTICAL 21, cold */
    {"KAM", 0x1D, 0x16}, /* flowIQ 2200 */
    {"KAW", 0x3A, 0x16}, /* flowIQ 2200 */
    {"KAW", 0x3C, 0x16}, /* flowIQ 2200 */
    {"KAW", 0x3C, 0x06},
    {"KAW", 0x42, 0x06}, /* KWM2230 / 3230, warm */
    {"KAW", 0x42, 0x16}, /* KWM2230 / 3230, cold */
    {{0}, 0, 0}};

const WmbusDriver wmbus_drv_kamstrup_multical21 = {
    .title = "Kamstrup MULTICAL 21",
    .mvt = k_mvt_mc21,
    .fn = &(const WmbusDriverFns){.decode_ex = mc21_decode},
};
