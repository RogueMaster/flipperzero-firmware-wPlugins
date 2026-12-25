#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "crypto/ed25519_compact.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Bitchat mainnet BLE UUIDs (128-bit, little-endian wire order for STM32WB/GAP) */
/* Service:        F47B5E2D-4A9E-4C5A-9B3F-8E1D2C3A4B5C */
/* Characteristic: A1B2C3D4-E5F6-4A5B-8C9D-0E1F2A3B4C5D */
#define BITCHAT_SVC_UUID_LE     {0x5C, 0x4B, 0x3A, 0x2C, 0x1D, 0x8E, 0x3F, 0x9B,      0x5A, 0x4C, 0x9E, 0x4A, 0x2D, 0x5E, 0x7B, 0xF4}

#define BITCHAT_CHAR_UUID_LE     {0x5D, 0x4C, 0x3B, 0x2A, 0x1F, 0x0E, 0x9D, 0x8C,      0x5B, 0x4A, 0xF6, 0xE5, 0xD4, 0xC3, 0xB2, 0xA1}

/* STM32WB aci_gap_set_discoverable() ADV_IND budget (max 31 bytes):
 *   Flags (3 B) + TX Power Level (3 B) + 128-bit Service UUID (18 B) = 24 B.
 *   Remaining budget for Complete Local Name AD element (len + type + name) = 7 B -> max 5 chars.
 *   Using "BC" (2 chars -> 4 B AD element) gives 28 B total (3 B safety margin) and a valid
 *   non-empty GAP Device Name for aci_gap_init(). */
#define BITCHAT_BLE_ADV_LOCAL_NAME  "BC"
#define BITCHAT_BLE_ADV_IND_MAX_LEN 31

#define BITCHAT_PROTO_VERSION_1 1
#define BITCHAT_PROTO_VERSION_2 2
#define BITCHAT_HEADER_SIZE_V1  14
#define BITCHAT_HEADER_SIZE_V2  16
#define BITCHAT_PEER_ID_SIZE    8
#define BITCHAT_SIG_SIZE        64
#define BITCHAT_TTL_DEFAULT     7

#define BITCHAT_TYPE_ANNOUNCE   0x01
#define BITCHAT_TYPE_MESSAGE    0x02
#define BITCHAT_TYPE_LEAVE      0x03
#define BITCHAT_TYPE_NOISE_HANDSHAKE 0x10
#define BITCHAT_TYPE_NOISE_ENCRYPTED 0x11
#define BITCHAT_TYPE_FRAGMENT        0x20

#define BITCHAT_NOISE_PAYLOAD_PRIVATE_MSG  0x01
#define BITCHAT_NOISE_PAYLOAD_READ_RECEIPT 0x02
#define BITCHAT_NOISE_PAYLOAD_DELIVERED    0x03

#define BITCHAT_PM_TLV_MESSAGE_ID       0x00
#define BITCHAT_PM_TLV_CONTENT          0x01
#define BITCHAT_PM_TLV_EXTENDED_CONTENT 0x02

#define BITCHAT_FLAG_HAS_RECIPIENT 0x01
#define BITCHAT_FLAG_HAS_SIGNATURE 0x02
#define BITCHAT_FLAG_IS_COMPRESSED 0x04
#define BITCHAT_FLAG_HAS_ROUTE     0x08
#define BITCHAT_FLAG_IS_RSR        0x10

#define BITCHAT_TLV_NICKNAME    0x01
#define BITCHAT_TLV_NOISE_PUB   0x02
#define BITCHAT_TLV_SIGN_PUB    0x03

#define BITCHAT_MAX_NICKNAME    24
#define BITCHAT_MAX_PAYLOAD     1024
#define BITCHAT_MAX_PACKET_WIRE 1280

#define BITCHAT_FRAG_HEADER_LEN 13
#define BITCHAT_FRAG_SLOTS      4
#define BITCHAT_FRAG_MAX_TOTAL  16
#define BITCHAT_FRAG_MAX_BUF    2048

#define BITCHAT_DEDUP_SLOTS     64

typedef struct {
    uint8_t version;
    uint8_t type;
    uint8_t ttl;
    uint64_t timestamp_ms;
    uint8_t flags;
    uint8_t sender_id[BITCHAT_PEER_ID_SIZE];
    bool has_recipient;
    uint8_t recipient_id[BITCHAT_PEER_ID_SIZE];
    bool has_signature;
    uint8_t signature[BITCHAT_SIG_SIZE];
    bool is_compressed;
    bool is_rsr;
    uint16_t payload_len;
    uint8_t payload[BITCHAT_MAX_PAYLOAD];
} BitchatPacket;

typedef struct {
    char nickname[BITCHAT_MAX_NICKNAME + 1];
    uint8_t noise_pub[X25519_KEY_SIZE];
    uint8_t sign_pub[ED25519_PUBKEY_SIZE];
} BitchatAnnounce;

