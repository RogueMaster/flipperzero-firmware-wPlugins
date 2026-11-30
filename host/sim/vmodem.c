// Virtual Flipper modem on a pseudo-terminal, for testing against real
// MMDVMHost. The same core runs as on the Flipper: MMDVM protocol, D-STAR
// RX (fed from recorded/synthesised discriminator audio through the simulated
// CC1101 slicer and clock recovery) and D-STAR TX (bits paced in real time and
// decoded back by a second receiver, so we can see what would have gone on air).
//
// usage: vmodem LINK [--rx FILE.f32 [--rx-delay S] [--rx-repeat S]] [--allow-tx] [--duration S]
// LINK is a symlink created to the pty's slave side; point MMDVMHost's
// [Modem] UARTPort at it.
#define _GNU_SOURCE
#include "../../app/core/cdr.h"
#include "../../app/core/dstar_rx.h"
#include "../../app/core/dstar_tx.h"
#include "../../app/core/mmdvm.h"
#include "cc1101_sim.h"

#include <errno.h>
#include <fcntl.h>
#include <pty.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static int master_fd;
static double t0;
static MmdvmModem modem;
static DStarTx tx;
static DStarRx rx, txmon;
static Cdr cdr;
static Cc1101Sim sim;
static unsigned rx_frames, txmon_frames;

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec * 1e-9;
}
#define LOG(...)                                   \
    do {                                           \
        printf("[vmodem %7.3f] ", now() - t0);     \
        printf(__VA_ARGS__);                       \
        printf("\n");                              \
        fflush(stdout);                            \
    } while(0)

static const char* type_name(uint8_t t) {
    switch(t) {
    case MMDVM_GET_VERSION: return "GET_VERSION";
    case MMDVM_GET_STATUS: return "GET_STATUS";
    case MMDVM_SET_CONFIG: return "SET_CONFIG";
    case MMDVM_SET_MODE: return "SET_MODE";
    case MMDVM_SET_FREQ: return "SET_FREQ";
    case MMDVM_SEND_CWID: return "SEND_CWID";
    case MMDVM_DSTAR_HEADER: return "DSTAR_HEADER";
    case MMDVM_DSTAR_DATA: return "DSTAR_DATA";
    case MMDVM_DSTAR_LOST: return "DSTAR_LOST";
    case MMDVM_DSTAR_EOT: return "DSTAR_EOT";
    case MMDVM_ACK: return "ACK";
    case MMDVM_NAK: return "NAK";
    case MMDVM_QSO_INFO: return "QSO_INFO";
    default: return "?";
    }
}

// Trace frames in both directions (status polls and data frames summarised).
static unsigned polls, data_in, data_out;
static void trace(const char* dir, const uint8_t* f, size_t n) {
    uint8_t t = f[2];
    if(t == MMDVM_GET_STATUS) {
        polls++;
        return;
    }
    if(t == MMDVM_DSTAR_DATA) {
        if(dir[0] == '>')
            data_out++;
        else
            data_in++;
        return;
    }
    char hex[3 * 64 + 4] = {0};
    size_t k = 0;
    for(size_t i = 0; i < n && i < 64; i++) k += (size_t)sprintf(hex + k, "%02X ", f[i]);
    LOG("%s %-12s %s%s", dir, type_name(t), hex, n > 64 ? "..." : "");
}

static void host_write(void* ctx, const uint8_t* d, size_t n) {
    (void)ctx;
    trace("> host", d, n);
    while(n > 0) {
        ssize_t w = write(master_fd, d, n);
        if(w < 0) {
            if(errno == EAGAIN) {
                usleep(1000);
                continue;
            }
            return;
        }
        d += w;
        n -= (size_t)w;
    }
}

static bool host_set_freq(void* ctx, uint32_t rxf, uint32_t txf, uint8_t level) {
    (void)ctx;
    bool ok = rxf >= 420000000u && rxf <= 450000000u && txf >= 420000000u && txf <= 450000000u;
    LOG("set_freq RX %.4f TX %.4f MHz level %u -> %s", rxf / 1e6, txf / 1e6, level, ok ? "ok" : "refused");
    return ok;
}

