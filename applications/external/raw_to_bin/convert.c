#include "convert.h"
#include <stdio.h>
#include <string.h>

#define CUSTOM "FuriHalSubGhzPresetCustom"
#define VOLPE_DATA \
    "02 0D 03 07 08 32 0B 06 14 00 13 00 12 30 11 4A 10 1C 18 18 19 18 1D 91 1C 00 1B 07 20 FB 22 11 21 B6 00 00 00 C0 00 00 00 00 00 00"
#define TONE_RUNS 228

static uint32_t magnitude(int32_t v) {
    return v < 0 ? (uint32_t)-v : (uint32_t)v;
}

// 1e6 / 32768 = 15625 / 512. Round absolute edges, not each period.
static int32_t tone_run(uint32_t index) {
    if(!(index & 1)) return 14;
    uint32_t phase = ((index / 2) % 512) * 15625 + 256;
    return 14 - (int32_t)(((phase + 15625) >> 9) - (phase >> 9));
}

static uint32_t find_period(const Capture* c) {
    for(uint32_t p = 2; p <= c->count / 2; p += 2) {
        if(!memcmp(c->runs, c->runs + p, (c->count - p) * sizeof(int32_t))) return p;
    }
    return 0;
}

static bool decimal(const char* s, uint32_t* value) {
    if(!*s) return false;
    uint32_t n = 0;
    for(; *s; s++) {
        if(*s < '0' || *s > '9' || n > 99999999) return false;
        n = n * 10 + (*s - '0');
    }
    *value = n;
    return true;
}

// Require stable high, low AND total times. A constant symbol period alone
// also occurs in PWM data and must not trigger tone reconstruction.
static bool stable(uint32_t lo, uint32_t hi) {
    // Two microseconds of edge jitter plus one tick for a fractional period.
    return hi - lo <= 3 || (hi - lo) * 8 <= lo;
}

static void finish_window(ToneScan* scan) {
    ToneWindow* w = &scan->current;
    ToneWindow* a = &scan->accepted;
    if(w->cycles >= 24) {
        if(!a->cycles) {
            *a = *w;
        } else {
            for(unsigned k = 0; k < 3; k++) {
                if(w->min[k] < a->min[k]) a->min[k] = w->min[k];
                if(w->max[k] > a->max[k]) a->max[k] = w->max[k];
                if(!stable(a->min[k], a->max[k])) scan->conflict = true;
            }
            a->cycles += w->cycles;
            a->period_us += w->period_us;
            a->high_us += w->high_us;
        }
    }
    memset(w, 0, sizeof(*w));
}

static void observe(ToneScan* scan, int32_t run) {
    if(run > 0) {
        scan->pending_high = (uint32_t)run;
        return;
    }
    if(!scan->pending_high || scan->conflict) return;
    uint32_t high = scan->pending_high, low = magnitude(run);
    scan->pending_high = 0;
    uint32_t times[] = {high, low, high + low};
    ToneWindow* w = &scan->current;
    if(high < 6 || low < 6 || high + low > 100000) {
        if(w->cycles) finish_window(scan);
        return;
    }
    if(w->cycles) {
        for(unsigned k = 0; k < 3; k++) {
            uint32_t lo = times[k] < w->min[k] ? times[k] : w->min[k];
            uint32_t hi = times[k] > w->max[k] ? times[k] : w->max[k];
            if(!stable(lo, hi)) {
                finish_window(scan);
                break;
            }
        }
    }
    for(unsigned k = 0; k < 3; k++) {
        if(!w->cycles || times[k] < w->min[k]) w->min[k] = times[k];
        if(times[k] > w->max[k]) w->max[k] = times[k];
    }
    w->cycles++;
    w->high_us += high;
    w->period_us += high + low;
}

static bool sample(Capture* c) {
    bool negative = c->line[0] == '-';
    uint32_t n;
    if(!decimal(c->line + negative, &n) || !n || n > 1000000) return false;
    int32_t run = negative ? -(int32_t)n : (int32_t)n;
    uint32_t i = c->count;

    if(i && negative != ((c->runs[0] < 0) ^ (bool)(i & 1))) return false;
    if(i < MAX_RUNS) {
        c->runs[i] = run;
    } else {
        if(i == MAX_RUNS) c->period = find_period(c);
        if(c->period && run != c->runs[i % c->period]) c->period = 0;
    }
    if(c->tone && run != tone_run(i)) c->tone = false;
    observe(&c->scan, run);
    c->count++;
    c->has_sample = true;
    return true;
}

