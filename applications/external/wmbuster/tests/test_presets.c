/* Host test for src/radio/wmbus_presets.h: computes data rate, deviation and
 * filter bandwidth from the register bytes with the CC1101 datasheet formulas
 * (SWRS061, 26 MHz crystal) and compares them with EN 13757-4 and TI AN067
 * (SWRA234). */

#include "../src/radio/wmbus_presets.h"

#include <math.h>
#include <stdio.h>

#define F_XTAL 26e6

static int failures = 0;

#define CHECK(cond, ...)         \
    do {                         \
        if(!(cond)) {            \
            printf("FAIL ");     \
            printf(__VA_ARGS__); \
            printf("\n");        \
            failures++;          \
        }                        \
    } while(0)

/* Register map of a preset: value, or -1 when the preset leaves it alone.
 * The layout is the firmware's: address/value pairs, 00 00, 8 PATABLE bytes. */
static void load(const char* name, const uint8_t* p, size_t len, int reg[0x2F]) {
    for(int i = 0; i < 0x2F; i++)
        reg[i] = -1;
    size_t i = 0;
    while(i + 1 < len && p[i] != 0) {
        CHECK(p[i] < 0x2F, "%s: 0x%02X is not a register", name, p[i]);
        if(p[i] < 0x2F) {
            CHECK(reg[p[i]] < 0, "%s: register 0x%02X set twice", name, p[i]);
            reg[p[i]] = p[i + 1];
        }
        i += 2;
    }
    CHECK(i + 10 == len && p[i + 1] == 0, "%s: bad end of the table", name);
}

static double data_rate(const int* r) {
    return (256 + r[0x11]) * exp2(r[0x10] & 0x0F) * F_XTAL / exp2(28);
}
static double bandwidth(const int* r) {
    return F_XTAL / (8.0 * (4 + ((r[0x10] >> 4) & 3)) * exp2((r[0x10] >> 6) & 3));
}
static double deviation(const int* r) {
    return F_XTAL / exp2(17) * (8 + (r[0x15] & 7)) * exp2((r[0x15] >> 4) & 7);
}

static void near(const char* name, const char* what, double got, double want, double tol) {
    printf("%s %s: %.0f\n", name, what, got);
    CHECK(
        fabs(got - want) <= tol, "%s %s: %.0f, expected %.0f +- %.0f", name, what, got, want, tol);
}

static void check(
    const char* name,
    WmbusMode mode,
    const uint8_t* p,
    size_t len,
    double rate,
    double dev,
    double bw,
    double freq,
    int sync) {
    int r[0x2F];
    CHECK(wmbus_preset_for(mode) == p, "%s: wrong preset for the mode", name);
    load(name, p, len, r);

    near(name, "data rate", data_rate(r), rate, rate * 0.002);
    near(name, "deviation", deviation(r), dev, 1000);
    near(name, "filter bandwidth", bandwidth(r), bw, 1000);

    /* The firmware writes FREQ after the preset, in steps of 397 Hz. */
    CHECK(r[0x0D] < 0 && r[0x0E] < 0 && r[0x0F] < 0, "%s: preset sets FREQ", name);
    uint32_t word = (uint32_t)(((uint64_t)wmbus_freq_for(mode) << 16) / 26000000u);
    near(name, "frequency", word * F_XTAL / 65536, freq, 400);

    CHECK((r[0x04] << 8 | r[0x05]) == sync, "%s: sync word", name);
    /* 2-FSK, no chip Manchester, 16/16 sync bits with carrier sense. */
    CHECK(r[0x12] == 0x06, "%s: MDMCFG2 %02X", name, r[0x12]);
    /* Infinite length, no whitening, no CRC; nothing appended to the data. */
    CHECK(r[0x08] == 0x02 && r[0x07] == 0x00, "%s: packet mode", name);
}

int main(void) {
    /* T: 100 kchip/s, meters send with 40..80 kHz deviation; C: 100 kbps,
     * 33.75..56.25 kHz. The receiver is set to 38 kHz (AN067 8.2.2). */
    check(
        "C/T",
        WmbusModeCT,
        k_preset_ct,
        sizeof(k_preset_ct),
        100000,
        38000,
        325000,
        868950000,
        0x543D);
    CHECK(wmbus_preset_for(WmbusModeT1) == k_preset_ct, "T1 preset");
    CHECK(wmbus_preset_for(WmbusModeC1) == k_preset_ct, "C1 preset");
    /* S: 32.768 kchip/s, 40..80 kHz, nominal 50 kHz. */
    check(
        "S1",
        WmbusModeS1,
        k_preset_s1,
        sizeof(k_preset_s1),
        32768,
        50000,
        270000,
        868300000,
        0x7696);

    if(failures)
        printf("%d preset test(s) failed\n", failures);
    else
        printf("all preset tests passed\n");
    return failures ? 1 : 0;
}
