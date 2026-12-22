#ifndef GHOST_NODE_H
#define GHOST_NODE_H

#include "ghost_config.h"
#include "ghost_crypto.h"
#include "ghost_protocol.h"
#include "ghost_nrf24.h"
#include "ghost_suite.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void (*on_chat)(
        void* user,
        uint8_t src_id,
        uint8_t dst_id,
        uint32_t seq,
        uint8_t flags,
        const char* text,
        size_t len);
    void (*on_beacon)(void* user, uint8_t src_id, const ghost_beacon_t* beacon);
    void (*on_ack)(void* user, uint8_t src_id, const ghost_ack_t* ack);
    void (*on_airbridge_cmd)(
        void* user,
        uint8_t src_id,
        uint32_t seq,
        const ghost_airbridge_cmd_t* cmd);
    void (*on_airbridge_resp)(void* user, uint8_t src_id, const ghost_airbridge_resp_t* resp);
    void (*on_voice)(void* user, uint8_t src_id, const int16_t pcm[GHOST_ADPCM_SAMPLES_PER_FRAME]);
    void (*on_fax_chunk)(void* user, uint8_t src_id, const ghost_fax_chunk_t* chunk);
    void (*on_synth)(void* user, uint8_t src_id, const ghost_synth_event_t* ev);
    void (*on_streetpass)(void* user, uint8_t src_id, const ghost_streetpass_t* sp);
    void (*on_deaddrop)(void* user, uint8_t src_id, const ghost_deaddrop_pkt_t* dd);
    void* user;
} ghost_node_callbacks_t;

typedef struct {
    uint32_t tx_frames;
    uint32_t rx_frames;
    uint32_t rx_bad_mac;
    uint32_t rx_replays;
    uint32_t tx_acks;
    uint32_t hop_changes;
} ghost_node_stats_t;

typedef struct {
    ghost_nrf24_t radio;
    ghost_room_profile_t room;
    ghost_replay_cache_t replay;
    ghost_reassembler_t reasm;
    ghost_node_callbacks_t cb;
    ghost_node_stats_t stats;

    uint8_t node_id;
    uint8_t device_kind;
    uint16_t caps_mask;
    char callsign[12];

    uint32_t next_seq;
    uint8_t hop_idx;
    uint32_t dwell_ms;
    uint32_t last_hop_ms;
    uint32_t boot_ms;
    bool fhss_enabled;
    bool airbridge_rx_enabled;
} ghost_node_t;

/* Initialize node with HAL, room passphrase, identity, and callbacks */
bool ghost_node_init(
    ghost_node_t* node,
    const ghost_nrf24_hal_t* hal,
    const char* room_passphrase,
    uint8_t node_id,
    ghost_device_kind_t device_kind,
    uint16_t caps_mask,
    const char* callsign,
    const ghost_node_callbacks_t* cb);

/* Change room passphrase dynamically (re-derives keys, RF address, and hop table) */
void ghost_node_set_room(ghost_node_t* node, const char* room_passphrase);

/* Poll radio, advance slow-hop RX schedule, dispatch incoming packets */
void ghost_node_poll(ghost_node_t* node);

/* Phase 1: GhostPager Chat & Beacons */
bool ghost_node_send_chat(
    ghost_node_t* node,
    uint8_t dst_id,
    const char* text,
    uint8_t extra_flags);
bool ghost_node_send_beacon(ghost_node_t* node, ghost_tx_power_t power_override);

/* 4-power-level Foxhunt burst (-18, -12, -6, 0 dBm) for true proximity estimation */
bool ghost_node_send_foxhunt_burst(ghost_node_t* node);

/* Phase 2: AirBridge remote hardware command & response */
bool ghost_node_send_airbridge_cmd(
    ghost_node_t* node,
    uint8_t dst_id,
    const ghost_airbridge_cmd_t* cmd);
bool ghost_node_send_airbridge_resp(
    ghost_node_t* node,
    uint8_t dst_id,
    const ghost_airbridge_resp_t* resp);

/* Phase 3: IMA-ADPCM Voice, Dead-Drop Sync */
bool ghost_node_send_voice_frame(
    ghost_node_t* node,
    uint8_t dst_id,
    ghost_adpcm_state_t* enc,
    const int16_t pcm[GHOST_ADPCM_SAMPLES_PER_FRAME]);
bool ghost_node_send_deaddrop(ghost_node_t* node, uint8_t dst_id, const ghost_deaddrop_pkt_t* dd);

/* Pocket Fax & StreetPass */
bool ghost_node_send_fax_chunk(ghost_node_t* node, uint8_t dst_id, const ghost_fax_chunk_t* chunk);
bool ghost_node_send_fax_image(
    ghost_node_t* node,
    uint8_t dst_id,
    uint8_t fax_id,
    const uint8_t fb[GHOST_FAX_BYTES]);
bool ghost_node_send_streetpass(ghost_node_t* node, const ghost_streetpass_t* sp);

/* AirSynth sub-ms wireless jam event */
bool ghost_node_send_synth(ghost_node_t* node, const ghost_synth_event_t* ev);

/* Returns currently active ISM channel (2..80) */
uint8_t ghost_node_current_channel(const ghost_node_t* node);

#ifdef __cplusplus
}
#endif

#endif /* GHOST_NODE_H */
