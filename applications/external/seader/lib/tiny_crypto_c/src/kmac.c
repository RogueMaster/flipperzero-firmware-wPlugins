/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <tiny_crypto/kmac.h>

#if TC_ENABLE_KMAC256
#include "kmac_internal.h"
#include <string.h>

#define TC_KMAC_RATE 136u

#if TC_KMAC_KECCAK_MODE == TC_KMAC_KECCAK_MODE_TABLE
#if defined(__AVR__) && TC_AVR_PROGMEM
#include <avr/pgmspace.h>
#define TC_KMAC_STORAGE PROGMEM
#define TC_KMAC_BYTE(p) pgm_read_byte(p)
#define TC_KMAC_LANE(out, p) memcpy_P(&(out), (p), sizeof(out))
#else
#define TC_KMAC_STORAGE
#define TC_KMAC_BYTE(p) (*(p))
#define TC_KMAC_LANE(out, p) memcpy(&(out), (p), sizeof(out))
#endif

/* Round constants, then the rotation offset and the destination lane of each
 * step in the rho and pi walk from lane 1. */
static const uint64_t tc_kmac_round_constants[24] TC_KMAC_STORAGE = {
    UINT64_C(0x0000000000000001), UINT64_C(0x0000000000008082), UINT64_C(0x800000000000808a),
    UINT64_C(0x8000000080008000), UINT64_C(0x000000000000808b), UINT64_C(0x0000000080000001),
    UINT64_C(0x8000000080008081), UINT64_C(0x8000000000008009), UINT64_C(0x000000000000008a),
    UINT64_C(0x0000000000000088), UINT64_C(0x0000000080008009), UINT64_C(0x000000008000000a),
    UINT64_C(0x000000008000808b), UINT64_C(0x800000000000008b), UINT64_C(0x8000000000008089),
    UINT64_C(0x8000000000008003), UINT64_C(0x8000000000008002), UINT64_C(0x8000000000000080),
    UINT64_C(0x000000000000800a), UINT64_C(0x800000008000000a), UINT64_C(0x8000000080008081),
    UINT64_C(0x8000000000008080), UINT64_C(0x0000000080000001), UINT64_C(0x8000000080008008)};
static const uint8_t tc_kmac_rho[24] TC_KMAC_STORAGE = {
    1, 3, 6, 10, 15, 21, 28, 36, 45, 55, 2, 14, 27, 41, 56, 8, 25, 43, 62, 18, 39, 61, 20, 44};
static const uint8_t tc_kmac_pi[24] TC_KMAC_STORAGE = {
    10, 7, 11, 17, 18, 3, 5, 16, 8, 21, 24, 4, 15, 23, 19, 13, 12, 2, 20, 14, 22, 9, 6, 1};
#endif

static uint64_t tc_kmac_rotate(uint64_t value, unsigned shift)
{
  return shift ? (value << shift) | (value >> (64u - shift)) : value;
}

/* Rearrange lanes in place to save 200 bytes of stack. The compact mode
 * generates the round constants with an LFSR and the rho and pi offsets from
 * their recurrences, so AVR builds need no table in RAM. The table mode
 * reads all three from read-only storage. */
