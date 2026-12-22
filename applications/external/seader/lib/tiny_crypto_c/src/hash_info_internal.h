/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_HASH_INFO_INTERNAL_H_
#define TC_HASH_INFO_INTERNAL_H_
#include <tiny_crypto/common.h>

enum { TC_HASH_SHA_FAMILY_COUNT = TC_HASH_SHA512 - TC_HASH_SHA1 + 1 };

/* SHA ordinal in configuration masks. The count also marks an unknown hash. */
static inline unsigned tc_hash_sha_index(TC_hash_algorithm hash)
{
  const unsigned value = (unsigned)hash;
  return value >= TC_HASH_SHA1 && value <= TC_HASH_SHA512 ? value - TC_HASH_SHA1
                                                          : TC_HASH_SHA_FAMILY_COUNT;
}

static inline int tc_hash_sha_selected(TC_hash_algorithm hash, unsigned mask)
{
  const unsigned index = tc_hash_sha_index(hash);
  return index < TC_HASH_SHA_FAMILY_COUNT && (mask & (1u << index)) != 0;
}

/* Some profile masks reserve an exact value to select every configured hash. */
static inline int tc_hash_sha_selected_or_all(TC_hash_algorithm hash, unsigned mask, unsigned all)
{
  return mask == all || tc_hash_sha_selected(hash, mask);
}

typedef struct {
  TC_bytes oid;
  TC_bytes digest_info;
  size_t digest_length;
} tc_hash_info;

/* RFC 8017 section 9.2 DER prefixes, ending before the digest bytes.
 * Metadata is available even when a hash implementation is disabled. The
 * table lives in hash_info.c and is shared by the signature and DER consumers. */
int tc_hash_info_get(TC_hash_algorithm algorithm, tc_hash_info* out);
#endif
