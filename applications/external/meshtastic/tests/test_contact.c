// Host test for mt_contact. Built by run_tests.sh.
// SPDX-License-Identifier: GPL-3.0-only
#include "../src/mt_contact.h"
#include "../src/mt_link.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

// A SharedContact made with the Python protobufs: node !0badcafe, "Trail Angel" / "TRLA",
// HELTEC_V3, public key 01..20.
#define PAYLOAD \
    "CP6Vt10SQgoJITBiYWRjYWZlEgtUcmFpbCBBbmdlbBoEVFJMQSgrQiABAgMEBQYHCAkKCwwNDg8QERITFBUWFxgZGhscHR4fIA"
#define LINK "https://meshtastic.org/v/#" PAYLOAD

static void is_trail_angel(const MtContact* c) {
    assert(c->num == 0x0badcafe);
    assert(strcmp(c->long_name, "Trail Angel") == 0);
    assert(strcmp(c->short_name, "TRLA") == 0);
    assert(c->has_key);
    assert(c->raw_len == 73 && c->raw[0] == 0x08 && c->raw[72] == 0x20);
}

// A Type 2 tag's data area holding one NDEF message of one URI record.
static size_t tag_with_uri(uint8_t* tag, uint8_t prefix_code, const char* rest) {
    size_t rest_len = strlen(rest);
    size_t payload = 1 + rest_len;
    size_t n = 0;
    tag[n++] = 0x01; // a lock control TLV first, as NTAGs have
    tag[n++] = 0x03;
    tag[n++] = 0xA0;
    tag[n++] = 0x0C;
    tag[n++] = 0x34;
    tag[n++] = 0x03;
    size_t message = (payload < 256 ? 4 : 7) + payload;
    if(message < 255) {
        tag[n++] = (uint8_t)message;
    } else {
        tag[n++] = 0xFF;
        tag[n++] = (uint8_t)(message >> 8);
        tag[n++] = (uint8_t)message;
    }
    if(payload < 256) {
        tag[n++] = 0xD1; // MB ME SR, well-known
        tag[n++] = 1;
        tag[n++] = (uint8_t)payload;
    } else {
        tag[n++] = 0xC1;
        tag[n++] = 1;
        tag[n++] = 0;
        tag[n++] = 0;
        tag[n++] = (uint8_t)(payload >> 8);
        tag[n++] = (uint8_t)payload;
    }
    tag[n++] = 'U';
    tag[n++] = prefix_code;
    memcpy(tag + n, rest, rest_len);
    n += rest_len;
    tag[n++] = 0xFE;
    return n;
}

