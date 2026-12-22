#include "ghost_node.h"
#include <string.h>

static size_t ghost_strnlen_node(const char* s, size_t max_len) {
    size_t n = 0u;
    while(n < max_len && s[n] != '\0') n++;
    return n;
}

static void tune_hop(ghost_node_t* node, uint8_t idx) {
    node->hop_idx = (uint8_t)(idx % GHOST_HOP_COUNT);
    ghost_nrf24_set_channel(&node->radio, node->room.hop_table[node->hop_idx]);
    node->stats.hop_changes++;
}

bool ghost_node_init(
    ghost_node_t* node,
    const ghost_nrf24_hal_t* hal,
    const char* room_passphrase,
    uint8_t node_id,
    ghost_device_kind_t device_kind,
    uint16_t caps_mask,
    const char* callsign,
    const ghost_node_callbacks_t* cb) {
    memset(node, 0, sizeof(*node));
    node->node_id     = (node_id == 0u || node_id == 0xFFu) ? 1u : node_id;
    node->device_kind = (uint8_t)device_kind;
    node->caps_mask   = caps_mask;
    node->next_seq    = 1u;
    node->dwell_ms    = GHOST_DEFAULT_DWELL_MS;
    node->fhss_enabled = true;
    node->airbridge_rx_enabled = true;
    if(cb) node->cb = *cb;

    if(callsign) {
        size_t len = ghost_strnlen_node(callsign, sizeof(node->callsign) - 1u);
        memcpy(node->callsign, callsign, len);
        node->callsign[len] = '\0';
    } else {
        memcpy(node->callsign, "GHOST", 6u);
    }

    ghost_kdf_room(room_passphrase ? room_passphrase : "ghost-default", &node->room);
    ghost_replay_init(&node->replay);
    ghost_reasm_init(&node->reasm);
    ghost_nrf24_bind(&node->radio, hal);

    node->boot_ms     = hal->millis(hal->ctx);
    node->last_hop_ms = node->boot_ms;

    return ghost_nrf24_init(
        &node->radio,
        node->room.rf_addr,
        node->room.hop_table[0],
        GHOST_RATE_1MBPS,
        GHOST_PWR_HIGH);
}

void ghost_node_set_room(ghost_node_t* node, const char* room_passphrase) {
    ghost_kdf_room(room_passphrase ? room_passphrase : "ghost-default", &node->room);
    ghost_replay_init(&node->replay);
    ghost_reasm_init(&node->reasm);
    node->hop_idx = 0u;
    if(node->radio.initialized) {
        ghost_nrf24_set_address(&node->radio, node->room.rf_addr);
        ghost_nrf24_set_channel(&node->radio, node->room.hop_table[0]);
        ghost_nrf24_start_rx(&node->radio);
    }
}

uint8_t ghost_node_current_channel(const ghost_node_t* node) {
    return node->room.hop_table[node->hop_idx % GHOST_HOP_COUNT];
}

