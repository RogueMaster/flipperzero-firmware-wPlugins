#include "include/domain/wc_timefmt.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_known_epochs(void) {
    char buf[32];
    // 2021-01-01 00:00:00 UTC = 1609459200
    wc_default_capture_name(1609459200u, buf, sizeof(buf));
    assert(strcmp(buf, "cap_20210101_0000") == 0);
    // 2026-09-19 13:45:00 UTC = 1789825500
    wc_default_capture_name(1789825500u, buf, sizeof(buf));
    assert(strcmp(buf, "cap_20260919_1345") == 0);
    // epoch 0 = 1970-01-01 00:00
    wc_default_capture_name(0u, buf, sizeof(buf));
    assert(strcmp(buf, "cap_19700101_0000") == 0);
}

// Around the leap days and the century that is not a leap year, where the calendar arithmetic
// is easiest to get subtly wrong.
static void test_calendar_edges(void) {
    static const struct {
        uint32_t epoch;
        const char* name;
    } k_cases[] = {
        {951868800u, "cap_20000301_0000"},
        {951868740u, "cap_20000229_2359"},
        {1613376300u, "cap_20210215_0805"},
        {1614556800u, "cap_20210301_0000"},
        {1709209800u, "cap_20240229_1230"},
        {1709251200u, "cap_20240301_0000"},
        {4102444740u, "cap_20991231_2359"},
        {4107542340u, "cap_21000228_2359"},
        {4107542400u, "cap_21000301_0000"},
        {4274533200u, "cap_21050615_1820"},
        {4294967280u, "cap_21060207_0628"},
    };
    for(size_t i = 0; i < sizeof(k_cases) / sizeof(k_cases[0]); i++) {
        char buf[32];
        wc_default_capture_name(k_cases[i].epoch, buf, sizeof(buf));
        assert(strcmp(buf, k_cases[i].name) == 0);
    }
}

int main(void) {
    test_known_epochs();
    test_calendar_edges();
    printf("test_timefmt: OK\n");
    return 0;
}
