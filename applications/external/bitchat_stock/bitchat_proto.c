#include "bitchat_proto.h"
#include "crypto/inflate_tiny.h"

#include <stdio.h>
#include "bitchat_utf8.h"

#include <stdlib.h>
#include <string.h>

static uint16_t rd_be16(const uint8_t* p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t rd_be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) |
           (uint32_t)p[3];
}

static uint64_t rd_be64(const uint8_t* p) {
    return ((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48) | ((uint64_t)p[2] << 40) |
           ((uint64_t)p[3] << 32) | ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16) |
           ((uint64_t)p[6] << 8) | (uint64_t)p[7];
}

static void wr_be16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFF);
}

static void wr_be64(uint8_t* p, uint64_t v) {
    p[0] = (uint8_t)(v >> 56);
    p[1] = (uint8_t)(v >> 48);
    p[2] = (uint8_t)(v >> 40);
    p[3] = (uint8_t)(v >> 32);
    p[4] = (uint8_t)(v >> 24);
    p[5] = (uint8_t)(v >> 16);
    p[6] = (uint8_t)(v >> 8);
    p[7] = (uint8_t)(v & 0xFF);
}

void bitchat_peer_id_from_noise_pub(
    const uint8_t noise_pub[X25519_KEY_SIZE],
    uint8_t out_peer_id[BITCHAT_PEER_ID_SIZE]) {
    uint8_t digest[SHA256_DIGEST_SIZE];
    bc_sha256(noise_pub, X25519_KEY_SIZE, digest);
    memcpy(out_peer_id, digest, BITCHAT_PEER_ID_SIZE);
}

void bitchat_identity_init(
    BitchatIdentity* id,
    const uint8_t ed_seed[ED25519_SEED_SIZE],
    const uint8_t noise_priv[X25519_KEY_SIZE],
    const char* nickname) {
    memset(id, 0, sizeof(*id));
    memcpy(id->ed_seed, ed_seed, ED25519_SEED_SIZE);
    bc_ed25519_public_key(id->ed_pub, id->ed_seed);
    memcpy(id->noise_priv, noise_priv, X25519_KEY_SIZE);
    bc_x25519_public_key(id->noise_pub, id->noise_priv);
    bitchat_peer_id_from_noise_pub(id->noise_pub, id->peer_id);

    const char* nick = (nickname && nickname[0] != '\0') ? nickname : "flipper";
    bitchat_utf8_truncate_bytes(nick, BITCHAT_MAX_NICKNAME, id->nickname, sizeof(id->nickname));
}

/* =========================================================================
 * PKCS#7 Padding (matches permissionlesstech/bitchat MessagePadding.swift)
 * ========================================================================= */

size_t bitchat_padding_signing_block_size(size_t data_size) {
    static const size_t blocks[4] = {256, 512, 1024, 2048};
    size_t total = data_size + 16;
    for(size_t i = 0; i < 4; i++) {
        if(total <= blocks[i]) return blocks[i];
    }
    return data_size;
}

size_t bitchat_padding_optimal_block_size(size_t data_size) {
    static const size_t blocks[8] = {256, 512, 768, 1024, 1280, 1536, 1792, 2048};
    for(size_t i = 0; i < 8; i++) {
        if(data_size <= blocks[i]) return blocks[i];
    }
    return data_size;
}

size_t bitchat_padding_pad(uint8_t* buf, size_t len, size_t target_size, size_t cap) {
    if(len >= target_size || target_size > cap) return len;
    size_t needed = target_size - len;
    if(needed == 0 || needed > 255) return len;
    memset(buf + len, (uint8_t)needed, needed);
    return target_size;
}

bool bitchat_padding_unpad_len(const uint8_t* data, size_t len, size_t* out_unpadded_len) {
    if(len == 0) return false;
    uint8_t pad = data[len - 1];
    if(pad == 0 || (size_t)pad > len) return false;
    size_t start = len - (size_t)pad;
    for(size_t i = start; i < len; i++) {
        if(data[i] != pad) return false;
    }
    *out_unpadded_len = start;
    return true;
}

/* =========================================================================
 * Wire Encode / Decode
 * ========================================================================= */

static size_t packet_encode_internal(
    const BitchatPacket* pkt,
    bool force_unsigned_v1,
    bool apply_padding,
    uint8_t* out,
    size_t out_cap) {
    if(!pkt || !out) return 0;
    uint8_t ver = force_unsigned_v1 ?
                      BITCHAT_PROTO_VERSION_1 :
                      ((pkt->version == 0) ? BITCHAT_PROTO_VERSION_1 : pkt->version);
    if(ver != BITCHAT_PROTO_VERSION_1) return 0;
    if(pkt->payload_len > BITCHAT_MAX_PAYLOAD) return 0;

    uint8_t ttl = force_unsigned_v1 ? 0 : pkt->ttl;
    bool has_sig = force_unsigned_v1 ? false : pkt->has_signature;
    bool is_rsr = force_unsigned_v1 ? false : pkt->is_rsr;

    size_t total = BITCHAT_HEADER_SIZE_V1 + BITCHAT_PEER_ID_SIZE;
    if(pkt->has_recipient) total += BITCHAT_PEER_ID_SIZE;
    total += pkt->payload_len;
    if(has_sig) total += BITCHAT_SIG_SIZE;
    if(total > out_cap) return 0;

    uint8_t flags = 0;
    if(pkt->has_recipient) flags |= BITCHAT_FLAG_HAS_RECIPIENT;
    if(has_sig) flags |= BITCHAT_FLAG_HAS_SIGNATURE;
    if(pkt->is_compressed) flags |= BITCHAT_FLAG_IS_COMPRESSED;
    if(is_rsr) flags |= BITCHAT_FLAG_IS_RSR;

    size_t pos = 0;
    out[pos++] = ver;
    out[pos++] = pkt->type;
    out[pos++] = ttl;
    wr_be64(out + pos, pkt->timestamp_ms);
    pos += 8;
    out[pos++] = flags;
    wr_be16(out + pos, pkt->payload_len);
    pos += 2;

    memcpy(out + pos, pkt->sender_id, BITCHAT_PEER_ID_SIZE);
    pos += BITCHAT_PEER_ID_SIZE;

    if(pkt->has_recipient) {
        memcpy(out + pos, pkt->recipient_id, BITCHAT_PEER_ID_SIZE);
        pos += BITCHAT_PEER_ID_SIZE;
    }

    if(pkt->payload_len > 0) {
        memcpy(out + pos, pkt->payload, pkt->payload_len);
        pos += pkt->payload_len;
    }

    if(has_sig) {
        memcpy(out + pos, pkt->signature, BITCHAT_SIG_SIZE);
        pos += BITCHAT_SIG_SIZE;
    }

    if(apply_padding) {
        size_t opt = bitchat_padding_optimal_block_size(pos);
        pos = bitchat_padding_pad(out, pos, opt, out_cap);
    }

    return pos;
}

