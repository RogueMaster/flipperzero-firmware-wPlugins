/* Simulierter CC1101 mit Zaehler auf der Gegenseite, virtuelle Zeit in us. */
#include "../radian.h"
#include "../radio.h"
#include <furi.h>
#include <furi_hal.h>

static int fails, checks;
#define CHECK(c)                                                 \
    do {                                                         \
        checks++;                                                \
        if(!(c)) {                                               \
            fails++;                                             \
            printf("FEHLER %s:%d %s\n", __FILE__, __LINE__, #c); \
        }                                                        \
    } while(0)

const FuriHalSpiBusHandle furi_hal_spi_bus_handle_subghz = {0};
static uint64_t now;
static uint8_t regs[64], fifo[64];
static int fifo_n;
enum {
    IDLE = 1,
    RX = 13,
    TX = 0x13,
    RXOVF = 0x11,
    TXUNF = 0x16
};
static int state;
static uint64_t ready_at, next_byte;
static uint8_t air[1000];
static int air_n;
static uint64_t tx_end;
static bool synced;
static bool slept;
static int cs;

/* Szenario */
static uint8_t meter_year;
static uint32_t meter_serial;
static uint32_t meter_freq = 433820000, tuned;
static bool meter_awake, drop_ack, corrupt, send_data;
static int jitter_ms;
static uint8_t raw[1500];
static int raw_n;
static bool answering;

static uint64_t
    sync_time(int frame, int stage) { /* Zeitpunkt, zu dem das Sync-Wort komplett ist */
    uint64_t t = tx_end + 43000 + 34000; /* Beginn der Nullen im ACK */
    if(frame) t += 14250 + 14000 + 83500 + 50000 + 34000;
    return stage ? t + 14250 + 14000 + 400 : t + 1700;
}
static uint8_t payload(int frame, int i) {
    if(!frame) return 0xA5;
    if(i >= raw_n) return 0x5A;
    return raw[i] ^ ((corrupt && i == 300) ? 0xFF : 0);
}
static int cur_frame, rx_idx;

static void check_request(void) {
    /* Empfaengt der Zaehler genau seine eigene Abfrage? */
    uint8_t want[39];
    radian_build_request(want, meter_year, meter_serial);
    int wake = 0;
    while(wake < air_n && air[wake] == 0x55)
        wake++;
    int d = (int)tuned - (int)meter_freq;
    answering = meter_awake && wake >= 600 && air_n - wake == 39 &&
                !memcmp(air + wake, want, 39) && abs(d) <= 12000;
    CHECK(wake == 616 && air_n == 655);
}

static void step(void) {
    while(1) {
        if(now < ready_at) return;
        if(state == TX) {
            if(next_byte < ready_at) next_byte = ready_at;
            if(next_byte > now) return;
            if(!fifo_n) {
                state = TXUNF;
                tx_end = next_byte;
                check_request();
                return;
            }
            CHECK((regs[0x10] & 0xF) == 6);
            CHECK(regs[8] == 2);
            air[air_n++] = fifo[0];
            memmove(fifo, fifo + 1, --fifo_n);
            next_byte += 3333;
        } else if(state == RX) {
            if(!synced) {
                if(!answering) return;
                int stage = regs[4] == 0xFF;
                bool found = false;
                for(int f = drop_ack; f < (send_data ? 2 : 1); f++) {
                    uint64_t s = sync_time(f, stage);
                    if(s >= ready_at && s <= now) {
                        CHECK(regs[5] == (stage ? 0xF0 : 0x50));
                        CHECK((regs[0x10] & 0xF) == (stage ? 8 : 6));
                        synced = found = true;
                        cur_frame = f;
                        rx_idx = 0;
                        next_byte = s + (stage ? 833 : 3333);
                        break;
                    }
                }
                if(!found) return;
            }
            if(next_byte > now) return;
            if(fifo_n == 64) {
                state = RXOVF;
                return;
            }
            fifo[fifo_n++] = payload(cur_frame, rx_idx++);
            next_byte += regs[4] == 0xFF ? 833 : 3333;
            if(regs[8] == 0) { /* feste Laenge 1: wieder auf Sync warten */
                synced = false;
                ready_at = next_byte;
            }
        } else
            return;
    }
}

uint32_t furi_get_tick(void) {
    return now / 1000;
}
void furi_delay_us(uint32_t us) {
    now += us;
    step();
}
void furi_delay_ms(uint32_t ms) {
    furi_delay_us(ms * 1000 + (rand() % (jitter_ms * 1000 + 1)));
}
bool furi_hal_gpio_read(int pin) {
    (void)pin;
    return false;
}
void furi_hal_spi_acquire(const FuriHalSpiBusHandle* h) {
    (void)h;
    CHECK(!cs);
    cs = 1;
}
void furi_hal_spi_release(const FuriHalSpiBusHandle* h) {
    (void)h;
    CHECK(cs);
    cs = 0;
}

bool furi_hal_spi_bus_trx(
    const FuriHalSpiBusHandle* h,
    const uint8_t* tx,
    uint8_t* rx,
    size_t n,
    uint32_t t) {
    (void)h;
    (void)t;
    now += 5 + n;
    step();
    uint8_t a = tx[0];
    if(a == 0x7F) {
        for(size_t i = 1; i < n; i++) {
            CHECK(fifo_n < 64);
            if(fifo_n < 64) fifo[fifo_n++] = tx[i];
        }
    } else if(a == 0xFF) {
        CHECK((int)n - 1 < fifo_n); /* nie ganz leeren */
        for(size_t i = 1; i < n; i++) {
            rx[i] = fifo[0];
            memmove(fifo, fifo + 1, --fifo_n);
        }
    } else if(n == 1) {
        if(a == 0x36) {
            if(state != RXOVF && state != TXUNF) state = IDLE;
        } else if(a == 0x3A || a == 0x3B) {
            CHECK(state != RX && state != TX);
            fifo_n = 0;
            state = IDLE;
        } else if(a == 0x35 || a == 0x34) {
            CHECK(state == IDLE);
            state = a == 0x35 ? TX : RX;
            ready_at = now + 800;
            next_byte = 0;
            synced = false;
            if(state == TX) air_n = 0;
        } else
            CHECK(!"Strobe");
    } else if((a & 0xC0) == 0xC0) {
        switch(a & 0x3F) {
        case 0x31:
            rx[1] = 0x14;
            break;
        case 0x32:
            rx[1] = 3;
            break;
        case 0x34:
            rx[1] = 0x20;
            break;
        case 0x35:
            rx[1] = state;
            break;
        case 0x3A:
            rx[1] = state == TXUNF ? 0x80 : fifo_n;
            break;
        case 0x3B:
            rx[1] = fifo_n | (state == RXOVF ? 0x80 : 0);
            break;
        }
    } else {
        CHECK(a != 0x00); /* IOCFG2 = Antennenschalter */
        regs[a] = tx[1];
    }
    return true;
}
void furi_hal_subghz_reset(void) {
    state = IDLE;
    memset(regs, 0, 64);
    fifo_n = 0;
    slept = false;
}
void furi_hal_subghz_sleep(void) {
    CHECK(state == IDLE);
    slept = true;
}
void furi_hal_subghz_load_patable(const uint8_t* p) {
    CHECK(p[0] == 0xC0);
}
uint32_t furi_hal_subghz_set_frequency_and_path(uint32_t f) {
    return tuned = f;
}
static bool tx_ok = true;
bool furi_hal_region_is_frequency_allowed(uint32_t f) {
    (void)f;
    return tx_ok;
}
bool furi_hal_subghz_is_frequency_valid(uint32_t f) {
    (void)f;
    return true;
}
void furi_hal_power_suppress_charge_enter(void) {
}
void furi_hal_power_suppress_charge_exit(void) {
}

static volatile bool abort_flag;
static int abort_at = -1;
static void prog(void* c, RadioPhase p, uint8_t pct) {
    (void)c;
    if(p == RadioPhaseWakeup && pct >= abort_at && abort_at > 0) abort_flag = true;
}
static RadioResult run(RadioReading* r) {
    abort_flag = false;
    RadioResult x =
        radio_read_meter(433820000, meter_year, meter_serial, &abort_flag, prog, NULL, r);
    CHECK(slept || x == RadioTxForbidden);
    return x;
}

#ifdef WITH_REFERENCE
size_t ref_request(uint8_t* out, uint8_t y, uint32_t s);
size_t ref_decode(const uint8_t* raw, int n, uint8_t* out, int max);
#endif

static int parse_hex(char* s, uint8_t* out) {
    int n = 0;
    for(char* t = strtok(s, " "); t; t = strtok(NULL, " "))
        out[n++] = strtol(t, 0, 16);
    return n;
}

int main(int argc, char** argv) {
    (void)argc;
#ifdef WITH_REFERENCE
    /* Abfrage bitgleich zur Referenz */
    for(int i = 0; i < 20000; i++) {
        uint8_t a[39], b[128] = {0};
        uint32_t s = rand() % 10000000;
        uint8_t y = rand() % 100;
        radian_build_request(a, y, s);
        CHECK(ref_request(b, y, s) == 39 && !memcmp(a, b, 39));
    }
    /* Decoder gegen Referenz: zufaellige Bytes, 4-fach abgetastet, Flanken um 1 verschoben */
    for(int i = 0; i < 20000; i++) {
        uint8_t r[800] = {0}, a[200], b[200], src[60];
        int bits[60 * 12 + 2], nb = 0, pos = 0, len = 5 + rand() % 55;
        for(int k = 0; k < len; k++) {
            src[k] = rand();
            if(k) bits[nb++] = 0;
            for(int q = 0; q < 8; q++)
                bits[nb++] = (src[k] >> q) & 1;
            for(int q = 0; q < 3; q++)
                bits[nb++] = 1;
        }
        bits[nb++] = 0;
        bits[nb++] = 1;
        for(int k = 0; k < nb;) {
            int e = k;
            while(e < nb && bits[e] == bits[k])
                e++;
            int samples = (e - k) * 4 + (i % 2 ? rand() % 3 - 1 : 0);
            while(samples--) {
                if(bits[k]) r[pos / 8] |= 0x80 >> (pos % 8);
                pos++;
            }
            k = e;
        }
        size_t x = radian_decode(r, pos / 8 + 1, a, 200), y = ref_decode(r, pos / 8 + 1, b, 200);
        CHECK(x == y && !memcmp(a, b, x));
        CHECK(x >= (size_t)len && !memcmp(a, src, len));
    }
#endif
    /* Echte Mitschnitte durch den simulierten Chip */
    FILE* f = fopen(argv[1], "r");
    static char line[20000];
    int frames = 0;
    while(fgets(line, sizeof line, f)) {
        if(line[0] == '#' || strlen(line) < 100) continue;
        char* hex = strchr(line, '|') + 1;
        char* rest = strchr(hex, '|');
        *rest++ = 0;
        uint32_t vol;
        int bat, cnt, hs, he;
        sscanf(rest, "%u|%d|%d|%d|%d", &vol, &bat, &cnt, &hs, &he);
        raw_n = parse_hex(hex, raw);
        meter_year = 20;
        meter_serial = atoi(line + 4);
        for(jitter_ms = 0; jitter_ms <= 12; jitter_ms += 3) {
            RadioReading r;
            meter_awake = send_data = true;
            drop_ack = corrupt = false;
            meter_freq = 433820000;
            RadioResult x = run(&r);
            CHECK(x == RadioOk);
            CHECK(
                r.reading.liters == vol && r.reading.battery_months == bat &&
                r.reading.read_counter == cnt);
            CHECK(
                r.reading.hour_start == hs && r.reading.hour_end == he &&
                r.reading.history_valid && r.reading.clock_valid);
            CHECK(r.rssi_dbm == -58 && r.freq_error_hz == 4761);
        }
        jitter_ms = 1;
        RadioReading r;
        drop_ack = true;
        CHECK(run(&r) == RadioOk);
        drop_ack = false;
        corrupt = true;
        CHECK(run(&r) == RadioCrc);
        corrupt = false;
        send_data = false;
        CHECK(run(&r) == RadioAckOnly);
        send_data = true;
        meter_awake = false;
        CHECK(run(&r) == RadioNoReply);
        meter_awake = true;
        meter_freq += 40000;
        CHECK(run(&r) == RadioNoReply);
        meter_freq -= 40000;
        meter_serial++;
        CHECK(run(&r) == RadioWrongMeter);
        meter_serial--;
        abort_at = 50;
        CHECK(run(&r) == RadioAborted);
        abort_at = -1;

        jitter_ms = 80;
        for(int q = 0; q < 20; q++)
            run(&r);
        jitter_ms = 1; /* RX-Ueberlauf */
        tx_ok = false;
        CHECK(run(&r) == RadioTxForbidden);
        tx_ok = true;
        printf(
            "%s: Zaehler %u -> %u L, Batterie %d, Typ %s\n",
            line,
            meter_serial,
            vol,
            bat,
            (run(&r), r.reading.type));
        frames++;
    }
    CHECK(frames == 6);
    printf("%d Pruefungen, %d Fehler\n", checks, fails);
    return fails != 0;
}