static bool custom_valid(const char* s) {
    size_t len = strlen(s);
    // Register/value pairs, terminator 00 00 and eight PA bytes.
    if(len < 35 || (len + 1) % 6 || strncmp(s + len - 29, "00 00 ", 6)) return false;
    for(size_t i = 0; i < len; i++) {
        if(i % 3 == 2) {
            if(s[i] != ' ') return false;
        } else if(!strchr("0123456789abcdefABCDEF", s[i]))
            return false;
    }
    return true;
}

static bool header(Capture* c) {
    char* key = c->line;
    if(!*key || *key == '#') return true;
    char* v = strchr(key, ':');
    if(!v || c->count) return false;
    *v++ = 0;
    while(*v == ' ' || *v == '\t')
        v++;
    if(!strcmp(key, "Filetype")) {
        if(c->type || strcmp(v, "Flipper SubGhz RAW File")) return false;
        c->type = true;
    } else if(!strcmp(key, "Version")) {
        if(c->version || strcmp(v, "1")) return false;
        c->version = true;
    } else if(!strcmp(key, "Protocol")) {
        if(c->raw || strcmp(v, "RAW")) return false;
        c->raw = true;
    } else if(!strcmp(key, "Frequency")) {
        return !c->frequency && decimal(v, &c->frequency) && c->frequency;
    } else if(!strcmp(key, "Preset")) {
        if(c->preset[0] || (strcmp(v, CUSTOM) && strcmp(v, "FuriHalSubGhzPresetOok270Async") &&
                            strcmp(v, "FuriHalSubGhzPresetOok650Async") &&
                            strcmp(v, "FuriHalSubGhzPreset2FSKDev238Async") &&
                            strcmp(v, "FuriHalSubGhzPreset2FSKDev476Async")))
            return false;
        strcpy(c->preset, v);
    } else if(!strcmp(key, "Custom_preset_module")) {
        c->module = !strcmp(v, "CC1101");
        return c->module;
    } else if(!strcmp(key, "Custom_preset_data")) {
        if(c->custom[0] || strlen(v) >= sizeof(c->custom) || !custom_valid(v)) return false;
        strcpy(c->custom, v);
    }
    return true;
}

void capture_init(Capture* c) {
    memset(c, 0, sizeof(*c));
    c->tone = true;
}

bool capture_feed(Capture* c, const char* data, size_t size) {
    for(size_t i = 0; i < size; i++) {
        char ch = data[i];
        if(!ch) return false;
        bool eol = ch == '\n' || ch == '\r';
        bool space = ch == ' ' || ch == '\t';
        if(eol || (space && c->samples)) {
            while(c->used && (c->line[c->used - 1] == ' ' || c->line[c->used - 1] == '\t'))
                c->used--;
            c->line[c->used] = 0;
            if(c->samples) {
                if(c->used && !sample(c)) return false;
                if(eol && !c->has_sample) return false;
            } else if(!header(c))
                return false;
            c->used = 0;
            if(eol) c->samples = c->has_sample = false;
        } else if(!space || c->used) {
            if(c->used >= sizeof(c->line) - 1) return false;
            c->line[c->used++] = ch;
            if(!c->samples && c->used == 9 && !memcmp(c->line, "RAW_Data:", 9)) {
                if(!c->raw) return false;
                c->samples = true;
                c->used = 0;
            }
        }
    }
    return true;
}

bool capture_finish(Capture* c) {
    if(!capture_feed(c, "\n", 1)) return false;
    finish_window(&c->scan);
    return c->type && c->version && c->raw && c->frequency && c->preset[0] && c->count >= 2 &&
           (strcmp(c->preset, CUSTOM) || (c->module && c->custom[0]));
}

static uint32_t gcd(uint32_t a, uint32_t b) {
    while(b) {
        uint32_t r = a % b;
        a = b;
        b = r;
    }
    return a;
}

// Carry rounding residue across edges. Reject a missing edge or >10% run error.
static bool pack(const Capture* c, BinFile* out, uint32_t n, uint32_t te, bool tone) {
    uint32_t bits = 0, worst = 0;
    out->shortest = 1000001;
    int32_t residue = 0;
    memset(out->bytes, 0, sizeof(out->bytes));
    for(uint32_t i = 0; i < n; i++) {
        int32_t run = tone ? tone_run(i) : c->runs[i];
        int32_t us = (int32_t)magnitude(run);
        int32_t adjusted = us + residue;
        if(adjusted <= 0) return false;
        uint32_t units = ((uint32_t)adjusted + te / 2) / te;
        if(!units || bits + units > MAX_BITS) return false;
        int32_t encoded = (int32_t)(units * te);
        if((uint32_t)encoded < out->shortest) out->shortest = (uint32_t)encoded;
        uint32_t error = magnitude(encoded - us);
        if(error * 10 > (uint32_t)us) return false;
        if(error > worst) worst = error;
        residue = adjusted - encoded;
        for(uint32_t j = 0; j < units; j++, bits++) {
            if(run > 0) out->bytes[bits / 8] |= 0x80 >> (bits % 8);
        }
    }
    // Unleashed reads a partial first byte right-aligned (MSB first).
    unsigned shift = (8 - bits % 8) % 8;
    if(shift) {
        for(int i = (int)((bits - 1) / 8); i >= 0; i--) {
            out->bytes[i] = (out->bytes[i] >> shift) | (i ? out->bytes[i - 1] << (8 - shift) : 0);
        }
    }
    out->te = te;
    out->bits = bits;
    out->max_error = worst;
    return true;
}

