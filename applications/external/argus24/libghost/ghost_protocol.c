#include "ghost_protocol.h"
#include <string.h>

static void build_frame_nonce(const uint8_t header[GHOST_HEADER_SIZE], uint8_t nonce[12]) {
    memcpy(nonce, header, GHOST_HEADER_SIZE);
    nonce[8] = 'G';
    nonce[9] = 'P';
    nonce[10] = '1';
    nonce[11] = '!';
}

bool ghost_frame_seal(
    const ghost_room_profile_t* profile,
    const ghost_frame_t* frame,
    uint8_t out_wire[GHOST_FRAME_SIZE]) {
    if(!profile || !frame || !out_wire) return false;
    if(frame->payload_len > GHOST_FRAG_DATA_MAX) return false;

    /* 8-byte cleartext header */
    out_wire[0] = (uint8_t)(((frame->version & 0x0Fu) << 4) | (frame->flags & 0x0Fu));
    out_wire[1] = (uint8_t)(((frame->msg_type & 0x0Fu) << 4) | (frame->frag_idx & 0x0Fu));
    out_wire[2] = frame->src_id;
    out_wire[3] = frame->dst_id;
    ghost_store32_le(out_wire + 4, frame->seq_nonce);

    /* 20-byte plaintext = [len (1B), payload (len B), zero-pad] */
    uint8_t pt[GHOST_CIPHER_SIZE];
    memset(pt, 0, sizeof(pt));
    pt[0] = frame->payload_len;
    if(frame->payload_len > 0u) {
        memcpy(pt + 1, frame->payload, frame->payload_len);
    }

    uint8_t nonce[12];
    build_frame_nonce(out_wire, nonce);
    ghost_chacha20_xor(
        profile->enc_key, nonce, 1u, pt, out_wire + GHOST_HEADER_SIZE, GHOST_CIPHER_SIZE);

    /* Encrypt-then-MAC: 32-bit truncated SipHash-2-4 over bytes 0..27 */
    uint64_t mac =
        ghost_siphash24(profile->mac_key, out_wire, GHOST_HEADER_SIZE + GHOST_CIPHER_SIZE);
    ghost_store32_le(
        out_wire + GHOST_HEADER_SIZE + GHOST_CIPHER_SIZE, (uint32_t)(mac & 0xFFFFFFFFu));
    return true;
}

bool ghost_frame_open(
    const ghost_room_profile_t* profile,
    const uint8_t in_wire[GHOST_FRAME_SIZE],
    ghost_frame_t* out_frame) {
    if(!profile || !in_wire || !out_frame) return false;

    /* Verify MAC before decrypting */
    uint64_t mac =
        ghost_siphash24(profile->mac_key, in_wire, GHOST_HEADER_SIZE + GHOST_CIPHER_SIZE);
    uint8_t expected_tag[4];
    ghost_store32_le(expected_tag, (uint32_t)(mac & 0xFFFFFFFFu));
    if(!ghost_ct_equal(expected_tag, in_wire + GHOST_HEADER_SIZE + GHOST_CIPHER_SIZE, 4u)) {
        return false;
    }

    uint8_t version = (uint8_t)((in_wire[0] >> 4) & 0x0Fu);
    if(version != GHOST_PROTO_VERSION) return false;

    uint8_t pt[GHOST_CIPHER_SIZE];
    uint8_t nonce[12];
    build_frame_nonce(in_wire, nonce);
    ghost_chacha20_xor(
        profile->enc_key, nonce, 1u, in_wire + GHOST_HEADER_SIZE, pt, GHOST_CIPHER_SIZE);

    if(pt[0] > GHOST_FRAG_DATA_MAX) return false;

    out_frame->version = version;
    out_frame->flags = (uint8_t)(in_wire[0] & 0x0Fu);
    out_frame->msg_type = (uint8_t)((in_wire[1] >> 4) & 0x0Fu);
    out_frame->frag_idx = (uint8_t)(in_wire[1] & 0x0Fu);
    out_frame->src_id = in_wire[2];
    out_frame->dst_id = in_wire[3];
    out_frame->seq_nonce = ghost_load32_le(in_wire + 4);
    out_frame->payload_len = pt[0];
    memset(out_frame->payload, 0, sizeof(out_frame->payload));
    if(out_frame->payload_len > 0u) {
        memcpy(out_frame->payload, pt + 1, out_frame->payload_len);
    }
    return true;
}

/* ==================== Structured Payloads ==================== */

static size_t ghost_strnlen(const char* s, size_t max_len) {
    size_t n = 0u;
    while(n < max_len && s[n] != '\0')
        n++;
    return n;
}

