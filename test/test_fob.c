// The number rules.
#include "check.h"
#include "sample_fob.h"

#include <string.h>

static PaxtonInfo info_of(uint32_t p4, uint32_t p5, uint32_t p6, uint32_t p7, uint8_t known) {
    const PaxtonFob fob = {{0, PAXTON_PASSWORD, 0, 0, p4, p5, p6, p7}, known};
    PaxtonInfo info;
    paxton_fob_info(&fob, &info);
    return info;
}

static void expect(PaxtonInfo info, const char* title, const char* number, uint32_t em4100) {
    CHECK(!strcmp(info.title, title), "title '%s', not '%s'", info.title, title);
    CHECK(!strcmp(info.number, number), "number '%s', not '%s'", info.number, number);
    CHECK(info.has_em4100 == (em4100 != 0), "%s: EM4100", number);
    CHECK(info.em4100 == em4100, "EM4100 %08X, not %08X", info.em4100, em4100);
}

static uint32_t group(int digit) {
    return digit | (__builtin_popcount(digit) % 2 ? 0 : 0x10);
}

/** @param shape the last byte of page 5, or -1 for Switch2, which has digits there */
static PaxtonInfo info_of_digits(const int* digit, int shape) {
    uint32_t page[4] = {0};
    for(int i = 0; i < 24; i++)
        page[i / 6] |= group(digit[i]) << (27 - 5 * (i % 6));
    if(shape >= 0) page[1] = (page[1] & ~0xFFU) | shape;
    return info_of(page[0], page[1], page[2], page[3], 0xFF);
}

static void test_net2(void) {
    expect(info_of(0xB6447420, 0x3C3F0006, 0, 0, 0xFF), "Net2 card", "69278870", 69278870);
    expect(info_of(0x3904211C, 0xAC3F0003, 0, 0, 0x30), "Net2 fob", "74222750", 74222750);
    expect(
        info_of(0xB6447420, 0x3C3F0002, 0, 0, 0xFF), "Net2 magstripe card", "69278870", 69278870);
    expect(info_of(0xB6447420, 0x3C3F0009, 0, 0, 0xFF), "Net2 token", "69278870", 69278870);

    int digit[24] = {0, 0, 0, 0, 1, 2, 3, 4, 0xF};
    expect(info_of_digits(digit, 3), "Net2 fob", "00001234", 1234); // zeros in front stay

    const char* none = "Unknown number";
    expect(info_of(0xB6447420, 0x3C3F0006, 0, 0, 0xDF), none, "", 0); // page 5 was not read
    expect(info_of(0xB6447420 ^ 1U << 31, 0x3C3F0006, 0, 0, 0xFF), none, "", 0); // only the parity
    digit[8] = 0xE;
    expect(info_of_digits(digit, 3), none, "", 0); // no end mark
    digit[8] = 0xF, digit[2] = 0xA;
    expect(info_of_digits(digit, 3), none, "", 0); // not a decimal digit
    expect(info_of(0, 0, 0, 0, 0xFF), none, "", 0);
    expect(info_of(~0U, ~0U, ~0U, ~0U, 0xFF), none, "", 0);
}

// Pages 4 to 7 of real tokens, from the Proxmark3 project (GPL-3.0), traces/paxton. The number is
// the one in the file name.
static const struct {
    uint32_t page[4];
    const char* title;
    const char* number;
    uint32_t em4100;
} switch2[] = {
    {{0x84030104, 0xB0B2299C, 0x3CE07840, 0x0C216084},
     "Switch2 function",
     "00102162",
     0}, // door open time
    {{0x84030104, 0xB072299C, 0x3C216840, 0x0C213084},
     "Switch2 function",
     "00102161",
     0}, // enrolment card
    {{0x84030104, 0xB133399C, 0x38A19840, 0x08615084},
     "Switch2 function",
     "00102164",
     0}, // fail open release
    {{0x84030140, 0xB5B229D8, 0x3E601840, 0x0C202084}, "Switch2 shadow", "00102066", 0}, // shadow 1
    {{0x84030140, 0xB1F229D8, 0x3E602840, 0x0C202084}, "Switch2 shadow", "00102067", 0}, // shadow 2
    {{0x84030140, 0xB23229D8, 0x3E613840, 0x0C202084}, "Switch2 shadow", "00102068", 0}, // shadow 3
    {{0x84030140, 0xB67229D8, 0x3E604840, 0x0C202084}, "Switch2 shadow", "00102069", 0}, // shadow 4
    {{0x84030104, 0xB432299C, 0x3E615840, 0x0C202084}, "Switch2 shadow", "00102160", 0}, // shadow 5
    {{0x84030104, 0xB4F3399C, 0x39E08840, 0x08610084},
     "Switch2 function",
     "00102163",
     0}, // silent operation
    {{0x84030140, 0xB5B229D8, 0x3A201840, 0x0C201084},
     "Switch2 user",
     "00102066",
     93700006}, // user 1
    {{0x84030140, 0xB1F229D8, 0x3A202840, 0x0C201084},
     "Switch2 user",
     "00102067",
     93700007}, // user 2
    {{0x84030140, 0xB23229D8, 0x3A213840, 0x0C201084},
     "Switch2 user",
     "00102068",
     93700008}, // user 3
    {{0x84030140, 0xB67229D8, 0x3A204840, 0x0C201084},
     "Switch2 user",
     "00102069",
     93700009}, // user 4
    {{0x84030104, 0xB432299C, 0x3A215840, 0x0C201084},
     "Switch2 user",
     "00102160",
     93700010}, // user 5
};

static void test_switch2(void) {
    const size_t count = sizeof(switch2) / sizeof(switch2[0]);
    for(size_t i = 0; i < count; i++) {
        const uint32_t* p = switch2[i].page;
        const PaxtonInfo info = info_of(p[0], p[1], p[2], p[3], 0xFF);
        expect(info, switch2[i].title, switch2[i].number, switch2[i].em4100);
        CHECK(!info_of(p[0], p[1], p[2], p[3], 0x7F).number[0], "page 7 was not read");
        CHECK(!info_of(p[0], p[1], p[2], p[3], 0xBF).number[0], "page 6 was not read");
    }

    int digit[24] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 8, 0, 7, 0, 6, 0, 0, 0, 0, 0, 0, 1, 1, 1};
    expect(info_of_digits(digit, -1), "Switch2 user", "12345678", 98762468);
    digit[23] = 2;
    expect(info_of_digits(digit, -1), "Unknown number", "", 0);
    printf("numbers                      Net2 rules, %zu real Switch2 tokens\n", count);
}

int main(void) {
    test_net2();
    test_switch2();
    CHECK(paxton_fob_page_count(&sample_fob) == 8, "page count");
    CHECK(paxton_fob_page_count(&(PaxtonFob){{0}, 0x31}) == 3, "page count");
    printf("numbers: %d failures\n", failures);
    return failures != 0;
}