typedef struct {
    uint8_t ed_seed[ED25519_SEED_SIZE];
    uint8_t ed_pub[ED25519_PUBKEY_SIZE];
    uint8_t noise_priv[X25519_KEY_SIZE];
    uint8_t noise_pub[X25519_KEY_SIZE];
    uint8_t peer_id[BITCHAT_PEER_ID_SIZE];
    char nickname[BITCHAT_MAX_NICKNAME + 1];
} BitchatIdentity;

typedef struct {
    uint64_t hashes[BITCHAT_DEDUP_SLOTS];
    uint8_t head;
    uint8_t count;
} BitchatDedup;

typedef struct {
    bool active;
    uint8_t sender_id[BITCHAT_PEER_ID_SIZE];
    uint8_t frag_id[8];
    uint8_t orig_type;
    uint16_t total;
    uint16_t received_mask;
    uint16_t chunk_len[BITCHAT_FRAG_MAX_TOTAL];
    uint16_t chunk_off[BITCHAT_FRAG_MAX_TOTAL];
    uint16_t used;
    uint64_t started_ms;
    uint8_t buf[BITCHAT_FRAG_MAX_BUF];
} BitchatFragSlot;

typedef struct {
    BitchatFragSlot slots[BITCHAT_FRAG_SLOTS];
} BitchatFragTable;

/* Identity helpers */
void bitchat_identity_init(
    BitchatIdentity* id,
    const uint8_t ed_seed[ED25519_SEED_SIZE],
    const uint8_t noise_priv[X25519_KEY_SIZE],
    const char* nickname);

void bitchat_peer_id_from_noise_pub(
    const uint8_t noise_pub[X25519_KEY_SIZE],
    uint8_t out_peer_id[BITCHAT_PEER_ID_SIZE]);

/* PKCS#7 padding helpers matching permissionlesstech/bitchat MessagePadding.swift */
size_t bitchat_padding_signing_block_size(size_t data_size);
size_t bitchat_padding_optimal_block_size(size_t data_size);
size_t bitchat_padding_pad(uint8_t* buf, size_t len, size_t target_size, size_t cap);
bool bitchat_padding_unpad_len(const uint8_t* data, size_t len, size_t* out_unpadded_len);

/* Wire encode/decode */
size_t bitchat_packet_encode(
    const BitchatPacket* pkt,
    bool apply_padding,
    uint8_t* out,
    size_t out_cap);

bool bitchat_packet_decode(const uint8_t* data, size_t len, BitchatPacket* out_pkt);

/* Signing & verification (Ed25519 over canonical padded unsigned preimage) */
bool bitchat_packet_sign(BitchatPacket* pkt, const BitchatIdentity* id);
bool bitchat_packet_verify(
    const BitchatPacket* pkt,
    const uint8_t sign_pub[ED25519_PUBKEY_SIZE]);

/* ANNOUNCE TLV encode/decode */
size_t bitchat_announce_encode(
    const BitchatAnnounce* ann,
    uint8_t* out,
    size_t out_cap);

bool bitchat_announce_decode(
    const uint8_t* data,
    size_t len,
    BitchatAnnounce* out_ann);

/* High-level signed packet builders */
bool bitchat_build_announce(
    const BitchatIdentity* id,
    uint64_t timestamp_ms,
    BitchatPacket* out_pkt);

bool bitchat_build_message(
    const BitchatIdentity* id,
    uint64_t timestamp_ms,
    const char* text,
    BitchatPacket* out_pkt);

bool bitchat_build_leave(
    const BitchatIdentity* id,
    uint64_t timestamp_ms,
    BitchatPacket* out_pkt);

/* Deduplication ring buffer */
void bitchat_dedup_init(BitchatDedup* d);
/* Returns true if this packet is NEW (and records it); false if duplicate */
bool bitchat_dedup_check_and_add(BitchatDedup* d, const BitchatPacket* pkt);

/* Fragmentation & reassembly */
void bitchat_frag_init(BitchatFragTable* tbl);

/* Feeds a BITCHAT_TYPE_FRAGMENT packet.
 * Returns true and writes reassembled wire bytes into out_wire/out_len when complete. */
bool bitchat_frag_feed(
    BitchatFragTable* tbl,
    const BitchatPacket* frag_pkt,
    uint64_t now_ms,
    uint8_t* out_wire,
    size_t out_cap,
    size_t* out_len);

/* Callback invoked for each encoded fragment wire packet */
typedef bool (*BitchatFragEmitFn)(const uint8_t* wire, size_t wire_len, void* ctx);

/* Splits an encoded wire packet into BITCHAT_TYPE_FRAGMENT packets whose wire length <= max_wire_len */
bool bitchat_frag_split(
    const uint8_t sender_id[BITCHAT_PEER_ID_SIZE],
    uint8_t orig_type,
    uint64_t timestamp_ms,
    const uint8_t frag_id[8],
    const uint8_t* wire,
    size_t wire_len,
    size_t max_wire_len,
    BitchatFragEmitFn emit,
    void* ctx);