static bool fit(const Capture* c, BinFile* out, uint32_t n) {
    uint32_t divisor = 0, total = 0, shortest = 1000000;
    for(uint32_t i = 0; i < n; i++) {
        uint32_t us = magnitude(c->runs[i]);
        divisor = gcd(divisor, us);
        total += us;
        if(us < shortest) shortest = us;
    }
    if(total / divisor <= MAX_BITS) return pack(c, out, n, divisor, false);
    uint32_t start = (total + MAX_BITS - 1) / MAX_BITS;
    uint32_t stop = shortest + shortest / 10;
    if(start > stop) return false;
    uint32_t step = 1 + (stop - start) / 128;
    for(uint32_t te = start; te <= stop; te += step) {
        if(pack(c, out, n, te, false)) return true;
    }
    return false;
}

static uint32_t rounded(uint64_t a, uint64_t b) {
    return (uint32_t)((a + b / 2) / b);
}

// Fit a whole number of periods, minimizing mean period error across the
// block boundary. Preserve the observed duty cycle using absolute edges.
static bool synthesize(const ToneWindow* w, BinFile* out) {
    uint32_t te = 1 + (uint32_t)((w->period_us - 1) / (512ULL * w->cycles));
    uint64_t scale = (uint64_t)te * w->cycles;
    if(w->min[0] < 4 * te || w->min[1] < 4 * te) return false;
    uint32_t best = 0;
    uint64_t best_error = 0;
    for(uint32_t n = 1; n <= MAX_RUNS / 2; n++) {
        uint64_t target = w->period_us * n;
        uint32_t bits = rounded(target, scale);
        if(bits > MAX_BITS) break;
        uint64_t actual = bits * scale;
        uint64_t error = actual > target ? actual - target : target - actual;
        if(!best || error * best <= best_error * n) {
            best = n;
            best_error = error;
            out->bits = bits;
        }
    }
    if(!best) return false;
    out->shortest = 1000000;
    uint32_t pad = (8 - out->bits % 8) % 8;
    uint32_t start = 0;
    for(uint32_t i = 0; i < best; i++) {
        uint32_t fall = rounded(w->period_us * i + w->high_us, scale);
        uint32_t next = rounded(w->period_us * (i + 1), scale);
        if(fall <= start || fall >= next) return false;
        uint32_t high = (fall - start) * te, low = (next - fall) * te;
        if(high < out->shortest) out->shortest = high;
        if(low < out->shortest) out->shortest = low;
        for(uint32_t bit = start + pad; bit < fall + pad; bit++)
            out->bytes[bit / 8] |= 0x80 >> (bit % 8);
        start = next;
    }
    out->te = te;
    out->synthesized = out->reduced = true;
    return true;
}

typedef struct {
    uint32_t baud;
    uint8_t mantissa, exponent;
} OokRate;

// CC1101 (26 MHz): R = (256 + M) * 2^E * 26 MHz / 2^28.
// Choose the lowest setting with at least ten async samples per short run.
static const OokRate rates[] = {
    {3794, 0x32, 7},
    {9596, 0x83, 8},
    {38383, 0x83, 10},
    {76767, 0x83, 11},
    {130920, 0x4A, 12},
    {230103, 0x22, 13},
};

static int reg_offset(const char* data, const char* address) {
    for(int i = 0; data[i] && strncmp(data + i, "00 00 ", 6); i += 6) {
        if(!strncmp(data + i, address, 2)) return i + 3;
    }
    return -1;
}

static bool async_ook(const Capture* c) {
    if(!strcmp(c->preset, "FuriHalSubGhzPresetOok650Async") ||
       !strcmp(c->preset, "FuriHalSubGhzPresetOok270Async"))
        return true;
    if(strcmp(c->preset, CUSTOM)) return false;
    int packet = reg_offset(c->custom, "08"), modem = reg_offset(c->custom, "12");
    return packet >= 0 && modem >= 0 && !strncmp(c->custom + packet, "32", 2) &&
           !strncmp(c->custom + modem, "30", 2);
}