static bool tx_frame_fhss(ghost_node_t* node, const ghost_frame_t* frame, int* locked_hop_idx, int bcast_passes) {
    uint8_t wire[GHOST_FRAME_SIZE];
    if(!ghost_frame_seal(&node->room, frame, wire)) return false;

    bool is_broadcast = (frame->dst_id == GHOST_ADDR_BROADCAST) || ((frame->flags & GHOST_FLAG_BROADCAST) != 0u);
    bool delivered = false;

    if(!node->fhss_enabled) {
        delivered = ghost_nrf24_tx_packet(&node->radio, wire, !is_broadcast);
        node->stats.tx_frames++;
        if(delivered && !is_broadcast) node->stats.tx_acks++;
        ghost_nrf24_start_rx(&node->radio);
        return delivered;
    }

    if(!is_broadcast && locked_hop_idx && *locked_hop_idx >= 0) {
        uint8_t idx = (uint8_t)(*locked_hop_idx % GHOST_HOP_COUNT);
        tune_hop(node, idx);
        for(int attempt = 0; attempt < 3 && !delivered; attempt++) {
            node->stats.tx_frames++;
            if(ghost_nrf24_tx_packet(&node->radio, wire, true)) {
                delivered = true;
                node->stats.tx_acks++;
                *locked_hop_idx = (int)((idx + 1u) % GHOST_HOP_COUNT);
                break;
            }
            node->radio.hal.delay_us(node->radio.hal.ctx, 2000u);
        }
        if(delivered) {
            ghost_nrf24_start_rx(&node->radio);
            return true;
        }
    }

    if(!is_broadcast) {
        for(int pass = 0; pass < 2 && !delivered; pass++) {
            for(uint8_t step = 0; step < GHOST_HOP_COUNT; step++) {
                uint8_t idx = (uint8_t)((node->hop_idx + step) % GHOST_HOP_COUNT);
                tune_hop(node, idx);
                node->stats.tx_frames++;
                if(ghost_nrf24_tx_packet(&node->radio, wire, true)) {
                    delivered = true;
                    node->stats.tx_acks++;
                    if(locked_hop_idx) {
                        *locked_hop_idx = (int)((idx + 1u) % GHOST_HOP_COUNT);
                    }
                    break;
                }
            }
        }
    } else {
        int passes = (bcast_passes < 1) ? 1 : bcast_passes;
        for(int pass = 0; pass < passes; pass++) {
            for(uint8_t step = 0; step < GHOST_HOP_COUNT; step++) {
                uint8_t idx = (uint8_t)((node->hop_idx + step) % GHOST_HOP_COUNT);
                tune_hop(node, idx);
                ghost_nrf24_tx_packet(&node->radio, wire, false);
                node->stats.tx_frames++;
            }
        }
        delivered = true;
    }

    ghost_nrf24_start_rx(&node->radio);
    return delivered;
}

bool ghost_node_send_chat(ghost_node_t* node, uint8_t dst_id, const char* text, uint8_t extra_flags) {
    if(!node || !text || !node->radio.initialized) return false;
    size_t total = strlen(text);
    if(total == 0u) return false;
    if(total > GHOST_MAX_MSG_LEN) total = GHOST_MAX_MSG_LEN;

    uint32_t seq = node->next_seq++;
    uint8_t total_frags = (uint8_t)((total + GHOST_FRAG_DATA_MAX - 1u) / GHOST_FRAG_DATA_MAX);
    int locked_hop = -1;
    bool all_ok = true;

    for(uint8_t f = 0; f < total_frags; f++) {
        size_t off = (size_t)f * GHOST_FRAG_DATA_MAX;
        size_t chunk = total - off;
        if(chunk > GHOST_FRAG_DATA_MAX) chunk = GHOST_FRAG_DATA_MAX;

        ghost_frame_t frame;
        memset(&frame, 0, sizeof(frame));
        frame.version     = GHOST_PROTO_VERSION;
        frame.msg_type    = GHOST_MSG_CHAT;
        frame.frag_idx    = f;
        frame.src_id      = node->node_id;
        frame.dst_id      = dst_id;
        frame.seq_nonce   = seq;
        frame.payload_len = (uint8_t)chunk;
        memcpy(frame.payload, text + off, chunk);

        uint8_t flags = (uint8_t)(extra_flags & 0x0Fu);
        if(f + 1u < total_frags) flags |= GHOST_FLAG_MORE_FRAGS;
        if(dst_id == GHOST_ADDR_BROADCAST) flags |= GHOST_FLAG_BROADCAST;
        frame.flags = flags;

        if(!tx_frame_fhss(node, &frame, &locked_hop, 2)) {
            all_ok = false;
            if(dst_id != GHOST_ADDR_BROADCAST) break;
        }
    }
    return all_ok;
}

bool ghost_node_send_beacon(ghost_node_t* node, ghost_tx_power_t power_override) {
    if(!node || !node->radio.initialized) return false;

    ghost_tx_power_t saved_pwr = node->radio.tx_power;
    ghost_nrf24_set_tx_power(&node->radio, power_override);

    ghost_beacon_t b;
    memset(&b, 0, sizeof(b));
    b.device_kind = node->device_kind;
    b.tx_power    = (uint8_t)power_override;
    b.caps_mask   = node->caps_mask;
    b.uptime_s    = (uint32_t)((node->radio.hal.millis(node->radio.hal.ctx) - node->boot_ms) / 1000u);
    memcpy(b.callsign, node->callsign, sizeof(b.callsign));

    ghost_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.version     = GHOST_PROTO_VERSION;
    frame.flags       = GHOST_FLAG_BROADCAST;
    frame.msg_type    = GHOST_MSG_BEACON;
    frame.frag_idx    = 0u;
    frame.src_id      = node->node_id;
    frame.dst_id      = GHOST_ADDR_BROADCAST;
    frame.seq_nonce   = node->next_seq++;
    frame.payload_len = ghost_beacon_encode(&b, frame.payload);

    bool ok = tx_frame_fhss(node, &frame, NULL, 1);
    ghost_nrf24_set_tx_power(&node->radio, saved_pwr);
    return ok;
}

