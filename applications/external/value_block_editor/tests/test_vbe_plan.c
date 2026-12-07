// Host test for vbe_plan.c using the firmware's real access-bit function (extracted at build time).
#include <nfc/protocols/mf_classic/mf_classic.h>
#include "../vbe_plan.h"
#include <stdio.h>
static int fails, checks;
#define CHECK(c)                                        \
    do {                                                \
        checks++;                                       \
        if(!(c)) {                                      \
            fails++;                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c); \
        }                                               \
    } while(0)

// Sets C1C2C3 of block `b` (0..2) in sector 1, as the trailer bytes 6..8.
static void set_ac(MfClassicData* d, int b, int c1, int c2, int c3) {
    uint8_t* a = d->tr[1].access_bits.data;
    a[0] = a[1] = a[2] = 0;
    // only the bit for block b matters here
    a[1] |= (c1 << (4 + b));
    a[2] |= (c2 << b) | (c3 << (4 + b));
}
static VbePlan plan(MfClassicData* d, int ka, int kb, int c1, int c2, int c3, int old, int nw) {
    d->key_a[1] = ka;
    d->key_b[1] = kb;
    set_ac(d, 1, c1, c2, c3);
    return vbe_plan_block(d, 4 + 1, true, old, true, nw, true);
}
int main(void) {
    MfClassicData d;
    memset(&d, 0, sizeof d);
    VbePlan p;
    // 000: everything with A or B
    p = plan(&d, 1, 1, 0, 0, 0, 100, 150);
    CHECK(p.method == VbeMethodInc && p.key_type == MfClassicKeyTypeA && p.diff == 50);
    p = plan(&d, 1, 1, 0, 0, 0, 100, 40);
    CHECK(p.method == VbeMethodDec && p.diff == -60);
    p = plan(&d, 0, 1, 0, 0, 0, 100, 150);
    CHECK(p.method == VbeMethodInc && p.key_type == MfClassicKeyTypeB);
    p = plan(&d, 0, 0, 0, 0, 0, 100, 150);
    CHECK(p.method == VbeMethodNo); // no key known
    // 001 (decrement only, as the mockup's S8 B2)
    p = plan(&d, 1, 1, 0, 0, 1, 120, 100);
    CHECK(p.method == VbeMethodDec);
    p = plan(&d, 1, 1, 0, 0, 1, 120, 130);
    CHECK(p.method == VbeMethodNo); // increase refused
    // 110: Inc and Write only with B; Dec with A or B
    p = plan(&d, 1, 1, 1, 1, 0, 10, 20);
    CHECK(p.method == VbeMethodInc && p.key_type == MfClassicKeyTypeB);
    p = plan(&d, 1, 0, 1, 1, 0, 10, 20);
    CHECK(p.method == VbeMethodNo); // only A: cannot increase
    p = plan(&d, 1, 0, 1, 1, 0, 20, 10);
    CHECK(p.method == VbeMethodDec && p.key_type == MfClassicKeyTypeA);
    // 100: read A|B, write B only
    p = plan(&d, 1, 1, 1, 0, 0, 10, 20);
    CHECK(p.method == VbeMethodWr && p.key_type == MfClassicKeyTypeB);
    p = plan(&d, 1, 0, 1, 0, 0, 10, 20);
    CHECK(p.method == VbeMethodNo);
    // 010 read-only, 101 / 111 no write
    p = plan(&d, 1, 1, 0, 1, 0, 10, 20);
    CHECK(p.method == VbeMethodNo);
    p = plan(&d, 1, 1, 1, 0, 1, 10, 20);
    CHECK(p.method == VbeMethodNo);
    p = plan(&d, 1, 1, 1, 1, 1, 10, 20);
    CHECK(p.method == VbeMethodNo);
    // 011: write with B (Read with B too)
    p = plan(&d, 1, 1, 0, 1, 1, 10, 20);
    CHECK(p.method == VbeMethodWr && p.key_type == MfClassicKeyTypeB);
    // not-a-value change: write whole block
    d.key_a[1] = 1;
    d.key_b[1] = 1;
    set_ac(&d, 1, 0, 0, 0);
    p = vbe_plan_block(&d, 4 + 1, false, 0, false, 0, true);
    CHECK(p.method == VbeMethodWr);
    // value to the same number but other bytes: write
    p = vbe_plan_block(&d, 4 + 1, true, 5, true, 5, true);
    CHECK(p.method == VbeMethodWr);
    // extreme difference: 2147483647 - (-5) does not fit int32 -> block write, not INC
    p = vbe_plan_block(&d, 4 + 1, true, -5, true, 2147483647, true);
    CHECK(p.method == VbeMethodWr);
    // trailer and block 0 are never planned
    // different address bytes: INC/DEC would keep the card's address, so a full write is used
    d.key_a[1] = 1;
    d.key_b[1] = 1;
    set_ac(&d, 1, 0, 0, 0);
    p = vbe_plan_block(&d, 4 + 1, true, 100, true, 150, false);
    CHECK(p.method == VbeMethodWr);
    p = vbe_plan_block(&d, 4 + 1, true, 100, true, 40, false);
    CHECK(p.method == VbeMethodWr);
    p = vbe_plan_block(&d, 4 + 1, true, 100, true, 150, true);
    CHECK(p.method == VbeMethodInc);
    p = vbe_plan_block(&d, 7, false, 0, false, 0, true);
    CHECK(p.method == VbeMethodNo);
    p = vbe_plan_block(&d, 0, false, 0, false, 0, true);
    CHECK(p.method == VbeMethodNo);
    printf("%d checks, %d failures\n", checks, fails);
    return fails != 0;
}
