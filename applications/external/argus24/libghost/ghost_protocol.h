#ifndef GHOST_PROTOCOL_H
#define GHOST_PROTOCOL_H

#include "ghost_config.h"
#include "ghost_crypto.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Unpacked 32-byte GhostPager frame */
typedef struct {
    uint8_t version;
    uint8_t flags;
    uint8_t msg_type;
    uint8_t frag_idx;
    uint8_t src_id;
    uint8_t dst_id;
    uint32_t seq_nonce;
    uint8_t payload_len;
    uint8_t payload[GHOST_FRAG_DATA_MAX];
} ghost_frame_t;

/* Beacon payload (fits inside 19-byte frame payload) */
typedef struct {
    uint8_t device_kind;
    uint8_t tx_power; /* 0..3 (-18, -12, -6, 0 dBm) for proximity/foxhunt */
    uint16_t caps_mask;
    char callsign[12]; /* Up to 11 chars + null terminator */
    uint32_t uptime_s;
} ghost_beacon_t;

/* ACK payload */
typedef struct {
    uint32_t acked_seq;
    uint16_t frag_mask;
    uint8_t rx_hint;
    uint8_t status;
} ghost_ack_t;

/* AirBridge command payload (Phase 2 remote hardware triggers) */
typedef struct {
    uint8_t subsys; /* ghost_airbridge_subsys_t */
    uint8_t action_id;
    uint8_t arg_len; /* 0..16 */
    uint8_t args[16];
} ghost_airbridge_cmd_t;

/* AirBridge response payload */
typedef struct {
    uint32_t cmd_seq;
    uint8_t status; /* ghost_airbridge_status_t */
    uint8_t detail_len; /* 0..13 */
    uint8_t detail[13];
} ghost_airbridge_resp_t;

/* Replay & dedup ring buffer */
typedef struct {
    uint8_t src_id;
    uint8_t frag_idx;
    uint16_t _pad;
    uint32_t seq_nonce;
} ghost_replay_entry_t;

typedef struct {
    ghost_replay_entry_t entries[GHOST_REPLAY_CACHE_SIZE];
    uint8_t write_idx;
    uint8_t count;
} ghost_replay_cache_t;

/* Multi-fragment reassembler */
typedef struct {
    bool active;
    uint8_t src_id;
    uint8_t dst_id;
    uint8_t msg_type;
    uint8_t flags;
    uint32_t base_seq;
    uint32_t last_rx_ms;
    uint16_t received_mask;
    uint8_t total_frags; /* 0 until final fragment arrives */
    uint8_t frag_lens[GHOST_MAX_FRAGS];
    uint8_t data[GHOST_MAX_FRAGS][GHOST_FRAG_DATA_MAX];
} ghost_reasm_slot_t;

typedef struct {
    ghost_reasm_slot_t slots[GHOST_REASM_SLOTS];
} ghost_reassembler_t;

/* Seal (Encrypt-then-MAC) a frame into a 32-byte wire buffer */
bool ghost_frame_seal(
    const ghost_room_profile_t* profile,
    const ghost_frame_t* frame,
    uint8_t out_wire[GHOST_FRAME_SIZE]);

/* Open (verify MAC & decrypt) a 32-byte wire buffer into a frame */
bool ghost_frame_open(
    const ghost_room_profile_t* profile,
    const uint8_t in_wire[GHOST_FRAME_SIZE],
    ghost_frame_t* out_frame);

/* Structured payload encoders / decoders */
uint8_t ghost_beacon_encode(const ghost_beacon_t* b, uint8_t out[GHOST_FRAG_DATA_MAX]);
bool ghost_beacon_decode(const uint8_t* in, uint8_t len, ghost_beacon_t* out);

uint8_t ghost_ack_encode(const ghost_ack_t* a, uint8_t out[GHOST_FRAG_DATA_MAX]);
bool ghost_ack_decode(const uint8_t* in, uint8_t len, ghost_ack_t* out);

uint8_t
    ghost_airbridge_cmd_encode(const ghost_airbridge_cmd_t* cmd, uint8_t out[GHOST_FRAG_DATA_MAX]);
bool ghost_airbridge_cmd_decode(const uint8_t* in, uint8_t len, ghost_airbridge_cmd_t* out);

uint8_t ghost_airbridge_resp_encode(
    const ghost_airbridge_resp_t* resp,
    uint8_t out[GHOST_FRAG_DATA_MAX]);
bool ghost_airbridge_resp_decode(const uint8_t* in, uint8_t len, ghost_airbridge_resp_t* out);

/* Replay cache */
void ghost_replay_init(ghost_replay_cache_t* cache);
/* Returns true if frame is NEW (and inserts it); false if duplicate/replay */
bool ghost_replay_check_and_add(
    ghost_replay_cache_t* cache,
    uint8_t src_id,
    uint32_t seq_nonce,
    uint8_t frag_idx);

/* Reassembler */
void ghost_reasm_init(ghost_reassembler_t* reasm);
void ghost_reasm_expire(ghost_reassembler_t* reasm, uint32_t now_ms);
/* Returns true when a complete message is reassembled into out_buf */
bool ghost_reasm_push(
    ghost_reassembler_t* reasm,
    const ghost_frame_t* frame,
    uint32_t now_ms,
    uint8_t* out_buf,
    size_t out_cap,
    size_t* out_len);

#ifdef __cplusplus
}
#endif

#endif /* GHOST_PROTOCOL_H */