bool ghost_node_send_foxhunt_burst(ghost_node_t* node) {
    /* Fires 4 beacons stepping through -18, -12, -6, 0 dBm for receiver proximity scoring */
    bool ok = true;
    for(int p = 0; p < 4; p++) {
        if(!ghost_node_send_beacon(node, (ghost_tx_power_t)p)) ok = false;
    }
    return ok;
}

bool ghost_node_send_airbridge_cmd(ghost_node_t* node, uint8_t dst_id, const ghost_airbridge_cmd_t* cmd) {
    if(!node || !cmd || !node->radio.initialized) return false;

    ghost_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.version     = GHOST_PROTO_VERSION;
    frame.flags       = GHOST_FLAG_NEED_ACK | ((dst_id == GHOST_ADDR_BROADCAST) ? GHOST_FLAG_BROADCAST : 0u);
    frame.msg_type    = GHOST_MSG_AIRBRIDGE_CMD;
    frame.frag_idx    = 0u;
    frame.src_id      = node->node_id;
    frame.dst_id      = dst_id;
    frame.seq_nonce   = node->next_seq++;
    frame.payload_len = ghost_airbridge_cmd_encode(cmd, frame.payload);

    int locked_hop = -1;
    return tx_frame_fhss(node, &frame, &locked_hop, 2);
}

bool ghost_node_send_airbridge_resp(ghost_node_t* node, uint8_t dst_id, const ghost_airbridge_resp_t* resp) {
    if(!node || !resp || !node->radio.initialized) return false;

    ghost_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.version     = GHOST_PROTO_VERSION;
    frame.flags       = GHOST_FLAG_NONE;
    frame.msg_type    = GHOST_MSG_AIRBRIDGE_RESP;
    frame.frag_idx    = 0u;
    frame.src_id      = node->node_id;
    frame.dst_id      = dst_id;
    frame.seq_nonce   = node->next_seq++;
    frame.payload_len = ghost_airbridge_resp_encode(resp, frame.payload);

    int locked_hop = -1;
    return tx_frame_fhss(node, &frame, &locked_hop, 2);
}

bool ghost_node_send_voice_frame(
    ghost_node_t* node,
    uint8_t dst_id,
    ghost_adpcm_state_t* enc,
    const int16_t pcm[GHOST_ADPCM_SAMPLES_PER_FRAME]) {
    if(!node || !enc || !pcm || !node->radio.initialized) return false;
    ghost_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.version     = GHOST_PROTO_VERSION;
    frame.flags       = (dst_id == GHOST_ADDR_BROADCAST) ? GHOST_FLAG_BROADCAST : GHOST_FLAG_NONE;
    frame.msg_type    = GHOST_MSG_VOICE_ADPCM;
    frame.frag_idx    = 0u;
    frame.src_id      = node->node_id;
    frame.dst_id      = dst_id;
    frame.seq_nonce   = node->next_seq++;
    frame.payload_len = ghost_adpcm_encode_frame(enc, pcm, frame.payload);
    return tx_frame_fhss(node, &frame, NULL, 1);
}

bool ghost_node_send_deaddrop(ghost_node_t* node, uint8_t dst_id, const ghost_deaddrop_pkt_t* dd) {
    if(!node || !dd || !node->radio.initialized) return false;
    ghost_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.version     = GHOST_PROTO_VERSION;
    frame.flags       = (dst_id == GHOST_ADDR_BROADCAST) ? GHOST_FLAG_BROADCAST : GHOST_FLAG_NONE;
    frame.msg_type    = GHOST_MSG_DEADDROP_SYNC;
    frame.frag_idx    = 0u;
    frame.src_id      = node->node_id;
    frame.dst_id      = dst_id;
    frame.seq_nonce   = node->next_seq++;
    frame.payload_len = ghost_deaddrop_encode(dd, frame.payload);
    int locked_hop = -1;
    return tx_frame_fhss(node, &frame, &locked_hop, 2);
}