static void mode_changed(void* ctx, uint8_t mode) {
    (void)ctx;
    LOG("mode -> %u", mode);
}

static void print_header(const char* who, const uint8_t* h) {
    LOG("%s header flags %02X %02X %02X RPT2 '%.8s' RPT1 '%.8s' UR '%.8s' MY '%.8s/%.4s'", who, h[0], h[1], h[2], h + 3,
        h + 11, h + 19, h + 27, h + 35);
}

static void on_rx(void* ctx, DStarRxEvent ev, const uint8_t* d, size_t n) {
    (void)ctx;
    (void)n;
    switch(ev) {
    case DStarRxHeader:
        print_header("RF RX", d);
        rx_frames = 0;
        mmdvm_dstar_header(&modem, d);
        break;
    case DStarRxHeaderBad:
        print_header("RF RX (bad CRC)", d);
        break;
    case DStarRxData:
        rx_frames++;
        mmdvm_dstar_data(&modem, d);
        break;
    case DStarRxEnd:
        LOG("RF RX end after %u frames", rx_frames);
        mmdvm_dstar_eot(&modem);
        break;
    case DStarRxLost:
        LOG("RF RX lost after %u frames", rx_frames);
        mmdvm_dstar_lost(&modem);
        break;
    }
}

static void on_txmon(void* ctx, DStarRxEvent ev, const uint8_t* d, size_t n) {
    (void)ctx;
    (void)n;
    switch(ev) {
    case DStarRxHeader:
        print_header("RF TX (decoded back)", d);
        txmon_frames = 0;
        break;
    case DStarRxHeaderBad:
        print_header("RF TX (decoded back, BAD CRC)", d);
        break;
    case DStarRxData:
        txmon_frames++;
        break;
    case DStarRxEnd:
        LOG("RF TX end pattern after %u frames", txmon_frames);
        break;
    case DStarRxLost:
        LOG("RF TX lost after %u frames", txmon_frames);
        break;
    }
}

static void on_bit(void* ctx, uint8_t b) {
    (void)ctx;
    dstar_rx_bit(&rx, b);
}
static void on_run(void* ctx, bool level, uint32_t us) {
    (void)ctx;
    cdr_run(&cdr, level, us);
}

