#include "include/domain/wc_marauder_parse.h"
#include "include/domain/wc_observation.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static bool parse(const char* line, WcObservation* o) {
    return wc_parse_summary_line(line, strlen(line), o);
}

static void test_garbage_rejected(void) {
    WcObservation o;
    assert(!parse("no mac here at all", &o));
    assert(!parse("", &o));
    assert(!parse("aa:bb:cc", &o)); // partial MAC
}

static void test_ssid_over_32_truncated(void) {
    WcObservation o;
    char line[128];
    snprintf(
        line,
        sizeof(line),
        "MAC: 00:1B:21:00:00:01 SSID: %s",
        "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"); // 40 A's
    assert(parse(line, &o));
    assert(strlen(o.probed_ssid) == WC_SSID_MAX_LEN); // clamped to 32
}

static void test_long_line_is_safe(void) {
    WcObservation o;
    // MAC near the front of a very long line: parses fine, no overflow.
    char big[600];
    memset(big, 'X', sizeof(big));
    memcpy(big, "MAC: 00:1B:21:00:00:02 ", 23);
    big[sizeof(big) - 1] = '\0';
    assert(wc_parse_summary_line(big, strlen(big), &o));
    const uint8_t expect[6] = {0x00, 0x1B, 0x21, 0x00, 0x00, 0x02};
    assert(memcmp(o.mac, expect, 6) == 0);

    // MAC only beyond the parse window: safely truncated away -> not found, no crash.
    char big2[600];
    memset(big2, 'y', sizeof(big2));
    memcpy(big2 + 300, "00:1B:21:00:00:03", 17);
    assert(!wc_parse_summary_line(big2, sizeof(big2), &o));
}

static void test_long_digit_run_does_not_overflow(void) {
    WcObservation o;
    // A pathological RSSI with ~150 digits must not overflow the accumulator (UBSan).
    char line[220];
    int k = snprintf(line, sizeof(line), "MAC: 00:1B:21:00:00:04 RSSI:");
    for(int i = k; i < 200; i++)
        line[i] = '9';
    line[200] = '\0';
    assert(wc_parse_summary_line(line, strlen(line), &o));
    assert(o.rssi == 127); // clamped, no UB
}

static void test_quoted_ssid_without_label(void) {
    // Some Marauder builds print the probed network in quotes with no "SSID" token.
    WcObservation o;
    assert(parse("RSSI: -50 CH: 6 AA:BB:CC:DD:EE:FF -> \"HomeNet\"", &o));
    assert(strcmp(o.probed_ssid, "HomeNet") == 0);
}

// The three cases below are verbatim lines captured from a real ESP32 Marauder v1.17 running
// `sniffprobe`: "<-RSSI> Ch: <n> Client: <MAC> Requesting: <SSID>". RSSI is a bare leading
// value, the channel label is "Ch", the MAC is under "Client:", and the probed network follows
// "Requesting:" (empty for a wildcard probe).
static void test_marauder_v117_requesting_directed(void) {
    WcObservation o;
    assert(parse("-86 Ch: 1 Client: c0:38:96:31:db:b7 Requesting: Xiaomi 15T Pro", &o));
    const uint8_t expect[6] = {0xC0, 0x38, 0x96, 0x31, 0xDB, 0xB7};
    assert(memcmp(o.mac, expect, 6) == 0);
    assert(o.rssi == -86);
    assert(o.channel == 1);
    assert(strcmp(o.probed_ssid, "Xiaomi 15T Pro") == 0);
    assert(!o.is_beacon);
}

static void test_marauder_v117_wildcard_empty_requesting(void) {
    WcObservation o;
    assert(parse("-91 Ch: 1 Client: 96:8d:49:fc:e9:5f Requesting:", &o));
    const uint8_t expect[6] = {0x96, 0x8D, 0x49, 0xFC, 0xE9, 0x5F};
    assert(memcmp(o.mac, expect, 6) == 0);
    assert(o.rssi == -91);
    assert(o.channel == 1);
    assert(o.mac_random); // 0x96 has the locally-administered bit set
    assert(o.probed_ssid[0] == '\0');
}