size_t bitchat_packet_encode(
    const BitchatPacket* pkt,
    bool apply_padding,
    uint8_t* out,
    size_t out_cap) {
    return packet_encode_internal(pkt, false, apply_padding, out, out_cap);
}

static bool decode_core(const uint8_t* data, size_t len, BitchatPacket* out) {
    if(len < BITCHAT_HEADER_SIZE_V1 + BITCHAT_PEER_ID_SIZE) return false;

    uint8_t ver = data[0];
    if(ver != BITCHAT_PROTO_VERSION_1 && ver != BITCHAT_PROTO_VERSION_2) return false;
    size_t hdr_size = (ver == BITCHAT_PROTO_VERSION_2) ? BITCHAT_HEADER_SIZE_V2 :
                                                         BITCHAT_HEADER_SIZE_V1;
    if(len < hdr_size + BITCHAT_PEER_ID_SIZE) return false;

    uint8_t type = data[1];
    uint8_t ttl = data[2];
    uint64_t ts = rd_be64(data + 3);
    uint8_t flags = data[11];

    uint32_t payload_len = (ver == BITCHAT_PROTO_VERSION_2) ? rd_be32(data + 12) :
                                                              rd_be16(data + 12);
    if(payload_len > BITCHAT_MAX_PAYLOAD) return false;

    bool has_recip = (flags & BITCHAT_FLAG_HAS_RECIPIENT) != 0;
    bool has_sig = (flags & BITCHAT_FLAG_HAS_SIGNATURE) != 0;
    bool is_comp = (flags & BITCHAT_FLAG_IS_COMPRESSED) != 0;
    bool has_route = (ver >= BITCHAT_PROTO_VERSION_2) && ((flags & BITCHAT_FLAG_HAS_ROUTE) != 0);
    bool is_rsr = (flags & BITCHAT_FLAG_IS_RSR) != 0;

    size_t pos = hdr_size;
    const uint8_t* sender_ptr = data + pos;
    pos += BITCHAT_PEER_ID_SIZE;

    const uint8_t* recip_ptr = NULL;
    if(has_recip) {
        if(pos + BITCHAT_PEER_ID_SIZE > len) return false;
        recip_ptr = data + pos;
        pos += BITCHAT_PEER_ID_SIZE;
    }

    if(has_route) {
        if(pos >= len) return false;
        uint8_t route_count = data[pos++];
        size_t route_bytes = (size_t)route_count * BITCHAT_PEER_ID_SIZE;
        if(pos + route_bytes > len) return false;
        pos += route_bytes;
    }

    if(pos + payload_len > len) return false;
    const uint8_t* payload_ptr = data + pos;
    pos += payload_len;

    const uint8_t* sig_ptr = NULL;
    if(has_sig) {
        if(pos + BITCHAT_SIG_SIZE > len) return false;
        sig_ptr = data + pos;
        pos += BITCHAT_SIG_SIZE;
    }

    if(pos != len) return false;

    memset(out, 0, sizeof(*out));
    out->version = ver;
    out->type = type;
    out->ttl = ttl;
    out->timestamp_ms = ts;
    out->flags = flags;
    memcpy(out->sender_id, sender_ptr, BITCHAT_PEER_ID_SIZE);
    out->has_recipient = has_recip;
    if(has_recip) memcpy(out->recipient_id, recip_ptr, BITCHAT_PEER_ID_SIZE);
    out->has_signature = has_sig;
    if(has_sig) memcpy(out->signature, sig_ptr, BITCHAT_SIG_SIZE);
    out->is_compressed = is_comp;
    out->is_rsr = is_rsr;
    if(is_comp) {
        size_t orig_len_bytes = (ver == BITCHAT_PROTO_VERSION_2) ? 4 : 2;
        if(payload_len <= orig_len_bytes) return false;
        uint32_t orig_size = (ver == BITCHAT_PROTO_VERSION_2) ? rd_be32(payload_ptr) :
                                                                (uint32_t)rd_be16(payload_ptr);
        size_t comp_len = payload_len - orig_len_bytes;
        if(orig_size == 0 || orig_size > BITCHAT_MAX_PAYLOAD) return false;
        /* Cap expansion ratio to defend against zip bombs */
        if((uint64_t)orig_size > (uint64_t)comp_len * 100ULL) return false;
        if(!bc_inflate_exact(
               payload_ptr + orig_len_bytes, comp_len, out->payload, (size_t)orig_size)) {
            return false;
        }
        out->payload_len = (uint16_t)orig_size;
    } else {
        out->payload_len = (uint16_t)payload_len;
        if(payload_len > 0) memcpy(out->payload, payload_ptr, payload_len);
    }
    return true;
}

bool bitchat_packet_decode(const uint8_t* data, size_t len, BitchatPacket* out_pkt) {
    if(!data || !out_pkt || len == 0) return false;
    if(decode_core(data, len, out_pkt)) return true;

    size_t unpadded = 0;
    if(!bitchat_padding_unpad_len(data, len, &unpadded)) return false;
    return decode_core(data, unpadded, out_pkt);
}

/* =========================================================================
 * Signing & Verification
 * ========================================================================= */

static size_t encode_unsigned_for_signing(const BitchatPacket* pkt, uint8_t* buf, size_t buf_cap) {
    return packet_encode_internal(pkt, true, false, buf, buf_cap);
}

#define BITCHAT_PREIMAGE_CAP 2048

bool bitchat_packet_sign(BitchatPacket* pkt, const BitchatIdentity* id) {
    if(!pkt || !id) return false;
    uint8_t* preimage = malloc(BITCHAT_PREIMAGE_CAP);
    if(!preimage) return false;

    size_t raw_len = encode_unsigned_for_signing(pkt, preimage, BITCHAT_PREIMAGE_CAP);
    if(raw_len == 0) {
        free(preimage);
        return false;
    }

    size_t target = bitchat_padding_signing_block_size(raw_len);
    size_t padded_len = bitchat_padding_pad(preimage, raw_len, target, BITCHAT_PREIMAGE_CAP);

    bc_ed25519_sign(pkt->signature, preimage, padded_len, id->ed_seed, id->ed_pub);
    free(preimage);
    pkt->has_signature = true;
    return true;
}

