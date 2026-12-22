/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_SCP_AES_MESSAGE_INTERNAL_H_
#define TC_SCP_AES_MESSAGE_INTERNAL_H_
#include <tiny_crypto/scp.h>
#include "internal.h"

#if TC_SCP_ENABLE_03 || TC_SCP_ENABLE_11
#define TC_SCP03_SESSION_MAGIC 0x53435033u
#define TC_SCP11_SESSION_MAGIC 0x53435011u
typedef struct {
  uint32_t magic;
  size_t total_size;
  uint32_t command_counter;
  uint8_t chaining_value[16];
  uint8_t key_length;
  uint8_t role;
  uint8_t mode;
  uint8_t implementation;
  uint8_t state;
  uint8_t security_level;
  uint8_t base_security_level;
  uint8_t pending_response;
#if TC_SCP_ENABLE_11 && TC_SCP11_ENABLE_CARD
  uint8_t scp11_variant;
  TC_SCP11_command_policy command_policy;
  void* policy_context;
#endif
} tc_scp_aes_session;

static inline int tc_scp_aes_buffers_disjoint(TC_buffer left, TC_buffer right)
{
  return tc_internal_ranges_disjoint(left.data, left.capacity, right.data, right.capacity);
}

static inline int tc_scp_aes_session_active(const tc_scp_aes_session* session, TC_SCP_role role)
{
  return session != NULL && session->state == TC_SCP_SESSION_ACTIVE &&
         session->role == (uint8_t)role;
}

static inline void tc_scp_aes_session_keys(tc_scp_aes_session* session, TC_SCP03_session_keys* keys)
{
  uint8_t* bytes = (uint8_t*)(session + 1);
  keys->encryption = (TC_buffer){bytes, session->key_length};
  keys->command_mac = (TC_buffer){bytes + session->key_length, session->key_length};
  keys->response_mac = (TC_buffer){bytes + 2u * session->key_length, session->key_length};
  keys->key_length = session->key_length;
}

#if TC_SCP_ENABLE_03
static inline int scp03_key_valid(TC_bytes key)
{
  return tc_internal_span_valid(key.data, key.length) &&
         TC_AES_WIDTH_ALLOWED(TC_SCP03_AES_MASK, key.length);
}

static inline int scp03_mode_valid(TC_SCP03_mode mode)
{
  return (mode == TC_SCP03_S8 && TC_SCP03_ENABLE_S8) ||
         (mode == TC_SCP03_S16 && TC_SCP03_ENABLE_S16);
}

#endif

tc_scp_aes_session* tc_scp_aes_session_get(TC_buffer storage, uint32_t protocol);
TC_SCP_result tc_scp_aes_session_clear(uint32_t protocol, TC_buffer storage);
void tc_scp_aes_session_abort(uint32_t protocol, TC_buffer storage);
TC_SCP_result tc_scp_aes_command_mac(TC_bytes session_mac, TC_SCP03_mode mode,
                                     TC_bytes chaining_value, TC_SCP_command command, TC_buffer mac,
                                     TC_buffer next_chaining_value);
#endif
#endif
