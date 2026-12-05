#include "include/domain/wc_observation.h"
#include "include/domain/wc_signature.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static WcObservation obs_of(const uint8_t mac[6], int8_t rssi, const char* ssid, bool beacon) {
    WcObservation o;
    memset(&o, 0, sizeof(o));
    memcpy(o.mac, mac, 6);
    o.mac_random = wc_mac_is_random(mac);
    o.rssi = rssi;
    o.channel = 6;
    o.is_beacon = beacon;
    if(ssid) {
        strncpy(o.probed_ssid, ssid, WC_SSID_MAX_LEN);
    }
    return o;
}

// OUIs added by the IEEE-registry expansion (not in the original hand-curated set), each
// verified against the registry. Proves the generated table is wired in and correct.
static void test_signature_from_and_merge(void) {
    uint8_t mac[6] = {0x24, 0x0A, 0xC4, 1, 2, 3};
    WcObservation first = obs_of(mac, -70, "HomeNet", false);
    WcSignature sig;
    wc_signature_from_obs(&sig, &first, 1000);

    assert(memcmp(sig.mac, mac, 6) == 0);
    assert(sig.type == WcDeviceIot);
    assert(sig.rssi_max == -70);
    assert(sig.obs_count == 1);
    assert(sig.first_seen == 1000 && sig.last_seen == 1000);
    assert(sig.ssid_count == 1);
    assert(wc_signature_has_ssid(&sig, "HomeNet"));

    // A stronger, later sighting with a new SSID.
    WcObservation second = obs_of(mac, -55, "Office", false);
    wc_signature_merge(&sig, &second, 1005);
    assert(sig.obs_count == 2);
    assert(sig.rssi_max == -55); // kept the stronger
    assert(sig.last_seen == 1005 && sig.first_seen == 1000);
    assert(sig.ssid_count == 2);

    // A weaker, repeated SSID does not grow the list nor lower rssi_max.
    WcObservation third = obs_of(mac, -80, "HomeNet", false);
    wc_signature_merge(&sig, &third, 1010);
    assert(sig.obs_count == 3);
    assert(sig.rssi_max == -55);
    assert(sig.ssid_count == 2);
}

static void test_signature_ssid_cap(void) {
    uint8_t mac[6] = {0x24, 0x0A, 0xC4, 9, 9, 9};
    WcObservation o = obs_of(mac, -60, "net0", false); // from_obs records the first SSID
    WcSignature sig;
    wc_signature_from_obs(&sig, &o, 0);
    assert(sig.ssid_count == 1);
    // Fill the rest of the slots, then confirm further adds are rejected.
    char name[8];
    for(int i = 1; i < WC_SIG_MAX_SSIDS; i++) {
        snprintf(name, sizeof(name), "net%d", i);
        assert(wc_signature_add_ssid(&sig, name));
    }
    assert(sig.ssid_count == WC_SIG_MAX_SSIDS);
    assert(!wc_signature_add_ssid(&sig, "overflow")); // full
    assert(!wc_signature_add_ssid(&sig, "")); // empty ignored
}

// Zero means "not measured", not a reading. A pcap carries no clock and no signal level, so a
// device from one must not overwrite the RSSI and epoch of the same device seen live.
static void test_unknown_never_beats_a_real_reading(void) {
    WcSignature dst, src;
    memset(&dst, 0, sizeof(dst));
    memset(&src, 0, sizeof(src));
    dst.rssi_max = -55;
    dst.first_seen = 1700000000;
    dst.last_seen = 1700000100;
    dst.obs_count = 5;
    src.obs_count = 1; // everything else unknown, as a pcap import leaves it

    wc_signature_absorb(&dst, &src);
    assert(dst.rssi_max == -55);
    assert(dst.first_seen == 1700000000);

    WcSignature blank;
    memset(&blank, 0, sizeof(blank));
    wc_signature_absorb(&blank, &dst); // and the real reading wins when it arrives second
    assert(blank.rssi_max == -55);
    assert(blank.first_seen == 1700000000);
}

static void test_ssid_lookup_and_dedupe(void) {
    WcSignature sig;
    memset(&sig, 0, sizeof(sig));
    assert(!wc_signature_has_ssid(&sig, ""));
    assert(wc_signature_add_ssid(&sig, "alpha"));
    assert(!wc_signature_add_ssid(&sig, "alpha"));
    assert(sig.ssid_count == 1);
    assert(!wc_signature_has_ssid(&sig, ""));
    assert(wc_signature_add_ssid(&sig, "beta"));
    assert(wc_signature_has_ssid(&sig, "alpha"));
    assert(wc_signature_has_ssid(&sig, "beta"));
    assert(!wc_signature_has_ssid(&sig, "gamma"));
}

static void test_longest_ssid_is_kept_whole(void) {
    char longest[WC_SSID_MAX_LEN + 1];
    memset(longest, 'x', WC_SSID_MAX_LEN);
    longest[WC_SSID_MAX_LEN] = '\0';
    WcSignature sig;
    memset(&sig, 0xFF, sizeof(sig));
    sig.ssid_count = 0;
    assert(wc_signature_add_ssid(&sig, longest));
    assert(strlen(sig.ssids[0]) == WC_SSID_MAX_LEN);
}