static void tc_kmac_permute(uint64_t* a)
{
  uint64_t c[5], t, d;
  unsigned round, x, y, i, j;
#if TC_KMAC_KECCAK_MODE == TC_KMAC_KECCAK_MODE_COMPACT
  uint8_t lfsr = 1;
#endif
  for (round = 0; round < 24; ++round) {
    for (x = 0; x < 5; ++x)
      c[x] = a[x] ^ a[x + 5] ^ a[x + 10] ^ a[x + 15] ^ a[x + 20];
    for (x = 0; x < 5; ++x) {
      d = c[(x + 4) % 5] ^ tc_kmac_rotate(c[(x + 1) % 5], 1);
      for (y = 0; y < 25; y += 5)
        a[y + x] ^= d;
    }
    t = a[1];
#if TC_KMAC_KECCAK_MODE == TC_KMAC_KECCAK_MODE_TABLE
    for (i = 0; i < 24; ++i) {
      j = TC_KMAC_BYTE(tc_kmac_pi + i);
      d = a[j];
      a[j] = tc_kmac_rotate(t, TC_KMAC_BYTE(tc_kmac_rho + i));
      t = d;
    }
#else
    x = 1;
    y = 0;
    {
      unsigned rot = 0;
      for (i = 0; i < 24; ++i) {
        j = y;
        y = (2 * x + 3 * y) % 5;
        x = j;
        rot = (rot + i + 1) & 63u;
        d = a[x + 5 * y];
        a[x + 5 * y] = tc_kmac_rotate(t, rot);
        t = d;
      }
    }
#endif
    for (y = 0; y < 25; y += 5) {
      for (x = 0; x < 5; ++x)
        c[x] = a[y + x];
      for (x = 0; x < 5; ++x)
        a[y + x] = c[x] ^ ((~c[(x + 1) % 5]) & c[(x + 2) % 5]);
    }
#if TC_KMAC_KECCAK_MODE == TC_KMAC_KECCAK_MODE_TABLE
    TC_KMAC_LANE(d, tc_kmac_round_constants + round);
    a[0] ^= d;
#else
    for (j = 0; j < 7; ++j) {
      if (lfsr & 1u)
        a[0] ^= UINT64_C(1) << ((1u << j) - 1u);
      lfsr = (uint8_t)((lfsr << 1) ^ ((lfsr & 0x80u) ? 0x71u : 0u));
    }
#endif
  }
  TC_secure_zero(c, sizeof(c));
}

static void tc_kmac_byte(struct TC_KMAC256_ctx* ctx, uint8_t byte)
{
  unsigned p = ctx->position;
  ctx->state[p / 8] ^= (uint64_t)byte << (8 * (p % 8));
  if (++ctx->position == TC_KMAC_RATE) {
    tc_kmac_permute(ctx->state);
    ctx->position = 0;
  }
}

static void tc_kmac_absorb(struct TC_KMAC256_ctx* ctx, const uint8_t* data, size_t len)
{
  while (len--)
    tc_kmac_byte(ctx, *data++);
}

static void tc_kmac_encode(struct TC_KMAC256_ctx* ctx, uint64_t value, int right)
{
  uint64_t v = value;
  unsigned n = 1, i;
  while ((v >>= 8) != 0)
    ++n;
  if (!right)
    tc_kmac_byte(ctx, (uint8_t)n);
  for (i = n; i != 0; --i)
    tc_kmac_byte(ctx, (uint8_t)(value >> (8 * (i - 1))));
  if (right)
    tc_kmac_byte(ctx, (uint8_t)n);
}

static void tc_kmac_pad(struct TC_KMAC256_ctx* ctx)
{
  if (ctx->position) {
    tc_kmac_permute(ctx->state);
    ctx->position = 0;
  }
}

static void tc_kmac_clear(struct TC_KMAC256_ctx* ctx)
{
  if (ctx)
    TC_secure_zero(ctx, sizeof(*ctx));
}

static TC_status tc_kmac_init(struct TC_KMAC256_ctx* ctx, TC_bytes key, TC_bytes custom)
{
  if (!ctx || tc_internal_init_input_inside(ctx, sizeof(*ctx), key.data, key.length) ||
      tc_internal_init_input_inside(ctx, sizeof(*ctx), custom.data, custom.length))
    return TC_ERROR;
  if (!tc_kmac_span(key.data, key.length) || !tc_kmac_span(custom.data, custom.length)) {
    tc_kmac_clear(ctx);
    return TC_ERROR;
  }
  memset(ctx, 0, sizeof(*ctx));
  /* SP 800-185 section 4.3: newX = bytepad(encode_string(K), 136) || X,
   * absorbed by cSHAKE256 with N = "KMAC" and S = custom. The cSHAKE prefix
   * is bytepad(encode_string(N) || encode_string(S), 136) (section 3.3). */
  tc_kmac_encode(ctx, TC_KMAC_RATE, 0);
  tc_kmac_encode(ctx, 32, 0);
  tc_kmac_byte(ctx, 'K');
  tc_kmac_byte(ctx, 'M');
  tc_kmac_byte(ctx, 'A');
  tc_kmac_byte(ctx, 'C');
  tc_kmac_encode(ctx, (uint64_t)custom.length * 8, 0);
  tc_kmac_absorb(ctx, custom.data, custom.length);
  tc_kmac_pad(ctx);
  tc_kmac_encode(ctx, TC_KMAC_RATE, 0);
  tc_kmac_encode(ctx, (uint64_t)key.length * 8, 0);
  tc_kmac_absorb(ctx, key.data, key.length);
  tc_kmac_pad(ctx);
  ctx->active = 1;
  return TC_OK;
}

