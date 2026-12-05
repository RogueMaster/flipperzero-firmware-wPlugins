#include "include/domain/wc_census.h"
#include "include/domain/wc_compare.h"
#include "include/domain/wc_observation.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static WcObservation obs_of(const uint8_t mac[6], const char* ssid, bool beacon) {
    WcObservation o;
    memset(&o, 0, sizeof(o));
    memcpy(o.mac, mac, 6);
    o.mac_random = wc_mac_is_random(mac);
    o.rssi = -60;
    o.channel = 6;
    o.is_beacon = beacon;
    if(ssid) {
        strncpy(o.probed_ssid, ssid, WC_SSID_MAX_LEN);
    }
    return o;
}

static void test_stable_mac_crosses(void) {
    WcCensus a, b;
    wc_census_init(&a);
    wc_census_init(&b);
    uint8_t laptop[6] = {0x00, 0x1B, 0x21, 1, 2, 3};
    uint8_t onlyA[6] = {0xB8, 0x27, 0xEB, 9, 9, 9};
    WcObservation oa = obs_of(laptop, NULL, false);
    WcObservation ob = obs_of(laptop, NULL, false);
    WcObservation oc = obs_of(onlyA, NULL, false);
    wc_census_observe(&a, &oa, 1);
    wc_census_observe(&a, &oc, 1);
    wc_census_observe(&b, &ob, 1);

    WcCompareResult r;
    wc_compare(&r, &a, &b);
    assert(r.na == 2 && r.nb == 1);
    assert(r.intersection == 1);
    assert(r.match_count == 1);
    assert(r.matches[0].reason == WcMatchByMac);
    assert(memcmp(r.matches[0].mac, laptop, 6) == 0);
}

static void test_ssid_crosses_random_macs(void) {
    WcCensus a, b;
    wc_census_init(&a);
    wc_census_init(&b);
    // Friend's phone: different randomized MAC in each place, same directed SSID.
    uint8_t macA[6] = {0xDA, 0, 0, 0, 0, 1};
    uint8_t macB[6] = {0xEE, 0, 0, 0, 0, 2};
    WcObservation oa = obs_of(macA, "Ekin_Casa", false);
    WcObservation ob = obs_of(macB, "Ekin_Casa", false);
    wc_census_observe(&a, &oa, 1);
    wc_census_observe(&b, &ob, 1);

    WcCompareResult r;
    wc_compare(&r, &a, &b);
    assert(r.intersection == 1);
    assert(r.matches[0].reason == WcMatchBySsid);
    assert(strcmp(r.matches[0].detail, "Ekin_Casa") == 0);
    assert(r.random_a == 1 && r.random_b == 1);
}

static void test_random_without_ssid_never_crosses(void) {
    WcCensus a, b;
    wc_census_init(&a);
    wc_census_init(&b);
    uint8_t macA[6] = {0xDA, 0, 0, 0, 0, 1};
    uint8_t macB[6] = {0xEE, 0, 0, 0, 0, 2};
    WcObservation oa = obs_of(macA, NULL, false);
    WcObservation ob = obs_of(macB, NULL, false);
    wc_census_observe(&a, &oa, 1);
    wc_census_observe(&b, &ob, 1);

    WcCompareResult r;
    wc_compare(&r, &a, &b);
    assert(r.intersection == 0);
    assert(r.random_a == 1 && r.random_b == 1);
}

static WcSignature sig_of(const uint8_t mac[6], const char* ssid1, const char* ssid2) {
    WcSignature s;
    memset(&s, 0, sizeof(s));
    memcpy(s.mac, mac, 6);
    s.mac_random = wc_mac_is_random(mac);
    s.obs_count = 1;
    if(ssid1) {
        wc_signature_add_ssid(&s, ssid1);
    }
    if(ssid2) {
        wc_signature_add_ssid(&s, ssid2);
    }
    return s;
}