int main(void) {
    MtContact c;
    uint8_t tag[600];

    assert(mt_contact_from_url(LINK, &c) == MtContactOk);
    is_trail_angel(&c);
    assert(mt_contact_from_url("https://www.meshtastic.org/v/#" PAYLOAD, &c) == MtContactOk);
    assert(mt_contact_from_url("HTTPS://Meshtastic.org/v#" PAYLOAD, &c) == MtContactOk);
    assert(
        mt_contact_from_url("https://meshtastic.org/v/?exchange=true#" PAYLOAD, &c) ==
        MtContactOk);
    assert(mt_contact_from_url("meshtastic:///v/#" PAYLOAD, &c) == MtContactOk);
    assert(mt_contact_from_url("https://meshtastic.org/v/#" PAYLOAD "==", &c) == MtContactOk);
    is_trail_angel(&c);

    // not contacts
    assert(mt_contact_from_url("https://meshtastic.org/e/#CgMSAQE", &c) == MtContactOtherLink);
    assert(mt_contact_from_url("https://example.com/v/#" PAYLOAD, &c) == MtContactOtherLink);
    assert(
        mt_contact_from_url("https://meshtastic.org.evil.example/v/#" PAYLOAD, &c) ==
        MtContactOtherLink);
    assert(mt_contact_from_url("", &c) == MtContactOtherLink);
    // contact links with nothing usable in them
    assert(mt_contact_from_url("https://meshtastic.org/v/", &c) == MtContactBadData);
    assert(mt_contact_from_url("https://meshtastic.org/v/#", &c) == MtContactBadData);
    assert(mt_contact_from_url("https://meshtastic.org/v/#!!!", &c) == MtContactBadData);
    assert(
        mt_contact_from_url("https://meshtastic.org/v/#CP6Vt10", &c) ==
        MtContactBadData); // no user
    assert(
        mt_contact_from_url("https://meshtastic.org/v/#EgA", &c) == MtContactBadData); // no number
    assert(
        mt_contact_from_url("https://meshtastic.org/v/#CP6Vt10SQgoJ", &c) ==
        MtContactBadData); // cut short

    // tags
    size_t n = tag_with_uri(tag, 0x04, "meshtastic.org/v/#" PAYLOAD);
    memset(&c, 0, sizeof(c));
    assert(mt_contact_from_tag(tag, n, &c) == MtContactOk);
    is_trail_angel(&c);
    n = tag_with_uri(tag, 0x00, LINK);
    assert(mt_contact_from_tag(tag, n, &c) == MtContactOk);
    n = tag_with_uri(tag, 0x02, "meshtastic.org/v/#" PAYLOAD);
    assert(mt_contact_from_tag(tag, n, &c) == MtContactOk);
    n = tag_with_uri(tag, 0x04, "flipperzero.one");
    assert(mt_contact_from_tag(tag, n, &c) == MtContactOtherLink);
    n = tag_with_uri(tag, 0x04, "meshtastic.org/v/#CP6Vt10");
    assert(mt_contact_from_tag(tag, n, &c) == MtContactBadData);
    // a long record (4-byte length), too long to be a contact
    char longrest[300];
    memset(longrest, 'a', sizeof(longrest) - 1);
    longrest[sizeof(longrest) - 1] = '\0';
    n = tag_with_uri(tag, 0x04, longrest);
    assert(mt_contact_from_tag(tag, n, &c) == MtContactOtherLink);

    // an empty tag, a blank one, and every truncation of a good one
    assert(mt_contact_from_tag(tag, 0, &c) == MtContactNoLink);
    memset(tag, 0, sizeof(tag));
    assert(mt_contact_from_tag(tag, sizeof(tag), &c) == MtContactNoLink);
    n = tag_with_uri(tag, 0x04, "meshtastic.org/v/#" PAYLOAD);
    for(size_t cut = 0; cut < n - 1; cut++) {
        uint8_t part[600];
        memcpy(part, tag, cut);
        assert(mt_contact_from_tag(part, cut, &c) != MtContactOk);
    }
    // junk of every byte value does no harm
    for(int b = 0; b < 256; b++) {
        memset(tag, b, sizeof(tag));
        mt_contact_from_tag(tag, sizeof(tag), &c);
    }

    // and back out again: a contact to a link to a tag, which reads as the same contact
    char url[MT_CONTACT_URL_LEN];
    assert(mt_contact_from_url(LINK, &c) == MtContactOk);
    assert(mt_contact_link(c.raw, c.raw_len, url, sizeof(url)) == strlen(LINK));
    assert(strcmp(url, LINK) == 0);
    assert(mt_contact_link(c.raw, c.raw_len, url, strlen(LINK)) == 0); // no room for the NUL
    for(uint16_t len = 1; len <= MT_CONTACT_RAW_LEN; len++) { // every padding, both record sizes
        MtContact big, back;
        memset(&big, 0, sizeof(big));
        for(uint16_t i = 0; i < len; i++)
            big.raw[i] = (uint8_t)(i * 7 + len);
        assert(mt_contact_link(big.raw, len, url, sizeof(url)));
        n = mt_contact_tag_data(url, tag, sizeof(tag));
        assert(n && n <= 4 * 126); // an NTAG215's data area
        assert(mt_contact_tag_data(url, tag, n - 1) == 0);
        MtContactResult r = mt_contact_from_tag(tag, n, &back);
        assert(r == MtContactOk || r == MtContactBadData); // junk bytes are no contact...
        assert(
            back.raw_len == len && memcmp(back.raw, big.raw, len) == 0); // ...but come back whole
    }
    assert(
        mt_contact_tag_data("http://meshtastic.org/v/#x", tag, sizeof(tag)) !=
        0); // any link goes on a tag now

    // any link on a tag, and back off it
    {
        char back[64];
        uint8_t t[80];
        size_t len = mt_link_tag_data("geo:47.6062,-122.3321", t, sizeof(t));
        assert(len && t[6] == 0x00); // no abbreviation for geo:
        assert(mt_link_tag_uri(t, len, back, sizeof(back)) == 21);
        assert(strcmp(back, "geo:47.6062,-122.3321") == 0);
        assert(mt_link_tag_uri(t, len, back, 10) == 0);
        len = mt_link_tag_data("https://meshtastic.org/", t, sizeof(t));
        assert(
            mt_link_tag_uri(t, len, back, sizeof(back)) &&
            strcmp(back, "https://meshtastic.org/") == 0);
        memset(t, 0, sizeof(t));
        assert(mt_link_tag_uri(t, sizeof(t), back, sizeof(back)) == 0);
    }

    printf("test_contact: ok\n");
    return 0;
}