bool bitchat_packet_verify(const BitchatPacket* pkt, const uint8_t sign_pub[ED25519_PUBKEY_SIZE]) {
    if(!pkt || !sign_pub || !pkt->has_signature) return false;
    if(pkt->version != BITCHAT_PROTO_VERSION_1) return false;

    uint8_t* preimage = malloc(BITCHAT_PREIMAGE_CAP);
    if(!preimage) return false;

    size_t raw_len = encode_unsigned_for_signing(pkt, preimage, BITCHAT_PREIMAGE_CAP);
    if(raw_len == 0) {
        free(preimage);
        return false;
    }

    bool ok = false;

    /* 1. Standard signingBlockSize preimage (iOS 1.x / 2.2+ & Android) */
    size_t sign_sz = bitchat_padding_signing_block_size(raw_len);
    size_t len1 = bitchat_padding_pad(preimage, raw_len, sign_sz, BITCHAT_PREIMAGE_CAP);
    if(bc_ed25519_verify(pkt->signature, preimage, len1, sign_pub)) {
        ok = true;
    }

    /* 2. Wire-padded optimalBlockSize preimage (iOS 2.0.0 / 2.1.0 compatibility) */
    if(!ok) {
        size_t wire_sz = bitchat_padding_optimal_block_size(raw_len);
        if(wire_sz != sign_sz) {
            size_t len2 = bitchat_padding_pad(preimage, raw_len, wire_sz, BITCHAT_PREIMAGE_CAP);
            if(len2 != len1 && bc_ed25519_verify(pkt->signature, preimage, len2, sign_pub)) {
                ok = true;
            }
        }
    }

    /* 3. Unpadded fallback */
    if(!ok && len1 != raw_len && bc_ed25519_verify(pkt->signature, preimage, raw_len, sign_pub)) {
        ok = true;
    }

    free(preimage);
    return ok;
}

/* =========================================================================
 * ANNOUNCE TLV Encode / Decode
 * ========================================================================= */

size_t bitchat_announce_encode(const BitchatAnnounce* ann, uint8_t* out, size_t out_cap) {
    if(!ann || !out) return 0;
    size_t nlen = strlen(ann->nickname);
    if(nlen == 0 || nlen > BITCHAT_MAX_NICKNAME) return 0;

    size_t need = (2 + nlen) + (2 + X25519_KEY_SIZE) + (2 + ED25519_PUBKEY_SIZE);
    if(need > out_cap) return 0;

    size_t pos = 0;
    out[pos++] = BITCHAT_TLV_NICKNAME;
    out[pos++] = (uint8_t)nlen;
    memcpy(out + pos, ann->nickname, nlen);
    pos += nlen;

    out[pos++] = BITCHAT_TLV_NOISE_PUB;
    out[pos++] = X25519_KEY_SIZE;
    memcpy(out + pos, ann->noise_pub, X25519_KEY_SIZE);
    pos += X25519_KEY_SIZE;

    out[pos++] = BITCHAT_TLV_SIGN_PUB;
    out[pos++] = ED25519_PUBKEY_SIZE;
    memcpy(out + pos, ann->sign_pub, ED25519_PUBKEY_SIZE);
    pos += ED25519_PUBKEY_SIZE;

    return pos;
}

bool bitchat_announce_decode(const uint8_t* data, size_t len, BitchatAnnounce* out_ann) {
    if(!data || !out_ann || len == 0) return false;
    memset(out_ann, 0, sizeof(*out_ann));

    bool got_nick = false;
    bool got_noise = false;
    bool got_sign = false;
    size_t pos = 0;

    while(pos + 2 <= len) {
        uint8_t t = data[pos++];
        uint8_t l = data[pos++];
        if(pos + l > len) return false;

        if(t == BITCHAT_TLV_NICKNAME && l > 0) {
            char raw_nick[256];
            memcpy(raw_nick, data + pos, l);
            raw_nick[l] = '\0';
            bitchat_utf8_truncate_bytes(
                raw_nick, BITCHAT_MAX_NICKNAME, out_ann->nickname, sizeof(out_ann->nickname));
            bitchat_utf8_sanitize_inplace(out_ann->nickname);
            got_nick = true;
        } else if(t == BITCHAT_TLV_NOISE_PUB && l == X25519_KEY_SIZE) {
            memcpy(out_ann->noise_pub, data + pos, X25519_KEY_SIZE);
            got_noise = true;
        } else if(t == BITCHAT_TLV_SIGN_PUB && l == ED25519_PUBKEY_SIZE) {
            memcpy(out_ann->sign_pub, data + pos, ED25519_PUBKEY_SIZE);
            got_sign = true;
        }
        pos += l;
    }

    return got_nick && got_noise && got_sign;
}

/* =========================================================================
 * High-Level Signed Packet Builders
 * ========================================================================= */

bool bitchat_build_announce(
    const BitchatIdentity* id,
    uint64_t timestamp_ms,
    BitchatPacket* out_pkt) {
    if(!id || !out_pkt) return false;
    BitchatAnnounce ann;
    memset(&ann, 0, sizeof(ann));
    memcpy(ann.nickname, id->nickname, BITCHAT_MAX_NICKNAME);
    ann.nickname[BITCHAT_MAX_NICKNAME] = '\0';
    memcpy(ann.noise_pub, id->noise_pub, X25519_KEY_SIZE);
    memcpy(ann.sign_pub, id->ed_pub, ED25519_PUBKEY_SIZE);

    memset(out_pkt, 0, sizeof(*out_pkt));
    out_pkt->version = BITCHAT_PROTO_VERSION_1;
    out_pkt->type = BITCHAT_TYPE_ANNOUNCE;
    out_pkt->ttl = BITCHAT_TTL_DEFAULT;
    out_pkt->timestamp_ms = timestamp_ms;
    memcpy(out_pkt->sender_id, id->peer_id, BITCHAT_PEER_ID_SIZE);

    size_t plen = bitchat_announce_encode(&ann, out_pkt->payload, sizeof(out_pkt->payload));
    if(plen == 0) return false;
    out_pkt->payload_len = (uint16_t)plen;
    return bitchat_packet_sign(out_pkt, id);
}

bool bitchat_build_message(
    const BitchatIdentity* id,
    uint64_t timestamp_ms,
    const char* text,
    BitchatPacket* out_pkt) {
    if(!id || !text || !out_pkt) return false;
    size_t tlen = strlen(text);
    if(tlen == 0 || tlen > BITCHAT_MAX_PAYLOAD) return false;

    memset(out_pkt, 0, sizeof(*out_pkt));
    out_pkt->version = BITCHAT_PROTO_VERSION_1;
    out_pkt->type = BITCHAT_TYPE_MESSAGE;
    out_pkt->ttl = BITCHAT_TTL_DEFAULT;
    out_pkt->timestamp_ms = timestamp_ms;
    memcpy(out_pkt->sender_id, id->peer_id, BITCHAT_PEER_ID_SIZE);
    memcpy(out_pkt->payload, text, tlen);
    out_pkt->payload_len = (uint16_t)tlen;
    return bitchat_packet_sign(out_pkt, id);
}