static void test_marauder_v117_directed_underscore_ssid(void) {
    WcObservation o;
    assert(parse("-74 Ch: 1 Client: 7c:2e:bd:67:e8:bf Requesting: REDWIFI_Az3t", &o));
    const uint8_t expect[6] = {0x7C, 0x2E, 0xBD, 0x67, 0xE8, 0xBF};
    assert(memcmp(o.mac, expect, 6) == 0);
    assert(o.rssi == -74);
    assert(o.channel == 1);
    assert(!o.mac_random);
    assert(strcmp(o.probed_ssid, "REDWIFI_Az3t") == 0);
}

// "SSID" must only match where a word starts. Inside "BSSID" it captures an access point's MAC
// as the network a client was asking for, and that string can become a permanent known rule.
static void test_bssid_is_not_an_ssid(void) {
    WcObservation o;
    const char* line = "RSSI: -50 Ch: 6 BSSID: 00:11:22:33:44:55 ESSID: HomeNet";
    assert(wc_parse_summary_line(line, strlen(line), &o));
    // The MAC text must not become the network name, and the real name must not be lost.
    assert(strcmp(o.probed_ssid, "HomeNet") == 0);
    assert(o.rssi == -50);
    assert(o.channel == 6);
}

// A phone asking for a network called "BEACON" is a phone. Typing it as an access point drops
// it out of the linking rule and out of every comparison.
static void test_a_network_named_beacon_is_not_a_beacon(void) {
    WcObservation o;
    const char* line = "MAC: 02:11:22:33:44:55 RSSI: -60 SSID: BEACON";
    assert(wc_parse_summary_line(line, strlen(line), &o));
    assert(!o.is_beacon);
    assert(strcmp(o.probed_ssid, "BEACON") == 0);
}

static void test_a_line_that_is_only_a_mac_parses(void) {
    WcObservation o;
    assert(parse("aa:bb:cc:dd:ee:ff", &o));
    assert(o.mac[0] == 0xAA && o.mac[5] == 0xFF);
    assert(!parse("aa:bb:cc:dd:ee:f", &o));
}

// A label counts only at the start of a word; every character on either edge of a word-character
// range is tried in front of "SSID".
static void test_label_needs_a_word_boundary(void) {
    static const char k_word[] = {'a', 'z', 'A', 'Z', '0', '9', '_'};
    static const char k_other[] = {'`', '{', '@', '[', '/', ':', '^', '-', ' '};
    for(size_t i = 0; i < sizeof(k_word); i++) {
        char line[96];
        snprintf(line, sizeof(line), "MAC: 00:1B:21:00:00:01 %cSSID: Net", k_word[i]);
        WcObservation o;
        assert(parse(line, &o));
        assert(o.probed_ssid[0] == '\0');
    }
    for(size_t i = 0; i < sizeof(k_other); i++) {
        char line[96];
        snprintf(line, sizeof(line), "MAC: 00:1B:21:00:00:01 %cSSID: Net", k_other[i]);
        WcObservation o;
        assert(parse(line, &o));
        assert(strcmp(o.probed_ssid, "Net") == 0);
    }
}

static void test_numbers_keep_leading_zeros_and_stop_at_six_digits(void) {
    WcObservation o;
    assert(parse("MAC: 00:1B:21:00:00:01 CH: 06", &o));
    assert(o.channel == 6);
    assert(parse("MAC: 00:1B:21:00:00:01 CH: 000007", &o));
    assert(o.channel == 7);
    assert(parse("MAC: 00:1B:21:00:00:01 CH: 0000007", &o));
    assert(o.channel == 0);
    assert(parse("MAC: 00:1B:21:00:00:01 RSSI: -000007", &o));
    assert(o.rssi == -7);
    assert(parse("MAC: 00:1B:21:00:00:01 RSSI: -0000007", &o));
    assert(o.rssi == 0);
}

static void test_channel_is_clamped_to_the_real_range(void) {
    WcObservation o;
    assert(parse("MAC: 00:1B:21:00:00:01 CH: -5", &o));
    assert(o.channel == 0);
    assert(parse("MAC: 00:1B:21:00:00:01 CH: 14", &o));
    assert(o.channel == 14);
    assert(parse("MAC: 00:1B:21:00:00:01 CH: 99", &o));
    assert(o.channel == 14);
}

