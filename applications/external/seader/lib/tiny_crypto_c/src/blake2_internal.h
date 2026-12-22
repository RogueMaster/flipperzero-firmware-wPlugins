/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Included twice by blake2.c. Each specialization has its own word size,
 * rotations, initial state, counter width and round count (RFC 7693 §2.1). */
#if TC_BLAKE2_WIDE
#define B2_API(name) TC_BLAKE2B_##name
#define B2_LOCAL(name) tc_blake2b_##name
#define B2_WORD uint64_t
#define B2_LOAD tc_internal_load_le64
#define B2_ROUNDS 12u
#define B2_R1 32u
#define B2_R2 24u
#define B2_R3 16u
#define B2_R4 63u
static const uint64_t tc_blake2b_iv[8] TC_BLAKE2_STORAGE = {
    UINT64_C(0x6a09e667f3bcc908), UINT64_C(0xbb67ae8584caa73b), UINT64_C(0x3c6ef372fe94f82b),
    UINT64_C(0xa54ff53a5f1d36f1), UINT64_C(0x510e527fade682d1), UINT64_C(0x9b05688c2b3e6c1f),
    UINT64_C(0x1f83d9abfb41bd6b), UINT64_C(0x5be0cd19137e2179)};
#else
#define B2_API(name) TC_BLAKE2S_##name
#define B2_LOCAL(name) tc_blake2s_##name
#define B2_WORD uint32_t
#define B2_LOAD tc_internal_load_le32
#define B2_ROUNDS 10u
#define B2_R1 16u
#define B2_R2 12u
#define B2_R3 8u
#define B2_R4 7u
static const uint32_t tc_blake2s_iv[8] TC_BLAKE2_STORAGE = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u,
                                                            0xa54ff53au, 0x510e527fu, 0x9b05688cu,
                                                            0x1f83d9abu, 0x5be0cd19u};
#endif

static inline B2_WORD B2_LOCAL(rotate)(B2_WORD word, unsigned n)
{
  return (word >> n) | (word << (8u * sizeof(word) - n));
}

/* RFC 7693 sections 3.1 and 3.2. Load message words from the caller's
 * block as needed, keeping the working vector as the only scratch array. */
static void B2_LOCAL(compress)(struct B2_API(ctx) * ctx, const uint8_t* block, int last)
{
  B2_WORD v[16];
  unsigned round, i;
  memcpy(v, ctx->state, sizeof(ctx->state));
  TC_BLAKE2_COPY_IV(v + 8, B2_LOCAL(iv));
  v[12] ^= (B2_WORD)ctx->count;
#if TC_BLAKE2_WIDE
  v[13] ^= ctx->count_high;
#else
  v[13] ^= (uint32_t)(ctx->count >> 32);
#endif
  if (last)
    v[14] = ~v[14];

  for (round = 0; round < B2_ROUNDS; ++round) {
    const uint8_t* schedule = tc_blake2_sigma[round < 10 ? round : round - 10];
    for (i = 0; i < 8; ++i) {
      /* Mix the four columns, then the four diagonals. */
      unsigned a = i & 3u, step = i >> 2;
      unsigned b = 4 + ((a + step) & 3u);
      unsigned c = 8 + ((a + 2 * step) & 3u);
      unsigned d = 12 + ((a + 3 * step) & 3u);
      uint8_t pair = TC_BLAKE2_READ(schedule + i);
      v[a] += v[b] + B2_LOAD(block + sizeof(B2_WORD) * (pair >> 4));
      v[d] = B2_LOCAL(rotate)(v[d] ^ v[a], B2_R1);
      v[c] += v[d];
      v[b] = B2_LOCAL(rotate)(v[b] ^ v[c], B2_R2);
      v[a] += v[b] + B2_LOAD(block + sizeof(B2_WORD) * (pair & 15u));
      v[d] = B2_LOCAL(rotate)(v[d] ^ v[a], B2_R3);
      v[c] += v[d];
      v[b] = B2_LOCAL(rotate)(v[b] ^ v[c], B2_R4);
    }
  }
  for (i = 0; i < 8; ++i)
    ctx->state[i] ^= v[i] ^ v[i + 8];
  TC_secure_zero(v, sizeof v);
}

void B2_API(ctx_clear)(struct B2_API(ctx) * ctx)
{
  TC_secure_zero(ctx, sizeof *ctx);
}