bool ghost_node_send_fax_chunk(ghost_node_t* node, uint8_t dst_id, const ghost_fax_chunk_t* chunk) {
    if(!node || !chunk || !node->radio.initialized) return false;
    ghost_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.version     = GHOST_PROTO_VERSION;
    frame.flags       = (dst_id == GHOST_ADDR_BROADCAST) ? GHOST_FLAG_BROADCAST : GHOST_FLAG_NONE;
    frame.msg_type    = GHOST_MSG_FAX_CHUNK;
    frame.frag_idx    = 0u;
    frame.src_id      = node->node_id;
    frame.dst_id      = dst_id;
    frame.seq_nonce   = node->next_seq++;
    frame.payload_len = ghost_fax_encode_chunk(chunk, frame.payload);
    return tx_frame_fhss(node, &frame, NULL, 1);
}

bool ghost_node_send_fax_image(ghost_node_t* node, uint8_t dst_id, uint8_t fax_id, const uint8_t fb[GHOST_FAX_BYTES]) {
    if(!node || !fb || !node->radio.initialized) return false;
    bool ok = true;
    for(uint8_t c = 0; c < GHOST_FAX_TOTAL_CHUNKS; c++) {
        ghost_fax_chunk_t chunk;
        chunk.fax_id    = fax_id;
        chunk.chunk_idx = c;
        chunk.flags     = (uint8_t)((c == 0u ? 1u : 0u) | (c + 1u == GHOST_FAX_TOTAL_CHUNKS ? 2u : 0u));
        memcpy(chunk.data, fb + (size_t)c * GHOST_FAX_CHUNK_DATA, GHOST_FAX_CHUNK_DATA);
        if(!ghost_node_send_fax_chunk(node, dst_id, &chunk)) ok = false;
    }
    return ok;
}

bool ghost_node_send_streetpass(ghost_node_t* node, const ghost_streetpass_t* sp) {
    if(!node || !sp || !node->radio.initialized) return false;
    ghost_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.version     = GHOST_PROTO_VERSION;
    frame.flags       = GHOST_FLAG_BROADCAST;
    frame.msg_type    = GHOST_MSG_STREETPASS;
    frame.frag_idx    = 0u;
    frame.src_id      = node->node_id;
    frame.dst_id      = GHOST_ADDR_BROADCAST;
    frame.seq_nonce   = node->next_seq++;
    frame.payload_len = ghost_streetpass_encode(sp, frame.payload);
    return tx_frame_fhss(node, &frame, NULL, 1);
}

bool ghost_node_send_synth(ghost_node_t* node, const ghost_synth_event_t* ev) {
    if(!node || !ev || !node->radio.initialized) return false;
    ghost_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.version     = GHOST_PROTO_VERSION;
    frame.flags       = GHOST_FLAG_BROADCAST;
    frame.msg_type    = GHOST_MSG_SYNTH;
    frame.frag_idx    = 0u;
    frame.src_id      = node->node_id;
    frame.dst_id      = GHOST_ADDR_BROADCAST;
    frame.seq_nonce   = node->next_seq++;
    frame.payload_len = ghost_synth_encode(ev, frame.payload);
    /* Single pass for ultra-low-latency musical timing */
    return tx_frame_fhss(node, &frame, NULL, 1);
}