bool bitchat_build_leave(const BitchatIdentity* id, uint64_t timestamp_ms, BitchatPacket* out_pkt) {
    if(!id || !out_pkt) return false;

    memset(out_pkt, 0, sizeof(*out_pkt));
    out_pkt->version = BITCHAT_PROTO_VERSION_1;
    out_pkt->type = BITCHAT_TYPE_LEAVE;
    out_pkt->ttl = BITCHAT_TTL_DEFAULT;
    out_pkt->timestamp_ms = timestamp_ms;
    memcpy(out_pkt->sender_id, id->peer_id, BITCHAT_PEER_ID_SIZE);
    out_pkt->payload_len = 0;
    return bitchat_packet_sign(out_pkt, id);
}

/* =========================================================================
 * Deduplication Ring Buffer
 * ========================================================================= */

void bitchat_dedup_init(BitchatDedup* d) {
    memset(d, 0, sizeof(*d));
}

static uint64_t dedup_hash_packet(const BitchatPacket* pkt) {
    /* FNV-1a 64-bit over (type, timestamp_ms, sender_id, payload) */
    uint64_t h = 14695981039346656037ULL;
    h ^= pkt->type;
    h *= 1099511628211ULL;
    for(int i = 0; i < 8; i++) {
        h ^= (uint8_t)(pkt->timestamp_ms >> (i * 8));
        h *= 1099511628211ULL;
    }
    for(int i = 0; i < BITCHAT_PEER_ID_SIZE; i++) {
        h ^= pkt->sender_id[i];
        h *= 1099511628211ULL;
    }
    for(uint16_t i = 0; i < pkt->payload_len; i++) {
        h ^= pkt->payload[i];
        h *= 1099511628211ULL;
    }
    return h;
}

bool bitchat_dedup_check_and_add(BitchatDedup* d, const BitchatPacket* pkt) {
    if(!d || !pkt) return false;
    uint64_t h = dedup_hash_packet(pkt);
    for(uint8_t i = 0; i < d->count; i++) {
        if(d->hashes[i] == h) return false;
    }
    d->hashes[d->head] = h;
    d->head = (uint8_t)((d->head + 1) % BITCHAT_DEDUP_SLOTS);
    if(d->count < BITCHAT_DEDUP_SLOTS) d->count++;
    return true;
}

/* =========================================================================
 * Fragmentation & Reassembly
 * ========================================================================= */

void bitchat_frag_init(BitchatFragTable* tbl) {
    memset(tbl, 0, sizeof(*tbl));
}

bool bitchat_frag_feed(
    BitchatFragTable* tbl,
    const BitchatPacket* frag_pkt,
    uint64_t now_ms,
    uint8_t* out_wire,
    size_t out_cap,
    size_t* out_len) {
    if(!tbl || !frag_pkt || !out_wire || !out_len) return false;
    if(frag_pkt->type != BITCHAT_TYPE_FRAGMENT) return false;
    if(frag_pkt->payload_len <= BITCHAT_FRAG_HEADER_LEN) return false;

    const uint8_t* p = frag_pkt->payload;
    uint16_t index = rd_be16(p + 8);
    uint16_t total = rd_be16(p + 10);
    uint8_t orig_type = p[12];
    const uint8_t* chunk = p + BITCHAT_FRAG_HEADER_LEN;
    uint16_t chunk_len = (uint16_t)(frag_pkt->payload_len - BITCHAT_FRAG_HEADER_LEN);

    if(total == 0 || total > BITCHAT_FRAG_MAX_TOTAL || index >= total || chunk_len == 0) {
        return false;
    }

    /* Expire stale slots (> 30 s) and find matching or free slot */
    BitchatFragSlot* slot = NULL;
    BitchatFragSlot* oldest = &tbl->slots[0];
    for(size_t i = 0; i < BITCHAT_FRAG_SLOTS; i++) {
        BitchatFragSlot* s = &tbl->slots[i];
        if(s->active && now_ms > s->started_ms && (now_ms - s->started_ms) > 30000ULL) {
            s->active = false;
        }
        if(s->active && memcmp(s->sender_id, frag_pkt->sender_id, BITCHAT_PEER_ID_SIZE) == 0 &&
           memcmp(s->frag_id, p, 8) == 0) {
            slot = s;
            break;
        }
        if(!s->active && !slot) {
            slot = s;
        }
        if(s->active && s->started_ms < oldest->started_ms) {
            oldest = s;
        }
    }

    if(!slot) {
        slot = oldest;
        slot->active = false;
    }

    if(!slot->active) {
        memset(slot, 0, sizeof(*slot));
        slot->active = true;
        memcpy(slot->sender_id, frag_pkt->sender_id, BITCHAT_PEER_ID_SIZE);
        memcpy(slot->frag_id, p, 8);
        slot->orig_type = orig_type;
        slot->total = total;
        slot->started_ms = now_ms;
    }

    if(slot->total != total) return false;
    uint16_t bit = (uint16_t)(1U << index);
    if((slot->received_mask & bit) != 0) return false;
    if((size_t)slot->used + chunk_len > BITCHAT_FRAG_MAX_BUF) {
        slot->active = false;
        return false;
    }

    slot->chunk_off[index] = slot->used;
    slot->chunk_len[index] = chunk_len;
    memcpy(slot->buf + slot->used, chunk, chunk_len);
    slot->used = (uint16_t)(slot->used + chunk_len);
    slot->received_mask |= bit;

    uint16_t full_mask = (uint16_t)((1U << total) - 1U);
    if(slot->received_mask != full_mask) return false;

    /* Reassemble in index order 0..total-1 */
    size_t pos = 0;
    for(uint16_t i = 0; i < total; i++) {
        if(pos + slot->chunk_len[i] > out_cap) {
            slot->active = false;
            return false;
        }
        memcpy(out_wire + pos, slot->buf + slot->chunk_off[i], slot->chunk_len[i]);
        pos += slot->chunk_len[i];
    }

    slot->active = false;
    *out_len = pos;
    return true;
}