static void test_find_reports_the_device_and_why(void) {
    const uint8_t stable1[6] = {0x00, 0x1B, 0x21, 0, 0, 1};
    const uint8_t stable2[6] = {0x00, 0x1B, 0x21, 0, 0, 2};
    const uint8_t rnd[6] = {0x02, 0, 0, 0, 0, 3};
    const uint8_t rnd_other[6] = {0x06, 0, 0, 0, 0, 4};
    WcCensus c;
    wc_census_init(&c);
    WcSignature s = sig_of(stable1, NULL, NULL);
    wc_census_add(&c, &s);
    s = sig_of(stable2, NULL, NULL);
    wc_census_add(&c, &s);
    s = sig_of(rnd, "Home", NULL);
    wc_census_add(&c, &s);

    WcMatchReason why = (WcMatchReason)42;
    char shared[WC_SSID_MAX_LEN + 1] = "stale";
    WcSignature probe = sig_of(stable2, NULL, NULL);
    assert(wc_compare_find(&c, &probe, &why, shared) == &c.devices[1]);
    assert(why == WcMatchByMac && shared[0] == '\0');

    probe = sig_of(rnd_other, "Home", NULL);
    why = (WcMatchReason)42;
    assert(wc_compare_find(&c, &probe, &why, shared) == &c.devices[2]);
    assert(why == WcMatchBySsid && strcmp(shared, "Home") == 0);
    assert(wc_compare_find(&c, &probe, NULL, NULL) == &c.devices[2]);

    probe = sig_of(rnd_other, "Elsewhere", NULL);
    assert(wc_compare_find(&c, &probe, &why, shared) == NULL);
    probe = sig_of(stable1, NULL, NULL);
    assert(wc_compare_find(&c, &probe, &why, shared) == &c.devices[0]);
    wc_census_free(&c);
}

static void test_find_ignores_slots_past_the_count(void) {
    const uint8_t stable1[6] = {0x00, 0x1B, 0x21, 0, 0, 1};
    const uint8_t ghost[6] = {0x00, 0x1B, 0x21, 0, 0, 9};
    WcCensus c;
    wc_census_init(&c);
    WcSignature s = sig_of(stable1, NULL, NULL);
    wc_census_add(&c, &s);
    s = sig_of(ghost, NULL, NULL);
    wc_census_add(&c, &s);
    c.count = 1;
    WcSignature probe = sig_of(ghost, NULL, NULL);
    assert(wc_compare_find(&c, &probe, NULL, NULL) == NULL);
    wc_census_free(&c);
}

static void test_ssid_match_needs_a_shared_name_on_either_slot(void) {
    const uint8_t rnd_a[6] = {0x02, 0, 0, 0, 0, 1};
    const uint8_t rnd_b[6] = {0x06, 0, 0, 0, 0, 2};
    const uint8_t stable[6] = {0x00, 0x1B, 0x21, 0, 0, 3};
    WcCensus a, b;
    wc_census_init(&a);
    wc_census_init(&b);
    WcSignature s = sig_of(rnd_a, "first", "second");
    wc_census_add(&a, &s);
    s = sig_of(rnd_b, "other", "second");
    wc_census_add(&b, &s);
    WcCompareResult* r = malloc(sizeof(*r));
    assert(r);
    wc_compare(r, &a, &b);
    assert(r->intersection == 1 && strcmp(r->matches[0].detail, "second") == 0);

    wc_census_free(&b);
    wc_census_init(&b);
    s = sig_of(stable, "unrelated", NULL);
    wc_census_add(&b, &s);
    wc_compare(r, &a, &b);
    assert(r->intersection == 0);
    free(r);
    wc_census_free(&a);
    wc_census_free(&b);
}

static void test_ssid_match_keeps_a_full_length_name(void) {
    char longest[WC_SSID_MAX_LEN + 1];
    memset(longest, 'n', WC_SSID_MAX_LEN);
    longest[WC_SSID_MAX_LEN] = '\0';
    const uint8_t rnd_a[6] = {0x02, 0, 0, 0, 0, 1};
    const uint8_t rnd_b[6] = {0x06, 0, 0, 0, 0, 2};
    WcCensus a, b;
    wc_census_init(&a);
    wc_census_init(&b);
    WcSignature s = sig_of(rnd_a, longest, NULL);
    wc_census_add(&a, &s);
    s = sig_of(rnd_b, longest, NULL);
    wc_census_add(&b, &s);

    WcCompareResult* r = malloc(sizeof(*r));
    assert(r);
    wc_compare(r, &a, &b);
    assert(strlen(r->matches[0].detail) == WC_SSID_MAX_LEN);
    WcMatchReason why;
    char shared[WC_SSID_MAX_LEN + 1];
    memset(shared, 0xFF, sizeof(shared));
    assert(wc_compare_find(&b, &a.devices[0], &why, shared));
    assert(strlen(shared) == WC_SSID_MAX_LEN);
    free(r);
    wc_census_free(&a);
    wc_census_free(&b);
}

