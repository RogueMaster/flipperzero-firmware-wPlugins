// Run a recorded D-STAR discriminator signal through the Flipper receive chain:
// CC1101 async slicer (simulated) -> clock recovery -> D-STAR receiver.
//
// usage: fixture_rx IN.f32 [--rate 48000] [--invert] [--frames OUT.txt]
//                   [--dc-tau 0.1] [--lp 0] [--offset HZ] [--noise HZ_RMS] [--seed N]
// IN.f32 = float32 samples of instantaneous frequency (Hz), as the reference decoder's
// iq2disc.py writes them. --frames writes each voice frame's 72 bits (as sent)
// one per line, the same format as the reference decoder's voiceframes.txt.
#include "../../app/core/cdr.h"
#include "../../app/core/dstar_rx.h"
#include "cc1101_sim.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    DStarRx rx;
    Cdr cdr;
    FILE* frames;
    double t; // seconds of input consumed (for event times)
    unsigned frames_out;
} Chain;

static void print_call(const char* label, const uint8_t* h) {
    printf("%s flags %02X %02X %02X RPT2 '%.8s' RPT1 '%.8s' UR '%.8s' MY '%.8s/%.4s'\n", label, h[0], h[1], h[2],
        h + 3, h + 11, h + 19, h + 27, h + 35);
}

static void on_event(void* ctx, DStarRxEvent ev, const uint8_t* d, size_t n) {
    Chain* c = ctx;
    (void)n;
    switch(ev) {
    case DStarRxHeader:
        printf("%7.2f ", c->t);
        print_call("HEADER", d);
        break;
    case DStarRxHeaderBad:
        printf("%7.2f ", c->t);
        print_call("HEADER(CRC BAD)", d);
        break;
    case DStarRxData:
        c->frames_out++;
        if(c->frames) {
            for(unsigned i = 0; i < 72; i++) fputc((d[i >> 3] >> (i & 7)) & 1 ? '1' : '0', c->frames);
            fputc('\n', c->frames);
        }
        break;
    case DStarRxEnd:
        printf("%7.2f END after %u frames (bits into the frame at detection %u, slot %u)\n", c->t, c->frames_out, c->rx.qn, c->rx.slot);
        break;
    case DStarRxLost:
        printf("%7.2f LOST after %u frames\n", c->t, c->frames_out);
        break;
    }
}

static void on_bit(void* ctx, uint8_t b) {
    dstar_rx_bit(&((Chain*)ctx)->rx, b);
}

static void on_run(void* ctx, bool level, uint32_t us) {
    cdr_run(&((Chain*)ctx)->cdr, level, us);
}

static double gauss(void) {
    double u1 = (rand() + 1.0) / (RAND_MAX + 2.0), u2 = (rand() + 1.0) / (RAND_MAX + 2.0);
    return sqrt(-2 * log(u1)) * cos(2 * M_PI * u2);
}

int main(int argc, char** argv) {
    if(argc < 2) {
        fprintf(stderr, "usage: %s IN.f32 [--rate HZ] [--invert] [--frames OUT] [--dc-tau S] [--lp HZ] [--offset HZ] [--noise HZ]\n", argv[0]);
        return 2;
    }
    double rate = 48000, dc_tau = 0.1, lp = 0, offset = 0, noise = 0;
    bool invert = false;
    const char* frames_path = NULL;
    for(int i = 2; i < argc; i++) {
        if(!strcmp(argv[i], "--rate") && i + 1 < argc) rate = atof(argv[++i]);
        else if(!strcmp(argv[i], "--invert")) invert = true;
        else if(!strcmp(argv[i], "--frames") && i + 1 < argc) frames_path = argv[++i];
        else if(!strcmp(argv[i], "--dc-tau") && i + 1 < argc) dc_tau = atof(argv[++i]);
        else if(!strcmp(argv[i], "--lp") && i + 1 < argc) lp = atof(argv[++i]);
        else if(!strcmp(argv[i], "--offset") && i + 1 < argc) offset = atof(argv[++i]);
        else if(!strcmp(argv[i], "--noise") && i + 1 < argc) noise = atof(argv[++i]);
        else if(!strcmp(argv[i], "--seed") && i + 1 < argc) srand((unsigned)atoi(argv[++i]));
    }
    FILE* f = fopen(argv[1], "rb");
    if(!f) {
        perror(argv[1]);
        return 1;
    }
    static Chain c;
    memset(&c, 0, sizeof(c));
    if(frames_path) c.frames = fopen(frames_path, "w");
    dstar_rx_init(&c.rx, on_event, &c);
    cdr_init(&c.cdr, 4800, on_bit, &c);
    if(getenv("DC_COMP")) cdr_set_dc_comp(&c.cdr, true);
    Cc1101Sim sim;
    cc1101_sim_init(&sim, rate, dc_tau, lp, on_run, &c);
    sim.invert = invert;

    float buf[4096];
    size_t n, total = 0;
    while((n = fread(buf, sizeof(float), 4096, f)) > 0) {
        for(size_t i = 0; i < n; i++) {
            double x = buf[i] + offset + (noise > 0 ? noise * gauss() : 0);
            cc1101_sim_push(&sim, (float)x);
            c.t = (double)(total + i) / rate;
        }
        total += n;
    }
    cc1101_sim_flush(&sim);
    fclose(f);
    if(c.frames) fclose(c.frames);
    DStarRxStats* s = &c.rx.stats;
    printf("%.2f s: frame syncs %u, headers ok %u bad %u (last header %u corrections), late entries %u, frames %u, "
           "resyncs %u, misses %u, slips %u, ends %u, lost %u, inverted %u; cdr edges %u glitches %u\n",
        (double)total / rate, s->frame_syncs, s->headers_ok, s->headers_bad, s->last_header_errors, s->late_entries,
        s->frames, s->resyncs, s->resync_misses, s->slips, s->ends, s->lost, s->inverted, c.cdr.edges, c.cdr.glitches);
    return 0;
}