bool bitchat_frag_split(
    const uint8_t sender_id[BITCHAT_PEER_ID_SIZE],
    uint8_t orig_type,
    uint64_t timestamp_ms,
    const uint8_t frag_id[8],
    const uint8_t* wire,
    size_t wire_len,
    size_t max_wire_len,
    BitchatFragEmitFn emit,
    void* ctx) {
    if(!sender_id || !frag_id || !wire || wire_len == 0 || !emit) return false;
    const size_t overhead =
        BITCHAT_HEADER_SIZE_V1 + BITCHAT_PEER_ID_SIZE + BITCHAT_FRAG_HEADER_LEN;
    if(max_wire_len <= overhead) return false;
    size_t chunk_cap = max_wire_len - overhead;
    if(chunk_cap > BITCHAT_MAX_PAYLOAD - BITCHAT_FRAG_HEADER_LEN) {
        chunk_cap = BITCHAT_MAX_PAYLOAD - BITCHAT_FRAG_HEADER_LEN;
    }

    size_t total = (wire_len + chunk_cap - 1) / chunk_cap;
    if(total == 0 || total > BITCHAT_FRAG_MAX_TOTAL) return false;

    typedef struct {
        BitchatPacket fpkt;
        uint8_t fwire[BITCHAT_MAX_PACKET_WIRE];
    } FragSplitScratch;

    FragSplitScratch* sc = malloc(sizeof(FragSplitScratch));
    if(!sc) return false;

    bool ok = true;
    for(size_t idx = 0; idx < total; idx++) {
        size_t off = idx * chunk_cap;
        size_t clen = wire_len - off;
        if(clen > chunk_cap) clen = chunk_cap;

        memset(&sc->fpkt, 0, sizeof(sc->fpkt));
        sc->fpkt.version = BITCHAT_PROTO_VERSION_1;
        sc->fpkt.type = BITCHAT_TYPE_FRAGMENT;
        sc->fpkt.ttl = BITCHAT_TTL_DEFAULT;
        sc->fpkt.timestamp_ms = timestamp_ms;
        memcpy(sc->fpkt.sender_id, sender_id, BITCHAT_PEER_ID_SIZE);

        memcpy(sc->fpkt.payload, frag_id, 8);
        wr_be16(sc->fpkt.payload + 8, (uint16_t)idx);
        wr_be16(sc->fpkt.payload + 10, (uint16_t)total);
        sc->fpkt.payload[12] = orig_type;
        memcpy(sc->fpkt.payload + BITCHAT_FRAG_HEADER_LEN, wire + off, clen);
        sc->fpkt.payload_len = (uint16_t)(BITCHAT_FRAG_HEADER_LEN + clen);

        size_t wlen = bitchat_packet_encode(&sc->fpkt, false, sc->fwire, sizeof(sc->fwire));
        if(wlen == 0 || !emit(sc->fwire, wlen, ctx)) {
            ok = false;
            break;
        }
    }
    free(sc);
    return ok;
}

/* =========================================================================
 * Inbound GATT Stream Assembler (matches iOS NotificationStreamAssembler
 * & OpenUV Link::written / whole)
 * ========================================================================= */

int bitchat_expected_frame_len(const uint8_t* data, size_t len) {
    if(!data || len == 0) return 0;

    uint8_t ver = data[0];
    if(ver != BITCHAT_PROTO_VERSION_1 && ver != BITCHAT_PROTO_VERSION_2) return -1;

    size_t hdr_size = (ver == BITCHAT_PROTO_VERSION_2) ? BITCHAT_HEADER_SIZE_V2 :
                                                         BITCHAT_HEADER_SIZE_V1;
    size_t prefix = hdr_size + BITCHAT_PEER_ID_SIZE;
    if(len < prefix) return 0;

    uint8_t flags = data[11];
    uint32_t payload_len = (ver == BITCHAT_PROTO_VERSION_2) ? rd_be32(data + 12) :
                                                              rd_be16(data + 12);
    if(payload_len > BITCHAT_MAX_PAYLOAD) return -1;

    bool is_comp = (flags & BITCHAT_FLAG_IS_COMPRESSED) != 0;
    size_t len_field_sz = (ver == BITCHAT_PROTO_VERSION_2) ? 4 : 2;
    if(is_comp && payload_len < len_field_sz) return -1;

    bool has_recip = (flags & BITCHAT_FLAG_HAS_RECIPIENT) != 0;
    bool has_sig = (flags & BITCHAT_FLAG_HAS_SIGNATURE) != 0;
    bool has_route = (ver >= BITCHAT_PROTO_VERSION_2) && ((flags & BITCHAT_FLAG_HAS_ROUTE) != 0);

    size_t req = prefix + (has_recip ? BITCHAT_PEER_ID_SIZE : 0);
    if(has_route) {
        if(len <= req) return 0;
        uint8_t route_count = data[req];
        req += 1 + (size_t)route_count * BITCHAT_PEER_ID_SIZE;
    }

    size_t total = req + (size_t)payload_len + (has_sig ? BITCHAT_SIG_SIZE : 0);
    if(total > BITCHAT_MAX_PACKET_WIRE) return -1;
    return (int)total;
}

void bitchat_stream_init(BitchatStreamAssembler* st) {
    if(!st) return;
    memset(st, 0, sizeof(*st));
}

void bitchat_stream_reset(BitchatStreamAssembler* st) {
    if(!st) return;
    st->len = 0;
    st->pad_byte = 0;
    st->pad_rem = 0;
}

static void stream_drop_front(BitchatStreamAssembler* st, size_t n) {
    if(n >= st->len) {
        st->len = 0;
    } else if(n > 0) {
        memmove(st->buf, st->buf + n, st->len - n);
        st->len -= n;
    }
}