uint8_t ghost_beacon_encode(const ghost_beacon_t* b, uint8_t out[GHOST_FRAG_DATA_MAX]) {
    memset(out, 0, GHOST_FRAG_DATA_MAX);
    out[0] = b->device_kind;
    out[1] = b->tx_power;
    out[2] = (uint8_t)(b->caps_mask & 0xFFu);
    out[3] = (uint8_t)((b->caps_mask >> 8) & 0xFFu);
    ghost_store32_le(out + 4, b->uptime_s);
    size_t clen = ghost_strnlen(b->callsign, 11u);
    memcpy(out + 8, b->callsign, clen);
    return (uint8_t)(8u + clen);
}

bool ghost_beacon_decode(const uint8_t* in, uint8_t len, ghost_beacon_t* out) {
    if(!in || !out || len < 8u || len > GHOST_FRAG_DATA_MAX) return false;
    memset(out, 0, sizeof(*out));
    out->device_kind = in[0];
    out->tx_power = in[1];
    out->caps_mask = (uint16_t)in[2] | ((uint16_t)in[3] << 8);
    out->uptime_s = ghost_load32_le(in + 4);
    size_t clen = (size_t)(len - 8u);
    if(clen > 11u) clen = 11u;
    memcpy(out->callsign, in + 8, clen);
    out->callsign[clen] = '\0';
    return true;
}

uint8_t ghost_ack_encode(const ghost_ack_t* a, uint8_t out[GHOST_FRAG_DATA_MAX]) {
    ghost_store32_le(out, a->acked_seq);
    out[4] = (uint8_t)(a->frag_mask & 0xFFu);
    out[5] = (uint8_t)((a->frag_mask >> 8) & 0xFFu);
    out[6] = a->rx_hint;
    out[7] = a->status;
    return 8u;
}

bool ghost_ack_decode(const uint8_t* in, uint8_t len, ghost_ack_t* out) {
    if(!in || !out || len < 8u) return false;
    out->acked_seq = ghost_load32_le(in);
    out->frag_mask = (uint16_t)in[4] | ((uint16_t)in[5] << 8);
    out->rx_hint = in[6];
    out->status = in[7];
    return true;
}

uint8_t
    ghost_airbridge_cmd_encode(const ghost_airbridge_cmd_t* cmd, uint8_t out[GHOST_FRAG_DATA_MAX]) {
    uint8_t alen = (cmd->arg_len > 16u) ? 16u : cmd->arg_len;
    out[0] = cmd->subsys;
    out[1] = cmd->action_id;
    out[2] = alen;
    if(alen > 0u) memcpy(out + 3, cmd->args, alen);
    return (uint8_t)(3u + alen);
}

bool ghost_airbridge_cmd_decode(const uint8_t* in, uint8_t len, ghost_airbridge_cmd_t* out) {
    if(!in || !out || len < 3u) return false;
    uint8_t alen = in[2];
    if(alen > 16u || (uint8_t)(3u + alen) > len) return false;
    memset(out, 0, sizeof(*out));
    out->subsys = in[0];
    out->action_id = in[1];
    out->arg_len = alen;
    if(alen > 0u) memcpy(out->args, in + 3, alen);
    return true;
}

uint8_t ghost_airbridge_resp_encode(
    const ghost_airbridge_resp_t* resp,
    uint8_t out[GHOST_FRAG_DATA_MAX]) {
    uint8_t dlen = (resp->detail_len > 13u) ? 13u : resp->detail_len;
    ghost_store32_le(out, resp->cmd_seq);
    out[4] = resp->status;
    out[5] = dlen;
    if(dlen > 0u) memcpy(out + 6, resp->detail, dlen);
    return (uint8_t)(6u + dlen);
}

bool ghost_airbridge_resp_decode(const uint8_t* in, uint8_t len, ghost_airbridge_resp_t* out) {
    if(!in || !out || len < 6u) return false;
    uint8_t dlen = in[5];
    if(dlen > 13u || (uint8_t)(6u + dlen) > len) return false;
    memset(out, 0, sizeof(*out));
    out->cmd_seq = ghost_load32_le(in);
    out->status = in[4];
    out->detail_len = dlen;
    if(dlen > 0u) memcpy(out->detail, in + 6, dlen);
    return true;
}

/* ==================== Replay Cache ==================== */

void ghost_replay_init(ghost_replay_cache_t* cache) {
    memset(cache, 0, sizeof(*cache));
}

