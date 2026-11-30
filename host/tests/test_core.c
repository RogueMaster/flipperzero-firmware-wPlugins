// Unit tests for the portable core. Build: make -C host test
#include "../../app/core/cdr.h"
#include "../../app/core/dstar.h"
#include "../../app/core/dstar_rx.h"
#include "../../app/core/dstar_tx.h"
#include "../../app/core/mmdvm.h"
#include "../../app/core/setup.h"
#include "../../app/core/cw.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
#define CHECK(cond, ...)                         \
    do {                                         \
        checks++;                                \
        if(!(cond)) {                            \
            failures++;                          \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                 \
            printf("\n");                        \
        }                                        \
    } while(0)

static uint32_t rng = 12345;
static uint32_t rnd(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

// --- coding ---------------------------------------------------------------

static void test_constants(void) {
    CHECK(dstar_crc((const uint8_t*)"123456789", 9) == 0x906E, "CRC-16/X-25 check value");

    uint8_t s[3] = {0};
    for(unsigned i = 0; i < 24; i++)
        if(dstar_scrambler_bit(i)) s[i >> 3] |= (uint8_t)(1u << (i & 7));
    CHECK(memcmp(s, dstar_slow_scrambler, 3) == 0, "scrambler start = 70 4F 93 (got %02X %02X %02X)", s[0], s[1], s[2]);

    for(int i = 0; i < 3; i++)
        CHECK((0x66 ^ dstar_slow_scrambler[i]) == dstar_silence_frame[9 + i], "silence slow data");

    // Byte forms (LSB first) agree with the bit patterns (first bit = MSB).
    uint64_t v = 0;
    for(unsigned i = 0; i < 24; i++) v = (v << 1) | ((dstar_resync_bytes[i >> 3] >> (i & 7)) & 1);
    CHECK(v == DSTAR_RESYNC, "resync bytes vs pattern");
    v = 0;
    for(unsigned i = 0; i < 48; i++) v = (v << 1) | ((dstar_end_bytes[i >> 3] >> (i & 7)) & 1);
    CHECK(v == DSTAR_END, "end bytes vs pattern");
}

static void test_header_fec(void) {
    uint8_t h[41], d[41], bits[660];
    dstar_header_build(h, 0x00, "DIRECT", "DIRECT", "CQCQCQ", "N0CALL", "TEST");
    CHECK(dstar_header_crc_ok(h), "built header CRC");
    dstar_header_encode(h, bits);
    unsigned e = dstar_header_decode(bits, d);
    CHECK(e == 0 && memcmp(h, d, 41) == 0, "clean round trip (errors %u)", e);

    // Random scattered errors: interleaving spreads them, K=3 fixes isolated ones.
    int ok = 0, trials = 200;
    for(int t = 0; t < trials; t++) {
        uint8_t b2[660];
        memcpy(b2, bits, 660);
        for(int k = 0; k < 8; k++) b2[rnd() % 660] ^= 1;
        dstar_header_decode(b2, d);
        if(memcmp(h, d, 41) == 0) ok++;
    }
    CHECK(ok >= trials * 95 / 100, "8 random errors corrected in %d/%d", ok, trials);
    printf("  header FEC: 8 random bit errors in 660 -> %d/%d corrected\n", ok, trials);

    // A burst of 10 consecutive errors on air (a fade) is spread by the interleave.
    memcpy(d, bits, 0);
    uint8_t b3[660];
    memcpy(b3, bits, 660);
    for(int k = 300; k < 310; k++) b3[k] ^= 1;
    dstar_header_decode(b3, d);
    CHECK(memcmp(h, d, 41) == 0, "10-bit burst corrected");
}

// --- RX/TX loopback ---------------------------------------------------------

typedef struct {
    int headers, bad_headers, frames, ends, lost;
    uint8_t header[41];
    uint8_t frames_data[400][12];
} Capture;

static void cap_cb(void* ctx, DStarRxEvent ev, const uint8_t* data, size_t len) {
    Capture* c = ctx;
    (void)len;
    switch(ev) {
    case DStarRxHeader:
        c->headers++;
        memcpy(c->header, data, 41);
        break;
    case DStarRxHeaderBad:
        c->bad_headers++;
        break;
    case DStarRxData:
        if(c->frames < 400) memcpy(c->frames_data[c->frames], data, 12);
        c->frames++;
        break;
    case DStarRxEnd:
        c->ends++;
        break;
    case DStarRxLost:
        c->lost++;
        break;
    }
}

// Frames the host would send: random AMBE, slow data with the resync every 21st.
static void make_frames(uint8_t f[][12], int n) {
    for(int i = 0; i < n; i++) {
        for(int k = 0; k < 9; k++) f[i][k] = (uint8_t)rnd();
        if(i % 21 == 0)
            memcpy(f[i] + 9, dstar_resync_bytes, 3);
        else
            for(int k = 9; k < 12; k++) f[i][k] = (uint8_t)rnd();
    }
}

static DStarTx tx;

// Build a transmission and return its air bits.
static int air_bits(uint8_t* out, int max, const uint8_t h[41], uint8_t f[][12], int n) {
    dstar_tx_init(&tx);
    dstar_tx_set_preamble_ms(&tx, 50);
    CHECK(dstar_tx_push_header(&tx, h), "push header");
    for(int i = 0; i < n; i++) CHECK(dstar_tx_push_frame(&tx, f[i]), "push frame %d", i);
    dstar_tx_push_eot(&tx);
    CHECK(dstar_tx_ready(&tx, 3), "ready");
    dstar_tx_begin(&tx);
    int k = 0;
    uint8_t b;
    while(k < max && dstar_tx_next_bit(&tx, &b)) out[k++] = b;
    return k;
}

static uint8_t bits[200000];
static uint8_t frames[60][12];

static void test_loopback(void) {
    uint8_t h[41];
    dstar_header_build(h, 0x00, "DIRECT", "DIRECT", "CQCQCQ", "N0CALL", "TEST");
    make_frames(frames, 60);
    int n = air_bits(bits, sizeof(bits), h, frames, 60);
    // The last frame's slow data is replaced by the end pattern.
    CHECK(n == 240 + 15 + 660 + 59 * 96 + 72 + 48 + 16, "air length %d", n);

    for(int inv = 0; inv < 2; inv++) {
        static Capture c;
        memset(&c, 0, sizeof(c));
        DStarRx rx;
        dstar_rx_init(&rx, cap_cb, &c);
        for(int i = 0; i < 300; i++) dstar_rx_bit(&rx, (uint8_t)(rnd() & 1)); // noise first
        for(int i = 0; i < n; i++) dstar_rx_bit(&rx, bits[i] ^ (uint8_t)inv);
        for(int i = 0; i < 300; i++) dstar_rx_bit(&rx, (uint8_t)(rnd() & 1));
        CHECK(c.headers == 1 && memcmp(c.header, h, 41) == 0, "inv %d: header", inv);
        CHECK(c.frames == 60, "inv %d: frames %d", inv, c.frames);
        int same = 0;
        for(int i = 0; i < 60 && i < c.frames; i++) same += memcmp(c.frames_data[i], frames[i], i == 59 ? 9 : 12) == 0;
        CHECK(same == 60, "inv %d: %d/60 frames identical", inv, same);
        CHECK(c.ends == 1 && c.lost == 0, "inv %d: end %d lost %d", inv, c.ends, c.lost);
        CHECK(rx.stats.inverted == (uint32_t)inv, "inv %d: polarity stat", inv);
    }

    // Late entry: start 1000 bits into the frames (header missed).
    {
        static Capture c;
        memset(&c, 0, sizeof(c));
        DStarRx rx;
        dstar_rx_init(&rx, cap_cb, &c);
        int start = 240 + 15 + 660 + 1000;
        for(int i = start; i < n; i++) dstar_rx_bit(&rx, bits[i]);
        // First resync after the cut: frame 21 (validated at frame 42).
        CHECK(c.headers == 0 && rx.stats.late_entries == 1, "late entry");
        CHECK(c.frames == 60 - 42, "late entry frames %d", c.frames);
        int same = 0;
        for(int i = 0; i < c.frames && i < 18; i++) same += memcmp(c.frames_data[i], frames[42 + i], i == 17 ? 9 : 12) == 0;
        CHECK(same == 18, "late entry: %d/18 identical", same);
        CHECK(c.ends == 1, "late entry end");
    }

    // Lost: stop mid-stream, then noise.
    {
        static Capture c;
        memset(&c, 0, sizeof(c));
        DStarRx rx;
        dstar_rx_init(&rx, cap_cb, &c);
        for(int i = 0; i < 240 + 15 + 660 + 30 * 96; i++) dstar_rx_bit(&rx, bits[i]);
        for(int i = 0; i < 5000; i++) dstar_rx_bit(&rx, (uint8_t)(rnd() & 1));
        CHECK(c.headers == 1 && c.lost == 1 && c.ends == 0, "lost after noise (lost %d)", c.lost);
    }
}

static void test_noise_false_syncs(void) {
    static Capture c;
    memset(&c, 0, sizeof(c));
    DStarRx rx;
    dstar_rx_init(&rx, cap_cb, &c);
    const int N = 4800 * 600; // 10 minutes of noise
    for(int i = 0; i < N; i++) dstar_rx_bit(&rx, (uint8_t)(rnd() & 1));
    printf(
        "  10 min of random bits: %u frame syncs, %d good headers, %d bad, %u late entries, %d frames out\n",
        rx.stats.frame_syncs, c.headers, c.bad_headers, rx.stats.late_entries, c.frames);
    CHECK(c.headers == 0 && c.frames == 0, "noise produced output");
}

// --- level/duration and clock recovery --------------------------------------

typedef struct {
    DStarRx* rx;
} CdrCtx;
static void cdr_bit(void* ctx, uint8_t bit) {
    dstar_rx_bit(((CdrCtx*)ctx)->rx, bit);
}

static void test_runs_and_cdr(void) {
    uint8_t h[41];
    dstar_header_build(h, 0x00, "N0CALL B", "N0CALL G", "CQCQCQ", "N0CALL", "FLPR");
    make_frames(frames, 60);

    for(int ppm_i = 0; ppm_i < 3; ppm_i++) {
        const double ppm = ppm_i == 0 ? 0 : (ppm_i == 1 ? 300 : -300);
        dstar_tx_init(&tx);
        dstar_tx_set_preamble_ms(&tx, 100);
        dstar_tx_push_header(&tx, h);
        for(int i = 0; i < 60; i++) dstar_tx_push_frame(&tx, frames[i]);
        dstar_tx_push_eot(&tx);
        dstar_tx_begin(&tx);

        static Capture c;
        memset(&c, 0, sizeof(c));
        DStarRx rx;
        dstar_rx_init(&rx, cap_cb, &c);
        CdrCtx cc = {&rx};
        Cdr cdr;
        cdr_init(&cdr, 4800, cdr_bit, &cc);
        cdr_run(&cdr, 0, 5000); // silence before

        bool level;
        uint32_t dur;
        uint64_t total = 0;
        int runs = 0;
        double carry = 0;
        while(dstar_tx_next_run(&tx, &level, &dur)) {
            total += dur;
            runs++;
            // Receiver sees the transmitter's clock off by ppm, plus +-8 us of
            // jitter on each edge (the CC1101 samples at 8x the bit rate).
            double d = dur * (1.0 + ppm * 1e-6) + carry;
            double j = ((int)(rnd() % 17) - 8);
            double dd = d + j;
            if(dd < 1) dd = 1;
            carry = d - dd;
            cdr_run(&cdr, level, (uint32_t)lround(dd));
        }
        cdr_run(&cdr, 1, 300);
        cdr_run(&cdr, 0, 50000);
        double expect = (double)(tx.bit_index) * 1e6 / 4800.0;
        if(ppm_i == 0)
            CHECK(fabs((double)total - expect) <= 1.0, "run durations sum %llu vs %.1f", (unsigned long long)total, expect);
        CHECK(c.headers == 1, "ppm %+.0f: header", ppm);
        int same = 0;
        for(int i = 0; i < 60 && i < c.frames; i++) same += memcmp(c.frames_data[i], frames[i], i == 59 ? 9 : 12) == 0;
        CHECK(same == 60 && c.ends == 1, "ppm %+.0f: %d/60 frames, end %d", ppm, same, c.ends);
        printf("  CDR %+4.0f ppm, +-8 us jitter: header %d, %d/60 frames, end %d (%d runs)\n", ppm, c.headers, same, c.ends, runs);
    }
}

// --- duty-cycle bias (receiver a little off the carrier) ----------------------------

// High runs lengthened and low runs shortened by `bias_us`, as a receiver tuned slightly
// off the carrier sees it; 130 us is the 337/78 us split seen on air in the preamble.
static int run_biased(double ppm, double bias_us, bool comp, int* frames_ok) {
    uint8_t h[41];
    dstar_header_build(h, 0x00, "N0CALL B", "N0CALL G", "CQCQCQ", "N0CALL", "FLPR");
    make_frames(frames, 60);
    dstar_tx_init(&tx);
    dstar_tx_set_preamble_ms(&tx, 100);
    dstar_tx_push_header(&tx, h);
    for(int i = 0; i < 60; i++) dstar_tx_push_frame(&tx, frames[i]);
    dstar_tx_push_eot(&tx);
    dstar_tx_begin(&tx);
    static Capture c;
    memset(&c, 0, sizeof(c));
    DStarRx rx;
    dstar_rx_init(&rx, cap_cb, &c);
    CdrCtx cc = {&rx};
    Cdr cdr;
    cdr_init(&cdr, 4800, cdr_bit, &cc);
    cdr_set_dc_comp(&cdr, comp);
    cdr_run(&cdr, 0, 50000); // silence before
    bool level;
    uint32_t dur;
    while(dstar_tx_next_run(&tx, &level, &dur)) {
        double d = dur * (1.0 + ppm * 1e-6) + (level ? bias_us : -bias_us) + ((int)(rnd() % 17) - 8);
        if(d < 1) d = 1;
        cdr_run(&cdr, level, (uint32_t)lround(d));
    }
    cdr_run(&cdr, 1, 300);
    cdr_run(&cdr, 0, 50000);
    int same = 0;
    for(int i = 0; i < 60 && i < c.frames; i++) same += memcmp(c.frames_data[i], frames[i], i == 59 ? 9 : 12) == 0;
    *frames_ok = same;
    return c.headers;
}

static void test_dc_comp(void) {
    const double biases[] = {0, 60, 130};
    const double ppms[] = {0, 300, -300};
    for(int b = 0; b < 3; b++) {
        for(int p = 0; p < 3; p++) {
            int f_off, f_on;
            int h_off = run_biased(ppms[p], biases[b], false, &f_off);
            int h_on = run_biased(ppms[p], biases[b], true, &f_on);
            printf("  bias %3.0f us, %+4.0f ppm: without comp header %d, %d/60 frames; with comp header %d, %d/60\n",
                biases[b], ppms[p], h_off, f_off, h_on, f_on);
            // Always the header; frames as good as without it, and most of them even at the worst
            // bias (the test's frames aren't bit-balanced like real AMBE, so the estimate wobbles).
            CHECK(h_on == 1, "dc comp: bias %.0f us %+.0f ppm -> header (got %d)", biases[b], ppms[p], h_on);
            CHECK(f_on >= f_off && f_on >= (biases[b] > 100 ? 30 : 59), "dc comp: bias %.0f us %+.0f ppm frames %d (without %d)",
                biases[b], ppms[p], f_on, f_off);
            if(biases[b] > 100) CHECK(h_off == 0, "bias %.0f us without comp loses the header (the on-air failure)", biases[b]);
        }
    }
}

// The bias fades while the CC1101's AFC pulls in (seen on air: 130 us at the preamble, gone
// within about half a second). The estimate has to follow it, and stay inside its limit.
static void test_dc_tracking(void) {
    uint8_t h[41];
    dstar_header_build(h, 0x00, "N0CALL B", "N0CALL G", "CQCQCQ", "N0CALL", "FLPR");
    make_frames(frames, 60);
    dstar_tx_init(&tx);
    dstar_tx_set_preamble_ms(&tx, 100);
    dstar_tx_push_header(&tx, h);
    for(int i = 0; i < 60; i++) dstar_tx_push_frame(&tx, frames[i]);
    dstar_tx_push_eot(&tx);
    dstar_tx_begin(&tx);
    static Capture c;
    memset(&c, 0, sizeof(c));
    DStarRx rx;
    dstar_rx_init(&rx, cap_cb, &c);
    CdrCtx cc = {&rx};
    Cdr cdr;
    cdr_init(&cdr, 4800, cdr_bit, &cc);
    cdr_set_dc_comp(&cdr, true);
    cdr_run(&cdr, 0, 50000);
    bool level;
    uint32_t dur;
    double t = 0, worst = 0, peak = 0;
    bool was_locked = false;
    while(dstar_tx_next_run(&tx, &level, &dur)) {
        double bias = 130.0 * exp(-t / 300000.0); // tau 300 ms
        double d = dur + (level ? bias : -bias) + ((int)(rnd() % 17) - 8);
        if(d < 1) d = 1;
        cdr_run(&cdr, level, (uint32_t)lround(d));
        t += dur;
        if(cdr.dc_locked) was_locked = true;
        if(fabs(cdr.dc_bias) > peak) peak = fabs(cdr.dc_bias);
        // After the preamble (100 ms) the estimate should be close to the true bias.
        if(t > 150000 && cdr.dc_locked && fabs(cdr.dc_bias - bias) > worst) worst = fabs(cdr.dc_bias - bias);
    }
    int same = 0;
    for(int i = 0; i < 60 && i < c.frames; i++) same += memcmp(c.frames_data[i], frames[i], i == 59 ? 9 : 12) == 0;
    printf("  fading bias (130 us, tau 300 ms): header %d, %d/60 frames, estimate within %.1f us, peak %.1f us\n",
        c.headers, same, worst, peak);
    CHECK(was_locked, "dc tracking: locked on the preamble");
    CHECK(c.headers == 1 && same >= 59, "dc tracking: header %d, %d/60 frames", c.headers, same);
    CHECK(worst < 25.0, "dc tracking: estimate follows the fading bias (worst error %.1f us)", worst);
    CHECK(peak <= 0.72 * (1e6 / 4800) + 0.01, "dc tracking: estimate stays inside its limit (peak %.1f us)", peak);

    // The limit holds whatever the input: runs that would drag the estimate far away.
    cdr_init(&cdr, 4800, cdr_bit, &cc);
    cdr_set_dc_comp(&cdr, true);
    for(int i = 0; i < 64; i++) cdr_run(&cdr, i & 1, (i & 1) ? 338 : 78); // a preamble with 130 us bias
    // On the preamble itself the estimate is capped at 0.4 bit (83 us); tracking tops it up after.
    CHECK(cdr.dc_locked && cdr.dc_bias > 70 && cdr.dc_bias < 95, "dc tracking: preamble measured (%.1f us)", (double)cdr.dc_bias);
    for(int i = 0; i < 4000; i++) cdr_run(&cdr, i & 1, (i & 1) ? 400 + (rnd() % 600) : 60 + (rnd() % 40));
    CHECK(fabs(cdr.dc_bias) <= 0.72 * (1e6 / 4800) + 0.01, "dc tracking: clamp holds (%.1f us)", (double)cdr.dc_bias);
    cdr_run(&cdr, 1, 20); // a glitch drops it
    CHECK(!cdr.dc_locked && cdr.dc_bias == 0, "dc tracking: a glitch resets the estimate");
}

// The host stalls mid-stream (the modem sends silence), then its late frames arrive in a
// burst: skipping as many as the silence sent keeps the resync every 21 frames.
static void test_tx_underrun_resume(void) {
    uint8_t h[41];
    dstar_header_build(h, 0, "DIRECT", "DIRECT", "CQCQCQ", "N0CALL", "");
    static uint8_t f[130][12];
    make_frames(f, 130);
    for(int stall = 14; stall <= 32; stall += 6) {
        dstar_tx_init(&tx);
        dstar_tx_set_preamble_ms(&tx, 20);
        static Capture c;
        memset(&c, 0, sizeof(c));
        DStarRx rx;
        dstar_rx_init(&rx, cap_cb, &c);
        dstar_tx_push_header(&tx, h);
        int pushed = 0;
        for(; pushed < 3; pushed++) dstar_tx_push_frame(&tx, f[pushed]);
        dstar_tx_begin(&tx);
        uint8_t b;
        int tick = 0; // host frame times since the start
        bool eot = false;
        for(int guard = 0; guard < 400000 && dstar_tx_next_bit(&tx, &b); guard++) {
            dstar_rx_bit(&rx, b);
            if(guard % 96) continue;
            tick++;
            // Nothing from the host for `stall` frame times after frame 40, then everything it owes at once.
            int due = tick + 3;
            if(tick > 40 && tick <= 40 + stall) due = 43;
            while(pushed < due && pushed < 130) dstar_tx_push_frame(&tx, f[pushed++]);
            if(pushed == 130 && !eot) dstar_tx_push_eot(&tx), eot = true;
        }
        CHECK(tx.fill_frames > 0 && tx.late_dropped == tx.fill_frames, "underrun %d: %u silence frames, %u late frames skipped",
            stall, tx.fill_frames, tx.late_dropped);
        CHECK(rx.stats.resync_misses == 0 && c.lost == 0 && c.ends == 1,
            "underrun %d: stream stays in step (%u resync misses, %d lost, %d ends)", stall, rx.stats.resync_misses, c.lost, c.ends);
        CHECK(c.frames == 130, "underrun %d: %d frames on air for 130 frame times", stall, c.frames);
    }
}

// A false frame sync on noise must not hide a real transmission that starts while its
// "header" is being collected.
static void test_rx_restart(void) {
    uint8_t h[41];
    dstar_header_build(h, 0, "DIRECT", "DIRECT", "CQCQCQ", "N0CALL", "");
    make_frames(frames, 30);
    static uint8_t bits[20000];
    int n = air_bits(bits, sizeof(bits), h, frames, 30);
    for(int gap = 0; gap <= 600; gap += 150) {
        static Capture c;
        memset(&c, 0, sizeof(c));
        DStarRx rx;
        dstar_rx_init(&rx, cap_cb, &c);
        // a fake sync: 16 preamble bits + the frame sync, then `gap` random bits, then the real thing
        for(int i = 0; i < 16; i++) dstar_rx_bit(&rx, (uint8_t)((i & 1) ^ 1));
        for(int i = 14; i >= 0; i--) dstar_rx_bit(&rx, (uint8_t)((DSTAR_FRAME_SYNC >> i) & 1));
        CHECK(rx.state == DStarRxHeaderBits, "restart: fake sync taken");
        for(int i = 0; i < gap; i++) dstar_rx_bit(&rx, (uint8_t)(rnd() & 1));
        for(int i = 0; i < n; i++) dstar_rx_bit(&rx, bits[i]);
        CHECK(c.headers == 1 && c.frames == 30 && c.ends == 1, "restart after %d bits: header %d, %d/30 frames, end %d (restarts %u)",
            gap, c.headers, c.frames, c.ends, rx.stats.restarts);
    }
}

// --- TX underrun and slot keeping -------------------------------------------

static void test_tx_fill(void) {
    uint8_t h[41];
    dstar_header_build(h, 0, "DIRECT", "DIRECT", "CQCQCQ", "N0CALL", "");
    make_frames(frames, 10);
    dstar_tx_init(&tx);
    dstar_tx_set_preamble_ms(&tx, 20);
    dstar_tx_push_header(&tx, h);
    for(int i = 0; i < 10; i++) dstar_tx_push_frame(&tx, frames[i]);
    // no EOT: the host stops. Expect 10 frames, then silence up to the limit, then end.
    dstar_tx_begin(&tx);
    static Capture c;
    memset(&c, 0, sizeof(c));
    DStarRx rx;
    dstar_rx_init(&rx, cap_cb, &c);
    uint8_t b;
    while(dstar_tx_next_bit(&tx, &b)) dstar_rx_bit(&rx, b);
    CHECK(tx.fill_frames == DSTAR_TX_MAX_FILL, "fill frames %u", tx.fill_frames);
    CHECK(c.frames == 10 + DSTAR_TX_MAX_FILL, "rx frames %d", c.frames);
    CHECK(rx.stats.resync_misses == 0, "silence kept the resync in place (%u misses)", rx.stats.resync_misses);
    CHECK(c.ends == 1, "ended with the end pattern");
}

// Two transmissions queued back to back (the second header arrives while the
// first is still going out) must both come out whole.
static void test_back_to_back(void) {
    uint8_t h1[41], h2[41];
    dstar_header_build(h1, 0, "DIRECT", "DIRECT", "CQCQCQ", "N0ONE", "");
    dstar_header_build(h2, 0, "DIRECT", "DIRECT", "CQCQCQ", "N0TWO", "");
    static uint8_t f1[30][12], f2[30][12];
    make_frames(f1, 30);
    make_frames(f2, 30);
    dstar_tx_init(&tx);
    dstar_tx_set_preamble_ms(&tx, 20);
    static Capture c;
    memset(&c, 0, sizeof(c));
    DStarRx rx;
    dstar_rx_init(&rx, cap_cb, &c);
    dstar_tx_push_header(&tx, h1);
    for(int i = 0; i < 5; i++) dstar_tx_push_frame(&tx, f1[i]);
    CHECK(dstar_tx_ready(&tx, 3) && dstar_tx_begin(&tx), "first begins");
    int pushed1 = 5, pushed2 = -1;
    uint8_t b;
    for(int guard = 0; guard < 400000; guard++) {
        // The host feeds one frame per 96 bits sent, like real time.
        if(guard % 96 == 0) {
            if(pushed1 < 30) dstar_tx_push_frame(&tx, f1[pushed1++]);
            else if(pushed1 == 30) { dstar_tx_push_eot(&tx); pushed1++; dstar_tx_push_header(&tx, h2); pushed2 = 0; }
            else if(pushed2 >= 0 && pushed2 < 30) dstar_tx_push_frame(&tx, f2[pushed2++]);
            else if(pushed2 == 30) { dstar_tx_push_eot(&tx); pushed2++; }
        }
        if(dstar_tx_active(&tx)) {
            if(dstar_tx_next_bit(&tx, &b)) dstar_rx_bit(&rx, b);
        } else {
            // Unkeyed: what the radio layer does after a transmission
            for(int k = 0; k < 200; k++) dstar_rx_bit(&rx, (uint8_t)(rnd() & 1));
            tx.state = DStarTxIdle;
            if(dstar_tx_ready(&tx, 3)) dstar_tx_begin(&tx);
            else if(pushed2 > 30 && !dstar_tx_pending(&tx)) break;
        }
    }
    CHECK(c.headers == 2, "back to back: %d headers", c.headers);
    CHECK(c.frames == 60 && c.ends == 2 && c.lost == 0, "back to back: %d frames, %d ends, %d lost", c.frames, c.ends, c.lost);
    int same = 0;
    for(int i = 0; i < 30; i++) same += memcmp(c.frames_data[i], f1[i], i == 29 ? 9 : 12) == 0;
    for(int i = 0; i < 30; i++) same += memcmp(c.frames_data[30 + i], f2[i], i == 29 ? 9 : 12) == 0;
    CHECK(same == 60, "back to back: %d/60 identical (fill %u)", same, tx.fill_frames);
    printf("  back to back: %d headers, %d frames, %d ends, %u fill frames\n", c.headers, c.frames, c.ends, tx.fill_frames);
}

// The host vanishes mid-transmission (fill-limit ending), then late frames and
// an end arrive, then a new transmission: the leftovers must not wedge it.
static void test_stale_items(void) {
    uint8_t h1[41], h2[41];
    dstar_header_build(h1, 0, "DIRECT", "DIRECT", "CQCQCQ", "N0ONE", "");
    dstar_header_build(h2, 0, "DIRECT", "DIRECT", "CQCQCQ", "N0TWO", "");
    make_frames(frames, 20);
    dstar_tx_init(&tx);
    dstar_tx_set_preamble_ms(&tx, 20);
    dstar_tx_push_header(&tx, h1);
    for(int i = 0; i < 5; i++) dstar_tx_push_frame(&tx, frames[i]);
    dstar_tx_begin(&tx);
    uint8_t b;
    while(dstar_tx_next_bit(&tx, &b)) {
    }
    tx.state = DStarTxIdle;
    // late leftovers of the first, then the second transmission
    for(int i = 5; i < 8; i++) dstar_tx_push_frame(&tx, frames[i]);
    dstar_tx_push_eot(&tx);
    dstar_tx_push_header(&tx, h2);
    for(int i = 0; i < 10; i++) dstar_tx_push_frame(&tx, frames[i]);
    dstar_tx_push_eot(&tx);
    CHECK(!dstar_tx_pending(&tx), "leftovers block the head before cleanup");
    dstar_tx_drop_stale(&tx);
    CHECK(dstar_tx_pending(&tx) && dstar_tx_ready(&tx, 3), "second transmission ready after cleanup");
    static Capture c;
    memset(&c, 0, sizeof(c));
    DStarRx rx;
    dstar_rx_init(&rx, cap_cb, &c);
    dstar_tx_begin(&tx);
    while(dstar_tx_next_bit(&tx, &b)) dstar_rx_bit(&rx, b);
    CHECK(c.headers == 1 && memcmp(c.header, h2, 41) == 0 && c.frames == 10 && c.ends == 1, "second transmission whole (%d frames)", c.frames);
}

// --- MMDVM protocol ---------------------------------------------------------

typedef struct {
    uint8_t out[4096];
    size_t n;
    uint32_t rx_hz, tx_hz;
} Host;

static void host_write(void* ctx, const uint8_t* d, size_t n) {
    Host* h = ctx;
    if(h->n + n <= sizeof(h->out)) {
        memcpy(h->out + h->n, d, n);
        h->n += n;
    }
}
static int cwid_calls;
static char cwid_text[17];
static void host_cwid(void* ctx, const uint8_t* text, size_t len) {
    cwid_calls++;
    size_t n = len < 16 ? len : 16;
    memcpy(cwid_text, text, n);
    cwid_text[n] = 0;
}

static bool host_freq(void* ctx, uint32_t rx, uint32_t txf, uint8_t lvl) {
    Host* h = ctx;
    (void)lvl;
    if(rx < 420000000u || rx > 450000000u) return false;
    h->rx_hz = rx;
    h->tx_hz = txf;
    return true;
}

static void test_mmdvm(void) {
    static Host host;
    memset(&host, 0, sizeof(host));
    MmdvmPlatform p = {.write = host_write, .set_freq = host_freq, .mode_changed = NULL, .cw_id = host_cwid};
    MmdvmModem m;
    dstar_tx_init(&tx);
    mmdvm_init(&m, &p, &host, &tx);

    const uint8_t ver[] = {0xE0, 0x03, 0x00};
    mmdvm_input(&m, ver, sizeof(ver));
    CHECK(host.n > 23 && host.out[0] == 0xE0 && host.out[1] == host.n && host.out[2] == 0x00, "version frame");
    CHECK(host.out[3] == 2 && host.out[4] == 0x01 && host.out[6] == 2, "v2, D-Star only, STM32");
    printf("  version reply: \"%.*s\"\n", (int)host.n - 23, host.out + 23);

    // SET_FREQ as MMDVMHost sends it (17 bytes): 441.000 MHz both ways, level 100%
    host.n = 0;
    uint8_t fq[17] = {0xE0, 17, 0x04, 0x00};
    uint32_t f = 441000000u;
    for(int i = 0; i < 4; i++) fq[4 + i] = fq[8 + i] = (uint8_t)(f >> (8 * i));
    fq[12] = 255;
    mmdvm_input(&m, fq, sizeof(fq));
    CHECK(host.n == 4 && host.out[2] == 0x70 && host.out[3] == 0x04 && host.rx_hz == f, "SET_FREQ ACK");

    // Out of band: NAK
    host.n = 0;
    f = 146520000u;
    for(int i = 0; i < 4; i++) fq[4 + i] = fq[8 + i] = (uint8_t)(f >> (8 * i));
    mmdvm_input(&m, fq, sizeof(fq));
    CHECK(host.n == 5 && host.out[2] == 0x7F && host.out[3] == 0x04, "SET_FREQ NAK out of band");

    // SET_CONFIG v2 (40 bytes): simplex, D-Star on, TX delay 100 ms, idle
    host.n = 0;
    uint8_t cfg[40] = {0xE0, 40, 0x02, 0x80, 0x01, 0x00, 10, 0x00};
    mmdvm_input(&m, cfg, sizeof(cfg));
    CHECK(host.n == 4 && host.out[2] == 0x70 && host.out[3] == 0x02, "SET_CONFIG ACK");
    CHECK(m.simplex && m.dstar_enabled && m.tx_delay_10ms == 10, "config parsed");

    // Split across reads, plus garbage before it
    host.n = 0;
    const uint8_t mode[] = {0x55, 0xAA, 0xE0, 0x04, 0x03, 0x01};
    mmdvm_input(&m, mode, 3);
    mmdvm_input(&m, mode + 3, 3);
    CHECK(host.n == 4 && host.out[2] == 0x70 && host.out[3] == 0x03 && m.mode == 1, "SET_MODE D-Star");

    host.n = 0;
    const uint8_t st[] = {0xE0, 0x03, 0x01};
    mmdvm_input(&m, st, 3);
    CHECK(host.n == 15 && host.out[2] == 0x01 && host.out[3] == 1 && host.out[6] == DSTAR_TX_QUEUE, "status v2 (space %u)", host.out[6]);

    // CW ID: acknowledged either way, but only sent (callback) while TX is allowed
    const uint8_t cwid[] = {0xE0, 9, 0x0A, 'N', '0', 'C', 'A', 'L', 'L'};
    host.n = 0;
    mmdvm_input(&m, cwid, sizeof(cwid));
    CHECK(cwid_calls == 0 && host.n == 4 && host.out[2] == 0x70 && host.out[3] == 0x0A, "unarmed CW ID: ACK, no TX");

    // TX not armed: header refused
    uint8_t hdr[3 + 41] = {0xE0, 44, 0x10};
    dstar_header_build(hdr + 3, 0, "DIRECT", "DIRECT", "CQCQCQ", "N0CALL", "TEST");
    mmdvm_input(&m, hdr, sizeof(hdr));
    CHECK(m.tx_refused == 1 && !dstar_tx_pending(&tx), "unarmed TX refused");
    mmdvm_set_tx_allowed(&m, true);
    mmdvm_input(&m, cwid, sizeof(cwid));
    CHECK(cwid_calls == 1 && strcmp(cwid_text, "N0CALL") == 0, "armed CW ID: sent '%s'", cwid_text);
    mmdvm_input(&m, hdr, sizeof(hdr));
    CHECK(dstar_tx_pending(&tx), "armed TX accepted");
    uint8_t dat[3 + 12] = {0xE0, 15, 0x11};
    memcpy(dat + 3, dstar_silence_frame, 12);
    for(int i = 0; i < 5; i++) mmdvm_input(&m, dat, sizeof(dat));
    CHECK(dstar_tx_queued(&tx) == 6, "header + 5 frames queued");
    host.n = 0;
    mmdvm_input(&m, st, 3);
    CHECK(host.out[6] == DSTAR_TX_QUEUE - 6, "space after header + 5 frames %u", host.out[6]);

    // RX path to the host
    host.n = 0;
    mmdvm_dstar_data(&m, dstar_silence_frame);
    CHECK(host.n == 15 && host.out[1] == 15 && host.out[2] == 0x11, "DSTAR_DATA to host");
    host.n = 0;
    mmdvm_dstar_eot(&m);
    CHECK(host.n == 3 && host.out[2] == 0x13, "DSTAR_EOT to host");
}

static void test_setup(void) {
    int32_t res = 0;
    // Measured on air: the D75 heard 4 FREQEST steps low -> move down 16 synth steps.
    int32_t d75[] = {-6347, -6347, -6347, -6347, -6347};
    CHECK(setup_calibrate(0, d75, 5, &res) == -16 && res == -6347, "calibrate: -6347 Hz -> -16 steps");
    int32_t zero[] = {0, 0, 0};
    CHECK(setup_calibrate(-16, zero, 3, NULL) == -16, "calibrate: already on frequency stays put");
    int32_t outlier[] = {-6347, -6347, 1587, -6347, -4760};
    CHECK(setup_calibrate(0, outlier, 5, &res) == -16 && res == -6347, "calibrate: median rejects an edge sample");
    int32_t up[] = {6347};
    CHECK(setup_calibrate(35, up, 1, NULL) == SETUP_OFFSET_MAX, "calibrate: clamps at +max");
    int32_t down[] = {-15000};
    CHECK(setup_calibrate(-35, down, 1, NULL) == -SETUP_OFFSET_MAX, "calibrate: clamps at -max");
    int32_t r1[] = {198}, r2[] = {199}, r3[] = {-198}, r4[] = {-199};
    CHECK(setup_calibrate(0, r1, 1, NULL) == 0 && setup_calibrate(0, r2, 1, NULL) == 1 &&
              setup_calibrate(0, r3, 1, NULL) == 0 && setup_calibrate(0, r4, 1, NULL) == -1,
          "calibrate: rounds half a step symmetrically");
    CHECK(setup_calibrate(7, NULL, 0, &res) == 7 && res == 0, "calibrate: no samples, no change");

    // Firmware TX bands: n == 0 is Unleashed (everything allowed); US = official US region.
    const SetupBand us[] = {{304100000, 321950000}, {433050000, 434790000}, {915000000, 928000000}};
    const SetupBand narrow[] = {{433050000, 433600000}};
    const SetupBand no70[] = {{902000000, 928000000}};
    CHECK(setup_tx_allowed(NULL, 0, 441000000) && !setup_tx_allowed(NULL, 0, 450500000), "tx_allowed: any firmware keeps 420-450");
    CHECK(!setup_tx_allowed(us, 3, 441000000) && setup_tx_allowed(us, 3, 434000000), "tx_allowed: US region");
    CHECK(!setup_tx_allowed(us, 3, 915000000), "tx_allowed: never outside 70 cm");
    CHECK(setup_default_freq(NULL, 0) == 441000000, "default: 441.000 where allowed");
    CHECK(setup_default_freq(us, 3) == 434000000, "default: 434.000 on stock US firmware");
    CHECK(setup_default_freq(narrow, 1) == 433050000, "default: first clear channel in a narrow band");
    CHECK(setup_default_freq(no70, 1) == 0, "default: 0 = receive only");

    char cs[9];
    CHECK(setup_callsign("n0call", cs) && strcmp(cs, "N0CALL") == 0, "callsign: uppercased");
    CHECK(setup_callsign("  N0CALL  ", cs) && strcmp(cs, "N0CALL") == 0, "callsign: trimmed");
    CHECK(setup_callsign("N0CALL/AB", cs) && strcmp(cs, "N0CALL") == 0, "callsign: suffix dropped");
    CHECK(setup_callsign("2E0ABC", cs), "callsign: may start with a digit");
    CHECK(setup_callsign("N0CALL\n", cs) && strcmp(cs, "N0CALL") == 0, "callsign: a file's trailing newline ends it");
    CHECK(setup_callsign("\r\nn0call\r\n", cs) && strcmp(cs, "N0CALL") == 0, "callsign: CRLF around it");
    CHECK(!setup_callsign("ABCDEF", cs) && !setup_callsign("123456", cs), "callsign: needs letters and digits");
    CHECK(!setup_callsign("K1", cs) && !setup_callsign("N0CALLXYZ", cs), "callsign: 3-8 characters");
    CHECK(!setup_callsign("KR-4PCD", cs) && !setup_callsign("", cs) && !setup_callsign(NULL, cs), "callsign: rejects junk");
}

// Decode a CW run stream back to text from timing alone (marks = toggling runs).
static int cw_decode(CwTx* cw, char* out, size_t max, uint32_t* total_us, uint32_t* lead_us) {
    bool lv;
    uint32_t us, mark = 0, dit = cw->dit_us, half = cw->half_us;
    char sym[8];
    size_t ns = 0, n = 0;
    int runs = 0;
    *total_us = 0;
    *lead_us = 0;
    while(cw_tx_next_run(cw, &lv, &us)) {
        runs++;
        *total_us += us;
        if(us <= half) { // inside a tone
            mark += us;
            continue;
        }
        if(mark) { // a mark just ended
            if(ns < sizeof(sym) - 1) sym[ns++] = mark > 2 * dit ? '-' : '.';
            mark = 0;
        } else if(*total_us == us) {
            *lead_us = us;
            continue;
        }
        if(us >= 2 * dit) { // letter (or word) gap: emit the letter
            sym[ns] = 0;
            for(char c = '/'; c <= 'Z'; c++) {
                const char* code = cw_code(c);
                if(code && strcmp(code, sym) == 0 && n < max - 1) {
                    out[n++] = c;
                    break;
                }
            }
            ns = 0;
            if(us >= 5 * dit && n < max - 1) out[n++] = ' ';
        }
    }
    if(mark && ns < sizeof(sym) - 1) sym[ns++] = mark > 2 * dit ? '-' : '.';
    if(ns) { // the carrier dropping ends the last letter
        sym[ns] = 0;
        for(char c = '/'; c <= 'Z'; c++) {
            const char* code = cw_code(c);
            if(code && strcmp(code, sym) == 0 && n < max - 1) {
                out[n++] = c;
                break;
            }
        }
    }
    while(n && out[n - 1] == ' ') n--;
    out[n] = 0;
    return runs;
}

static void test_overload(void) {
    SetupOverload o = {0};
    int alerts = 0;
    uint32_t t = 1000;
    // A good, strong transmission that decodes: never a warning.
    for(int i = 0; i < 20; i++, t += 200) alerts += setup_overload_step(&o, -20, true, t);
    CHECK(alerts == 0 && o.last == 0, "overload: strong but decoding -> no warning");
    // Weak and undecoded (someone far away, or noise): no warning either.
    for(int i = 0; i < 20; i++, t += 200) alerts += setup_overload_step(&o, -90, false, t);
    CHECK(alerts == 0, "overload: weak and undecoded -> no warning");
    // Saturated and undecoded: one warning after 600 ms, not one per reading.
    int first = -1;
    for(int i = 0; i < 25; i++, t += 200) {
        if(setup_overload_step(&o, -15, false, t)) {
            alerts++;
            if(first < 0) first = i;
        }
    }
    CHECK(alerts == 1 && first == 3, "overload: one warning, after 600 ms (got %d, first at reading %d)", alerts, first);
    CHECK(o.last == ((t - 200) | 1), "overload: last reading time kept for the display");
    // Released and keyed again within 3 s: stays quiet; after a pause it warns again.
    alerts = 0;
    alerts += setup_overload_step(&o, -105, false, t);
    t += 1000;
    for(int i = 0; i < 6; i++, t += 200) alerts += setup_overload_step(&o, -14, false, t);
    CHECK(alerts == 0, "overload: re-key within 3 s -> quiet");
    alerts += setup_overload_step(&o, -105, false, t);
    t += 4000;
    for(int i = 0; i < 6; i++, t += 200) alerts += setup_overload_step(&o, -14, false, t);
    CHECK(alerts == 1, "overload: re-key after a pause -> warns again (got %d)", alerts);
    // A brief spike (under 600 ms) is not an overload.
    SetupOverload q = {0};
    alerts = setup_overload_step(&q, -14, false, 50000) + setup_overload_step(&q, -14, false, 50200) +
             setup_overload_step(&q, -100, false, 50400);
    CHECK(alerts == 0 && q.last == 0, "overload: 400 ms spike ignored");
}

static void test_cw(void) {
    CwTx cw;
    char text[32];
    uint32_t total, lead;
    cw_tx_init(&cw, "n0call", 6, 0, 0);
    CHECK(cw.dit_us == 60000 && cw.half_us == 625, "cw: 20 wpm = 60 ms dit, 800 Hz tone");
    int runs = cw_decode(&cw, text, sizeof(text), &total, &lead);
    CHECK(strcmp(text, "N0CALL") == 0, "cw: N0CALL decodes back (got '%s')", text);
    CHECK(lead == CW_LEAD_MS * 1000, "cw: carrier lead-in %u us", lead);
    // N0CALL: 58 dits of elements and element gaps + 5 letter gaps of 3 dits, + 2 x 100 ms carrier
    CHECK(total == (58 + 15) * 60000 + 2 * CW_LEAD_MS * 1000, "cw: total %u us", total);
    CHECK(runs > 1000, "cw: tone made of short runs (%d)", runs);
    cw_tx_init(&cw, "AB CD", 5, 20, 800);
    cw_decode(&cw, text, sizeof(text), &total, &lead);
    CHECK(strcmp(text, "AB CD") == 0, "cw: word gap kept (got '%s')", text);
    cw_tx_init(&cw, "N0CALL/P", 8, 20, 800);
    cw_decode(&cw, text, sizeof(text), &total, &lead);
    CHECK(strcmp(text, "N0CALL/P") == 0, "cw: slash (got '%s')", text);
    cw_tx_init(&cw, "  ", 2, 20, 800);
    bool lv;
    uint32_t us;
    int n = 0;
    while(cw_tx_next_run(&cw, &lv, &us)) n++;
    CHECK(n >= 1 && n <= 2, "cw: empty text is just a short carrier (%d runs)", n);
}

// A simulated radio that decodes offsets lo..hi (relative to the calibration).
static int8_t tune_run(int lo, int hi, bool* failed, int* tries) {
    SetupTune t;
    setup_tune_start(&t);
    while(!setup_tune_answer(&t, t.probe >= lo && t.probe <= hi)) {
    }
    *failed = t.failed;
    *tries = t.tries;
    return t.result;
}

static void test_tune(void) {
    bool failed;
    int tries;
    // On air: calibrated -16 steps, the D75 decoded -14..-12 -> relative +2..+4 -> keep +3 (-13).
    int8_t r = tune_run(2, 4, &failed, &tries);
    CHECK(!failed && r == 3 && tries == 3, "tune: the on-air case -> +3 (got %d, %d tries)", r, tries);
    r = tune_run(0, 2, &failed, &tries);
    CHECK(!failed && r == 1 && tries == 2, "tune: window 0..+2 -> +1 (got %d)", r);
    r = tune_run(0, 0, &failed, &tries);
    CHECK(!failed && r == 0 && tries == 3, "tune: only 0 decodes -> stay (got %d)", r);
    r = tune_run(-2, 0, &failed, &tries);
    CHECK(!failed && r == -1, "tune: window -2..0 -> -1 (got %d)", r);
    r = tune_run(-6, -4, &failed, &tries);
    CHECK(!failed && r == -5, "tune: window -6..-4 -> -5 (got %d)", r);
    r = tune_run(6, 6, &failed, &tries);
    CHECK(!failed && r == 6, "tune: only +6 decodes -> +6 (got %d)", r);
    r = tune_run(-20, 20, &failed, &tries);
    CHECK(!failed && r == 1 && tries == 2, "tune: wide window -> barely moves (got %d)", r);
    // A window narrower than a probe step, between the coarse points: the fine pass finds it.
    r = tune_run(1, 1, &failed, &tries);
    CHECK(!failed && r == 1, "tune: narrow window at +1 found by the fine pass (got %d, %d tries)", r, tries);
    r = tune_run(-3, -3, &failed, &tries);
    CHECK(!failed && r == -3, "tune: narrow window at -3 (got %d)", r);
    r = tune_run(5, 6, &failed, &tries);
    CHECK(!failed && (r == 5 || r == 6), "tune: window +5..+6 (got %d)", r);
    r = tune_run(50, 60, &failed, &tries);
    CHECK(failed && tries == 13, "tune: nothing within +-2.4 kHz -> failed after %d bursts", tries);
}

int main(void) {
    printf("core tests\n");
    test_constants();
    test_header_fec();
    test_loopback();
    test_noise_false_syncs();
    test_runs_and_cdr();
    test_dc_comp();
    test_dc_tracking();
    test_tx_fill();
    test_tx_underrun_resume();
    test_rx_restart();
    test_back_to_back();
    test_stale_items();
    test_mmdvm();
    test_setup();
    test_cw();
    test_tune();
    test_overload();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