static void test_bare_leading_rssi(void) {
    WcObservation o;
    assert(parse("  -05 Ch: 1 Client: 00:1b:21:00:00:01 Requesting: Net", &o));
    assert(o.rssi == -5);
    assert(parse("-0 Ch: 1 Client: 00:1b:21:00:00:01 Requesting: Net", &o));
    assert(o.rssi == 0);
    assert(parse("-86 Ch: 1 Client: 00:1b:21:00:00:01", &o));
    assert(o.rssi == -86);
    assert(parse("-000007 Ch: 1 Client: 00:1b:21:00:00:01", &o));
    assert(o.rssi == -7);
    assert(parse("-0000007 Ch: 1 Client: 00:1b:21:00:00:01", &o));
    assert(o.rssi == 0);

    char line[220];
    int k = snprintf(line, sizeof(line), "-");
    for(int i = k; i < 120; i++)
        line[i] = '9';
    snprintf(line + 120, sizeof(line) - 120, " Ch: 1 Client: 00:1b:21:00:00:01");
    assert(parse(line, &o));
    assert(o.rssi == -128);
}

static void test_quoted_ssid_is_cut_at_the_longest_name(void) {
    WcObservation o;
    char line[160];
    snprintf(
        line,
        sizeof(line),
        "MAC: 00:1B:21:00:00:01 SSID: \"%s\"",
        "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB");
    assert(parse(line, &o));
    assert(strlen(o.probed_ssid) == WC_SSID_MAX_LEN);
    assert(parse("MAC: 00:1B:21:00:00:01 SSID: \"\"", &o));
    assert(o.probed_ssid[0] == '\0');
}

static void test_unquoted_ssid_loses_its_trailing_spaces(void) {
    WcObservation o;
    assert(parse("MAC: 00:1B:21:00:00:01 SSID: Home   ", &o));
    assert(strcmp(o.probed_ssid, "Home") == 0);
    assert(parse("MAC: 00:1B:21:00:00:01 SSID: Two Words\r\n", &o));
    assert(strcmp(o.probed_ssid, "Two Words") == 0);
    assert(parse("MAC: 00:1B:21:00:00:01 SSID:    ", &o));
    assert(o.probed_ssid[0] == '\0');
}

static void test_beacon_is_read_wherever_the_line_has_no_ssid_label(void) {
    WcObservation o;
    assert(parse(
        "MAC: 00:1B:21:00:00:01 RSSI: -50 CH: 6 filler filler filler filler filler BEACON", &o));
    assert(o.is_beacon);
    assert(parse("AP: Net MAC: 00:1B:21:00:00:01", &o));
    assert(o.is_beacon);
    assert(parse("BEACON MAC: 00:1B:21:00:00:01 SSID: Net", &o));
    assert(o.is_beacon && strcmp(o.probed_ssid, "Net") == 0);
    assert(parse("MAC: 00:1B:21:00:00:01 ESSID: BEACON", &o));
    assert(!o.is_beacon);
    assert(parse("MAC: 00:1B:21:00:00:01 ESSID: xBEACON", &o));
    assert(!o.is_beacon);
}

int main(void) {
    test_marauder_v117_requesting_directed();
    test_marauder_v117_wildcard_empty_requesting();
    test_marauder_v117_directed_underscore_ssid();
    test_quoted_ssid_without_label();
    test_long_digit_run_does_not_overflow();
    test_garbage_rejected();
    test_ssid_over_32_truncated();
    test_long_line_is_safe();
    test_bssid_is_not_an_ssid();
    test_a_network_named_beacon_is_not_a_beacon();
    test_a_line_that_is_only_a_mac_parses();
    test_label_needs_a_word_boundary();
    test_numbers_keep_leading_zeros_and_stop_at_six_digits();
    test_channel_is_clamped_to_the_real_range();
    test_bare_leading_rssi();
    test_quoted_ssid_is_cut_at_the_longest_name();
    test_unquoted_ssid_loses_its_trailing_spaces();
    test_beacon_is_read_wherever_the_line_has_no_ssid_label();
    printf("test_marauder_parse: OK\n");
    return 0;
}