bool ghost_replay_check_and_add(
    ghost_replay_cache_t* cache,
    uint8_t src_id,
    uint32_t seq_nonce,
    uint8_t frag_idx) {
    for(uint8_t i = 0; i < cache->count; i++) {
        const ghost_replay_entry_t* e = &cache->entries[i];
        if(e->src_id == src_id && e->seq_nonce == seq_nonce && e->frag_idx == frag_idx) {
            return false; /* Duplicate / replay */
        }
    }
    cache->entries[cache->write_idx].src_id = src_id;
    cache->entries[cache->write_idx].seq_nonce = seq_nonce;
    cache->entries[cache->write_idx].frag_idx = frag_idx;
    cache->write_idx = (uint8_t)((cache->write_idx + 1u) % GHOST_REPLAY_CACHE_SIZE);
    if(cache->count < GHOST_REPLAY_CACHE_SIZE) {
        cache->count++;
    }
    return true;
}

/* ==================== Multi-Fragment Reassembler ==================== */

void ghost_reasm_init(ghost_reassembler_t* reasm) {
    memset(reasm, 0, sizeof(*reasm));
}

void ghost_reasm_expire(ghost_reassembler_t* reasm, uint32_t now_ms) {
    for(size_t i = 0; i < GHOST_REASM_SLOTS; i++) {
        if(reasm->slots[i].active &&
           (uint32_t)(now_ms - reasm->slots[i].last_rx_ms) > GHOST_REASM_TIMEOUT_MS) {
            reasm->slots[i].active = false;
        }
    }
}

bool ghost_reasm_push(
    ghost_reassembler_t* reasm,
    const ghost_frame_t* frame,
    uint32_t now_ms,
    uint8_t* out_buf,
    size_t out_cap,
    size_t* out_len) {
    if(!reasm || !frame || !out_buf || !out_len) return false;
    if(frame->frag_idx >= GHOST_MAX_FRAGS) return false;

    /* Fast path: single-fragment message */
    if(frame->frag_idx == 0u && (frame->flags & GHOST_FLAG_MORE_FRAGS) == 0u) {
        size_t n = frame->payload_len;
        if(n > out_cap) n = out_cap;
        if(n > 0u) memcpy(out_buf, frame->payload, n);
        *out_len = n;
        return true;
    }

    ghost_reasm_expire(reasm, now_ms);

    /* Find existing slot for (src_id, seq_nonce) or allocate one */
    ghost_reasm_slot_t* slot = NULL;
    ghost_reasm_slot_t* free_slot = NULL;
    ghost_reasm_slot_t* oldest = &reasm->slots[0];

    for(size_t i = 0; i < GHOST_REASM_SLOTS; i++) {
        ghost_reasm_slot_t* s = &reasm->slots[i];
        if(s->active && s->src_id == frame->src_id && s->base_seq == frame->seq_nonce &&
           s->msg_type == frame->msg_type) {
            slot = s;
            break;
        }
        if(!s->active && !free_slot) {
            free_slot = s;
        }
        if(s->active && (int32_t)(s->last_rx_ms - oldest->last_rx_ms) < 0) {
            oldest = s;
        }
    }

    if(!slot) {
        slot = free_slot ? free_slot : oldest;
        memset(slot, 0, sizeof(*slot));
        slot->active = true;
        slot->src_id = frame->src_id;
        slot->dst_id = frame->dst_id;
        slot->msg_type = frame->msg_type;
        slot->flags = frame->flags;
        slot->base_seq = frame->seq_nonce;
    }

    slot->last_rx_ms = now_ms;
    slot->frag_lens[frame->frag_idx] = frame->payload_len;
    if(frame->payload_len > 0u) {
        memcpy(slot->data[frame->frag_idx], frame->payload, frame->payload_len);
    }
    slot->received_mask |= (uint16_t)(1u << frame->frag_idx);

    if((frame->flags & GHOST_FLAG_MORE_FRAGS) == 0u) {
        slot->total_frags = (uint8_t)(frame->frag_idx + 1u);
    }

    if(slot->total_frags > 0u) {
        uint16_t want_mask = (uint16_t)((1u << slot->total_frags) - 1u);
        if((slot->received_mask & want_mask) == want_mask) {
            size_t pos = 0u;
            for(uint8_t f = 0; f < slot->total_frags; f++) {
                size_t flen = slot->frag_lens[f];
                if(pos + flen > out_cap) flen = (out_cap > pos) ? (out_cap - pos) : 0u;
                if(flen > 0u) {
                    memcpy(out_buf + pos, slot->data[f], flen);
                    pos += flen;
                }
            }
            slot->active = false;
            *out_len = pos;
            return true;
        }
    }
    return false;
}
