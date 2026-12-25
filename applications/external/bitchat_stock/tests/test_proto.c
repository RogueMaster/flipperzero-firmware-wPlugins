#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bitchat_kbd.h"
#include "bitchat_utf8.h"
#include "crypto/noise_xx.h"
#include "crypto/inflate_tiny.h"
#include "bitchat_proto.h"
#include "crypto/ed25519_compact.h"

static void hex_to_bytes(const char* hex, uint8_t* out, size_t out_len) {
    for(size_t i = 0; i < out_len; i++) {
        unsigned int v = 0;
        assert(sscanf(hex + i * 2, "%2x", &v) == 1);
        out[i] = (uint8_t)v;
    }
}

/* =========================================================================
 * 1. RFC 8032 Section 7.1 Ed25519 Test Vectors (Vectors 1, 2, 3) + X25519
 * ========================================================================= */
static void test_ed25519_rfc8032(void) {
    /* Vector 1: empty message */
    {
        uint8_t seed[32], exp_pub[32], exp_sig[64], pub[32], sig[64];
        hex_to_bytes("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", seed, 32);
        hex_to_bytes(
            "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", exp_pub, 32);
        hex_to_bytes(
            "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
            "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b",
            exp_sig,
            64);
        bc_ed25519_public_key(pub, seed);
        assert(memcmp(pub, exp_pub, 32) == 0);
        bc_ed25519_sign(sig, (const uint8_t*)"", 0, seed, pub);
        assert(memcmp(sig, exp_sig, 64) == 0);
        assert(bc_ed25519_verify(sig, (const uint8_t*)"", 0, pub));
        sig[0] ^= 0x01;
        assert(!bc_ed25519_verify(sig, (const uint8_t*)"", 0, pub));
    }

    /* Vector 2: 1-byte message 0x72 */
    {
        uint8_t seed[32], exp_pub[32], exp_sig[64], pub[32], sig[64];
        uint8_t msg[1] = {0x72};
        hex_to_bytes("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb", seed, 32);
        hex_to_bytes(
            "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", exp_pub, 32);
        hex_to_bytes(
            "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da"
            "085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00",
            exp_sig,
            64);
        bc_ed25519_public_key(pub, seed);
        assert(memcmp(pub, exp_pub, 32) == 0);
        bc_ed25519_sign(sig, msg, 1, seed, pub);
        assert(memcmp(sig, exp_sig, 64) == 0);
        assert(bc_ed25519_verify(sig, msg, 1, pub));
    }

    /* Vector 3: 2-byte message 0xaf82 */
    {
        uint8_t seed[32], exp_pub[32], exp_sig[64], pub[32], sig[64];
        uint8_t msg[2] = {0xaf, 0x82};
        hex_to_bytes("c5aa8df43f9f837bedb7442f31dcb7b166d38535076f094b85ce3a2e0b4458f7", seed, 32);
        hex_to_bytes(
            "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", exp_pub, 32);
        hex_to_bytes(
            "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac"
            "18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a",
            exp_sig,
            64);
        bc_ed25519_public_key(pub, seed);
        assert(memcmp(pub, exp_pub, 32) == 0);
        bc_ed25519_sign(sig, msg, 2, seed, pub);
        assert(memcmp(sig, exp_sig, 64) == 0);
        assert(bc_ed25519_verify(sig, msg, 2, pub));
    }

    /* X25519 RFC 7748 Section 6.1 Alice public key check */
    {
        uint8_t priv[32], pub[32], exp_pub[32];
        hex_to_bytes("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a", priv, 32);
        hex_to_bytes(
            "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a", exp_pub, 32);
        bc_x25519_public_key(pub, priv);
        assert(memcmp(pub, exp_pub, 32) == 0);
    }

    printf("[PASS] test_ed25519_rfc8032 (+ X25519 RFC 7748)\n");
}

/* =========================================================================
 * 2. Bitchat v1 Packet, ANNOUNCE TLV, MESSAGE, LEAVE, Signature & Padding
 * ========================================================================= */
static void test_bitchat_packets(void) {
    uint8_t seed[32], noise_priv[32];
    for(int i = 0; i < 32; i++) {
        seed[i] = (uint8_t)(i + 1);
        noise_priv[i] = (uint8_t)(0xA0 + i);
    }
    BitchatIdentity id;
    bitchat_identity_init(&id, seed, noise_priv, "flipper");

    uint64_t ts = 1766473600000ULL;

    /* ANNOUNCE roundtrip + signature + TTL invariance */
    BitchatPacket ann_pkt;
    assert(bitchat_build_announce(&id, ts, &ann_pkt));
    assert(ann_pkt.has_signature);
    assert(bitchat_packet_verify(&ann_pkt, id.ed_pub));

    /* Decrementing TTL (as a relay does) must still verify! */
    ann_pkt.ttl = 3;
    assert(bitchat_packet_verify(&ann_pkt, id.ed_pub));

    /* Wire encode both unpadded and PKCS#7 padded, decode both */
    uint8_t wire[BITCHAT_MAX_PACKET_WIRE];
    size_t wlen = bitchat_packet_encode(&ann_pkt, false, wire, sizeof(wire));
    assert(wlen > 0 && wlen < 244);

    BitchatPacket dec;
    assert(bitchat_packet_decode(wire, wlen, &dec));
    assert(dec.type == BITCHAT_TYPE_ANNOUNCE);
    assert(dec.ttl == 3);
    assert(dec.timestamp_ms == ts);
    assert(memcmp(dec.sender_id, id.peer_id, BITCHAT_PEER_ID_SIZE) == 0);
    assert(bitchat_packet_verify(&dec, id.ed_pub));

    BitchatAnnounce ann;
    assert(bitchat_announce_decode(dec.payload, dec.payload_len, &ann));
    assert(strcmp(ann.nickname, "flipper") == 0);
    assert(memcmp(ann.noise_pub, id.noise_pub, 32) == 0);
    assert(memcmp(ann.sign_pub, id.ed_pub, 32) == 0);

    /* Padded wire decode */
    uint8_t pwire[BITCHAT_MAX_PACKET_WIRE];
    size_t pwlen = bitchat_packet_encode(&ann_pkt, true, pwire, sizeof(pwire));
    assert(pwlen == 256);
    assert(bitchat_packet_decode(pwire, pwlen, &dec));
    assert(bitchat_packet_verify(&dec, id.ed_pub));

    /* MESSAGE roundtrip + tamper detection */
    BitchatPacket msg_pkt;
    assert(bitchat_build_message(&id, ts + 1000, "Hello from Flipper!", &msg_pkt));
    wlen = bitchat_packet_encode(&msg_pkt, false, wire, sizeof(wire));
    assert(wlen > 0);
    assert(bitchat_packet_decode(wire, wlen, &dec));
    assert(dec.type == BITCHAT_TYPE_MESSAGE);
    assert(dec.payload_len == strlen("Hello from Flipper!"));
    assert(memcmp(dec.payload, "Hello from Flipper!", dec.payload_len) == 0);
    assert(bitchat_packet_verify(&dec, id.ed_pub));

    /* Tamper payload -> verify must fail */
    dec.payload[0] ^= 0x01;
    assert(!bitchat_packet_verify(&dec, id.ed_pub));

    /* LEAVE roundtrip */
    BitchatPacket leave_pkt;
    assert(bitchat_build_leave(&id, ts + 2000, &leave_pkt));
    wlen = bitchat_packet_encode(&leave_pkt, false, wire, sizeof(wire));
    assert(wlen > 0);
    assert(bitchat_packet_decode(wire, wlen, &dec));
    assert(dec.type == BITCHAT_TYPE_LEAVE);
    assert(dec.payload_len == 0);
    assert(bitchat_packet_verify(&dec, id.ed_pub));

    printf("[PASS] test_bitchat_packets\n");
}