TC_status B2_API(init)(struct B2_API(ctx) * ctx, size_t digest_length, TC_bytes key)
{
  if (!ctx || tc_internal_init_input_inside(ctx, sizeof *ctx, key.data, key.length))
    return TC_ERROR;
  B2_API(ctx_clear)(ctx);
  if (digest_length == 0 || digest_length > B2_API(MAX_DIGESTLEN) ||
      key.length > B2_API(MAX_KEYLEN) || !tc_internal_span_valid(key.data, key.length))
    return TC_ERROR;

  /* RFC 7693 sections 2.5 and 3.3. In keyed mode the zero-padded key may
   * itself be the last block, so defer compression until data arrives. */
  TC_BLAKE2_COPY_IV(ctx->state, B2_LOCAL(iv));
  ctx->state[0] ^= UINT32_C(0x01010000) | ((uint32_t)key.length << 8) | (uint32_t)digest_length;
  ctx->digest_length = (uint8_t)digest_length;
  if (key.length) {
    memcpy(ctx->buf, key.data, key.length);
    ctx->buf_len = sizeof ctx->buf;
    ctx->count = sizeof ctx->buf;
  }
  return TC_OK;
}

static int B2_LOCAL(live)(const struct B2_API(ctx) * ctx)
{
  return ctx && ctx->digest_length && ctx->digest_length <= B2_API(MAX_DIGESTLEN) &&
         ctx->buf_len <= sizeof ctx->buf;
}

static void B2_LOCAL(advance)(struct B2_API(ctx) * ctx, size_t n)
{
  ctx->count += n;
#if TC_BLAKE2_WIDE
  if (ctx->count < n)
    ++ctx->count_high;
#endif
}

TC_status B2_API(update)(struct B2_API(ctx) * ctx, TC_bytes data)
{
  const size_t block_size = sizeof ctx->buf;
  if (!B2_LOCAL(live)(ctx) || !tc_internal_span_valid(data.data, data.length) ||
      !tc_internal_ranges_disjoint(ctx, sizeof *ctx, data.data, data.length))
    return TC_ERROR;
  /* Check the entire request before changing the counter or the buffer. */
#if TC_BLAKE2_WIDE
  if (ctx->count_high == UINT64_MAX && data.length > UINT64_MAX - ctx->count)
#else
  if (data.length > UINT64_MAX - ctx->count)
#endif
    return TC_ERROR;

  /* RFC 7693 section 3.3 sets the final flag even for an exact multiple
   * of the block size. Keep the last block until more input follows. */
  if (ctx->buf_len && data.length > block_size - ctx->buf_len) {
    size_t take = block_size - ctx->buf_len;
    if (take)
      memcpy(ctx->buf + ctx->buf_len, data.data, take);
    B2_LOCAL(advance)(ctx, take);
    B2_LOCAL(compress)(ctx, ctx->buf, 0);
    TC_secure_zero(ctx->buf, block_size);
    ctx->buf_len = 0;
    data.data += take;
    data.length -= take;
  }
  while (data.length > block_size) {
    B2_LOCAL(advance)(ctx, block_size);
    B2_LOCAL(compress)(ctx, data.data, 0);
    data.data += block_size;
    data.length -= block_size;
  }
  if (data.length) {
    memcpy(ctx->buf + ctx->buf_len, data.data, data.length);
    B2_LOCAL(advance)(ctx, data.length);
    ctx->buf_len = (uint8_t)(ctx->buf_len + data.length);
  }
  return TC_OK;
}

TC_status B2_API(final)(struct B2_API(ctx) * ctx, TC_buffer out)
{
  size_t i;
  if (!B2_LOCAL(live)(ctx) || out.capacity != ctx->digest_length ||
      !tc_internal_span_valid(out.data, out.capacity) ||
      !tc_internal_ranges_disjoint(ctx, sizeof *ctx, out.data, out.capacity))
    return TC_ERROR;
  /* Initialization and each buffer flush clear the unused suffix. */
  B2_LOCAL(compress)(ctx, ctx->buf, 1);
  for (i = 0; i < out.capacity; ++i)
    out.data[i] = (uint8_t)(ctx->state[i / sizeof(B2_WORD)] >> (8u * (i % sizeof(B2_WORD))));
  B2_API(ctx_clear)(ctx);
  return TC_OK;
}

#undef B2_API
#undef B2_LOCAL
#undef B2_WORD
#undef B2_LOAD
#undef B2_ROUNDS
#undef B2_R1
#undef B2_R2
#undef B2_R3
#undef B2_R4
