#include "validation.h"
#include "pcap_join.h"
#include "fixtures.h"
#include <stdio.h>
#include <stdlib.h>
static unsigned checks;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        ++checks;                                                                                  \
        if(!(x)) {                                                                                 \
            fprintf(stderr, "line %d: %s\n", __LINE__, #x);                                        \
            exit(1);                                                                               \
        }                                                                                          \
    } while(0)
static FwValidation v;
static const uint8_t ap[] = {2, 0, 0, 0, 0, 1}, client[] = {2, 0, 0, 0, 0, 2};
static uint8_t frame[256];
static uint32_t record;
static void begin(bool ssid) {
    fw_validation_init(&v, ap);
    record = 0;
    if(ssid)
        fw_validation_packet(&v, frame, fixture_beacon(frame), 0, ++record, 1);
}
static void key(unsigned msg, uint64_t time, unsigned attempt) {
    size_t n = fixture_key(frame, msg, 2);
    fw_validation_packet(&v, frame, n, time, ++record, attempt);
}
static FwValidationState state(void) { return fw_validation_find(&v, client).state; }
static void matching(void) {
    begin(true);
    key(1, 1000, 1);
    key(2, 2000, 1);
    FwValidationResult r = fw_validation_find(&v, client);
    CHECK(r.state == FwValidationPair && r.m2_record == 3 && r.peer_record == 2 && r.attempt == 1 &&
          r.peer_message == 1);
    key(3, 3000, 1);
    r = fw_validation_find(&v, client);
    CHECK(r.state == FwValidationPair && r.peer_message == 3 && r.peer_record == 4);
    /* Late conflicting ANonce invalidates a previously good candidate. */
    size_t n = fixture_key(frame, 3, 2);
    frame[32 + 17] ^= 1;
    fw_validation_packet(&v, frame, n, 3001, ++record, 1);
    CHECK(state() == FwValidationAmbiguousNonce);
    /* A later independent exchange can still be structurally usable. */
    key(1, 10000000, 2);
    key(2, 10001000, 2);
    CHECK(state() == FwValidationPair);
    begin(true);
    key(2, 1000, 1);
    key(3, 1001, 1);
    CHECK(state() == FwValidationPair);
    begin(true);
    key(1, 0, 1);
    key(2, 5000000, 1);
    CHECK(state() == FwValidationPair);
    begin(true);
    key(1, 0, 1);
    key(2, 5000001, 1);
    CHECK(state() == FwValidationNoPair);
    begin(true);
    key(1, 2000, 1);
    key(2, 1000, 1);
    CHECK(state() == FwValidationNoPair);
    begin(true);
    key(3, 1000, 1);
    key(2, 2000, 1);
    CHECK(state() == FwValidationNoPair);
    begin(true);
    key(1, 1000, 1);
    key(2, 2000, 2);
    CHECK(state() == FwValidationNoPair);
    begin(false);
    key(1, 1000, 1);
    key(2, 2000, 1);
    CHECK(state() == FwValidationMissingSsid);
    n = fixture_beacon(frame);
    fw_validation_packet(&v, frame, n, 3000, ++record, 1);
    CHECK(state() == FwValidationPair);
    frame[38] = 'x';
    fw_validation_packet(&v, frame, n, 4000, ++record, 1);
    CHECK(state() == FwValidationAmbiguousSsid);
    begin(true);
    for(unsigned i = 0; i < FW_VALIDATION_KEYS; ++i)
        key(i & 1 ? 2 : 1, i, 1);
    CHECK(state() == FwValidationPair);
    key(1, 100, 1);
    CHECK(state() == FwValidationKeyLimit);
}
static void malformed(void) {
    for(unsigned variant = 0; variant < 26; ++variant) {
        begin(true);
        key(1, 1000, 1);
        size_t n = fixture_key(frame, 2, 2);
        uint8_t* e = frame + 32;
        switch(variant) {
        case 0:
            frame[1] |= 0x40;
            break;
        case 1:
            frame[1] |= 4;
            break;
        case 2:
            frame[22] = 1;
            break;
        case 3:
            frame[1] = 3;
            break;
        case 4:
            frame[4] ^= 1;
            break;
        case 5:
            frame[15] = 3;
            break;
        case 6:
            e[0] = 4;
            break;
        case 7:
            e[1] = 0;
            break;
        case 8:
            e[4] = 254;
            break;
        case 9:
            e[6] = 9;
            break;
        case 10:
            e[6] &= (uint8_t)~8;
            break;
        case 11:
            e[5] |= 4;
            break;
        case 12:
            e[5] |= 8;
            break;
        case 13:
            e[6] |= 0x40;
            break;
        case 14:
            e[5] |= 0x10;
            break;
        case 15:
            e[3]++;
            break;
        case 16:
            e[98]--;
            break;
        case 17:
            memset(e + 17, 0, 32);
            break;
        case 18:
            memset(e + 81, 0, 16);
            break;
        case 19:
            e[99] = 0;
            break; /* missing client RSN */
        case 20:
            e[118] = 8;
            break; /* SAE selected by client */
        case 21:
            e[112] = 2;
            break; /* TKIP pairwise */
        case 22:
            e[101] = 2;
            break; /* RSN version */
        case 23:
            e[100]++;
            break; /* truncated IE */
        case 24:
            e[16]++;
            break; /* replay mismatch */
        case 25:
            e[5] |= 0x80;
            break; /* reserved flag */
        }
        fw_validation_packet(&v, frame, n, 2000, ++record, 1);
        CHECK(state() == FwValidationNoPair);
    }
    /* Every truncated prefix is handled without reading beyond the provided bytes. */
    for(unsigned n = 0; n < 153; ++n) {
        begin(true);
        key(1, 1000, 1);
        fixture_key(frame, 2, 2);
        fw_validation_packet(&v, frame, n, 2000, ++record, 1);
        CHECK(state() == FwValidationNoPair);
    }
    begin(true);
    key(3, 3000, 1);
    size_t n = fixture_key(frame, 2, 2);
    memset(frame + 41, 255, 8);
    fw_validation_packet(&v, frame, n, 2000, ++record, 1);
    CHECK(state() == FwValidationNoPair); /* replay + 1 cannot wrap */
    /* QoS with HT control, supported by the capture profile. */
    begin(true);
    key(1, 1000, 1);
    n = fixture_key(frame, 2, 2);
    memmove(frame + 30, frame + 24, n - 24);
    memset(frame + 24, 0, 6);
    frame[0] = 0x88;
    frame[1] |= 0x80;
    fw_validation_packet(&v, frame, n + 6, 2000, ++record, 1);
    CHECK(state() == FwValidationPair);
    begin(false);
    n = fixture_beacon(frame);
    frame[n++] = 1;
    fw_validation_packet(&v, frame, n, 0, ++record, 1);
    CHECK(state() == FwValidationMissingSsid); /* malformed trailing IE */
    begin(false);
    n = fixture_beacon(frame);
    frame[n++] = 0;
    frame[n++] = 0;
    fw_validation_packet(&v, frame, n, 0, ++record, 1);
    CHECK(state() == FwValidationMissingSsid); /* duplicate SSID */
}
static void group_ciphers(void) {
    /* The group cipher is independent of the client's CCMP pairwise selection. */
    for(unsigned group = 0; group <= 255; ++group) {
        begin(true);
        key(1, 1000, 1);
        size_t n = fixture_key(frame, 2, 2);
        frame[32 + 106] = (uint8_t)group;
        fw_validation_packet(&v, frame, n, 2000, ++record, 1);
        CHECK(state() == (group == 2 || group == 4 ? FwValidationPair : FwValidationNoPair));
    }
    for(unsigned group = 2; group <= 4; group += 2) {
        for(unsigned peer = 1; peer <= 3; peer += 2) {
            begin(true);
            key(peer, peer == 1 ? 1000 : 3000, 1);
            size_t n = fixture_key(frame, 2, 2);
            frame[32 + 106] = (uint8_t)group;
            fw_validation_packet(&v, frame, n, 2000, ++record, 1);
            FwValidationResult r = fw_validation_find(&v, client);
            CHECK(r.state == FwValidationPair && r.peer_message == peer && r.m2_record == 3);
        }
        /* Accepting a TKIP group must not admit TKIP with a v2 descriptor, SAE, vendor suites,
         * descriptor v1/v3, malformed data, or a mismatched replay counter. */
        static const unsigned changes[][2] = {
            {103, 1}, {104, 0}, {105, 0}, {112, 2}, {112, 9}, {109, 1},   {118, 8},
            {118, 1}, {115, 1}, {6, 9},   {6, 11},  {101, 2}, {100, 255}, {16, 99},
        };
        for(unsigned i = 0; i < sizeof(changes) / sizeof(changes[0]); ++i) {
            begin(true);
            key(1, 1000, 1);
            size_t n = fixture_key(frame, 2, 2);
            frame[32 + 106] = (uint8_t)group;
            frame[32 + changes[i][0]] = (uint8_t)changes[i][1];
            fw_validation_packet(&v, frame, n, 2000, ++record, 1);
            CHECK(state() == FwValidationNoPair);
        }
    }
}
static void put32(uint8_t* p, uint32_t value) {
    for(unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(value >> (8 * i));
}
static uint32_t get32(const uint8_t* p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void joining(void) {
    static const uint8_t global[24] = {0xd4, 0xc3, 0xb2, 0xa1, 2, 0,  4, 0, 0, 0,  0,
                                       0,    0,    0,    0,    0, 15, 9, 0, 0, 127};
    uint8_t data[256] = {0}, out[256];
    size_t size;
    FwPcapJoin j = {0};
    CHECK(fw_join_begin(&j, 100000000));
    CHECK(!fw_join_begin(&j, 0));
    CHECK(fw_join_chunk(&j, global, 24, out, &size) && size == 24);
    put32(data, 1);
    put32(data + 4, 999999);
    put32(data + 8, 300);
    put32(data + 12, 300);
    CHECK(fw_join_chunk(&j, data, 256, out, &size) && size == 256);
    CHECK(get32(out) == 101 && get32(out + 4) == 999999 && !j.records && j.remaining == 60);
    CHECK(!fw_join_begin(&j, 0));
    CHECK(fw_join_chunk(&j, data, 60, out, &size) && j.records == 1 && !j.remaining);
    CHECK(fw_join_begin(&j, 110000123));
    CHECK(fw_join_chunk(&j, global, 24, out, &size) && !size && j.bytes == 340);
    put32(data, 0);
    put32(data + 4, 999999);
    put32(data + 8, 15);
    put32(data + 12, 15);
    CHECK(fw_join_chunk(&j, data, 31, out, &size));
    CHECK(get32(out) == 111 && get32(out + 4) == 122 && j.records == 2 && j.bytes == 371);
    CHECK(fw_join_begin(&j, 110000123));
    CHECK(fw_join_chunk(&j, global, 24, out, &size));
    put32(data + 4, 0);
    CHECK(!fw_join_chunk(&j, data, 31, out, &size)); /* regressing timestamp */
    memset(&j, 0, sizeof(j));
    CHECK(fw_join_begin(&j, 0));
    CHECK(!fw_join_chunk(&j, global, 23, out, &size)); /* no ACK for RAM-only fragments */
    CHECK(fw_join_chunk(&j, global, 24, out, &size));
    CHECK(!fw_join_chunk(&j, data, 15, out, &size));
    CHECK(!fw_join_chunk(&j, data, 32, out, &size)); /* crossing record boundary */
    CHECK(fw_join_begin(&j, (uint64_t)UINT32_MAX * 1000000));
    CHECK(fw_join_chunk(&j, global, 24, out, &size));
    put32(data, 1);
    CHECK(!fw_join_chunk(&j, data, 31, out, &size));
    CHECK(sizeof(FwValidation) < 6000); /* bounded heap footprint on Flipper */
}
static void security_profiles(void) {
    /* Identical byte corpus is consumed by the Rust converter tests. */
    FILE* file = fopen("tests/fixtures/security-profiles.txt", "rb");
    CHECK(file != NULL);
    char line[2048], name[80], expected[48], hex[1024];
    unsigned pair = 0, group = 0, version = 0, cases = 0;
    while(fgets(line, sizeof(line), file)) {
        if(!strncmp(line, "CASE ", 5)) {
            CHECK(sscanf(line, "CASE %79s %u %u %u %47s", name, &pair, &group, &version,
                         expected) == 5);
            begin(false);
        } else if(!strncmp(line, "FRAME ", 6)) {
            unsigned time, attempt;
            CHECK(sscanf(line, "FRAME %u %u %1023s", &time, &attempt, hex) == 3);
            size_t size = strlen(hex) / 2;
            CHECK(size <= sizeof(frame) && strlen(hex) == size * 2);
            for(size_t i = 0; i < size; ++i) {
                unsigned byte;
                CHECK(sscanf(hex + 2 * i, "%2x", &byte) == 1);
                frame[i] = (uint8_t)byte;
            }
            fw_validation_packet(&v, frame, size, time, ++record, attempt);
        } else if(!strncmp(line, "END", 3)) {
            FwValidationResult r = fw_validation_find(&v, client);
            if(strcmp(fw_validation_name(r.state), expected))
                fprintf(stderr, "fixture %s: got %s, expected %s\n", name,
                        fw_validation_name(r.state), expected);
            CHECK(!strcmp(fw_validation_name(r.state), expected));
            if(r.state == FwValidationPair) {
                CHECK(r.profile.pairwise == pair && r.profile.group == group);
                CHECK(r.profile.descriptor_type == 2 && r.profile.descriptor_version == version &&
                      r.profile.akm == 2);
            }
            ++cases;
        }
    }
    CHECK(!ferror(file) && fclose(file) == 0 && cases == 38);
    /* Full selector space for each supported pairwise profile. */
    const unsigned pairs[] = {2, 4, 8};
    for(unsigned p = 0; p < 3; ++p) {
        for(unsigned g = 0; g <= 255; ++g) {
            begin(true);
            unsigned ver = pairs[p] == 2 ? 1 : 2;
            size_t n = fixture_key(frame, 1, 2);
            frame[38] = (uint8_t)((frame[38] & ~7u) | ver);
            fw_validation_packet(&v, frame, n, 1000, ++record, 1);
            n = fixture_key(frame, 2, 2);
            frame[38] = (uint8_t)((frame[38] & ~7u) | ver);
            frame[32 + 112] = (uint8_t)pairs[p];
            frame[32 + 106] = (uint8_t)g;
            fw_validation_packet(&v, frame, n, 2000, ++record, 1);
            bool supported = pairs[p] == 2   ? g == 2
                             : pairs[p] == 4 ? (g == 2 || g == 4)
                                             : (g == 2 || g == 4 || g == 8);
            CHECK((state() == FwValidationPair) == supported);
        }
    }
    /* Descriptor-filtered lookup must not return an earlier different profile. */
    begin(true);
    key(1, 1000, 1);
    key(2, 2000, 1);
    for(unsigned msg = 1; msg <= 2; ++msg) {
        size_t n = fixture_key(frame, msg, 2);
        frame[38] = (uint8_t)((frame[38] & ~7u) | 1);
        if(msg == 2) {
            frame[32 + 106] = 2;
            frame[32 + 112] = 2;
        }
        fw_validation_packet(&v, frame, n, msg * 1000, ++record, 1);
    }
    CHECK(fw_validation_find_for(&v, client, 2, 1).profile.pairwise == 2);
    CHECK(fw_validation_find_for(&v, client, 2, 2).profile.pairwise == 4);
    CHECK(fw_validation_find_for(&v, client, 254, 1).state == FwValidationNoPair);
}

int main(void) {
    security_profiles();
    matching();
    malformed();
    group_ciphers();
    joining();
    printf("Structural WPA2 validation / PCAP join: %u checks passed\n", checks);
    return 0;
}