#if TC_KMAC256_CAN_GENERATE
/* One-shot generation reuses these routines. Give them file scope when
 * streaming is disabled. */
#if TC_KMAC256_CAN_GENERATE_STREAM
#define TC_KMAC_STREAM_SCOPE
#else
#define TC_KMAC_STREAM_SCOPE static
#endif
TC_KMAC_STREAM_SCOPE TC_status TC_KMAC256_init(struct TC_KMAC256_ctx* ctx, TC_bytes key,
                                               TC_bytes custom)
{
  return tc_kmac_init(ctx, key, custom);
}

static int tc_kmac_live(const struct TC_KMAC256_ctx* ctx)
{
  return ctx->active == 1 && ctx->position < TC_KMAC_RATE;
}
#endif

/* Absorb X || right_encode(L) with the cSHAKE domain suffix and pad10*1
 * (SP 800-185 section 4.3), then permute. position becomes the squeeze
 * offset. */
static void tc_kmac_finish_absorb(struct TC_KMAC256_ctx* ctx, size_t output_length)
{
  tc_kmac_encode(ctx, (uint64_t)output_length * 8, 1);
  ctx->state[ctx->position / 8] ^= UINT64_C(0x04) << (8 * (ctx->position % 8));
  ctx->state[(TC_KMAC_RATE - 1) / 8] ^= UINT64_C(0x80) << 56;
  tc_kmac_permute(ctx->state);
  ctx->position = 0;
}

/* Squeeze the next length output bytes after tc_kmac_finish_absorb. */
static void tc_kmac_squeeze(struct TC_KMAC256_ctx* ctx, uint8_t* out, size_t length)
{
  while (length--) {
    if (ctx->position == TC_KMAC_RATE) {
      tc_kmac_permute(ctx->state);
      ctx->position = 0;
    }
    *out++ = (uint8_t)(ctx->state[ctx->position / 8] >> (8 * (ctx->position % 8)));
    ++ctx->position;
  }
}

#if TC_KMAC256_CAN_GENERATE
TC_KMAC_STREAM_SCOPE TC_status TC_KMAC256_update(struct TC_KMAC256_ctx* ctx, TC_bytes data)
{
  if (!ctx || !tc_kmac_live(ctx) || !tc_internal_span_valid(data.data, data.length) ||
      !tc_internal_ranges_disjoint(ctx, sizeof(*ctx), data.data, data.length))
    return TC_ERROR;
  tc_kmac_absorb(ctx, data.data, data.length);
  return TC_OK;
}

static int tc_kmac_output(TC_buffer out)
{
  return out.data != NULL && out.capacity != 0 && tc_kmac_length(out.capacity);
}

static TC_status tc_kmac_final(struct TC_KMAC256_ctx* ctx, TC_buffer out, int short_tag)
{
  if (!ctx || !tc_kmac_output(out) || !tc_kmac_tag_length_allowed(out.capacity, short_tag) ||
      !tc_kmac_live(ctx) || !tc_internal_ranges_disjoint(ctx, sizeof(*ctx), out.data, out.capacity))
    return TC_ERROR;
  tc_kmac_finish_absorb(ctx, out.capacity);
  tc_kmac_squeeze(ctx, out.data, out.capacity);
  tc_kmac_clear(ctx);
  return TC_OK;
}