/* =========================================================================
 * 3. Deduplication & Fragmentation / Reassembly & Clock Sync
 * ========================================================================= */
typedef struct {
    BitchatFragTable* tbl;
    uint64_t now_ms;
    uint8_t reassembled[BITCHAT_MAX_PACKET_WIRE];
    size_t reassembled_len;
    bool completed;
    int frag_count;
} FragTestCtx;

static bool on_frag_emit(const uint8_t* wire, size_t wire_len, void* ctx) {
    FragTestCtx* fc = (FragTestCtx*)ctx;
    assert(wire_len <= 100);
    BitchatPacket fp;
    assert(bitchat_packet_decode(wire, wire_len, &fp));
    assert(fp.type == BITCHAT_TYPE_FRAGMENT);
    fc->frag_count++;
    if(bitchat_frag_feed(
           fc->tbl,
           &fp,
           fc->now_ms,
           fc->reassembled,
           sizeof(fc->reassembled),
           &fc->reassembled_len)) {
        fc->completed = true;
    }
    return true;
}

static void test_dedup_frag_clock(void) {
    uint8_t seed[32] = {7}, noise[32] = {9};
    BitchatIdentity id;
    bitchat_identity_init(&id, seed, noise, "node1");

    /* Dedup */
    BitchatDedup dd;
    bitchat_dedup_init(&dd);
    BitchatPacket p1, p2;
    assert(bitchat_build_message(&id, 1766473600000ULL, "msg one", &p1));
    assert(bitchat_build_message(&id, 1766473600001ULL, "msg two", &p2));
    assert(bitchat_dedup_check_and_add(&dd, &p1) == true);
    assert(bitchat_dedup_check_and_add(&dd, &p1) == false);
    assert(bitchat_dedup_check_and_add(&dd, &p2) == true);

    /* Fragmentation & reassembly */
    char long_text[260];
    memset(long_text, 'A', 259);
    long_text[259] = '\0';
    BitchatPacket big_pkt;
    assert(bitchat_build_message(&id, 1766473605000ULL, long_text, &big_pkt));

    uint8_t big_wire[BITCHAT_MAX_PACKET_WIRE];
    size_t big_len = bitchat_packet_encode(&big_pkt, false, big_wire, sizeof(big_wire));
    assert(big_len > 300);

    BitchatFragTable ft;
    bitchat_frag_init(&ft);
    FragTestCtx fc = {.tbl = &ft, .now_ms = 1766473605000ULL};
    uint8_t fid[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    assert(bitchat_frag_split(
        id.peer_id,
        BITCHAT_TYPE_MESSAGE,
        1766473605000ULL,
        fid,
        big_wire,
        big_len,
        100,
        on_frag_emit,
        &fc));
    assert(fc.frag_count >= 5);
    assert(fc.completed);
    assert(fc.reassembled_len == big_len);
    assert(memcmp(fc.reassembled, big_wire, big_len) == 0);

    BitchatPacket re_dec;
    assert(bitchat_packet_decode(fc.reassembled, fc.reassembled_len, &re_dec));
    assert(bitchat_packet_verify(&re_dec, id.ed_pub));

    /* Clock sync */
    int64_t offset = 0;
    uint32_t unset_rtc = 1000; /* 1970 */
    assert(bitchat_clock_observe_peer_ts(unset_rtc, 1766473600000ULL, &offset));
    assert(bitchat_clock_now_ms(unset_rtc, offset) == 1766473600000ULL);
    assert(!bitchat_clock_observe_peer_ts(unset_rtc, 1766473605000ULL, &offset));

    printf("[PASS] test_dedup_frag_clock\n");
}

/* =========================================================================
 * 4. External Keyboard Handler (I2C CardKB + GPIO UART)
 * ========================================================================= */
static void test_external_keyboard(void) {
    BitchatKbdState kb;
    bitchat_kbd_init(&kb);
    char out[BITCHAT_KBD_MAX_LEN + 1];

    /* CardKB: ASCII typing, Backspace, Enter submit */
    assert(bitchat_kbd_feed_cardkb(&kb, 'H', out, sizeof(out)) == BitchatKbdEventChanged);
    assert(bitchat_kbd_feed_cardkb(&kb, 'i', out, sizeof(out)) == BitchatKbdEventChanged);
    assert(bitchat_kbd_feed_cardkb(&kb, '!', out, sizeof(out)) == BitchatKbdEventChanged);
    assert(bitchat_kbd_feed_cardkb(&kb, 0x08, out, sizeof(out)) == BitchatKbdEventChanged);
    assert(strcmp(kb.buf, "Hi") == 0);
    assert(bitchat_kbd_feed_cardkb(&kb, 0x0D, out, sizeof(out)) == BitchatKbdEventSubmit);
    assert(strcmp(out, "Hi") == 0);
    assert(kb.len == 0);

    /* CardKB: Escape clear + arrow keys */
    assert(bitchat_kbd_feed_cardkb(&kb, 'X', out, sizeof(out)) == BitchatKbdEventChanged);
    assert(bitchat_kbd_feed_cardkb(&kb, 0x1B, out, sizeof(out)) == BitchatKbdEventCleared);
    assert(kb.len == 0);
    assert(
        bitchat_kbd_feed_cardkb(&kb, BITCHAT_CARDKB_KEY_UP, out, sizeof(out)) ==
        BitchatKbdEventScrollUp);
    assert(
        bitchat_kbd_feed_cardkb(&kb, BITCHAT_CARDKB_KEY_DOWN, out, sizeof(out)) ==
        BitchatKbdEventScrollDown);
    assert(bitchat_kbd_feed_cardkb(&kb, 0x00, out, sizeof(out)) == BitchatKbdEventNone);

    /* UART: ASCII typing, 0x7F Backspace, ANSI arrow keys, ESC timeout clear, max-len clamp */
    assert(bitchat_kbd_feed_uart(&kb, 'O', out, sizeof(out)) == BitchatKbdEventChanged);
    assert(bitchat_kbd_feed_uart(&kb, 'K', out, sizeof(out)) == BitchatKbdEventChanged);
    assert(bitchat_kbd_feed_uart(&kb, 0x7F, out, sizeof(out)) == BitchatKbdEventChanged);
    assert(strcmp(kb.buf, "O") == 0);
    assert(bitchat_kbd_feed_uart(&kb, 0x1B, out, sizeof(out)) == BitchatKbdEventNone);
    assert(bitchat_kbd_feed_uart(&kb, '[', out, sizeof(out)) == BitchatKbdEventNone);
    assert(bitchat_kbd_feed_uart(&kb, 'A', out, sizeof(out)) == BitchatKbdEventScrollUp);
    assert(strcmp(kb.buf, "O") == 0);
    assert(bitchat_kbd_feed_uart(&kb, 0x1B, out, sizeof(out)) == BitchatKbdEventNone);
    assert(bitchat_kbd_uart_esc_timeout(&kb) == BitchatKbdEventCleared);
    assert(kb.len == 0);

    /* Max-length clamp */
    for(int i = 0; i < BITCHAT_KBD_MAX_LEN + 20; i++) {
        BitchatKbdEvent ev = bitchat_kbd_feed_uart(&kb, 'a', out, sizeof(out));
        if(i < BITCHAT_KBD_MAX_LEN) {
            assert(ev == BitchatKbdEventChanged);
        } else {
            assert(ev == BitchatKbdEventNone);
        }
    }
    assert(kb.len == BITCHAT_KBD_MAX_LEN);
    assert(bitchat_kbd_feed_uart(&kb, '\n', out, sizeof(out)) == BitchatKbdEventSubmit);
    assert(strlen(out) == BITCHAT_KBD_MAX_LEN);
    assert(kb.len == 0);

    printf("[PASS] test_external_keyboard\n");
}

/* =========================================================================
 * 5. BLE Advertising Budget (STM32WB 31-byte ADV_IND) & 128-bit UUID Order
 * ========================================================================= */
static void test_ble_adv_budget_and_uuids(void) {
    /* STM32WB aci_gap_set_discoverable() builds ADV_IND as:
     *   Flags (3 B) + TX Power Level (3 B) + 128-bit Service UUID (18 B) + Local Name (2 + len). */
    const size_t flags_len = 3;
    const size_t tx_power_len = 3;
    const size_t svc_uuid128_len = 1 + 1 + 16; /* len + AD_TYPE(0x07) + 16-byte UUID */
    const size_t name_chars = strlen(BITCHAT_BLE_ADV_LOCAL_NAME);
    assert(name_chars >= 1);
    const size_t name_ad_len = 1 + 1 + name_chars; /* len + AD_TYPE(0x09) + chars */
    const size_t adv_total = flags_len + tx_power_len + svc_uuid128_len + name_ad_len;
    assert(adv_total <= BITCHAT_BLE_ADV_IND_MAX_LEN);

    /* Verify exact little-endian wire order of mainnet Bitchat UUIDs:
     * Service:        F47B5E2D-4A9E-4C5A-9B3F-8E1D2C3A4B5C
     * Characteristic: A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D */
    const uint8_t svc[16] = BITCHAT_SVC_UUID_LE;
    const uint8_t expected_svc[16] = {
        0x5C,
        0x4B,
        0x3A,
        0x2C,
        0x1D,
        0x8E,
        0x3F,
        0x9B,
        0x5A,
        0x4C,
        0x9E,
        0x4A,
        0x2D,
        0x5E,
        0x7B,
        0xF4,
    };
    assert(memcmp(svc, expected_svc, 16) == 0);

    const uint8_t chr[16] = BITCHAT_CHAR_UUID_LE;
    const uint8_t expected_chr[16] = {
        0x5D,
        0x4C,
        0x3B,
        0x2A,
        0x1F,
        0x0E,
        0x9D,
        0x8C,
        0x5B,
        0x4A,
        0xF6,
        0xE5,
        0xD4,
        0xC3,
        0xB2,
        0xA1,
    };
    assert(memcmp(chr, expected_chr, 16) == 0);

    printf("[PASS] test_ble_adv_budget_and_uuids (ADV_IND=%zu/31 B)\n", adv_total);
}

/* =========================================================================
 * 6. Inbound GATT Stream Assembler (STM32WB split writes, MTU=23/185, PKCS#7)
 * ========================================================================= */
typedef struct {
    size_t count;
    size_t lens[8];
    uint8_t frames[8][BITCHAT_MAX_PACKET_WIRE];
} StreamCapture;

static void capture_frame(const uint8_t* frame, size_t len, void* ctx) {
    StreamCapture* cap = (StreamCapture*)ctx;
    assert(cap->count < 8);
    assert(len <= BITCHAT_MAX_PACKET_WIRE);
    memcpy(cap->frames[cap->count], frame, len);
    cap->lens[cap->count] = len;
    cap->count++;
}

static void test_stream_assembler(void) {
    uint8_t ed_seed[32], noise_priv[32];
    for(int i = 0; i < 32; i++) {
        ed_seed[i] = (uint8_t)(0x31 + i);
        noise_priv[i] = (uint8_t)(0x71 + i);
    }
    BitchatIdentity id;
    bitchat_identity_init(&id, ed_seed, noise_priv, "iphone");

    BitchatPacket ann_pkt, msg_pkt;
    assert(bitchat_build_announce(&id, 1766500000100ULL, &ann_pkt));
    assert(bitchat_build_message(&id, 1766500000200ULL, "Hello from iPhone!", &msg_pkt));

    /* Case A: iOS 256-byte PKCS#7 padded ANNOUNCE + MESSAGE split as STM32WB 243 + 13 B HCI events */
    uint8_t ann_padded[512], msg_padded[512];
    size_t ann_pad_len = bitchat_packet_encode(&ann_pkt, true, ann_padded, sizeof(ann_padded));
    size_t msg_pad_len = bitchat_packet_encode(&msg_pkt, true, msg_padded, sizeof(msg_padded));
    assert(ann_pad_len == 256);
    assert(msg_pad_len == 256);

    BitchatStreamAssembler st;
    StreamCapture cap;
    bitchat_stream_init(&st);
    memset(&cap, 0, sizeof(cap));

    assert(bitchat_stream_feed(&st, ann_padded, 243, 1000, capture_frame, &cap) == 1);
    assert(bitchat_stream_feed(&st, ann_padded + 243, 13, 1005, capture_frame, &cap) == 0);
    assert(st.len == 0 && st.pad_rem == 0);

    assert(bitchat_stream_feed(&st, msg_padded, 243, 1010, capture_frame, &cap) == 1);
    assert(bitchat_stream_feed(&st, msg_padded + 243, 13, 1015, capture_frame, &cap) == 0);
    assert(st.len == 0 && st.pad_rem == 0);
    assert(cap.count == 2);

    BitchatPacket dec_ann, dec_msg;
    assert(bitchat_packet_decode(cap.frames[0], cap.lens[0], &dec_ann));
    assert(dec_ann.type == BITCHAT_TYPE_ANNOUNCE);
    BitchatAnnounce ann;
    assert(bitchat_announce_decode(dec_ann.payload, dec_ann.payload_len, &ann));
    assert(strcmp(ann.nickname, "iphone") == 0);
    assert(bitchat_packet_verify(&dec_ann, ann.sign_pub));

    assert(bitchat_packet_decode(cap.frames[1], cap.lens[1], &dec_msg));
    assert(dec_msg.type == BITCHAT_TYPE_MESSAGE);
    assert(dec_msg.payload_len == strlen("Hello from iPhone!"));
    assert(memcmp(dec_msg.payload, "Hello from iPhone!", dec_msg.payload_len) == 0);
    assert(bitchat_packet_verify(&dec_msg, ann.sign_pub));

    /* Case B: Unpadded OpenUV MESSAGE split into 20-byte MTU=23 chunks + back-to-back ANNOUNCE */
    uint8_t msg_raw[512], ann_raw[512], combined[1024];
    size_t msg_raw_len = bitchat_packet_encode(&msg_pkt, false, msg_raw, sizeof(msg_raw));
    size_t ann_raw_len = bitchat_packet_encode(&ann_pkt, false, ann_raw, sizeof(ann_raw));
    assert(msg_raw_len > 20 && msg_raw_len < 200);
    memcpy(combined, msg_raw, msg_raw_len);
    memcpy(combined + msg_raw_len, ann_raw, ann_raw_len);
    size_t total_raw = msg_raw_len + ann_raw_len;

    bitchat_stream_init(&st);
    memset(&cap, 0, sizeof(cap));
    for(size_t off = 0; off < total_raw; off += 20) {
        size_t clen = (total_raw - off > 20) ? 20 : (total_raw - off);
        bitchat_stream_feed(&st, combined + off, clen, 2000 + off, capture_frame, &cap);
    }
    assert(cap.count == 2);
    assert(cap.lens[0] == msg_raw_len);
    assert(cap.lens[1] == ann_raw_len);
    assert(st.len == 0);

    /* Case C: 1-byte PKCS#7 pad edge case (255-byte frame + 1 byte of 0x01) followed by next packet */
    char long_msg[170];
    memset(long_msg, 'A', 169);
    long_msg[169] = '\0';
    BitchatPacket edge_pkt;
    assert(bitchat_build_message(&id, 1766500000300ULL, long_msg, &edge_pkt));
    uint8_t edge_wire[512];
    size_t edge_unpadded = bitchat_packet_encode(&edge_pkt, false, edge_wire, sizeof(edge_wire));
    assert(edge_unpadded == 14 + 8 + 169 + 64); /* 255 bytes! */
    size_t edge_padded = bitchat_packet_encode(&edge_pkt, true, edge_wire, sizeof(edge_wire));
    assert(edge_padded == 256 && edge_wire[255] == 0x01);

    bitchat_stream_init(&st);
    memset(&cap, 0, sizeof(cap));
    bitchat_stream_feed(&st, edge_wire, 182, 3000, capture_frame, &cap);
    bitchat_stream_feed(&st, edge_wire + 182, 74, 3005, capture_frame, &cap);
    bitchat_stream_feed(&st, msg_raw, msg_raw_len, 3010, capture_frame, &cap);
    assert(cap.count == 2);
    assert(cap.lens[0] == 255);
    assert(cap.lens[1] == msg_raw_len);
    assert(st.len == 0);

    /* Case D: Stale partial buffer expires after BITCHAT_STREAM_TIMEOUT_MS */
    bitchat_stream_init(&st);
    memset(&cap, 0, sizeof(cap));
    bitchat_stream_feed(&st, msg_raw, 15, 4000, capture_frame, &cap);
    assert(st.len == 15);
    assert(bitchat_stream_feed(&st, msg_raw, msg_raw_len, 9000, capture_frame, &cap) == 1);
    assert(cap.count == 1 && cap.lens[0] == msg_raw_len);

    printf("[PASS] test_stream_assembler (STM32WB 243+13, MTU=23 20B, 255+1B pad, timeout)\n");
}

/* =========================================================================
 * 7. UTF-8 Swedish/Nordic Handling (Packets, Decode/Decompose, Truncate, Kbd)
 * ========================================================================= */
static void test_utf8_swedish_and_keyboard(void) {
    /* 1. UTF-8 decode & decompose for Swedish åäöÅÄÖ and Nordic/Latin-1 */
    const char* swe = "\xC3\xA5\xC3\xA4\xC3\xB6\xC3\x85\xC3\x84\xC3\x96"; /* åäöÅÄÖ */
    const uint32_t expected_cp[6] = {0x00E5, 0x00E4, 0x00F6, 0x00C5, 0x00C4, 0x00D6};
    const char expected_base[6] = {'a', 'a', 'o', 'A', 'A', 'O'};
    const BitchatDiacritic expected_diac[6] = {
        BitchatDiacriticRing,
        BitchatDiacriticUmlaut,
        BitchatDiacriticUmlaut,
        BitchatDiacriticRing,
        BitchatDiacriticUmlaut,
        BitchatDiacriticUmlaut,
    };
    const bool expected_upper[6] = {false, false, false, true, true, true};

    size_t pos = 0;
    for(size_t i = 0; i < 6; i++) {
        uint32_t cp = 0;
        size_t n = bitchat_utf8_decode(swe + pos, &cp);
        assert(n == 2);
        assert(cp == expected_cp[i]);
        BitchatGlyphDecomp d;
        assert(bitchat_utf8_decompose(cp, &d));
        assert(d.base == expected_base[i]);
        assert(d.diacritic == expected_diac[i]);
        assert(d.is_upper == expected_upper[i]);
        pos += n;
    }
    assert(swe[pos] == '\0');

    /* Invalid/overlong UTF-8 sequences must safely yield U+FFFD and advance 1 byte */
    {
        uint32_t cp = 0;
        const char bad_overlong[] = "\xC0\xAF";
        assert(bitchat_utf8_decode(bad_overlong, &cp) == 1 && cp == 0xFFFDu);
        const char bad_trunc[] = "\xC3";
        assert(bitchat_utf8_decode(bad_trunc, &cp) == 1 && cp == 0xFFFDu);
        const char bad_cont[] = "\x80";
        assert(bitchat_utf8_decode(bad_cont, &cp) == 1 && cp == 0xFFFDu);
    }

    /* 2. UTF-8 byte truncation never splits a 2-byte codepoint */
    {
        char out[16];
        /* "Hej åäö" = 4 ASCII + 6 UTF-8 bytes = 10 bytes. Truncating at 5 bytes must stop at 4 ("Hej ")! */
        const char* s = "Hej \xC3\xA5\xC3\xA4\xC3\xB6";
        size_t w = bitchat_utf8_truncate_bytes(s, 5, out, sizeof(out));
        assert(w == 4 && strcmp(out, "Hej ") == 0);
        w = bitchat_utf8_truncate_bytes(s, 6, out, sizeof(out));
        assert(w == 6 && strcmp(out, "Hej \xC3\xA5") == 0);
        w = bitchat_utf8_truncate_bytes(s, 7, out, sizeof(out));
        assert(w == 6 && strcmp(out, "Hej \xC3\xA5") == 0);
    }

    /* 3. Sanitize preserves valid UTF-8 and replaces control chars */
    {
        char msg[] = "Hall\xC3\xA5\n\x07v\xC3\xA4rlden!";
        bitchat_utf8_sanitize_inplace(msg);
        assert(strcmp(msg, "Hall\xC3\xA5  v\xC3\xA4rlden!") == 0);
    }

    /* 4. End-to-end Bitchat MESSAGE & ANNOUNCE packet encode/decode/sign/verify with UTF-8 åäöÅÄÖ */
    {
        uint8_t seed[32], noise_priv[32];
        for(int i = 0; i < 32; i++) {
            seed[i] = (uint8_t)(0x31 + i);
            noise_priv[i] = (uint8_t)(0x71 + i);
        }
        BitchatIdentity id;
        bitchat_identity_init(&id, seed, noise_priv, "Bj\xC3\xB6rn"); /* Björn */
        assert(strcmp(id.nickname, "Bj\xC3\xB6rn") == 0);

        BitchatPacket ann_pkt;
        assert(bitchat_build_announce(&id, 1766500100000ULL, &ann_pkt));
        uint8_t wire[512];
        size_t wlen = bitchat_packet_encode(&ann_pkt, true, wire, sizeof(wire));
        assert(wlen == 256);
        BitchatPacket ann_dec;
        assert(bitchat_packet_decode(wire, wlen, &ann_dec));
        assert(bitchat_packet_verify(&ann_dec, id.ed_pub));
        BitchatAnnounce ann;
        assert(bitchat_announce_decode(ann_dec.payload, ann_dec.payload_len, &ann));
        assert(strcmp(ann.nickname, "Bj\xC3\xB6rn") == 0);

        const char* utf8_msg = "Hej \xC3\xA5\xC3\xA4\xC3\xB6 \xC3\x85\xC3\x84\xC3\x96!";
        BitchatPacket msg_pkt;
        assert(bitchat_build_message(&id, 1766500100500ULL, utf8_msg, &msg_pkt));
        wlen = bitchat_packet_encode(&msg_pkt, true, wire, sizeof(wire));
        assert(wlen == 256);
        BitchatPacket msg_dec;
        assert(bitchat_packet_decode(wire, wlen, &msg_dec));
        assert(bitchat_packet_verify(&msg_dec, id.ed_pub));
        assert(msg_dec.payload_len == strlen(utf8_msg));
        assert(memcmp(msg_dec.payload, utf8_msg, msg_dec.payload_len) == 0);
    }

    /* 5. External UART keyboard UTF-8 input & whole-codepoint UTF-8 backspace */
    {
        BitchatKbdState kbd;
        bitchat_kbd_init(&kbd);
        char submitted[BITCHAT_KBD_MAX_LEN + 1];

        /* Type "åäö" over UART (6 bytes) */
        const uint8_t seq[] = {0xC3, 0xA5, 0xC3, 0xA4, 0xC3, 0xB6};
        assert(
            bitchat_kbd_feed_uart(&kbd, seq[0], submitted, sizeof(submitted)) ==
            BitchatKbdEventNone);
        assert(
            bitchat_kbd_feed_uart(&kbd, seq[1], submitted, sizeof(submitted)) ==
            BitchatKbdEventChanged);
        assert(kbd.len == 2);
        assert(
            bitchat_kbd_feed_uart(&kbd, seq[2], submitted, sizeof(submitted)) ==
            BitchatKbdEventNone);
        assert(
            bitchat_kbd_feed_uart(&kbd, seq[3], submitted, sizeof(submitted)) ==
            BitchatKbdEventChanged);
        assert(kbd.len == 4);
        assert(
            bitchat_kbd_feed_uart(&kbd, seq[4], submitted, sizeof(submitted)) ==
            BitchatKbdEventNone);
        assert(
            bitchat_kbd_feed_uart(&kbd, seq[5], submitted, sizeof(submitted)) ==
            BitchatKbdEventChanged);
        assert(kbd.len == 6);
        assert(strcmp(kbd.buf, "\xC3\xA5\xC3\xA4\xC3\xB6") == 0);

        /* Single backspace deletes full 2-byte 'ö', leaving "åä" (4 bytes) */
        assert(
            bitchat_kbd_feed_uart(&kbd, 0x7F, submitted, sizeof(submitted)) ==
            BitchatKbdEventChanged);
        assert(kbd.len == 4);
        assert(strcmp(kbd.buf, "\xC3\xA5\xC3\xA4") == 0);

        /* Append 'Ö' (0xC3 0x96) and submit */
        assert(
            bitchat_kbd_feed_uart(&kbd, 0xC3, submitted, sizeof(submitted)) ==
            BitchatKbdEventNone);
        assert(
            bitchat_kbd_feed_uart(&kbd, 0x96, submitted, sizeof(submitted)) ==
            BitchatKbdEventChanged);
        assert(
            bitchat_kbd_feed_uart(&kbd, '\r', submitted, sizeof(submitted)) ==
            BitchatKbdEventSubmit);
        assert(strcmp(submitted, "\xC3\xA5\xC3\xA4\xC3\x96") == 0);
        assert(kbd.len == 0);
    }

    printf(
        "[PASS] test_utf8_swedish_and_keyboard (UTF-8 decode/decompose/truncate/packets/UART kbd)\n");
}

static void test_config_and_presets(void) {
    /* 1. Backwards-compatible v0.5 config (no alerts= line) defaults to AlertAll */
    {
        const char* v05_cfg =
            "nick=flipper\n"
            "ed_seed=0102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f20\n"
            "noise_priv=2122232425262728292a2b2c2d2e2f303132333435363738393a3b3c3d3e3f40\n"
            "clock_offset=-3600000\n";
        BitchatConfig cfg;
        bitchat_config_parse(v05_cfg, &cfg);
        assert(strcmp(cfg.nickname, "flipper") == 0);
        assert(cfg.has_ed_seed && cfg.ed_seed[0] == 0x01 && cfg.ed_seed[31] == 0x20);
        assert(cfg.has_noise_priv && cfg.noise_priv[0] == 0x21 && cfg.noise_priv[31] == 0x40);
        assert(cfg.has_clock_offset && cfg.clock_offset_ms == -3600000LL);
        assert(cfg.alert_mode == BitchatAlertAll);
        assert(cfg.cfg_presets.count == 0);
    }

    /* 2. Round-trip config format + parse with alerts=vibe_led and preset= lines */
    {
        uint8_t ed[32], np[32];
        for(int i = 0; i < 32; i++) {
            ed[i] = (uint8_t)(0x10 + i);
            np[i] = (uint8_t)(0x50 + i);
        }
        BitchatIdentity id;
        bitchat_identity_init(&id, ed, np, "nordic");
        char buf[512];
        size_t n = bitchat_config_format(&id, 12345LL, BitchatAlertVibeLed, buf, sizeof(buf));
        assert(n > 0 && n < sizeof(buf));
        strcat(buf, "preset=Custom 1\npreset=Custom 2\n");

        BitchatConfig cfg;
        bitchat_config_parse(buf, &cfg);
        assert(strcmp(cfg.nickname, "nordic") == 0);
        assert(cfg.has_ed_seed && memcmp(cfg.ed_seed, ed, 32) == 0);
        assert(cfg.has_noise_priv && memcmp(cfg.noise_priv, np, 32) == 0);
        assert(cfg.clock_offset_ms == 12345LL);
        assert(cfg.alert_mode == BitchatAlertVibeLed);
        assert(cfg.cfg_presets.count == 2);
        assert(strcmp(cfg.cfg_presets.items[0], "Custom 1") == 0);
        assert(strcmp(cfg.cfg_presets.items[1], "Custom 2") == 0);
    }

    /* 3. Custom presets.txt parsing: comments, blanks, CRLF, UTF-8 truncation, max 16 */
    {
        const char* txt =
            "# Comment line\r\n"
            "   \r\n"
            "  QRV on #mesh  \r\n"
            "# Another comment\n"
            "Hej \xC3\xA5\xC3\xA4\xC3\xB6!\n"
            "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\xC3\xA5\n";
        BitchatPresets p;
        assert(bitchat_presets_parse_buffer(&p, txt, strlen(txt)));
        assert(p.count == 3);
        assert(strcmp(p.items[0], "QRV on #mesh") == 0);
        assert(strcmp(p.items[1], "Hej \xC3\xA5\xC3\xA4\xC3\xB6!") == 0);
        assert(strlen(p.items[2]) == 63);
    }

    /* 4. Empty / comments-only presets.txt falls back cleanly */
    {
        const char* empty_txt = "# only comments\n   \r\n";
        BitchatPresets p;
        assert(!bitchat_presets_parse_buffer(&p, empty_txt, strlen(empty_txt)));
        bitchat_presets_init_defaults(&p);
        assert(p.count == 5);
        assert(strcmp(p.items[0], "Hello from Flipper!") == 0);
    }

    printf("[PASS] test_config_and_presets (v0.5 compat, alerts persistence, presets.txt)\n");
}

static void test_compressed_packets(void) {
    const char* expected =
        "Hello from Bitchat mobile app! This is a long compressed message with repeated text to "
        "trigger dynamic Huffman DEFLATE compression: Hello from Bitchat! Hello from Bitchat! "
        "Swedish: \xC3\xA5\xC3\xA4\xC3\xB6\xC3\x85\xC3\x84\xC3\x96.";
    const size_t orig_len = 194U;
    assert(strlen(expected) == orig_len);

    static const uint8_t raw_deflate[] = {
        0x6d, 0x8e, 0xbb, 0x0d, 0xc2, 0x40, 0x10, 0x05, 0x5b, 0x79, 0x6e, 0x80, 0x02, 0x9c, 0x81,
        0x30, 0x72, 0x40, 0x06, 0x0d, 0x2c, 0xf6, 0xfa, 0x6e, 0xa5, 0xfb, 0xe9, 0x6e, 0x91, 0x21,
        0x87, 0x16, 0xa8, 0x00, 0x5a, 0xa0, 0x81, 0x6b, 0x0c, 0x47, 0x24, 0x20, 0x8d, 0xf4, 0xa4,
        0x09, 0x9e, 0xa6, 0x67, 0xe7, 0x22, 0xa6, 0x1c, 0x3d, 0x36, 0xa2, 0x83, 0x25, 0x85, 0x8f,
        0x27, 0x71, 0x0c, 0x4a, 0xa9, 0xc1, 0xd1, 0x4a, 0xc1, 0x02, 0xc1, 0xc5, 0x60, 0x30, 0x44,
        0x9f, 0x32, 0x97, 0xc2, 0x23, 0xfc, 0x32, 0x64, 0x18, 0xb3, 0xa8, 0x45, 0xe6, 0xc4, 0xa4,
        0x8b, 0x55, 0xbe, 0x28, 0x34, 0x42, 0xb3, 0x18, 0xc3, 0x19, 0xe3, 0x35, 0x90, 0x97, 0x01,
        0xfd, 0x79, 0x9a, 0x3c, 0x05, 0x6c, 0xbb, 0xdd, 0x7e, 0x7d, 0xec, 0xbe, 0x47, 0x12, 0x43,
        0x8b, 0xfe, 0xa7, 0xa1, 0xf9, 0xeb, 0x0e, 0x33, 0x8f, 0x52, 0x6c, 0x8b, 0xfa, 0xaa, 0xcf,
        0xfa, 0xae, 0xf7, 0x7a, 0xab, 0x8f, 0xd5, 0x07};
    static const uint8_t zlib_wrapped[] = {
        0x78, 0x9c, 0x6d, 0x8e, 0xbb, 0x0d, 0xc2, 0x40, 0x10, 0x05, 0x5b, 0x79, 0x6e, 0x80, 0x02,
        0x9c, 0x81, 0x30, 0x72, 0x40, 0x06, 0x0d, 0x2c, 0xf6, 0xfa, 0x6e, 0xa5, 0xfb, 0xe9, 0x6e,
        0x91, 0x21, 0x87, 0x16, 0xa8, 0x00, 0x5a, 0xa0, 0x81, 0x6b, 0x0c, 0x47, 0x24, 0x20, 0x8d,
        0xf4, 0xa4, 0x09, 0x9e, 0xa6, 0x67, 0xe7, 0x22, 0xa6, 0x1c, 0x3d, 0x36, 0xa2, 0x83, 0x25,
        0x85, 0x8f, 0x27, 0x71, 0x0c, 0x4a, 0xa9, 0xc1, 0xd1, 0x4a, 0xc1, 0x02, 0xc1, 0xc5, 0x60,
        0x30, 0x44, 0x9f, 0x32, 0x97, 0xc2, 0x23, 0xfc, 0x32, 0x64, 0x18, 0xb3, 0xa8, 0x45, 0xe6,
        0xc4, 0xa4, 0x8b, 0x55, 0xbe, 0x28, 0x34, 0x42, 0xb3, 0x18, 0xc3, 0x19, 0xe3, 0x35, 0x90,
        0x97, 0x01, 0xfd, 0x79, 0x9a, 0x3c, 0x05, 0x6c, 0xbb, 0xdd, 0x7e, 0x7d, 0xec, 0xbe, 0x47,
        0x12, 0x43, 0x8b, 0xfe, 0xa7, 0xa1, 0xf9, 0xeb, 0x0e, 0x33, 0x8f, 0x52, 0x6c, 0x8b, 0xfa,
        0xaa, 0xcf, 0xfa, 0xae, 0xf7, 0x7a, 0xab, 0x8f, 0xd5, 0x07, 0xb0, 0xbd, 0x48, 0xed};

    /* 1. Build a real v1 BitchatPacket with isCompressed flag (0x04): 2-byte BE orig_len + raw DEFLATE */
    uint8_t wire[512];
    size_t pos = 0;
    uint16_t wire_payload_len = (uint16_t)(2 + sizeof(raw_deflate));
    wire[pos++] = BITCHAT_PROTO_VERSION_1;
    wire[pos++] = BITCHAT_TYPE_MESSAGE;
    wire[pos++] = 7;
    for(int i = 0; i < 8; i++)
        wire[pos++] = (uint8_t)(i + 1);
    wire[pos++] = BITCHAT_FLAG_IS_COMPRESSED;
    wire[pos++] = (uint8_t)(wire_payload_len >> 8);
    wire[pos++] = (uint8_t)(wire_payload_len & 0xFF);
    for(int i = 0; i < 8; i++)
        wire[pos++] = (uint8_t)(0xA0 + i);
    wire[pos++] = (uint8_t)(orig_len >> 8);
    wire[pos++] = (uint8_t)(orig_len & 0xFF);
    memcpy(wire + pos, raw_deflate, sizeof(raw_deflate));
    pos += sizeof(raw_deflate);

    BitchatPacket dec;
    assert(bitchat_packet_decode(wire, pos, &dec));
    assert(dec.is_compressed);
    assert(dec.payload_len == orig_len);
    assert(memcmp(dec.payload, expected, orig_len) == 0);

    /* 2. Zlib-wrapped fallback also decompresses cleanly */
    uint8_t out_z[256];
    assert(bc_inflate_exact(zlib_wrapped, sizeof(zlib_wrapped), out_z, orig_len));
    assert(memcmp(out_z, expected, orig_len) == 0);

    /* 3. Wrong declared original length must be rejected */
    wire[22] = (uint8_t)((orig_len + 1) >> 8);
    wire[23] = (uint8_t)((orig_len + 1) & 0xFF);
    assert(!bitchat_packet_decode(wire, pos, &dec));

    /* 4. Oversized / zip-bomb declared original length (> BITCHAT_MAX_PAYLOAD) must be rejected */
    wire[22] = 0x10;
    wire[23] = 0x00;
    assert(!bitchat_packet_decode(wire, pos, &dec));

    /* 5. Corrupted deflate bytes must be rejected */
    wire[22] = (uint8_t)(orig_len >> 8);
    wire[23] = (uint8_t)(orig_len & 0xFF);
    wire[26] ^= 0xFF;
    assert(!bitchat_packet_decode(wire, pos, &dec));

    printf(
        "[PASS] test_compressed_packets (raw DEFLATE, zlib fallback, malformed/oversized rejection)\n");
}

static void test_chacha20_poly1305_rfc8439(void) {
    /* RFC 8439 Section 2.8.2 AEAD test vector */
    static const uint8_t key[32] = {
        0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a,
        0x8b, 0x8c, 0x8d, 0x8e, 0x8f, 0x90, 0x91, 0x92, 0x93, 0x94, 0x95,
        0x96, 0x97, 0x98, 0x99, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f,
    };
    static const uint8_t nonce[12] = {
        0x07,
        0x00,
        0x00,
        0x00,
        0x40,
        0x41,
        0x42,
        0x43,
        0x44,
        0x45,
        0x46,
        0x47,
    };
    static const uint8_t aad[12] = {
        0x50,
        0x51,
        0x52,
        0x53,
        0xc0,
        0xc1,
        0xc2,
        0xc3,
        0xc4,
        0xc5,
        0xc6,
        0xc7,
    };
    const char* pt_str =
        "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
    size_t pt_len = strlen(pt_str);

    static const uint8_t exp_ct[114] = {
        0xd3, 0x1a, 0x8d, 0x34, 0x64, 0x8e, 0x60, 0xdb, 0x7b, 0x86, 0xaf, 0xbc, 0x53, 0xef, 0x7e,
        0xc2, 0xa4, 0xad, 0xed, 0x51, 0x29, 0x6e, 0x08, 0xfe, 0xa9, 0xe2, 0xb5, 0xa7, 0x36, 0xee,
        0x62, 0xd6, 0x3d, 0xbe, 0xa4, 0x5e, 0x8c, 0xa9, 0x67, 0x12, 0x82, 0xfa, 0xfb, 0x69, 0xda,
        0x92, 0x72, 0x8b, 0x1a, 0x71, 0xde, 0x0a, 0x9e, 0x06, 0x0b, 0x29, 0x05, 0xd6, 0xa5, 0xb6,
        0x7e, 0xcd, 0x3b, 0x36, 0x92, 0xdd, 0xbd, 0x7f, 0x2d, 0x77, 0x8b, 0x8c, 0x98, 0x03, 0xae,
        0xe3, 0x28, 0x09, 0x1b, 0x58, 0xfa, 0xb3, 0x24, 0xe4, 0xfa, 0xd6, 0x75, 0x94, 0x55, 0x85,
        0x80, 0x8b, 0x48, 0x31, 0xd7, 0xbc, 0x3f, 0xf4, 0xde, 0xf0, 0x8e, 0x4b, 0x7a, 0x9d, 0xe5,
        0x76, 0xd2, 0x65, 0x86, 0xce, 0xc6, 0x4b, 0x61, 0x16,
    };
    static const uint8_t exp_tag[16] = {
        0x1a,
        0xe1,
        0x0b,
        0x59,
        0x4f,
        0x09,
        0xe2,
        0x6a,
        0x7e,
        0x90,
        0x2e,
        0xcb,
        0xd0,
        0x60,
        0x06,
        0x91,
    };

    uint8_t ct[128], tag[16], dec[128];
    bc_chacha20_poly1305_encrypt(
        key, nonce, aad, sizeof(aad), (const uint8_t*)pt_str, pt_len, ct, tag);
    assert(pt_len == sizeof(exp_ct));
    assert(memcmp(ct, exp_ct, sizeof(exp_ct)) == 0);
    assert(memcmp(tag, exp_tag, sizeof(exp_tag)) == 0);

    assert(bc_chacha20_poly1305_decrypt(key, nonce, aad, sizeof(aad), ct, pt_len, tag, dec));
    assert(memcmp(dec, pt_str, pt_len) == 0);

    ct[10] ^= 0x01;
    assert(!bc_chacha20_poly1305_decrypt(key, nonce, aad, sizeof(aad), ct, pt_len, tag, dec));
    ct[10] ^= 0x01;
    tag[0] ^= 0x80;
    assert(!bc_chacha20_poly1305_decrypt(key, nonce, aad, sizeof(aad), ct, pt_len, tag, dec));

    printf(
        "[PASS] test_chacha20_poly1305_rfc8439 (RFC 8439 section 2.8.2 vector + tamper reject)\n");
}

static void test_noise_xx_and_private_dm(void) {
    uint8_t a_ed[32], a_np[32], b_ed[32], b_np[32], e_a[32], e_b[32];
    for(int i = 0; i < 32; i++) {
        a_ed[i] = (uint8_t)(0x11 + i);
        a_np[i] = (uint8_t)(0x22 + i);
        b_ed[i] = (uint8_t)(0x33 + i);
        b_np[i] = (uint8_t)(0x44 + i);
        e_a[i] = (uint8_t)(0x55 + i);
        e_b[i] = (uint8_t)(0x66 + i);
    }

    BitchatIdentity alice, bob;
    bitchat_identity_init(&alice, a_ed, a_np, "alice");
    bitchat_identity_init(&bob, b_ed, b_np, "bob");

    BcNoiseHandshake hs_a, hs_b;
    bc_noise_hs_init(&hs_a, BcNoiseRoleInitiator, alice.noise_priv, alice.noise_pub);
    bc_noise_hs_init(&hs_b, BcNoiseRoleResponder, bob.noise_priv, bob.noise_pub);

    uint8_t m1[128], m2[128], m3[128], pbuf[32];
    size_t m1_len = 0, m2_len = 0, m3_len = 0, plen = 0;

    /* Msg 1: Alice -> Bob (32 bytes) */
    assert(bc_noise_hs_write_msg(&hs_a, e_a, NULL, 0, m1, sizeof(m1), &m1_len));
    assert(m1_len == 32);
    assert(bc_noise_hs_read_msg(&hs_b, m1, m1_len, pbuf, sizeof(pbuf), &plen));
    assert(plen == 0);

    /* Msg 2: Bob -> Alice (96 bytes) */
    assert(bc_noise_hs_write_msg(&hs_b, e_b, NULL, 0, m2, sizeof(m2), &m2_len));
    assert(m2_len == 96);
    assert(bc_noise_hs_read_msg(&hs_a, m2, m2_len, pbuf, sizeof(pbuf), &plen));
    assert(plen == 0);
    assert(hs_a.has_rs && memcmp(hs_a.rs_pub, bob.noise_pub, 32) == 0);

    /* Msg 3: Alice -> Bob (64 bytes) */
    assert(bc_noise_hs_write_msg(&hs_a, NULL, NULL, 0, m3, sizeof(m3), &m3_len));
    assert(m3_len == 64);
    assert(bc_noise_hs_read_msg(&hs_b, m3, m3_len, pbuf, sizeof(pbuf), &plen));
    assert(plen == 0);
    assert(hs_b.has_rs && memcmp(hs_b.rs_pub, alice.noise_pub, 32) == 0);

    assert(bc_noise_hs_is_complete(&hs_a) && bc_noise_hs_is_complete(&hs_b));

    BcNoiseCipher a_tx, a_rx, b_tx, b_rx;
    assert(bc_noise_hs_split(&hs_a, &a_tx, &a_rx, true));
    assert(bc_noise_hs_split(&hs_b, &b_tx, &b_rx, true));

    /* Bidirectional PrivateMessagePacket DM round-trip over BITCHAT_TYPE_NOISE_ENCRYPTED */
    uint8_t pt[256], ct[300], dec_pt[256], wire[512];
    size_t ct_len = 0, dec_len = 0;

    const char* dm1 = "Secret DM with \xC3\xA5\xC3\xA4\xC3\xB6!";
    size_t pt_len = bitchat_private_msg_encode("msg-0001", dm1, pt, sizeof(pt));
    assert(pt_len > 0);
    assert(bc_noise_cipher_encrypt(&a_tx, NULL, 0, pt, pt_len, ct, sizeof(ct), &ct_len));
    assert(ct[0] == 0 && ct[1] == 0 && ct[2] == 0 && ct[3] == 0);

    BitchatPacket tx_pkt, rx_pkt;
    assert(
        bitchat_build_noise_encrypted(&alice, bob.peer_id, 1766500200000ULL, ct, ct_len, &tx_pkt));
    size_t wlen = bitchat_packet_encode(&tx_pkt, true, wire, sizeof(wire));
    assert(wlen > 0);
    assert(bitchat_packet_decode(wire, wlen, &rx_pkt));
    assert(rx_pkt.type == BITCHAT_TYPE_NOISE_ENCRYPTED);
    assert(rx_pkt.has_recipient && memcmp(rx_pkt.recipient_id, bob.peer_id, 8) == 0);

    assert(bc_noise_cipher_decrypt(
        &b_rx, NULL, 0, rx_pkt.payload, rx_pkt.payload_len, dec_pt, sizeof(dec_pt), &dec_len));
    char got_id[32], got_msg[128];
    assert(bitchat_private_msg_decode(
        dec_pt, dec_len, got_id, sizeof(got_id), got_msg, sizeof(got_msg)));
    assert(strcmp(got_id, "msg-0001") == 0);
    assert(strcmp(got_msg, dm1) == 0);

    /* Replay of same ciphertext must be rejected */
    assert(!bc_noise_cipher_decrypt(
        &b_rx, NULL, 0, rx_pkt.payload, rx_pkt.payload_len, dec_pt, sizeof(dec_pt), &dec_len));

    /* Bob -> Alice */
    const char* dm2 = "Copy that, Alice!";
    pt_len = bitchat_private_msg_encode("msg-0002", dm2, pt, sizeof(pt));
    assert(bc_noise_cipher_encrypt(&b_tx, NULL, 0, pt, pt_len, ct, sizeof(ct), &ct_len));
    assert(bc_noise_cipher_decrypt(&a_rx, NULL, 0, ct, ct_len, dec_pt, sizeof(dec_pt), &dec_len));
    assert(bitchat_private_msg_decode(
        dec_pt, dec_len, got_id, sizeof(got_id), got_msg, sizeof(got_msg)));
    assert(strcmp(got_id, "msg-0002") == 0);
    assert(strcmp(got_msg, dm2) == 0);

    /* Wrong key / tampered ciphertext must be rejected */
    ct[6] ^= 0x55;
    assert(!bc_noise_cipher_decrypt(&a_rx, NULL, 0, ct, ct_len, dec_pt, sizeof(dec_pt), &dec_len));

    printf(
        "[PASS] test_noise_xx_and_private_dm (Noise_XX_25519_ChaChaPoly_SHA256 + TLV DM + replay/tamper)\n");
}

int main(void) {
    test_ed25519_rfc8032();
    test_bitchat_packets();
    test_dedup_frag_clock();
    test_external_keyboard();
    test_ble_adv_budget_and_uuids();
    test_stream_assembler();
    test_utf8_swedish_and_keyboard();
    test_config_and_presets();
    test_compressed_packets();
    test_chacha20_poly1305_rfc8439();
    test_noise_xx_and_private_dm();
    printf("ALL HOST TESTS PASSED.\n");
    return 0;
}
