#include "include/domain/wc_known.h"
#include "include/domain/wc_signature.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static WcSignature sig_stable(const uint8_t mac[6]) {
    WcSignature s;
    memset(&s, 0, sizeof(s));
    memcpy(s.mac, mac, 6);
    s.mac_random = false;
    return s;
}

static WcSignature sig_random_with_ssid(const char* ssid) {
    WcSignature s;
    memset(&s, 0, sizeof(s));
    const uint8_t mac[6] = {0xDA, 0, 0, 0, 0, 1};
    memcpy(s.mac, mac, 6);
    s.mac_random = true;
    strncpy(s.ssids[0], ssid, WC_SSID_MAX_LEN);
    s.ssid_count = 1;
    return s;
}

static void test_match(void) {
    WcKnownDb db;
    wc_known_init(&db);
    uint8_t mac[6] = {0xB8, 0x27, 0xEB, 1, 2, 3};
    WcSignature s = sig_stable(mac);
    WcKnown bymac, byssid;
    wc_known_rule_from_signature(&bymac, &s, "Pi lab");
    WcSignature phone = sig_random_with_ssid("Ekin_Casa");
    wc_known_rule_from_signature(&byssid, &phone, "Ekin");
    assert(wc_known_add(&db, &bymac));
    assert(wc_known_add(&db, &byssid));

    const WcKnown* m = wc_known_match(&db, &s);
    assert(m && strcmp(m->label, "Pi lab") == 0);

    WcSignature other_phone = sig_random_with_ssid("Ekin_Casa");
    other_phone.mac[0] = 0xEE; // a different random MAC, same SSID
    m = wc_known_match(&db, &other_phone);
    assert(m && strcmp(m->label, "Ekin") == 0);

    uint8_t stranger[6] = {0x00, 0x1B, 0x21, 9, 9, 9};
    WcSignature s2 = sig_stable(stranger);
    assert(wc_known_match(&db, &s2) == NULL);
}

static void test_round_trip(void) {
    WcKnownDb db;
    wc_known_init(&db);
    uint8_t mac[6] = {0xB8, 0x27, 0xEB, 1, 2, 3};
    WcSignature s = sig_stable(mac);
    WcKnown k1, k2;
    wc_known_rule_from_signature(&k1, &s, "Pi lab");
    WcSignature phone = sig_random_with_ssid("Ekin_Casa");
    wc_known_rule_from_signature(&k2, &phone, "Ekin");
    wc_known_add(&db, &k1);
    wc_known_add(&db, &k2);

    uint8_t buf[1024];
    size_t n = wc_known_write(buf, sizeof(buf), &db);
    assert(n == wc_known_size(&db) && n > 0);

    WcKnownDb db2;
    assert(wc_known_read(&db2, buf, n));
    assert(db2.count == 2);
    assert(db2.items[0].type == WcRuleByMac);
    assert(strcmp(db2.items[0].label, "Pi lab") == 0);
    assert(db2.items[1].type == WcRuleBySsid);
    assert(strcmp(db2.items[1].ssid, "Ekin_Casa") == 0);

    // truncation and bad magic rejected
    WcKnownDb db3;
    assert(!wc_known_read(&db3, buf, n - 1));
    buf[0] = 'X';
    assert(!wc_known_read(&db3, buf, n));
}

static void fill_name(char* out, size_t len, char ch) {
    memset(out, ch, len);
    out[len] = '\0';
}

static void test_full_length_label_and_ssid_stay_whole(void) {
    char label[WC_KNOWN_LABEL_MAX + 1], ssid[WC_SSID_MAX_LEN + 1];
    fill_name(label, WC_KNOWN_LABEL_MAX, 'l');
    fill_name(ssid, WC_SSID_MAX_LEN, 's');
    WcKnown k;
    memset(&k, 0xFF, sizeof(k));
    assert(wc_known_rule_ssid(&k, ssid, label));
    assert(strlen(k.label) == WC_KNOWN_LABEL_MAX && strlen(k.ssid) == WC_SSID_MAX_LEN);

    WcSignature phone = sig_random_with_ssid(ssid);
    memset(&k, 0xFF, sizeof(k));
    assert(wc_known_rule_from_signature(&k, &phone, label));
    assert(strlen(k.label) == WC_KNOWN_LABEL_MAX && strlen(k.ssid) == WC_SSID_MAX_LEN);

    WcKnownDb db, back;
    wc_known_init(&db);
    wc_known_add(&db, &k);
    uint8_t buf[256];
    size_t n = wc_known_write(buf, sizeof(buf), &db);
    memset(&back, 0xFF, sizeof(back));
    assert(wc_known_read(&back, buf, n));
    assert(strlen(back.items[0].label) == WC_KNOWN_LABEL_MAX);
    assert(strlen(back.items[0].ssid) == WC_SSID_MAX_LEN);
}

