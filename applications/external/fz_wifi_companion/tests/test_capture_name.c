#include "capture_name.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                        \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)

int main(void) {
    /* Fixed UTC-calendar Unix values, independently calculated with Python's
     * datetime. Input values represent the timezone-less Lithuanian RTC. */
    const struct {
        uint32_t wall;
        unsigned offset;
        const char* utc;
    } dates[] = {
        {1767227400, 2, "20251231T223000Z"},  {1782909296, 3, "20260701T093456Z"},
        {1774753199, 2, "20260329T005959Z"},  {1774756800, 3, "20260329T010000Z"},
        {1792897199, 3, "20261024T235959Z"},  {1792900800, 2, "20261025T020000Z"},
        {1711857600, 3, "20240331T010000Z"},  {1730001600, 2, "20241027T020000Z"},
        {1806206400, 3, "20270328T010000Z"},  {1824955200, 2, "20271031T020000Z"},
        {1041379200, 2, "20021231T220000Z"},  {1709166600, 2, "20240228T223000Z"},
        {4102444799u, 2, "20991231T215959Z"},
    };
    uint32_t utc;
    char stamp[FW_UTC_STAMP_SIZE];
    for(unsigned i = 0; i < sizeof(dates) / sizeof(*dates); ++i) {
        CHECK(fw_vilnius_utc(dates[i].wall, &utc));
        CHECK(utc == dates[i].wall - dates[i].offset * 3600u);
        CHECK(fw_utc_stamp(utc, stamp));
        CHECK(!strcmp(stamp, dates[i].utc));
    }
    const uint32_t invalid[] = {0,          1041379199, 1774753200,   1774756799,
                                1792897200, 1792900799, FW_EPOCH_MAX, UINT32_MAX};
    for(unsigned i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        utc = 123;
        CHECK(!fw_vilnius_utc(invalid[i], &utc));
        CHECK(utc == 123);
    }
    CHECK(!fw_vilnius_utc(1782909296, NULL));
    CHECK(!fw_utc_stamp(0, stamp));
    CHECK(!fw_utc_stamp(UINT32_MAX, stamp));
    CHECK(!fw_utc_stamp(1, NULL));
    CHECK(fw_utc_stamp(1, stamp) && !strcmp(stamp, "19700101T000001Z"));
    CHECK(fw_utc_stamp(951868799, stamp) && !strcmp(stamp, "20000229T235959Z"));
    CHECK(fw_utc_stamp(FW_EPOCH_MAX, stamp) && !strcmp(stamp, "21000101T000000Z"));
    char name[FW_FILENAME_MAX + 1];
    const char* mac = "cc:32:e5:68:88:3f";
    CHECK(fw_capture_filename(name, "TP-Link_883F", mac, 1792938612, 0));
    CHECK(!strcmp(name, "TP-Link_883F_20261025T143012Z.pcap"));
    CHECK(fw_capture_filename(name, "TP-Link_883F", mac, 1792938612, 1));
    CHECK(!strcmp(name, "TP-Link_883F_20261025T143012Z_000001.pcap"));
    CHECK(fw_capture_filename(name, "My Wi/Fi:<>.\"\\|?*", mac, 1792938612, 0));
    CHECK(!strcmp(name, "My_Wi_Fi__________20261025T143012Z.pcap"));
    CHECK(fw_capture_filename(name, "", mac, 1792938612, 0));
    CHECK(!strcmp(name, "ap_CC32E568883F_20261025T143012Z.pcap"));
    CHECK(fw_capture_filename(name, " /?_-", mac, 1792938612, 0));
    CHECK(!strcmp(name, "ap_CC32E568883F_20261025T143012Z.pcap"));
    CHECK(fw_capture_filename(name, NULL, "bad", 0, 0));
    CHECK(!strcmp(name, "ap_unknown_utc-unset.pcap"));
    CHECK(fw_capture_filename(name, "test", mac, 0, 1));
    CHECK(!strcmp(name, "test_utc-unset_000001.pcap"));
    CHECK(fw_capture_filename(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345", mac, 1792938612, 999999));
    CHECK(strlen(name) == 61 && fw_filename(name));
    CHECK(!strcmp(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345_20261025T143012Z_999999.pcap"));
    CHECK(!fw_capture_filename(name, "test", mac, 1, 1000000));
    CHECK(!fw_capture_filename(name, "test", mac, UINT32_MAX, 0));
    CHECK(!fw_capture_filename(NULL, "test", mac, 1, 0));
    /* Untrusted SSIDs can contain arbitrary bytes. Never emit path separators,
     * control characters, shell punctuation or extra extensions. */
    for(unsigned c = 1; c < 256; ++c) {
        char ssid[] = {'a', (char)c, 'z', 0};
        CHECK(fw_capture_filename(name, ssid, mac, 1792938612, 0));
        CHECK(fw_filename(name));
        CHECK(strlen(name) == 25);
    }
    char too_long[80];
    memset(too_long, 'A', sizeof(too_long));
    too_long[79] = 0;
    CHECK(fw_capture_filename(name, too_long, mac, 1, 999999));
    CHECK(strlen(name) == 61);
    CHECK(!strcmp(fw_clock_source_name(FwClockVilnius), "flipper_rtc_europe_vilnius"));
    CHECK(!strcmp(fw_clock_source_name(FwClockSupplied), "user_supplied"));
    CHECK(!strcmp(fw_clock_source_name(FwClockElapsed), "elapsed_only"));
    printf("PASS: %u checks for capture filenames and Lithuanian UTC conversion\n", checks);
    return 0;
}