size_t bitchat_stream_feed(
    BitchatStreamAssembler* st,
    const uint8_t* chunk,
    size_t chunk_len,
    uint64_t now_ms,
    BitchatStreamFrameFn on_frame,
    void* ctx) {
    if(!st || !chunk || chunk_len == 0) return 0;

    if((st->len > 0 || st->pad_rem > 0) && now_ms > st->last_rx_ms &&
       (now_ms - st->last_rx_ms) > BITCHAT_STREAM_TIMEOUT_MS) {
        bitchat_stream_reset(st);
    }
    st->last_rx_ms = now_ms;

    /* Consume any remaining trailing PKCS#7 padding bytes from a previous split padded frame */
    while(st->pad_rem > 0 && chunk_len > 0) {
        if(chunk[0] == st->pad_byte) {
            chunk++;
            chunk_len--;
            st->pad_rem--;
        } else {
            /* Next packet started immediately without padding; abort pad skip */
            st->pad_rem = 0;
            st->pad_byte = 0;
            break;
        }
    }
    if(chunk_len == 0) return 0;

    if(chunk_len > BITCHAT_STREAM_BUF_CAP) {
        bitchat_stream_reset(st);
        return 0;
    }
    if(st->len + chunk_len > BITCHAT_STREAM_BUF_CAP) {
        st->len = 0;
    }

    memcpy(st->buf + st->len, chunk, chunk_len);
    st->len += chunk_len;

    size_t frames = 0;
    while(st->len > 0) {
        uint8_t first = st->buf[0];
        if(first != BITCHAT_PROTO_VERSION_1 && first != BITCHAT_PROTO_VERSION_2) {
            /* Check for leading PKCS#7 padding run (e.g. tail bytes after a padded frame) */
            if(first >= 3) {
                size_t pad = (size_t)first;
                size_t check = (st->len < pad) ? st->len : pad;
                bool all_match = true;
                for(size_t i = 1; i < check; i++) {
                    if(st->buf[i] != first) {
                        all_match = false;
                        break;
                    }
                }
                if(all_match) {
                    if(st->len < pad) {
                        /* Wait for the rest of this padding run */
                        break;
                    }
                    stream_drop_front(st, pad);
                    continue;
                }
            }
            /* Unexpected garbage byte: drop 1 byte and resynchronize */
            stream_drop_front(st, 1);
            continue;
        }

        int want = bitchat_expected_frame_len(st->buf, st->len);
        if(want == 0) {
            /* Need more bytes to determine frame length */
            break;
        }
        if(want < 0) {
            /* Invalid header despite version byte 1/2: drop 1 byte and resync */
            stream_drop_front(st, 1);
            continue;
        }
        if((size_t)want > st->len) {
            /* Frame is valid so far, wait for remaining bytes */
            break;
        }

        if(on_frame) {
            on_frame(st->buf, (size_t)want, ctx);
        }
        frames++;
        stream_drop_front(st, (size_t)want);

        /* Immediately consume trailing PKCS#7 padding that rounds this frame to a 256-byte block
         * (including 1-byte 0x01 or 2-byte 0x02 pads that would otherwise look like version bytes). */
        if(st->len > 0) {
            uint8_t p = st->buf[0];
            if(p >= 1 && (((size_t)want + (size_t)p) % 256U) == 0U) {
                size_t check = (st->len < (size_t)p) ? st->len : (size_t)p;
                bool all_match = true;
                for(size_t i = 1; i < check; i++) {
                    if(st->buf[i] != p) {
                        all_match = false;
                        break;
                    }
                }
                if(all_match) {
                    if(st->len >= (size_t)p) {
                        stream_drop_front(st, (size_t)p);
                    } else {
                        st->pad_byte = p;
                        st->pad_rem = (uint8_t)((size_t)p - st->len);
                        st->len = 0;
                    }
                }
            }
        }
    }

    return frames;
}

/* =========================================================================
 * Clock Sync
 * ========================================================================= */

uint64_t bitchat_clock_now_ms(uint32_t rtc_unix_sec, int64_t offset_ms) {
    int64_t base = (int64_t)rtc_unix_sec * 1000LL;
    int64_t adj = base + offset_ms;
    return (adj > 0) ? (uint64_t)adj : 0ULL;
}

bool bitchat_clock_observe_peer_ts(
    uint32_t rtc_unix_sec,
    uint64_t peer_ts_ms,
    int64_t* io_offset_ms) {
    if(!io_offset_ms) return false;
    /* Accept plausible peer timestamps between 2024-01-01 and 2036-01-01 */
    const uint64_t min_valid = 1704067200000ULL;
    const uint64_t max_valid = 2082758400000ULL;
    if(peer_ts_ms < min_valid || peer_ts_ms > max_valid) return false;

    uint64_t cur = bitchat_clock_now_ms(rtc_unix_sec, *io_offset_ms);
    int64_t diff = (int64_t)peer_ts_ms - (int64_t)cur;
    if(diff > 60000LL || diff < -60000LL) {
        *io_offset_ms = (int64_t)peer_ts_ms - ((int64_t)rtc_unix_sec * 1000LL);
        return true;
    }
    return false;
}

/* =========================================================================
 * Noise XX Handshake / Encrypted DM & PrivateMessagePacket TLV
 * ========================================================================= */

bool bitchat_build_noise_handshake(
    const BitchatIdentity* id,
    const uint8_t recipient_id[BITCHAT_PEER_ID_SIZE],
    uint64_t timestamp_ms,
    const uint8_t* hs_payload,
    size_t hs_len,
    BitchatPacket* out_pkt) {
    if(!id || !recipient_id || !hs_payload || hs_len == 0 || hs_len > BITCHAT_MAX_PAYLOAD ||
       !out_pkt) {
        return false;
    }
    memset(out_pkt, 0, sizeof(*out_pkt));
    out_pkt->version = BITCHAT_PROTO_VERSION_1;
    out_pkt->type = BITCHAT_TYPE_NOISE_HANDSHAKE;
    out_pkt->ttl = BITCHAT_TTL_DEFAULT;
    out_pkt->timestamp_ms = timestamp_ms;
    memcpy(out_pkt->sender_id, id->peer_id, BITCHAT_PEER_ID_SIZE);
    out_pkt->has_recipient = true;
    memcpy(out_pkt->recipient_id, recipient_id, BITCHAT_PEER_ID_SIZE);
    out_pkt->has_signature = false;
    memcpy(out_pkt->payload, hs_payload, hs_len);
    out_pkt->payload_len = (uint16_t)hs_len;
    return true;
}

bool bitchat_build_noise_encrypted(
    const BitchatIdentity* id,
    const uint8_t recipient_id[BITCHAT_PEER_ID_SIZE],
    uint64_t timestamp_ms,
    const uint8_t* ciphertext,
    size_t ciphertext_len,
    BitchatPacket* out_pkt) {
    if(!id || !recipient_id || !ciphertext || ciphertext_len == 0 ||
       ciphertext_len > BITCHAT_MAX_PAYLOAD || !out_pkt) {
        return false;
    }
    memset(out_pkt, 0, sizeof(*out_pkt));
    out_pkt->version = BITCHAT_PROTO_VERSION_1;
    out_pkt->type = BITCHAT_TYPE_NOISE_ENCRYPTED;
    out_pkt->ttl = BITCHAT_TTL_DEFAULT;
    out_pkt->timestamp_ms = timestamp_ms;
    memcpy(out_pkt->sender_id, id->peer_id, BITCHAT_PEER_ID_SIZE);
    out_pkt->has_recipient = true;
    memcpy(out_pkt->recipient_id, recipient_id, BITCHAT_PEER_ID_SIZE);
    out_pkt->has_signature = false;
    memcpy(out_pkt->payload, ciphertext, ciphertext_len);
    out_pkt->payload_len = (uint16_t)ciphertext_len;
    return true;
}