#if TC_KMAC256_CAN_GENERATE_STREAM
TC_status TC_KMAC256_final(struct TC_KMAC256_ctx* ctx, TC_buffer out)
{
  return tc_kmac_final(ctx, out, 0);
}

TC_status TC_KMAC256_final_short_tag(struct TC_KMAC256_ctx* ctx, TC_buffer out)
{
  return tc_kmac_final(ctx, out, 1);
}

#endif

TC_KMAC_STREAM_SCOPE void TC_KMAC256_ctx_clear(struct TC_KMAC256_ctx* ctx)
{
  tc_kmac_clear(ctx);
}
#undef TC_KMAC_STREAM_SCOPE

#if TC_KMAC256_CAN_GENERATE_ONESHOT
static TC_status tc_kmac_digest(TC_bytes key, TC_bytes data, TC_bytes custom, TC_buffer out,
                                int short_tag)
{
  struct TC_KMAC256_ctx ctx;
  TC_status status;
  if (!tc_kmac_span(key.data, key.length) || !tc_internal_span_valid(data.data, data.length) ||
      !tc_kmac_span(custom.data, custom.length) || !tc_kmac_output(out) ||
      !tc_kmac_tag_length_allowed(out.capacity, short_tag))
    return TC_ERROR;
  /* The local context holds the keyed sponge. It is wiped on every path. */
  status = TC_KMAC256_init(&ctx, key, custom);
  if (status == TC_OK)
    status = TC_KMAC256_update(&ctx, data);
  if (status == TC_OK)
    status = tc_kmac_final(&ctx, out, short_tag);
  TC_KMAC256_ctx_clear(&ctx);
  return status;
}

TC_status TC_KMAC256_digest(TC_bytes key, TC_bytes data, TC_bytes custom, TC_buffer out)
{
  return tc_kmac_digest(key, data, custom, out, 0);
}

TC_status TC_KMAC256_digest_short_tag(TC_bytes key, TC_bytes data, TC_bytes custom, TC_buffer out)
{
  return tc_kmac_digest(key, data, custom, out, 1);
}
#endif
#endif /* TC_KMAC256_CAN_GENERATE */

#if TC_KMAC256_CAN_VERIFY
static TC_status tc_kmac_verify(TC_bytes key, TC_bytes data, TC_bytes custom, TC_bytes tag,
                                int short_tag)
{
  struct TC_KMAC256_ctx ctx;
  uint8_t chunk[32];
  size_t offset, length;
  TC_status status;
  volatile unsigned different = 0;

  if (!tc_kmac_span(tag.data, tag.length) || !tc_kmac_tag_length_allowed(tag.length, short_tag) ||
      !tc_internal_span_valid(data.data, data.length))
    return TC_ERROR;
  status = tc_kmac_init(&ctx, key, custom);
  if (status != TC_OK) {
    tc_kmac_clear(&ctx);
    return status;
  }
  tc_kmac_absorb(&ctx, data.data, data.length);
  /* Tags may be longer than any stack buffer. Squeeze in fixed chunks and
   * compare every chunk with TC_ct_equal. The scan length depends only on the
   * public tag length. */
  tc_kmac_finish_absorb(&ctx, tag.length);
  for (offset = 0; offset < tag.length; offset += length) {
    length = tag.length - offset < sizeof chunk ? tag.length - offset : sizeof chunk;
    tc_kmac_squeeze(&ctx, chunk, length);
    different |= (unsigned)(TC_ct_equal((TC_bytes){chunk, length},
                                        (TC_bytes){tag.data + offset, length}) != TC_OK);
  }
  TC_secure_zero(chunk, sizeof chunk);
  tc_kmac_clear(&ctx);
  return different == 0 ? TC_OK : TC_MISMATCH;
}

TC_status TC_KMAC256_verify(TC_bytes key, TC_bytes data, TC_bytes custom, TC_bytes tag)
{
  return tc_kmac_verify(key, data, custom, tag, 0);
}

TC_status TC_KMAC256_verify_short_tag(TC_bytes key, TC_bytes data, TC_bytes custom, TC_bytes tag)
{
  return tc_kmac_verify(key, data, custom, tag, 1);
}
#endif
#endif
