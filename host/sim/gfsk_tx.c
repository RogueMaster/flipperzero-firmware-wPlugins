// Build a D-STAR transmission with the Flipper's TX code and write what an FM
// receiver's discriminator would see (Hz, float32, 48 kHz), modulated the way
// the CC1101 does it: GFSK, Gaussian BT 0.5, deviation set by DEVIATN.
//
// usage: gfsk_tx OUT.f32 [--dev 1587] [--frames 100] [--noise HZ_RMS] [--offset HZ]
//                [--my CALL] [--suffix SFX] [--ur CQCQCQ] [--rpt1 X] [--rpt2 Y] [--invert] [--seed N]
//
// The air bits come from dstar_tx_next_run(), the same level/duration stream
// the Flipper's async TX would play, so run timing is tested too.
#include "../../app/core/dstar_tx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double gauss(void) {
    double u1 = (rand() + 1.0) / (RAND_MAX + 2.0), u2 = (rand() + 1.0) / (RAND_MAX + 2.0);
    return sqrt(-2 * log(u1)) * cos(2 * M_PI * u2);
}

int main(int argc, char** argv) {
    if(argc < 2) {
        fprintf(stderr, "usage: %s OUT.f32 [--dev HZ] [--frames N] [--noise HZ] [--offset HZ] [--my CALL] ...\n", argv[0]);
        return 2;
    }
    double dev = 1586.9, noise = 0, offset = 0, bt = 0.5;
    int flag1 = 0;
    int nframes = 100;
    bool invert = false;
    const char *my = "N0CALL", *suffix = "FLPR", *ur = "CQCQCQ", *rpt1 = "DIRECT", *rpt2 = "DIRECT";
    for(int i = 2; i < argc; i++) {
        if(!strcmp(argv[i], "--dev") && i + 1 < argc) dev = atof(argv[++i]);
        else if(!strcmp(argv[i], "--bt") && i + 1 < argc) bt = atof(argv[++i]);
        else if(!strcmp(argv[i], "--flag1") && i + 1 < argc) flag1 = (int)strtol(argv[++i], NULL, 0);
        else if(!strcmp(argv[i], "--frames") && i + 1 < argc) nframes = atoi(argv[++i]);
        else if(!strcmp(argv[i], "--noise") && i + 1 < argc) noise = atof(argv[++i]);
        else if(!strcmp(argv[i], "--offset") && i + 1 < argc) offset = atof(argv[++i]);
        else if(!strcmp(argv[i], "--my") && i + 1 < argc) my = argv[++i];
        else if(!strcmp(argv[i], "--suffix") && i + 1 < argc) suffix = argv[++i];
        else if(!strcmp(argv[i], "--ur") && i + 1 < argc) ur = argv[++i];
        else if(!strcmp(argv[i], "--rpt1") && i + 1 < argc) rpt1 = argv[++i];
        else if(!strcmp(argv[i], "--rpt2") && i + 1 < argc) rpt2 = argv[++i];
        else if(!strcmp(argv[i], "--invert")) invert = true;
        else if(!strcmp(argv[i], "--seed") && i + 1 < argc) srand((unsigned)atoi(argv[++i]));
    }

    static DStarTx tx;
    dstar_tx_init(&tx);
    dstar_tx_set_preamble_ms(&tx, 100);
    tx.invert = invert;
    uint8_t h[DSTAR_HEADER_LEN];
    dstar_header_build(h, (uint8_t)flag1, rpt2, rpt1, ur, my, suffix);
    dstar_tx_push_header(&tx, h);

    // Voice: AMBE silence. Slow data: a 20-character message ("0x40-0x43"
    // blocks), the resync every 21st frame. Slow data is scrambled.
    const char* msg = "Flipper D-STAR test ";
    int next_frame = 0;
#define TOP_UP()                                                                       \
    while(next_frame < nframes && dstar_tx_queued(&tx) < 10) {                         \
        uint8_t f[12];                                                                 \
        dstar_build_message_frame(f, (unsigned)next_frame++, msg);                                              \
        dstar_tx_push_frame(&tx, f);                                                   \
    }                                                                                  \
    if(next_frame >= nframes) dstar_tx_push_eot(&tx);
    TOP_UP();
    dstar_tx_begin(&tx);

    // Collect the run stream into a bit-rate NRZ at 48 kHz, then Gaussian-filter it.
    const double fs = 48000, T = 1.0 / 4800;
    size_t cap = (size_t)fs * 60, n = 0;
    float* nrz = calloc(cap, sizeof(float));
    // 50 ms of carrier before and after
    size_t lead = (size_t)(0.05 * fs);
    for(size_t i = 0; i < lead; i++) nrz[n++] = 0;
    bool level;
    uint32_t dur;
    double t_us = 0, t_written = 0;
    while(dstar_tx_next_run(&tx, &level, &dur)) {
        TOP_UP();
        t_us += dur;
        double end_samples = t_us * 1e-6 * fs;
        while(t_written < end_samples && n < cap) {
            nrz[n++] = level ? 1.0f : -1.0f;
            t_written += 1;
        }
    }
    for(size_t i = 0; i < lead && n < cap; i++) nrz[n++] = 0;

    // Gaussian pulse: sigma = sqrt(ln 2) / (2 pi BT) * T
    double sigma = sqrt(log(2.0)) / (2 * M_PI * bt) * T * fs; // samples
    int half = (int)ceil(4 * sigma);
    double* g = malloc(sizeof(double) * (2 * half + 1));
    double gs = 0;
    for(int k = -half; k <= half; k++) gs += g[k + half] = exp(-0.5 * (k / sigma) * (k / sigma));
    for(int k = 0; k <= 2 * half; k++) g[k] /= gs;

    FILE* out = fopen(argv[1], "wb");
    if(!out) {
        perror(argv[1]);
        return 1;
    }
    for(size_t i = 0; i < n; i++) {
        double acc = 0;
        for(int k = -half; k <= half; k++) {
            long j = (long)i - k;
            if(j >= 0 && (size_t)j < n) acc += g[k + half] * nrz[j];
        }
        float y = (float)(acc * dev + offset + (noise > 0 ? noise * gauss() : 0));
        fwrite(&y, sizeof(float), 1, out);
    }
    fclose(out);
    fprintf(stderr, "%s: %.2f s, %u frames sent (%u fill), dev %.1f Hz, BT %.2f\n", argv[1], n / fs, tx.frames_sent,
        tx.fill_frames, dev, bt);
    return 0;
}