static unsigned nibble(char ch) {
    if(ch >= '0' && ch <= '9') return ch - '0';
    return (ch | 32) - 'a' + 10;
}

static bool select_rate(const Capture* c, BinFile* out, char* data) {
    if(out->shortest < 6) return false;
    unsigned i = 0;
    while(i + 1 < sizeof(rates) / sizeof(rates[0]) &&
          (uint64_t)rates[i].baud * out->shortest < 1250000)
        i++;
    const OokRate* r = &rates[i];
    bool custom = !strcmp(c->preset, CUSTOM);
    if(!custom && !i) {
        out->baud = rates[0].baud;
        return false;
    }
    strcpy(data, custom ? c->custom : VOLPE_DATA);
    int m = reg_offset(data, "11"), e = reg_offset(data, "10");
    if(m < 0 || e < 0) return false;
    if(custom) {
        unsigned mantissa = 16 * nibble(data[m]) + nibble(data[m + 1]);
        unsigned exponent = nibble(data[e + 1]);
        uint32_t current = rounded((uint64_t)(256 + mantissa) * 26000000 << exponent, 1UL << 28);
        if(current >= r->baud) {
            out->baud = current;
            return false;
        }
    }
    const char* hex = "0123456789ABCDEF";
    data[m] = hex[r->mantissa >> 4];
    data[m + 1] = hex[r->mantissa & 15];
    data[e + 1] = hex[r->exponent];
    out->baud = r->baud;
    return true;
}

static bool serialize(const Capture* c, ConvertMode mode, BinFile* out) {
    bool volpe = mode == ModeVolpe;
    char data[sizeof(c->custom)];
    bool selected = mode == ModeAuto && async_ook(c) && select_rate(c, out, data);
    const char* preset = (volpe || selected) ? CUSTOM : c->preset;
    bool custom = !strcmp(preset, CUSTOM);
    out->frequency = volpe ? 327700000 : c->frequency;
    int len = snprintf(
        out->file,
        sizeof(out->file),
        "Filetype: Flipper SubGhz Key File\nVersion: 1\nFrequency: %lu\nPreset: %s\n%s%s%s"
        "Protocol: BinRAW\nBit: %lu\nTE: %lu\nRepeat: 200\nBit_RAW: %lu\nData_RAW:",
        (unsigned long)out->frequency,
        preset,
        custom ? "Custom_preset_module: CC1101\nCustom_preset_data: " : "",
        custom ? (volpe    ? VOLPE_DATA :
                  selected ? data :
                             c->custom) :
                 "",
        custom ? "\n" : "",
        (unsigned long)out->bits,
        (unsigned long)out->te,
        (unsigned long)out->bits);
    size_t size = (out->bits + 7) / 8;
    if(len < 0 || (size_t)len + 3 * size + 2 > sizeof(out->file)) return false;
    const char* hex = "0123456789ABCDEF";
    for(size_t i = 0; i < size; i++) {
        out->file[len++] = ' ';
        out->file[len++] = hex[out->bytes[i] >> 4];
        out->file[len++] = hex[out->bytes[i] & 15];
    }
    out->file[len++] = '\n';
    out->file[len] = 0;
    return true;
}

bool convert_capture(const Capture* c, ConvertMode mode, BinFile* out) {
    memset(out, 0, sizeof(*out));
    const ToneWindow* w = &c->scan.accepted;
    bool tone = mode == ModeAuto && async_ook(c) && !c->scan.conflict && w->cycles &&
                w->cycles * 20 >= c->count * 9;
    if(tone) {
        out->pulse_hz = rounded(1000000ULL * w->cycles, w->period_us);
        out->duty_percent = rounded(w->high_us * 100, w->period_us);
        out->cycles = w->cycles;
    }
    if(mode == ModeVolpe || (c->tone && c->count >= TONE_RUNS && !(c->count & 1))) {
        out->reduced = mode != ModeVolpe && c->count > TONE_RUNS;
        if(!pack(c, out, TONE_RUNS, 1, true)) return false;
    } else if(c->count > MAX_RUNS || !fit(c, out, c->count)) {
        // A repeating frame may contain a steady preamble and a data tail.
        // Prefer that frame, including its pauses, over a continuous tone.
        uint32_t p = c->count > MAX_RUNS ? c->period : find_period(c);
        bool repeats = p && !(c->count % p);
        if(repeats && (p > 2 || !tone) && fit(c, out, p)) {
            out->reduced = true;
        } else {
            memset(out->bytes, 0, sizeof(out->bytes));
            if(!tone || !synthesize(w, out)) {
                if(!repeats || p != 2 || !fit(c, out, p)) return false;
                out->reduced = true;
            }
        }
    }
    return serialize(c, mode, out);
}
