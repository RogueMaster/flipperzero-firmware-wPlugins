// Replay a run capture from the app's debug build (DS_RUNCAP: runs-NNN-E.bin from
// /ext/apps_data/dstar_hotspot/) through the same clock recovery and D-STAR receiver,
// and show where a transmission's start was lost.
//
//   runs_rx FILE [BITS_FROM_MS]
//
// Prints the RSSI/FREQEST samples and every receiver event on one time line (ms from the
// first run kept), then the recovered bits (64 per line) from BITS_FROM_MS (default: 300 ms
// before the first sample with RSSI above -90 dBm), marking the bit-sync preamble (1010...)
// and the frame sync (111011001010000) where they appear.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../app/core/cdr.h"
#include "../../app/core/dstar.h"
#include "../../app/core/dstar_rx.h"

typedef struct {
    uint32_t run;
    int16_t rssi_x10;
    int16_t pad;
    int32_t freqest;
} Sample;

static double now_us; // time of the run being processed
static uint8_t* bits;
static double* bit_t;
static size_t nbits, capbits;
static DStarRx rx;

static void on_event(void* ctx, DStarRxEvent ev, const uint8_t* d, size_t len) {
    (void)ctx;
    (void)len;
    const char* names[] = {"HEADER ok", "HEADER bad (CRC)", "data", "LOST", "END"};
    if(ev == DStarRxData) return;
    printf("%9.1f ms  %s", now_us / 1000.0, names[ev]);
    if(ev == DStarRxHeader || ev == DStarRxHeaderBad) {
        char my[9] = {0}, ur[9] = {0}, r1[9] = {0};
        memcpy(r1, d + 11, 8);
        memcpy(ur, d + 19, 8);
        memcpy(my, d + 27, 8);
        printf("  my=%.8s ur=%.8s rpt1=%.8s", my, ur, r1);
    }
    printf("  (inv %u)\n", rx.inv);
}

static void on_bit(void* ctx, uint8_t b) {
    (void)ctx;
    if(nbits == capbits) {
        capbits = capbits ? capbits * 2 : 65536;
        bits = realloc(bits, capbits);
        bit_t = realloc(bit_t, capbits * sizeof(double));
    }
    bits[nbits] = b;
    bit_t[nbits++] = now_us;
    uint32_t late_before = rx.stats.late_entries;
    dstar_rx_bit(&rx, b);
    if(rx.stats.late_entries != late_before) printf("%9.1f ms  LATE ENTRY (joined on resyncs)\n", now_us / 1000.0);
}

int main(int argc, char** argv) {
    if(argc < 2) {
        fprintf(stderr, "usage: %s runs-NNN-E.bin [BITS_FROM_MS]\n", argv[0]);
        return 2;
    }
    FILE* f = fopen(argv[1], "rb");
    if(!f) return perror(argv[1]), 1;
    uint32_t h[8];
    if(fread(h, 4, 8, f) != 8 || h[0] != 0x43525344) return fprintf(stderr, "not a DSRC file\n"), 1;
    uint32_t n = h[3], first = h[4], trig = h[5], m = h[6];
    uint16_t* runs = malloc(n * 2);
    Sample* s = malloc(m * sizeof(Sample));
    if(fread(runs, 2, n, f) != n || fread(s, sizeof(Sample), m, f) != m) return fprintf(stderr, "short file\n"), 1;
    fclose(f);
    printf("%s: event %c, %u runs (from run %u), trigger at run %u, %u samples\n", argv[1], (char)h[2], n, first,
        trig, m);

    // Times of each run start.
    double* t = malloc((n + 1) * sizeof(double));
    t[0] = 0;
    for(uint32_t i = 0; i < n; i++) t[i + 1] = t[i] + (runs[i] & 0x7FFF);

    // Samples on the same time line.
    double onset = -1;
    printf("\n-- RSSI / FREQEST (every 200 ms) --\n");
    for(uint32_t i = 0; i < m; i++) {
        if(s[i].run < first || s[i].run > first + n) continue;
        double ts = t[s[i].run - first];
        if(onset < 0 && s[i].rssi_x10 > -900) onset = ts;
        printf("%9.1f ms  RSSI %6.1f dBm  FREQEST %+6ld Hz\n", ts / 1000.0, s[i].rssi_x10 / 10.0, (long)s[i].freqest);
    }
    printf("   trigger at %.1f ms\n", t[trig - first] / 1000.0);

    // Replay.
    printf("\n-- receiver events --\n");
    Cdr cdr;
    cdr_init(&cdr, (float)h[7], on_bit, NULL);
    if(getenv("DC_COMP")) cdr_set_dc_comp(&cdr, true);
    dstar_rx_init(&rx, on_event, NULL);
    for(uint32_t i = 0; i < n; i++) {
        now_us = t[i];
        cdr_run(&cdr, (runs[i] & 0x8000) != 0, runs[i] & 0x7FFF);
    }
    printf("stats: frame syncs %u, headers ok %u bad %u, late entries %u, resyncs %u, lost %u, ends %u\n",
        rx.stats.frame_syncs, rx.stats.headers_ok, rx.stats.headers_bad, rx.stats.late_entries, rx.stats.resyncs,
        rx.stats.lost, rx.stats.ends);

    // Bits from the start of the transmission.
    double from = argc > 2 ? atof(argv[2]) * 1000.0 : (onset >= 0 ? onset - 300000.0 : t[trig - first] - 1500000.0);
    printf("\n-- bits from %.1f ms (64 per line; P = preamble run, S = frame sync) --\n", from / 1000.0);
    size_t b0 = 0;
    while(b0 < nbits && bit_t[b0] < from) b0++;
    size_t b1 = b0 + 64 * 40 < nbits ? b0 + 64 * 40 : nbits;
    for(size_t i = b0; i < b1; i += 64) {
        char line[65], mark[65];
        size_t k;
        for(k = 0; k < 64 && i + k < b1; k++) line[k] = (char)('0' + bits[i + k]), mark[k] = ' ';
        line[k] = mark[k] = 0;
        // frame sync 111011001010000 (either polarity), allowing 1 error
        static const char* fs = "111011001010000";
        for(size_t j = 0; j + 15 <= k; j++) {
            for(int inv = 0; inv < 2; inv++) {
                int e = 0;
                for(int q = 0; q < 15; q++) e += ((line[j + q] - '0') ^ inv) != (fs[q] - '0');
                if(e <= 1) for(int q = 0; q < 15; q++) mark[j + q] = 'S';
            }
        }
        // alternating runs of 16+
        for(size_t j = 0; j + 16 <= k; j++) {
            int ok = 1;
            for(int q = 1; q < 16; q++) ok &= line[j + q] != line[j + q - 1];
            if(ok) for(int q = 0; q < 16; q++) if(mark[j + q] == ' ') mark[j + q] = 'P';
        }
        printf("%9.1f  %s\n           %s\n", bit_t[i] / 1000.0, line, mark);
    }
    return 0;
}