static void fill_db(WcKnownDb* db, uint16_t n) {
    wc_known_init(db);
    for(uint16_t i = 0; i < n; i++) {
        char ssid[8];
        snprintf(ssid, sizeof(ssid), "n%u", (unsigned)i);
        WcKnown k;
        assert(wc_known_rule_ssid(&k, ssid, "x"));
        assert(wc_known_add(db, &k));
    }
}

static void test_the_database_holds_exactly_its_maximum(void) {
    WcKnownDb db;
    fill_db(&db, WC_KNOWN_MAX);
    WcKnown extra;
    assert(wc_known_rule_ssid(&extra, "extra", "x"));
    assert(!wc_known_add(&db, &extra));
    assert(db.count == WC_KNOWN_MAX);

    uint8_t* buf = malloc(wc_known_size(&db));
    assert(buf);
    assert(wc_known_write(buf, wc_known_size(&db), &db) == wc_known_size(&db));
    WcKnownDb back;
    assert(wc_known_read(&back, buf, wc_known_size(&db)));
    assert(back.count == WC_KNOWN_MAX);
    assert(strcmp(back.items[WC_KNOWN_MAX - 1].ssid, "n63") == 0);

    assert(wc_known_remove(&db, 0));
    assert(db.count == WC_KNOWN_MAX - 1);
    assert(strcmp(db.items[0].ssid, "n1") == 0);
    assert(strcmp(db.items[WC_KNOWN_MAX - 2].ssid, "n63") == 0);
    assert(!wc_known_remove(&db, db.count));
    free(buf);
}

static void test_a_removed_rule_no_longer_matches(void) {
    WcKnownDb db;
    fill_db(&db, 1);
    assert(wc_known_remove(&db, 0));
    WcSignature phone = sig_random_with_ssid("n0");
    assert(wc_known_match(&db, &phone) == NULL);
}

static void test_write_needs_exactly_its_size_and_no_more(void) {
    WcKnownDb db;
    fill_db(&db, 2);
    const size_t need = wc_known_size(&db);
    uint8_t buf[512];
    memset(buf, 0x5A, sizeof(buf));
    assert(wc_known_write(buf, need - 1, &db) == 0);
    assert(wc_known_write(buf, need, &db) == need);
    for(size_t i = need; i < sizeof(buf); i++) {
        assert(buf[i] == 0x5A);
    }
}

static void test_read_takes_an_empty_database_and_nothing_beyond_its_records(void) {
    WcKnownDb empty;
    wc_known_init(&empty);
    uint8_t buf[512];
    const size_t n0 = wc_known_write(buf, sizeof(buf), &empty);
    WcKnownDb db;
    fill_db(&db, 3);
    assert(wc_known_read(&db, buf, n0));
    assert(db.count == 0 && db.items[0].ssid[0] == '\0');

    fill_db(&empty, 1);
    const size_t n1 = wc_known_write(buf, sizeof(buf), &empty);
    memset(buf + n1, 0x5A, sizeof(buf) - n1);
    fill_db(&db, 3);
    assert(wc_known_read(&db, buf, n1));
    assert(db.count == 1);
    assert(db.items[1].ssid[0] == '\0' && db.items[1].label[0] == '\0');
}

static void test_read_rejects_a_header_whose_second_byte_is_set(void) {
    uint8_t hdr[8] = {'W', 'C', 'K', 'N', 1, 0, 0, 0};
    WcKnownDb db;
    assert(wc_known_read(&db, hdr, sizeof(hdr)));
    hdr[5] = 1; // version 257
    assert(!wc_known_read(&db, hdr, sizeof(hdr)));
    hdr[5] = 0;
    hdr[7] = 1; // count 256
    assert(!wc_known_read(&db, hdr, sizeof(hdr)));
    assert(!wc_known_read(&db, hdr, sizeof(hdr) - 1));
}

int main(void) {
    test_match();
    test_round_trip();
    test_full_length_label_and_ssid_stay_whole();
    test_the_database_holds_exactly_its_maximum();
    test_a_removed_rule_no_longer_matches();
    test_write_needs_exactly_its_size_and_no_more();
    test_read_takes_an_empty_database_and_nothing_beyond_its_records();
    test_read_rejects_a_header_whose_second_byte_is_set();
    printf("test_known: OK\n");
    return 0;
}
