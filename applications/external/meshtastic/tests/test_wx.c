// Host test for mt_wx: pulses as a sensor sends them, in; its reading, out.
// SPDX-License-Identifier: GPL-3.0-only
#include "../src/mt_wx.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static MtWxDecoder decoder;
static MtWxReading reading;
static int readings;

static void feed(bool level, uint32_t us) {
    if(mt_wx_feed(&decoder, level, us, &reading)) readings++;
}

// A packet the way all three send one: `bits` of data, most significant first, each a
// 500 us pulse and a gap; `repeats` times with the sync gap before each and after the last.
static void send(uint64_t data, int bits, int sync, int gap0, int gap1, int repeats, int jitter) {
    for(int r = 0; r < repeats; r++) {
        feed(true, 500 + jitter);
        feed(false, (uint32_t)(sync - jitter));
        for(int i = bits - 1; i >= 0; i--) {
            feed(true, (uint32_t)(500 - jitter));
            feed(false, (uint32_t)(((data >> i) & 1 ? gap1 : gap0) + jitter));
        }
    }
    feed(true, 500);
    feed(false, (uint32_t)sync);
}

// rtl_433's lfsr_digest8 with Acurite's generator and key, over three bytes.
static uint8_t digest(uint8_t a, uint8_t b, uint8_t c) {
    const uint8_t message[3] = {a, b, c};
    uint8_t sum = 0, key = 0xF1;
    for(int k = 0; k < 3; k++) {
        for(int i = 7; i >= 0; i--) {
            if((message[k] >> i) & 1) sum ^= key;
            key = (key & 1) ? (uint8_t)((key >> 1) ^ 0x98) : (uint8_t)(key >> 1);
        }
    }
    return sum;
}

static void start(void) {
    mt_wx_reset(&decoder);
    readings = 0;
}

int main(void) {
    // GT-WT-02, the two frames its decoder's source quotes: {37} 34 00 ed 47 60 is
    // +23.7 C, 35 %, channel 1, battery OK; 34 8f 87 15 90 is -12.1 C and "10 %" (below range).
    uint64_t gt1 = 0x3400ED4760ull >> 3, gt2 = 0x348F871590ull >> 3;
    start();
    send(gt1, 37, 9000, 2000, 4000, 1, 0);
    assert(readings == 1 && reading.protocol == 2);
    assert(reading.id == 0x34 && reading.channel == 1 && !reading.battery_low);
    assert(reading.temperature_c10 == 237 && reading.humidity == 35);
    start();
    send(gt2, 37, 9000, 2000, 4000, 4, 60); // four repeats, timings 60 us off
    assert(readings == 4 && reading.temperature_c10 == -121 && reading.humidity == 0);
    start();
    send(gt1 ^ 0x40, 37, 9000, 2000, 4000, 2, 0); // a humidity bit flipped: the sum is off
    assert(readings == 0);

    // Acurite 606TX: id 0F, 9.2 C. (The frame drawn in its decoder's source, 0F 30 5C E7,
    // is a drawing and not a capture: its last byte is not the digest of the others. The
    // digest here is rtl_433's lfsr_digest8 again, so this proves the framing and the
    // fields, and that a wrong digest is refused, but not the digest against a real sensor.)
    uint32_t acurite = 0x0F305C00 | digest(0x0F, 0x30, 0x5C);
    start();
    send(0x0F305CE7, 32, 8500, 2000, 4000, 3, 0);
    assert(readings == 0);
    start();
    send(acurite, 32, 8500, 2000, 4000, 3, -50);
    assert(readings == 3 && reading.protocol == 1);
    assert(reading.id == 0x0F && reading.temperature_c10 == 92 && !reading.battery_low);
    assert(reading.humidity == MT_WX_NO_HUMIDITY && reading.channel == MT_WX_NO_CHANNEL);
    start();
    send(acurite ^ 0x100, 32, 8500, 2000, 4000, 3, 0); // a temperature bit flipped
    assert(readings == 0);

    // Nexus-TH: id A7, battery OK, channel 2, -4.5 C (0xFD3), 1111, 61 %.
    uint64_t nexus = (0xA7ull << 28) | (1ull << 27) | (1ull << 24) | (0xFD3ull << 12) |
                     (0xFull << 8) | 61;
    start();
    send(nexus, 36, 4000, 1000, 2000, 12, 0);
    assert(readings == 12 && reading.protocol == 0);
    assert(reading.id == 0xA7 && reading.channel == 2 && !reading.battery_low);
    assert(reading.temperature_c10 == -45 && reading.humidity == 61);
    start();
    send(nexus & ~(0xFull << 8), 36, 4000, 1000, 2000, 3, 0); // without its 1111
    assert(readings == 0);
    start();
    send(nexus >> 1, 35, 4000, 1000, 2000, 3, 0); // a bit short
    assert(readings == 0);
    // one kind's packet is not another's
    start();
    send(nexus, 36, 9000, 2000, 4000, 2, 0);
    assert(readings == 0);

    // a packet cut off by noise does not stop the next one from being read
    start();
    feed(true, 500);
    feed(false, 4000);
    for(int i = 0; i < 20; i++) {
        feed(true, 500);
        feed(false, 1000);
    }
    feed(true, 3000);
    feed(false, 123);
    send(nexus, 36, 4000, 1000, 2000, 2, 0);
    assert(readings == 2);

    // noise of every kind does no harm, and says nothing
    start();
    srand(1);
    for(int i = 0; i < 200000; i++)
        feed(i & 1, (uint32_t)(rand() % 12000));
    assert(readings == 0);

    printf("test_wx: ok\n");
    return 0;
}