static void handle_rx_wire(ghost_node_t* node, const uint8_t wire[GHOST_FRAME_SIZE], uint32_t now_ms) {
    ghost_frame_t frame;
    if(!ghost_frame_open(&node->room, wire, &frame)) {
        node->stats.rx_bad_mac++;
        return;
    }

    if(frame.src_id == node->node_id) return;
    if(frame.dst_id != GHOST_ADDR_BROADCAST && frame.dst_id != node->node_id) return;

    if(!ghost_replay_check_and_add(&node->replay, frame.src_id, frame.seq_nonce, frame.frag_idx)) {
        node->stats.rx_replays++;
        return;
    }

    node->stats.rx_frames++;

    if(node->fhss_enabled && frame.dst_id == node->node_id && (frame.flags & GHOST_FLAG_MORE_FRAGS)) {
        tune_hop(node, (uint8_t)(node->hop_idx + 1u));
        node->last_hop_ms = now_ms;
    }

    switch(frame.msg_type) {
        case GHOST_MSG_CHAT: {
            uint8_t msg_buf[GHOST_MAX_MSG_LEN + 1u];
            size_t msg_len = 0u;
            if(ghost_reasm_push(&node->reasm, &frame, now_ms, msg_buf, GHOST_MAX_MSG_LEN, &msg_len)) {
                msg_buf[msg_len] = '\0';
                if(node->cb.on_chat) {
                    node->cb.on_chat(node->cb.user, frame.src_id, frame.dst_id, frame.seq_nonce, frame.flags, (const char*)msg_buf, msg_len);
                }
            }
            break;
        }
        case GHOST_MSG_BEACON: {
            ghost_beacon_t b;
            if(ghost_beacon_decode(frame.payload, frame.payload_len, &b) && node->cb.on_beacon) {
                node->cb.on_beacon(node->cb.user, frame.src_id, &b);
            }
            break;
        }
        case GHOST_MSG_ACK: {
            ghost_ack_t a;
            if(ghost_ack_decode(frame.payload, frame.payload_len, &a) && node->cb.on_ack) {
                node->cb.on_ack(node->cb.user, frame.src_id, &a);
            }
            break;
        }
        case GHOST_MSG_AIRBRIDGE_CMD: {
            ghost_airbridge_cmd_t cmd;
            if(node->airbridge_rx_enabled &&
               ghost_airbridge_cmd_decode(frame.payload, frame.payload_len, &cmd) &&
               node->cb.on_airbridge_cmd) {
                node->cb.on_airbridge_cmd(node->cb.user, frame.src_id, frame.seq_nonce, &cmd);
            }
            break;
        }
        case GHOST_MSG_AIRBRIDGE_RESP: {
            ghost_airbridge_resp_t resp;
            if(ghost_airbridge_resp_decode(frame.payload, frame.payload_len, &resp) && node->cb.on_airbridge_resp) {
                node->cb.on_airbridge_resp(node->cb.user, frame.src_id, &resp);
            }
            break;
        }
        case GHOST_MSG_VOICE_ADPCM: {
            int16_t pcm[GHOST_ADPCM_SAMPLES_PER_FRAME];
            if(ghost_adpcm_decode_frame(frame.payload, frame.payload_len, pcm) && node->cb.on_voice) {
                node->cb.on_voice(node->cb.user, frame.src_id, pcm);
            }
            break;
        }
        case GHOST_MSG_FAX_CHUNK: {
            ghost_fax_chunk_t chunk;
            if(ghost_fax_decode_chunk(frame.payload, frame.payload_len, &chunk) && node->cb.on_fax_chunk) {
                node->cb.on_fax_chunk(node->cb.user, frame.src_id, &chunk);
            }
            break;
        }
        case GHOST_MSG_SYNTH: {
            ghost_synth_event_t ev;
            if(ghost_synth_decode(frame.payload, frame.payload_len, &ev) && node->cb.on_synth) {
                node->cb.on_synth(node->cb.user, frame.src_id, &ev);
            }
            break;
        }
        case GHOST_MSG_STREETPASS: {
            ghost_streetpass_t sp;
            if(ghost_streetpass_decode(frame.payload, frame.payload_len, &sp) && node->cb.on_streetpass) {
                node->cb.on_streetpass(node->cb.user, frame.src_id, &sp);
            }
            break;
        }
        case GHOST_MSG_DEADDROP_SYNC: {
            ghost_deaddrop_pkt_t dd;
            if(ghost_deaddrop_decode(frame.payload, frame.payload_len, &dd) && node->cb.on_deaddrop) {
                node->cb.on_deaddrop(node->cb.user, frame.src_id, &dd);
            }
            break;
        }
        default:
            break;
    }
}

void ghost_node_poll(ghost_node_t* node) {
    if(!node || !node->radio.initialized) return;

    uint32_t now_ms = node->radio.hal.millis(node->radio.hal.ctx);

    uint8_t wire[GHOST_FRAME_SIZE];
    int guard = 8;
    while(guard-- > 0 && ghost_nrf24_read_rx(&node->radio, wire)) {
        handle_rx_wire(node, wire, now_ms);
    }

    if(node->fhss_enabled && (uint32_t)(now_ms - node->last_hop_ms) >= node->dwell_ms) {
        node->last_hop_ms = now_ms;
        tune_hop(node, (uint8_t)(node->hop_idx + 1u));
        ghost_nrf24_start_rx(&node->radio);
    }
}