static void test_merge_sharpens_only_unknown_fields(void) {
    uint8_t unknown_mac[6] = {0x00, 0x11, 0x22, 3, 4, 5};
    WcObservation first = obs_of(unknown_mac, -70, NULL, false);
    WcSignature sig;
    wc_signature_from_obs(&sig, &first, 10);
    assert(sig.type == WcDeviceUnknown && sig.ie_hash == 0 && sig.ie_vendor == WcVendorUnknown);

    WcObservation beacon = obs_of(unknown_mac, -70, NULL, true);
    beacon.ie_hash = 0xABCD;
    beacon.ie_vendor = WcVendorApple;
    wc_signature_merge(&sig, &beacon, 11);
    assert(sig.type == WcDeviceAp);
    assert(sig.ie_hash == 0xABCD);
    assert(sig.ie_vendor == WcVendorApple);

    WcObservation other = obs_of(unknown_mac, -70, NULL, false);
    other.mac_random = true;
    other.ie_hash = 0x1234;
    other.ie_vendor = WcVendorQualcomm;
    wc_signature_merge(&sig, &other, 12);
    assert(sig.type == WcDeviceAp);
    assert(sig.ie_hash == 0xABCD);
    assert(sig.ie_vendor == WcVendorApple);
}

static void test_absorb_unions_and_sharpens(void) {
    WcSignature dst, src;
    memset(&dst, 0, sizeof(dst));
    memset(&src, 0, sizeof(src));
    dst.obs_count = 2;
    dst.first_seen = 100;
    dst.last_seen = 200;
    dst.rssi_max = -60;
    src.obs_count = 3;
    src.first_seen = 50;
    src.last_seen = 300;
    src.rssi_max = -40;
    src.type = WcDevicePhone;
    src.ie_hash = 77;
    src.ie_vendor = WcVendorGoogle;
    wc_signature_add_ssid(&src, "two");
    wc_signature_add_ssid(&src, "three");

    wc_signature_absorb(&dst, &src);
    assert(dst.obs_count == 5);
    assert(dst.first_seen == 50 && dst.last_seen == 300 && dst.rssi_max == -40);
    assert(
        dst.ssid_count == 2 && wc_signature_has_ssid(&dst, "two") &&
        wc_signature_has_ssid(&dst, "three"));
    assert(dst.type == WcDevicePhone && dst.ie_hash == 77 && dst.ie_vendor == WcVendorGoogle);

    WcSignature later;
    memset(&later, 0, sizeof(later));
    later.first_seen = 500;
    later.last_seen = 10;
    later.rssi_max = -90;
    later.type = WcDeviceLaptop;
    later.ie_hash = 99;
    later.ie_vendor = WcVendorApple;
    wc_signature_absorb(&dst, &later);
    assert(dst.first_seen == 50 && dst.last_seen == 300 && dst.rssi_max == -40);
    assert(dst.type == WcDevicePhone && dst.ie_hash == 77 && dst.ie_vendor == WcVendorGoogle);
}

static void test_signature_vendor_prefers_oui(void) {
    WcSignature sig;
    memset(&sig, 0, sizeof(sig));
    const uint8_t apple[6] = {0x3C, 0x22, 0xFB, 1, 2, 3};
    memcpy(sig.mac, apple, 6);
    sig.ie_vendor = WcVendorQualcomm;
    assert(strcmp(wc_signature_vendor(&sig), "Apple") == 0);
    const uint8_t rnd[6] = {0xDA, 0, 0, 0, 0, 1};
    memcpy(sig.mac, rnd, 6);
    assert(strcmp(wc_signature_vendor(&sig), "Qualcomm") == 0);
}

static void test_ie_oui_vendors(void) {
    const uint8_t apple[3] = {0x00, 0x17, 0xF2};
    const uint8_t qualcomm[3] = {0x8C, 0xFD, 0xF0};
    const uint8_t broadcom_a[3] = {0x00, 0x10, 0x18};
    const uint8_t broadcom_b[3] = {0x00, 0x90, 0x4C};
    const uint8_t wps[3] = {0x00, 0x50, 0xF2};
    assert(wc_vendor_from_ie_oui(apple) == WcVendorApple);
    assert(wc_vendor_from_ie_oui(qualcomm) == WcVendorQualcomm);
    assert(wc_vendor_from_ie_oui(broadcom_a) == WcVendorBroadcom);
    assert(wc_vendor_from_ie_oui(broadcom_b) == WcVendorBroadcom);
    assert(wc_vendor_from_ie_oui(wps) == WcVendorUnknown);
    const uint8_t near_q[3][3] = {{0x8C, 0xFD, 0xF1}, {0x8C, 0xFE, 0xF0}, {0x8D, 0xFD, 0xF0}};
    const uint8_t near_b[4][3] = {
        {0x00, 0x10, 0x19}, {0x00, 0x11, 0x18}, {0x00, 0x90, 0x4D}, {0x00, 0x91, 0x4C}};
    for(int i = 0; i < 3; i++) {
        assert(wc_vendor_from_ie_oui(near_q[i]) == WcVendorUnknown);
    }
    for(int i = 0; i < 4; i++) {
        assert(wc_vendor_from_ie_oui(near_b[i]) == WcVendorUnknown);
    }
}

int main(void) {
    test_signature_from_and_merge();
    test_signature_ssid_cap();
    test_unknown_never_beats_a_real_reading();
    test_ssid_lookup_and_dedupe();
    test_longest_ssid_is_kept_whole();
    test_merge_sharpens_only_unknown_fields();
    test_absorb_unions_and_sharpens();
    test_signature_vendor_prefers_oui();
    test_ie_oui_vendors();
    printf("test_signature: OK\n");
    return 0;
}
