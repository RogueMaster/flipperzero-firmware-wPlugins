#include "screen.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned writes;
static bool ack = true, fail = false;
static uint8_t last[32];
static size_t last_n;
bool bus_tx(uint8_t addr, const uint8_t* b, size_t n) {
    assert(addr >= 8 && addr <= 0x77);
    assert(n > 0 && n <= sizeof(last));
    memcpy(last, b, n);
    last_n = n;
    writes++;
    return !fail;
}
bool bus_probe(uint8_t addr) {
    assert(addr >= 8 && addr <= 0x77);
    return ack;
}
void wait_ms(uint32_t n) {
    (void)n;
}
void wait_us(uint32_t n) {
    (void)n;
}
int main(void) {
    Screen s;
    Config c;
    screen_defaults(&c, PCF);
    assert(c.address == 0x27 && c.cols == 16 && c.rows == 2);
    screen_begin(&s, &c);
    screen_init(&s);
    assert(s.ok && s.light && s.on && writes > 0);
    screen_light(&s, false);
    assert(last_n == 1 && last[0] == 0);
    screen_light(&s, true);
    assert(last[0] == 8);
    screen_pattern(&s, 1);
    screen_text(&s, "FLIPPER!\nTEST OK!");
    screen_map(&s, 3);
    assert(s.ok);
    fail = true;
    screen_clear(&s);
    assert(!s.ok && s.tx_err == 1);
    unsigned count = writes;
    screen_text(&s, "x");
    assert(writes == count);
    assert(!screen_diagnostic_write(&s));
    fail = false;
    screen_init(&s);
    assert(s.ok);
    ack = false;
    screen_init(&s);
    assert(!s.ok);
    ack = true;
    for(unsigned d = 0; d < DRIVER_COUNT; d++) {
        screen_defaults(&c, (Driver)d);
        screen_begin(&s, &c);
        screen_init(&s);
        assert(s.ok);
        for(unsigned p = 0; p < 5; p++)
            screen_pattern(&s, p);
        screen_text(&s, "0123456789\nABCDEFGHIJ");
        screen_map(&s, 0);
        screen_scroll(&s, true);
        screen_scroll(&s, false);
        screen_power(&s, false);
        assert(!s.on);
        screen_power(&s, true);
        assert(s.on);
        screen_contrast(&s, 32);
        screen_clear(&s);
        assert(s.ok);
        assert(screen_diagnostic_write(&s));
        if(screen_oled(&c)) {
            for(unsigned i = 0; i < sizeof(s.fb); i++)
                assert(s.fb[i] == 0);
            screen_pattern(&s, 0);
            for(unsigned i = 0; i < 1024; i++)
                assert(s.fb[i] == 255);
            screen_pattern(&s, 1);
            assert(s.fb[0] == 0x55 && s.fb[1] == 0xaa);
            screen_invert(&s, true);
            assert(last_n == 2 && last[1] == 0xa7);
        }
    }
    puts("Driver mock tests passed");
    return 0;
}