int main(int argc, char** argv) {
    if(argc < 2) {
        fprintf(stderr, "usage: %s LINK [--rx FILE.f32] [--rx-delay S] [--rx-repeat S] [--allow-tx] [--duration S]\n", argv[0]);
        return 2;
    }
    const char* link = argv[1];
    const char* rx_path = NULL;
    double rx_delay = 5, rx_repeat = 0, duration = 60;
    bool allow_tx = false;
    for(int i = 2; i < argc; i++) {
        if(!strcmp(argv[i], "--rx") && i + 1 < argc) rx_path = argv[++i];
        else if(!strcmp(argv[i], "--rx-delay") && i + 1 < argc) rx_delay = atof(argv[++i]);
        else if(!strcmp(argv[i], "--rx-repeat") && i + 1 < argc) rx_repeat = atof(argv[++i]);
        else if(!strcmp(argv[i], "--allow-tx")) allow_tx = true;
        else if(!strcmp(argv[i], "--duration") && i + 1 < argc) duration = atof(argv[++i]);
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    t0 = now();

    float* samples = NULL;
    size_t nsamples = 0;
    if(rx_path) {
        FILE* f = fopen(rx_path, "rb");
        if(!f) {
            perror(rx_path);
            return 1;
        }
        fseek(f, 0, SEEK_END);
        nsamples = (size_t)ftell(f) / sizeof(float);
        fseek(f, 0, SEEK_SET);
        samples = malloc(nsamples * sizeof(float));
        if(fread(samples, sizeof(float), nsamples, f) != nsamples) return 1;
        fclose(f);
    }

    int slave_fd;
    char name[128];
    if(openpty(&master_fd, &slave_fd, name, NULL, NULL) < 0) {
        perror("openpty");
        return 1;
    }
    struct termios tio;
    tcgetattr(slave_fd, &tio);
    cfmakeraw(&tio);
    tcsetattr(slave_fd, TCSANOW, &tio);
    fcntl(master_fd, F_SETFL, fcntl(master_fd, F_GETFL) | O_NONBLOCK);
    unlink(link);
    if(symlink(name, link) < 0) {
        perror("symlink");
        return 1;
    }
    LOG("pty %s -> %s; TX %s", link, name, allow_tx ? "ALLOWED (simulated, nothing is radiated)" : "refused");

    dstar_tx_init(&tx);
    MmdvmPlatform p = {.write = host_write, .set_freq = host_set_freq, .mode_changed = mode_changed};
    mmdvm_init(&modem, &p, NULL, &tx);
    mmdvm_set_tx_allowed(&modem, allow_tx);
    dstar_rx_init(&rx, on_rx, NULL);
    dstar_rx_init(&txmon, on_txmon, NULL);
    cdr_init(&cdr, 4800, on_bit, NULL);
    cc1101_sim_init(&sim, 48000, 0.1, 0, on_run, NULL);

    double rx_start = -1, tx_start = -1, header_wait = -1;
    size_t rx_pos = 0;
    uint64_t tx_bits = 0;
    uint8_t in[512];
    while(now() - t0 < duration) {
        double t = now() - t0;
        // From the host
        ssize_t r = read(master_fd, in, sizeof(in));
        if(r > 0) {
            // trace host->modem frames: reparse cheaply for the log
            static uint8_t fb[300];
            static size_t fn = 0;
            for(ssize_t i = 0; i < r; i++) {
                if(fn == 0 && in[i] != 0xE0) continue;
                fb[fn++] = in[i];
                if(fn >= 3 && fb[1] >= 3 && fn == fb[1]) {
                    trace("< host", fb, fn);
                    fn = 0;
                } else if(fn >= sizeof(fb)) {
                    fn = 0;
                }
            }
            mmdvm_input(&modem, in, (size_t)r);
        }

        // RF receive (half duplex: not while transmitting)
        if(samples && modem.configured && rx_start < 0) rx_start = t + rx_delay;
        if(samples && rx_start >= 0 && t >= rx_start) {
            size_t due = (size_t)((t - rx_start) * 48000);
            if(due > nsamples) due = nsamples;
            while(rx_pos < due) {
                float s = dstar_tx_active(&tx) ? 0.0f : samples[rx_pos];
                cc1101_sim_push(&sim, s);
                rx_pos++;
            }
            if(rx_pos >= nsamples && rx_repeat > 0) {
                rx_start = t + rx_repeat;
                rx_pos = 0;
            }
        }

        // RF transmit: key up once the header and 3 frames are buffered (or 60 ms passed)
        if(!dstar_tx_active(&tx)) dstar_tx_drop_stale(&tx);
        if(!dstar_tx_active(&tx) && dstar_tx_pending(&tx)) {
            if(header_wait < 0) header_wait = t;
            if(dstar_tx_ready(&tx, 3) || t - header_wait > 0.06) {
                dstar_tx_begin(&tx);
                modem.tx_on = true;
                tx_start = t;
                tx_bits = 0;
                header_wait = -1;
                dstar_rx_reset(&txmon);
                LOG("TX key up (simulated)");
            }
        }
        if(dstar_tx_active(&tx)) {
            uint64_t due = (uint64_t)((t - tx_start) * 4800);
            uint8_t b;
            while(tx_bits < due) {
                if(!dstar_tx_next_bit(&tx, &b)) break;
                dstar_rx_bit(&txmon, b);
                tx_bits++;
            }
            if(!dstar_tx_active(&tx)) {
                modem.tx_on = false;
                tx.state = DStarTxIdle;
                LOG("TX unkey after %.2f s (%u frames from host, %u fill)", tx_bits / 4800.0, tx.frames_sent, tx.fill_frames);
            }
        }
        usleep(1000);
    }
    LOG("done: %u status polls, %u data frames to host, %u from host, %u NAKs, %u TX frames refused", polls, data_out,
        data_in, modem.naks, modem.tx_refused);
    unlink(link);
    return 0;
}