/* Inbound GATT write / notification stream assembler
 * Reassembles raw BLE write chunks, STM32WB split HCI events (>243 B),
 * BLE Long Writes, and PKCS#7-padded frames (256 B+) into complete Bitchat frames. */
#define BITCHAT_STREAM_BUF_CAP    2048
#define BITCHAT_STREAM_TIMEOUT_MS 4000ULL

typedef struct {
    uint8_t buf[BITCHAT_STREAM_BUF_CAP];
    size_t len;
    uint64_t last_rx_ms;
    uint8_t pad_byte;
    uint8_t pad_rem;
} BitchatStreamAssembler;

typedef void (*BitchatStreamFrameFn)(const uint8_t* frame, size_t frame_len, void* ctx);

/* Inspects a wire buffer prefix and computes expected unpadded frame length.
 * Returns >0 for exact frame length, 0 if more bytes are needed, -1 if invalid. */
int bitchat_expected_frame_len(const uint8_t* data, size_t len);

void bitchat_stream_init(BitchatStreamAssembler* st);
void bitchat_stream_reset(BitchatStreamAssembler* st);

/* Feeds an incoming BLE chunk into the assembler and invokes on_frame for each complete frame.
 * Returns the number of complete frames emitted. */
size_t bitchat_stream_feed(
    BitchatStreamAssembler* st,
    const uint8_t* chunk,
    size_t chunk_len,
    uint64_t now_ms,
    BitchatStreamFrameFn on_frame,
    void* ctx);

/* Clock synchronization helper */
uint64_t bitchat_clock_now_ms(uint32_t rtc_unix_sec, int64_t offset_ms);
bool bitchat_clock_observe_peer_ts(
    uint32_t rtc_unix_sec,
    uint64_t peer_ts_ms,
    int64_t* io_offset_ms);


/* Noise XX handshake & encrypted DM packet builders */
bool bitchat_build_noise_handshake(
    const BitchatIdentity* id,
    const uint8_t recipient_id[BITCHAT_PEER_ID_SIZE],
    uint64_t timestamp_ms,
    const uint8_t* hs_payload,
    size_t hs_len,
    BitchatPacket* out_pkt);

bool bitchat_build_noise_encrypted(
    const BitchatIdentity* id,
    const uint8_t recipient_id[BITCHAT_PEER_ID_SIZE],
    uint64_t timestamp_ms,
    const uint8_t* ciphertext,
    size_t ciphertext_len,
    BitchatPacket* out_pkt);

/* NoisePayload (0x01) + PrivateMessagePacket TLV encode/decode */
size_t bitchat_private_msg_encode(
    const char* msg_id,
    const char* content,
    uint8_t* out,
    size_t out_cap);

bool bitchat_private_msg_decode(
    const uint8_t* data,
    size_t len,
    char* out_msg_id,
    size_t msg_id_cap,
    char* out_content,
    size_t content_cap);

/* NoisePayload (0x03) delivered receipt encode */
size_t bitchat_delivered_receipt_encode(
    const char* msg_id,
    uint8_t* out,
    size_t out_cap);

/* Alert modes & persistence helpers */
typedef enum {
    BitchatAlertAll = 0,
    BitchatAlertVibeLed = 1,
    BitchatAlertLedOnly = 2,
    BitchatAlertOff = 3,
    BitchatAlertModeCount = 4,
} BitchatAlertMode;

const char* bitchat_alert_mode_name(BitchatAlertMode mode);
const char* bitchat_alert_mode_key(BitchatAlertMode mode);
bool bitchat_alert_mode_parse(const char* s, BitchatAlertMode* out_mode);

/* Custom quick presets from SD card */
#define BITCHAT_MAX_PRESETS    16
#define BITCHAT_MAX_PRESET_LEN 64

typedef struct {
    char items[BITCHAT_MAX_PRESETS][BITCHAT_MAX_PRESET_LEN + 1];
    size_t count;
} BitchatPresets;

void bitchat_presets_init_defaults(BitchatPresets* p);
bool bitchat_presets_add_line(BitchatPresets* p, const char* line, size_t line_len);
bool bitchat_presets_parse_buffer(BitchatPresets* p, const char* text, size_t text_len);

/* Backwards-compatible config.txt parser & formatter */
typedef struct {
    char nickname[BITCHAT_MAX_NICKNAME + 1];
    uint8_t ed_seed[ED25519_SEED_SIZE];
    bool has_ed_seed;
    uint8_t noise_priv[X25519_KEY_SIZE];
    bool has_noise_priv;
    int64_t clock_offset_ms;
    bool has_clock_offset;
    BitchatAlertMode alert_mode;
    BitchatPresets cfg_presets;
} BitchatConfig;

void bitchat_config_parse(const char* text, BitchatConfig* out);
size_t bitchat_config_format(
    const BitchatIdentity* id,
    int64_t clock_offset_ms,
    BitchatAlertMode alert_mode,
    char* out,
    size_t out_cap);

#ifdef __cplusplus
}
#endif