size_t bitchat_private_msg_encode(
    const char* msg_id,
    const char* content,
    uint8_t* out,
    size_t out_cap) {
    if(!msg_id || !content || !out) return 0;
    size_t id_len = strlen(msg_id);
    size_t ct_len = strlen(content);
    if(id_len == 0 || id_len > 255 || ct_len == 0 || ct_len > 255) return 0;

    size_t need = 1 + (2 + id_len) + (2 + ct_len);
    if(need > out_cap) return 0;

    size_t pos = 0;
    out[pos++] = BITCHAT_NOISE_PAYLOAD_PRIVATE_MSG;
    out[pos++] = BITCHAT_PM_TLV_MESSAGE_ID;
    out[pos++] = (uint8_t)id_len;
    memcpy(out + pos, msg_id, id_len);
    pos += id_len;
    out[pos++] = BITCHAT_PM_TLV_CONTENT;
    out[pos++] = (uint8_t)ct_len;
    memcpy(out + pos, content, ct_len);
    pos += ct_len;
    return pos;
}

bool bitchat_private_msg_decode(
    const uint8_t* data,
    size_t len,
    char* out_msg_id,
    size_t msg_id_cap,
    char* out_content,
    size_t content_cap) {
    if(!data || len < 2 || data[0] != BITCHAT_NOISE_PAYLOAD_PRIVATE_MSG) return false;
    if(!out_msg_id || msg_id_cap < 2 || !out_content || content_cap < 2) return false;

    bool got_id = false;
    bool got_content = false;
    size_t pos = 1;

    while(pos < len) {
        if(len - pos < 2) break;
        uint8_t tag = data[pos++];
        size_t vlen = 0;
        if(tag == BITCHAT_PM_TLV_MESSAGE_ID || tag == BITCHAT_PM_TLV_CONTENT) {
            vlen = data[pos++];
        } else if(tag == BITCHAT_PM_TLV_EXTENDED_CONTENT) {
            if(len - pos < 2) return false;
            vlen = rd_be16(data + pos);
            pos += 2;
        } else {
            return false;
        }
        if(pos + vlen > len) return false;

        if(tag == BITCHAT_PM_TLV_MESSAGE_ID) {
            if(got_id) return false;
            size_t cp = (vlen < msg_id_cap - 1) ? vlen : (msg_id_cap - 1);
            memcpy(out_msg_id, data + pos, cp);
            out_msg_id[cp] = '\0';
            got_id = true;
        } else if(tag == BITCHAT_PM_TLV_CONTENT || tag == BITCHAT_PM_TLV_EXTENDED_CONTENT) {
            if(got_content) return false;
            size_t cp = (vlen < content_cap - 1) ? vlen : (content_cap - 1);
            /* Avoid splitting a UTF-8 continuation sequence on truncation */
            while(cp > 0 && (data[pos + cp] & 0xC0U) == 0x80U && cp < vlen) {
                cp--;
            }
            memcpy(out_content, data + pos, cp);
            out_content[cp] = '\0';
            got_content = true;
        }
        pos += vlen;
    }

    return got_id && got_content && out_msg_id[0] != '\0';
}

size_t bitchat_delivered_receipt_encode(const char* msg_id, uint8_t* out, size_t out_cap) {
    if(!msg_id || !out) return 0;
    size_t id_len = strlen(msg_id);
    if(id_len == 0 || 1 + id_len > out_cap) return 0;
    out[0] = BITCHAT_NOISE_PAYLOAD_DELIVERED;
    memcpy(out + 1, msg_id, id_len);
    return 1 + id_len;
}

/* =========================================================================
 * Alert Mode Helpers
 * ========================================================================= */

const char* bitchat_alert_mode_name(BitchatAlertMode mode) {
    switch(mode) {
    case BitchatAlertAll:
        return "All";
    case BitchatAlertVibeLed:
        return "Vibe+LED";
    case BitchatAlertLedOnly:
        return "LED only";
    case BitchatAlertOff:
        return "Off";
    default:
        return "All";
    }
}

const char* bitchat_alert_mode_key(BitchatAlertMode mode) {
    switch(mode) {
    case BitchatAlertAll:
        return "all";
    case BitchatAlertVibeLed:
        return "vibe_led";
    case BitchatAlertLedOnly:
        return "led";
    case BitchatAlertOff:
        return "off";
    default:
        return "all";
    }
}

bool bitchat_alert_mode_parse(const char* s, BitchatAlertMode* out_mode) {
    if(!s || !out_mode) return false;
    if(strcmp(s, "all") == 0 || strcmp(s, "on") == 0 || strcmp(s, "0") == 0) {
        *out_mode = BitchatAlertAll;
        return true;
    }
    if(strcmp(s, "vibe_led") == 0 || strcmp(s, "vibe") == 0 || strcmp(s, "1") == 0) {
        *out_mode = BitchatAlertVibeLed;
        return true;
    }
    if(strcmp(s, "led") == 0 || strcmp(s, "led_only") == 0 || strcmp(s, "2") == 0) {
        *out_mode = BitchatAlertLedOnly;
        return true;
    }
    if(strcmp(s, "off") == 0 || strcmp(s, "3") == 0) {
        *out_mode = BitchatAlertOff;
        return true;
    }
    return false;
}

/* =========================================================================
 * Custom Quick Presets (SD card presets.txt / config.txt)
 * ========================================================================= */

static const char* const k_default_presets[] = {
    "Hello from Flipper!",
    "Copy",
    "On my way",
    "Where are you?",
    "OK",
};

void bitchat_presets_init_defaults(BitchatPresets* p) {
    if(!p) return;
    memset(p, 0, sizeof(*p));
    size_t n = sizeof(k_default_presets) / sizeof(k_default_presets[0]);
    for(size_t i = 0; i < n && i < BITCHAT_MAX_PRESETS; i++) {
        size_t len = strlen(k_default_presets[i]);
        if(len > BITCHAT_MAX_PRESET_LEN) len = BITCHAT_MAX_PRESET_LEN;
        memcpy(p->items[p->count], k_default_presets[i], len);
        p->items[p->count][len] = '\0';
        p->count++;
    }
}