static void test_compare_walks_every_device_of_both_sides(void) {
    const uint8_t m1[6] = {0x00, 0x1B, 0x21, 0, 0, 1};
    const uint8_t m2[6] = {0x00, 0x1B, 0x21, 0, 0, 2};
    const uint8_t m3[6] = {0x00, 0x1B, 0x21, 0, 0, 3};
    const uint8_t r1[6] = {0x02, 0, 0, 0, 0, 4};
    const uint8_t r2[6] = {0x06, 0, 0, 0, 0, 5};
    const uint8_t ghost[6] = {0x0A, 0, 0, 0, 0, 6};
    WcCensus a, b;
    wc_census_init(&a);
    wc_census_init(&b);
    WcSignature s = sig_of(m1, NULL, NULL);
    wc_census_add(&a, &s);
    s = sig_of(m2, NULL, NULL);
    wc_census_add(&a, &s);
    s = sig_of(r1, NULL, NULL);
    wc_census_add(&a, &s);
    s = sig_of(ghost, "G", NULL);
    wc_census_add(&a, &s);
    a.count = 3;
    s = sig_of(m3, NULL, NULL);
    wc_census_add(&b, &s);
    s = sig_of(r2, "G", NULL);
    wc_census_add(&b, &s);
    s = sig_of(m2, NULL, NULL);
    wc_census_add(&b, &s);
    s = sig_of(m1, NULL, NULL);
    wc_census_add(&b, &s);
    b.count = 3;

    WcCompareResult* r = malloc(sizeof(*r));
    assert(r);
    wc_compare(r, &a, &b);
    assert(r->na == 3 && r->nb == 3);
    assert(r->random_a == 1 && r->random_b == 1);
    assert(r->intersection == 1 && r->match_count == 1);
    assert(memcmp(r->matches[0].mac, m2, 6) == 0);
    assert(r->matches[0].reason == WcMatchByMac && r->matches[0].detail[0] == '\0');
    free(r);
    wc_census_free(&a);
    wc_census_free(&b);
}

static void test_listing_stops_at_the_cap_but_the_count_does_not(void) {
    const uint16_t shared = WC_COMPARE_MAX_MATCHES + 3;
    WcCensus a, b;
    wc_census_init(&a);
    wc_census_init(&b);
    wc_census_set_max(&a, shared);
    wc_census_set_max(&b, shared);
    for(uint16_t i = 0; i < shared; i++) {
        const uint8_t mac[6] = {0x00, 0x1B, 0x21, (uint8_t)(i >> 8), (uint8_t)i, 1};
        WcSignature s = sig_of(mac, NULL, NULL);
        wc_census_add(&a, &s);
        wc_census_add(&b, &s);
    }
    WcCompareResult* r = malloc(sizeof(*r));
    assert(r);
    wc_compare(r, &a, &b);
    assert(r->intersection == shared);
    assert(r->match_count == WC_COMPARE_MAX_MATCHES);
    free(r);
    wc_census_free(&a);
    wc_census_free(&b);
}

int main(void) {
    test_stable_mac_crosses();
    test_ssid_crosses_random_macs();
    test_random_without_ssid_never_crosses();
    test_find_reports_the_device_and_why();
    test_find_ignores_slots_past_the_count();
    test_ssid_match_needs_a_shared_name_on_either_slot();
    test_ssid_match_keeps_a_full_length_name();
    test_compare_walks_every_device_of_both_sides();
    test_listing_stops_at_the_cap_but_the_count_does_not();
    printf("test_compare: OK\n");
    return 0;
}
