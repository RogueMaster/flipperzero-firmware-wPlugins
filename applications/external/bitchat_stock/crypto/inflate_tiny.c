#include "inflate_tiny.h"

#include <stdlib.h>
#include <string.h>

/* Compact RFC 1951 raw DEFLATE decompressor.
 * Heap-allocated context keeps caller stack usage under ~128 bytes. */

#define INF_MAX_BITS   15
#define INF_MAX_LITLEN 288
#define INF_MAX_DIST   32
#define INF_MAX_CL     19

typedef struct {
    uint16_t count[INF_MAX_BITS + 1];
    uint16_t symbol[INF_MAX_LITLEN];
} InfTree;

typedef struct {
    const uint8_t* src;
    size_t src_len;
    size_t src_pos;
    uint32_t bitbuf;
    int bitcnt;

    uint8_t* dst;
    size_t dst_cap;
    size_t dst_pos;

    InfTree litlen_tree;
    InfTree dist_tree;
    InfTree cl_tree;
    uint8_t lengths[INF_MAX_LITLEN + INF_MAX_DIST];
} InfCtx;

static const uint16_t k_len_base[29] = {
    3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23,  27,
    31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258,
};

static const uint8_t k_len_extra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0,
};

static const uint16_t k_dist_base[30] = {
    1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
    193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577,
};

static const uint8_t k_dist_extra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
    6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13,
};

static const uint8_t k_cl_order[INF_MAX_CL] = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15,
};

static bool inf_bits(InfCtx* c, int n, uint32_t* out) {
    while(c->bitcnt < n) {
        if(c->src_pos >= c->src_len) return false;
        c->bitbuf |= ((uint32_t)c->src[c->src_pos++]) << c->bitcnt;
        c->bitcnt += 8;
    }
    *out = c->bitbuf & ((1U << n) - 1U);
    c->bitbuf >>= n;
    c->bitcnt -= n;
    return true;
}

static bool inf_build_tree(InfTree* t, const uint8_t* lengths, int num_syms) {
    memset(t->count, 0, sizeof(t->count));
    for(int i = 0; i < num_syms; i++) {
        if(lengths[i] > INF_MAX_BITS) return false;
        t->count[lengths[i]]++;
    }
    if(t->count[0] == num_syms) {
        return true; /* Empty tree (allowed for unused dist tree) */
    }

    int left = 1;
    for(int len = 1; len <= INF_MAX_BITS; len++) {
        left <<= 1;
        left -= t->count[len];
        if(left < 0) return false; /* Over-subscribed */
    }

    uint16_t offs[INF_MAX_BITS + 1];
    offs[1] = 0;
    for(int len = 1; len < INF_MAX_BITS; len++) {
        offs[len + 1] = (uint16_t)(offs[len] + t->count[len]);
    }

    for(int sym = 0; sym < num_syms; sym++) {
        if(lengths[sym] != 0) {
            t->symbol[offs[lengths[sym]]++] = (uint16_t)sym;
        }
    }
    return true;
}