bool bitchat_presets_add_line(BitchatPresets* p, const char* line, size_t line_len) {
    if(!p || !line || p->count >= BITCHAT_MAX_PRESETS) return false;

    /* Trim leading whitespace */
    while(line_len > 0 && (*line == ' ' || *line == '\t' || *line == '\r' || *line == '\n')) {
        line++;
        line_len--;
    }
    /* Trim trailing whitespace */
    while(line_len > 0 && (line[line_len - 1] == ' ' || line[line_len - 1] == '\t' ||
                           line[line_len - 1] == '\r' || line[line_len - 1] == '\n')) {
        line_len--;
    }
    if(line_len == 0 || line[0] == '#') return false;

    size_t cp = (line_len <= BITCHAT_MAX_PRESET_LEN) ? line_len : BITCHAT_MAX_PRESET_LEN;
    /* Do not split a multi-byte UTF-8 character on truncation */
    if(cp < line_len) {
        while(cp > 0 && ((uint8_t)line[cp] & 0xC0U) == 0x80U) {
            cp--;
        }
    }
    if(cp == 0) return false;

    memcpy(p->items[p->count], line, cp);
    p->items[p->count][cp] = '\0';
    p->count++;
    return true;
}

bool bitchat_presets_parse_buffer(BitchatPresets* p, const char* text, size_t text_len) {
    if(!p || !text) return false;
    memset(p, 0, sizeof(*p));

    size_t pos = 0;
    while(pos < text_len && p->count < BITCHAT_MAX_PRESETS) {
        size_t start = pos;
        while(pos < text_len && text[pos] != '\n')
            pos++;
        size_t line_len = pos - start;
        bitchat_presets_add_line(p, text + start, line_len);
        if(pos < text_len && text[pos] == '\n') pos++;
    }
    return p->count > 0;
}

/* =========================================================================
 * Config File Parser / Formatter (backwards-compatible with v0.5)
 * ========================================================================= */

static void cfg_bytes_to_hex(const uint8_t* in, size_t len, char* out) {
    static const char hex[] = "0123456789abcdef";
    for(size_t i = 0; i < len; i++) {
        out[i * 2] = hex[(in[i] >> 4) & 0x0F];
        out[i * 2 + 1] = hex[in[i] & 0x0F];
    }
    out[len * 2] = '\0';
}

static bool cfg_hex_to_bytes(const char* hex, uint8_t* out, size_t len) {
    if(strlen(hex) < len * 2) return false;
    for(size_t i = 0; i < len; i++) {
        uint8_t hi = 0, lo = 0;
        char c0 = hex[i * 2], c1 = hex[i * 2 + 1];
        if(c0 >= '0' && c0 <= '9')
            hi = (uint8_t)(c0 - '0');
        else if(c0 >= 'a' && c0 <= 'f')
            hi = (uint8_t)(c0 - 'a' + 10);
        else if(c0 >= 'A' && c0 <= 'F')
            hi = (uint8_t)(c0 - 'A' + 10);
        else
            return false;

        if(c1 >= '0' && c1 <= '9')
            lo = (uint8_t)(c1 - '0');
        else if(c1 >= 'a' && c1 <= 'f')
            lo = (uint8_t)(c1 - 'a' + 10);
        else if(c1 >= 'A' && c1 <= 'F')
            lo = (uint8_t)(c1 - 'A' + 10);
        else
            return false;

        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

void bitchat_config_parse(const char* text, BitchatConfig* out) {
    if(!out) return;
    memset(out, 0, sizeof(*out));
    snprintf(out->nickname, sizeof(out->nickname), "flipper");
    out->alert_mode = BitchatAlertAll;
    if(!text) return;

    const char* p = text;
    while(*p != '\0') {
        const char* nl = strchr(p, '\n');
        size_t llen = nl ? (size_t)(nl - p) : strlen(p);
        while(llen > 0 && p[llen - 1] == '\r')
            llen--;

        char line[128];
        if(llen >= sizeof(line)) llen = sizeof(line) - 1;
        memcpy(line, p, llen);
        line[llen] = '\0';

        if(strncmp(line, "nick=", 5) == 0 && line[5] != '\0') {
            size_t nlen = strlen(line + 5);
            if(nlen > BITCHAT_MAX_NICKNAME) nlen = BITCHAT_MAX_NICKNAME;
            memcpy(out->nickname, line + 5, nlen);
            out->nickname[nlen] = '\0';
        } else if(strncmp(line, "ed_seed=", 8) == 0) {
            out->has_ed_seed = cfg_hex_to_bytes(line + 8, out->ed_seed, ED25519_SEED_SIZE);
        } else if(strncmp(line, "noise_priv=", 11) == 0) {
            out->has_noise_priv = cfg_hex_to_bytes(line + 11, out->noise_priv, X25519_KEY_SIZE);
        } else if(strncmp(line, "clock_offset=", 13) == 0) {
            const char* cp = line + 13;
            bool neg = false;
            if(*cp == '-') {
                neg = true;
                cp++;
            } else if(*cp == '+') {
                cp++;
            }
            int64_t val = 0;
            while(*cp >= '0' && *cp <= '9') {
                val = val * 10 + (*cp - '0');
                cp++;
            }
            out->clock_offset_ms = neg ? -val : val;
            out->has_clock_offset = true;
        } else if(strncmp(line, "alerts=", 7) == 0) {
            BitchatAlertMode parsed = BitchatAlertAll;
            if(bitchat_alert_mode_parse(line + 7, &parsed)) {
                out->alert_mode = parsed;
            }
        } else if(strncmp(line, "preset=", 7) == 0) {
            bitchat_presets_add_line(&out->cfg_presets, line + 7, strlen(line + 7));
        }

        if(!nl) break;
        p = nl + 1;
    }
}

size_t bitchat_config_format(
    const BitchatIdentity* id,
    int64_t clock_offset_ms,
    BitchatAlertMode alert_mode,
    char* out,
    size_t out_cap) {
    if(!id || !out || out_cap == 0) return 0;
    char ed_hex[ED25519_SEED_SIZE * 2 + 1];
    char noise_hex[X25519_KEY_SIZE * 2 + 1];
    cfg_bytes_to_hex(id->ed_seed, ED25519_SEED_SIZE, ed_hex);
    cfg_bytes_to_hex(id->noise_priv, X25519_KEY_SIZE, noise_hex);

    int n = snprintf(
        out,
        out_cap,
        "nick=%s\ned_seed=%s\nnoise_priv=%s\nclock_offset=%lld\nalerts=%s\n",
        id->nickname,
        ed_hex,
        noise_hex,
        (long long)clock_offset_ms,
        bitchat_alert_mode_key(alert_mode));
    if(n <= 0) return 0;
    return ((size_t)n < out_cap) ? (size_t)n : (out_cap - 1);
}