static bool inf_decode_sym(InfCtx* c, const InfTree* t, uint16_t* sym_out) {
    int code = 0;
    int first = 0;
    int index = 0;
    for(int len = 1; len <= INF_MAX_BITS; len++) {
        uint32_t bit = 0;
        if(!inf_bits(c, 1, &bit)) return false;
        code |= (int)bit;
        int count = t->count[len];
        if(code - count < first) {
            *sym_out = t->symbol[index + (code - first)];
            return true;
        }
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return false;
}

static bool inf_stored_block(InfCtx* c) {
    /* Align to byte boundary */
    c->bitbuf = 0;
    c->bitcnt = 0;
    if(c->src_pos + 4 > c->src_len) return false;
    uint16_t len = (uint16_t)c->src[c->src_pos] | ((uint16_t)c->src[c->src_pos + 1] << 8);
    uint16_t nlen = (uint16_t)c->src[c->src_pos + 2] | ((uint16_t)c->src[c->src_pos + 3] << 8);
    c->src_pos += 4;
    if((uint16_t)(len ^ 0xFFFFU) != nlen) return false;
    if(c->src_pos + len > c->src_len) return false;
    if(c->dst_pos + len > c->dst_cap) return false;
    if(len > 0) {
        memcpy(c->dst + c->dst_pos, c->src + c->src_pos, len);
        c->src_pos += len;
        c->dst_pos += len;
    }
    return true;
}

static bool inf_huffman_block(InfCtx* c) {
    for(;;) {
        uint16_t sym = 0;
        if(!inf_decode_sym(c, &c->litlen_tree, &sym)) return false;
        if(sym < 256) {
            if(c->dst_pos >= c->dst_cap) return false;
            c->dst[c->dst_pos++] = (uint8_t)sym;
        } else if(sym == 256) {
            return true;
        } else {
            if(sym > 285) return false;
            int li = sym - 257;
            uint32_t extra = 0;
            if(k_len_extra[li] > 0 && !inf_bits(c, k_len_extra[li], &extra)) return false;
            size_t match_len = k_len_base[li] + extra;

            uint16_t dsym = 0;
            if(!inf_decode_sym(c, &c->dist_tree, &dsym)) return false;
            if(dsym > 29) return false;
            uint32_t dextra = 0;
            if(k_dist_extra[dsym] > 0 && !inf_bits(c, k_dist_extra[dsym], &dextra)) return false;
            size_t dist = k_dist_base[dsym] + dextra;

            if(dist == 0 || dist > c->dst_pos) return false;
            if(c->dst_pos + match_len > c->dst_cap) return false;
            for(size_t i = 0; i < match_len; i++) {
                c->dst[c->dst_pos] = c->dst[c->dst_pos - dist];
                c->dst_pos++;
            }
        }
    }
}

static bool inf_fixed_block(InfCtx* c) {
    for(int i = 0; i <= 143; i++)
        c->lengths[i] = 8;
    for(int i = 144; i <= 255; i++)
        c->lengths[i] = 9;
    for(int i = 256; i <= 279; i++)
        c->lengths[i] = 7;
    for(int i = 280; i <= 287; i++)
        c->lengths[i] = 8;
    if(!inf_build_tree(&c->litlen_tree, c->lengths, 288)) return false;

    for(int i = 0; i < 32; i++)
        c->lengths[i] = 5;
    if(!inf_build_tree(&c->dist_tree, c->lengths, 32)) return false;

    return inf_huffman_block(c);
}

static bool inf_dynamic_block(InfCtx* c) {
    uint32_t hlit = 0, hdist = 0, hclen = 0;
    if(!inf_bits(c, 5, &hlit) || !inf_bits(c, 5, &hdist) || !inf_bits(c, 4, &hclen)) return false;
    int nlit = (int)hlit + 257;
    int ndist = (int)hdist + 1;
    int nclen = (int)hclen + 4;
    if(nlit > 286 || ndist > 30) return false;

    memset(c->lengths, 0, INF_MAX_CL);
    for(int i = 0; i < nclen; i++) {
        uint32_t v = 0;
        if(!inf_bits(c, 3, &v)) return false;
        c->lengths[k_cl_order[i]] = (uint8_t)v;
    }
    if(!inf_build_tree(&c->cl_tree, c->lengths, INF_MAX_CL)) return false;

    int total = nlit + ndist;
    int idx = 0;
    while(idx < total) {
        uint16_t sym = 0;
        if(!inf_decode_sym(c, &c->cl_tree, &sym)) return false;
        if(sym < 16) {
            c->lengths[idx++] = (uint8_t)sym;
        } else {
            uint8_t val = 0;
            uint32_t rep = 0;
            if(sym == 16) {
                if(idx == 0) return false;
                val = c->lengths[idx - 1];
                if(!inf_bits(c, 2, &rep)) return false;
                rep += 3;
            } else if(sym == 17) {
                if(!inf_bits(c, 3, &rep)) return false;
                rep += 3;
            } else if(sym == 18) {
                if(!inf_bits(c, 7, &rep)) return false;
                rep += 11;
            } else {
                return false;
            }
            if(idx + (int)rep > total) return false;
            while(rep--)
                c->lengths[idx++] = val;
        }
    }

    if(c->lengths[256] == 0) return false; /* Must have end-of-block symbol */
    if(!inf_build_tree(&c->litlen_tree, c->lengths, nlit)) return false;
    if(!inf_build_tree(&c->dist_tree, c->lengths + nlit, ndist)) return false;
    return inf_huffman_block(c);
}

static bool inflate_raw_internal(
    InfCtx* c,
    const uint8_t* src,
    size_t src_len,
    uint8_t* out,
    size_t expected_len) {
    memset(c, 0, sizeof(*c));
    c->src = src;
    c->src_len = src_len;
    c->dst = out;
    c->dst_cap = expected_len;

    for(;;) {
        uint32_t bfinal = 0, btype = 0;
        if(!inf_bits(c, 1, &bfinal) || !inf_bits(c, 2, &btype)) return false;

        bool ok = false;
        if(btype == 0) {
            ok = inf_stored_block(c);
        } else if(btype == 1) {
            ok = inf_fixed_block(c);
        } else if(btype == 2) {
            ok = inf_dynamic_block(c);
        } else {
            return false;
        }
        if(!ok) return false;
        if(bfinal) break;
    }

    return c->dst_pos == expected_len;
}

bool bc_inflate_exact(const uint8_t* src, size_t src_len, uint8_t* out, size_t expected_len) {
    if(!src || !out || src_len == 0 || expected_len == 0) return false;

    InfCtx* ctx = calloc(1, sizeof(InfCtx));
    if(!ctx) return false;

    /* Primary: raw DEFLATE (RFC 1951), matching Apple Compression COMPRESSION_ZLIB
     * and Android Inflater(true) used by permissionlesstech/bitchat. */
    bool ok = inflate_raw_internal(ctx, src, src_len, out, expected_len);

    /* Fallback: 2-byte zlib header + raw DEFLATE + 4-byte Adler-32 trailer */
    if(!ok && src_len > 6 && (src[0] & 0x0FU) == 8U && (src[0] >> 4) <= 7U &&
       (((uint16_t)src[0] << 8) | src[1]) % 31U == 0U && (src[1] & 0x20U) == 0U) {
        ok = inflate_raw_internal(ctx, src + 2, src_len - 6, out, expected_len);
    }

    free(ctx);
    return ok;
}
