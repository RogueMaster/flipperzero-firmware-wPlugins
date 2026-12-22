/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */

/* AES secure messaging shared by SCP03 and SCP11. */
#include <string.h>
#include <tiny_crypto/aes_dynamic.h>
#include <tiny_crypto/apdu.h>
#include "scp_aes_message_internal.h"
#include "iso9797_internal.h"
#include "scp_buffer_internal.h"

#if TC_SCP_ENABLE_03 || TC_SCP_ENABLE_11
#if TC_SCP_ENABLE_11
#include "scp11_internal.h"
#endif
#if TC_SCP_ENABLE_11 && TC_SCP11_ENABLE_CARD
#include "tlv_internal.h"
#endif

#define TC_AES_MESSAGING_HOST (TC_SCP03_ENABLE_HOST || TC_SCP11_ENABLE_HOST)
#define TC_AES_MESSAGING_CARD (TC_SCP03_ENABLE_CARD || TC_SCP11_ENABLE_CARD)
#define TC_AES_MESSAGING_WIDTHS                                                                    \
  ((TC_SCP_ENABLE_03 ? TC_SCP03_AES_MASK : 0) | (TC_SCP_ENABLE_11 ? TC_SCP11_AES_MASK : 0))

#include "scp_aes_crypto_internal.h"

TC_SCP_result tc_scp_aes_command_mac(TC_bytes session_mac, TC_SCP03_mode mode,
                                     TC_bytes chaining_value, TC_SCP_command command, TC_buffer mac,
                                     TC_buffer next_chaining_value)
{
  uint8_t header[5];
  uint8_t tag[16];
  TC_bytes parts[3];
  TC_SCP_result result;
  if (!messaging_key_valid(session_mac) || !messaging_mode_valid(mode) ||
      chaining_value.length != 16 ||
      !tc_internal_span_valid(chaining_value.data, chaining_value.length) ||
      !tc_internal_span_valid(command.data.data, command.data.length) ||
      command.data.length > 255u - (size_t)mode)
    return TC_SCP_ARGUMENT;
  result = tc_scp_output_check(mac, (size_t)mode);
  if (result != TC_SCP_OK)
    return result;
  result = tc_scp_output_check(next_chaining_value, sizeof tag);
  if (result != TC_SCP_OK)
    return result;
  if (!tc_scp_aes_buffers_disjoint(mac, next_chaining_value))
    return TC_SCP_ARGUMENT;

  /* Encode channel zero for C-MAC and retain command chaining. */
  header[0] = (uint8_t)((command.cla & 0x90u) | 0x04u);
  header[1] = command.ins;
  header[2] = command.p1;
  header[3] = command.p2;
  header[4] = (uint8_t)(command.data.length + (size_t)mode);
  parts[0] = chaining_value;
  parts[1] = (TC_bytes){header, sizeof header};
  parts[2] = command.data;
  result = scp_aes_cmac_parts(session_mac, parts, 3, tag);
  if (result == TC_SCP_OK) {
    memcpy(mac.data, tag, (size_t)mode);
    memcpy(next_chaining_value.data, tag, sizeof tag);
  }
  TC_secure_zero(tag, sizeof tag);
  TC_secure_zero(header, sizeof header);
  return result;
}

#if TC_SCP_ENABLE_03
TC_SCP_result TC_SCP03_command_mac(TC_bytes session_mac, TC_SCP03_mode mode,
                                   TC_bytes chaining_value, TC_SCP_command command, TC_buffer mac,
                                   TC_buffer next_chaining_value)
{
  if (!scp03_key_valid(session_mac) || !scp03_mode_valid(mode))
    return TC_SCP_ARGUMENT;
  return tc_scp_aes_command_mac(session_mac, mode, chaining_value, command, mac,
                                next_chaining_value);
}

TC_SCP_result TC_SCP03_response_mac(TC_bytes session_rmac, TC_SCP03_mode mode,
                                    TC_bytes chaining_value, TC_bytes response_data,
                                    uint16_t status_word, TC_buffer mac)
{
  if (!scp03_key_valid(session_rmac) || !scp03_mode_valid(mode))
    return TC_SCP_ARGUMENT;
  return scp_aes_response_mac(session_rmac, mode, chaining_value, response_data, status_word, mac);
}

TC_SCP_result TC_SCP03_command_encrypt(TC_bytes key, uint32_t counter, TC_bytes plaintext,
                                       TC_buffer ciphertext, size_t* written)
{
  if (!scp03_key_valid(key))
    return TC_SCP_ARGUMENT;
  return scp_aes_encrypt(key, counter, 0, plaintext, ciphertext, written);
}

TC_SCP_result TC_SCP03_response_encrypt(TC_bytes key, uint32_t counter, TC_bytes plaintext,
                                        TC_buffer ciphertext, size_t* written)
{
  if (!scp03_key_valid(key))
    return TC_SCP_ARGUMENT;
  return scp_aes_encrypt(key, counter, 1, plaintext, ciphertext, written);
}

TC_SCP_result TC_SCP03_command_decrypt(TC_bytes key, uint32_t counter, TC_buffer ciphertext,
                                       size_t* written)
{
  if (!scp03_key_valid(key))
    return TC_SCP_ARGUMENT;
  return scp_aes_decrypt(key, counter, 0, ciphertext, written);
}

TC_SCP_result TC_SCP03_response_decrypt(TC_bytes key, uint32_t counter, TC_buffer ciphertext,
                                        size_t* written)
{
  if (!scp03_key_valid(key))
    return TC_SCP_ARGUMENT;
  return scp_aes_decrypt(key, counter, 1, ciphertext, written);
}
#endif

static size_t scp_aes_session_bytes(size_t key_length)
{
  if (!TC_AES_WIDTH_ALLOWED(TC_AES_MESSAGING_WIDTHS, key_length) ||
      key_length > (SIZE_MAX - sizeof(tc_scp_aes_session)) / 3u)
    return 0;
  return sizeof(tc_scp_aes_session) + 3u * key_length;
}

#if TC_SCP_ENABLE_03
size_t TC_SCP03_session_size(size_t key_length)
{
  return TC_AES_WIDTH_ALLOWED(TC_SCP03_AES_MASK, key_length) ? scp_aes_session_bytes(key_length)
                                                             : 0;
}
#endif

#if TC_SCP_ENABLE_11
size_t TC_SCP11_session_size(size_t key_length)
{
  return TC_AES_WIDTH_ALLOWED(TC_SCP11_AES_MASK, key_length) ? scp_aes_session_bytes(key_length)
                                                             : 0;
}
#endif

static size_t scp_aes_session_alignment(void)
{
  struct alignment_probe {
    char byte;
    tc_scp_aes_session header;
  };
  return offsetof(struct alignment_probe, header);
}

#if TC_SCP_ENABLE_03
size_t TC_SCP03_session_alignment(void)
{
  return scp_aes_session_alignment();
}
#endif

#if TC_SCP_ENABLE_11
size_t TC_SCP11_session_alignment(void)
{
  return scp_aes_session_alignment();
}
#endif

tc_scp_aes_session* tc_scp_aes_session_get(TC_buffer storage, uint32_t protocol)
{
  tc_scp_aes_session* session;
  size_t alignment = scp_aes_session_alignment();
  if (!tc_internal_span_valid(storage.data, storage.capacity) || storage.data == NULL ||
      ((uintptr_t)storage.data % alignment) != 0 || storage.capacity < sizeof *session)
    return NULL;
  session = (tc_scp_aes_session*)storage.data;
  if (session->magic != protocol || session->total_size > storage.capacity ||
      session->total_size != scp_aes_session_bytes(session->key_length) ||
      (session->role != TC_SCP_ROLE_HOST && session->role != TC_SCP_ROLE_CARD) ||
      session->state < TC_SCP_SESSION_INITIALIZED || session->state > TC_SCP_SESSION_ABORTED ||
      (session->state != TC_SCP_SESSION_ABORTED &&
       !messaging_mode_valid((TC_SCP03_mode)session->mode)))
    return NULL;
  return session;
}

static int scp_aes_session_io_valid(const tc_scp_aes_session* session, TC_bytes input,
                                    TC_buffer output, TC_bytes descriptor, TC_bytes count)
{
  const TC_bytes writable[] = {{(const uint8_t*)session, session->total_size},
                               {output.data, output.capacity},
                               descriptor,
                               count};
  return tc_internal_writes_disjoint(writable, sizeof writable / sizeof writable[0], &input, 1);
}

#if TC_SCP_ENABLE_11
TC_SCP_result TC_SCP11_messaging_init_with_policy(TC_buffer storage, TC_SCP_role role,
                                                  TC_SCP03_mode mode,
                                                  const TC_SCP11_auth_parameters* parameters,
                                                  const TC_SCP11_session_keys* keys,
                                                  TC_bytes receipt, TC_SCP11_command_policy policy,
                                                  void* policy_context)
{
  tc_scp_aes_session* session;
  TC_SCP03_session_keys destination;
  size_t needed;
  uint8_t security_level;
  if (parameters == NULL || keys == NULL || !messaging_mode_valid(mode) ||
      (role != TC_SCP_ROLE_HOST && role != TC_SCP_ROLE_CARD))
    return TC_SCP_ARGUMENT;
  if (!tc_scp11_variant_enabled(parameters->variant) || !tc_scp11_role_enabled(role))
    return TC_SCP_UNSUPPORTED;
  if (parameters->variant == TC_SCP11_C && role == TC_SCP_ROLE_CARD && policy == NULL)
    return TC_SCP_ARGUMENT;
  const TC_buffer source[] = {keys->encryption, keys->command_mac, keys->response_mac};
  const size_t key_length = keys->key_length;
  if (parameters->key_length != key_length || receipt.length != 16 ||
      !tc_internal_span_valid(receipt.data, receipt.length) ||
      !tc_internal_span_valid(storage.data, storage.capacity))
    return TC_SCP_ARGUMENT;
  if (!TC_AES_WIDTH_ALLOWED(TC_SCP11_AES_MASK, key_length))
    return TC_SCP_UNSUPPORTED;
  needed = scp_aes_session_bytes(key_length);
  if (needed == 0)
    return TC_SCP_UNSUPPORTED;
  if (storage.capacity < needed)
    return TC_SCP_LIMIT;
  if ((uintptr_t)storage.data % scp_aes_session_alignment() != 0 ||
      !tc_internal_ranges_disjoint(storage.data, storage.capacity, receipt.data, receipt.length) ||
      !tc_internal_ranges_disjoint(storage.data, storage.capacity, keys, sizeof *keys) ||
      !tc_internal_ranges_disjoint(storage.data, storage.capacity, parameters, sizeof *parameters))
    return TC_SCP_ARGUMENT;
  for (size_t i = 0; i < sizeof source / sizeof source[0]; ++i)
    if (source[i].capacity != key_length ||
        !tc_internal_span_valid(source[i].data, source[i].capacity) ||
        !tc_internal_ranges_disjoint(storage.data, storage.capacity, source[i].data, key_length))
      return TC_SCP_ARGUMENT;

  security_level = TC_SCP_SECURITY_C_MAC | TC_SCP_SECURITY_R_MAC;
  if (parameters->key_usage == 0x3c)
    security_level |= TC_SCP_SECURITY_C_ENCRYPTION | TC_SCP_SECURITY_R_ENCRYPTION;
  else if (parameters->variant == TC_SCP11_C && parameters->key_usage == 0x74)
    security_level |= TC_SCP_SECURITY_C_ENCRYPTION;
  else if (parameters->variant == TC_SCP11_C && parameters->key_usage == 0x1c)
    security_level = TC_SCP_SECURITY_C_MAC | TC_SCP_SECURITY_C_ENCRYPTION;
  else if (parameters->key_usage != 0x34)
    return TC_SCP_INVALID;

  TC_secure_zero(storage.data, storage.capacity);
  session = (tc_scp_aes_session*)storage.data;
  session->magic = TC_SCP11_SESSION_MAGIC;
  session->total_size = needed;
  session->key_length = (uint8_t)key_length;
  session->role = (uint8_t)role;
  session->mode = (uint8_t)mode;
  session->state = TC_SCP_SESSION_ACTIVE;
  session->security_level = security_level;
  session->base_security_level = security_level;
#if TC_SCP11_ENABLE_CARD
  session->scp11_variant = (uint8_t)parameters->variant;
  session->command_policy = policy;
  session->policy_context = policy_context;
#else
  (void)policy_context;
#endif
  memcpy(session->chaining_value, receipt.data, receipt.length);
  tc_scp_aes_session_keys(session, &destination);
  memcpy(destination.encryption.data, source[0].data, key_length);
  memcpy(destination.command_mac.data, source[1].data, key_length);
  memcpy(destination.response_mac.data, source[2].data, key_length);
  return TC_SCP_OK;
}
TC_SCP_result TC_SCP11_messaging_init(TC_buffer storage, TC_SCP_role role, TC_SCP03_mode mode,
                                      const TC_SCP11_auth_parameters* parameters,
                                      const TC_SCP11_session_keys* keys, TC_bytes receipt)
{
  if (parameters != NULL && parameters->variant == TC_SCP11_C)
    return TC_SCP_UNSUPPORTED;
  return TC_SCP11_messaging_init_with_policy(storage, role, mode, parameters, keys, receipt, NULL,
                                             NULL);
}

#endif

static uint8_t scp_aes_secure_messaging_bit(uint8_t cla)
{
  /* Further CLA coding uses bit 6 to leave room for channel numbers 4–19. */
  return (cla & 0x40u) ? 0x20u : 0x04u;
}

static int scp_aes_expects_response(const tc_scp_aes_session* session)
{
  /* SCP11c offline scripts use command-only messaging. */
  return session->magic != TC_SCP11_SESSION_MAGIC ||
         (session->security_level & TC_SCP_SECURITY_R_MAC);
}

static TC_SCP_result protected_capacity(size_t length, unsigned encrypt, size_t mac_length,
                                        size_t* required)
{
  if (encrypt) {
    const TC_SCP_result result = scp_aes_ciphertext_length(length, &length);
    if (result != TC_SCP_OK)
      return result;
  }
  if (length > SIZE_MAX - mac_length)
    return TC_SCP_LIMIT;
  *required = length + mac_length;
  return TC_SCP_OK;
}

static size_t message_mac_length(const tc_scp_aes_session* session, int response)
{
  const unsigned flag = response ? TC_SCP_SECURITY_R_MAC : TC_SCP_SECURITY_C_MAC;
  return session->security_level & flag ? session->mode : 0u;
}

static TC_SCP_result scp_message_capacity(uint32_t protocol, TC_buffer storage,
                                          TC_SCP_message_operation operation, uint16_t status_word,
                                          size_t length, size_t* required)
{
  const tc_scp_aes_session* session = tc_scp_aes_session_get(storage, protocol);
  if (!session || !required || operation < TC_SCP_COMMAND_PROTECT ||
      operation > TC_SCP_RESPONSE_UNPROTECT ||
      !tc_internal_writes_disjoint((TC_bytes[]){{(const uint8_t*)required, sizeof *required}}, 1,
                                   (TC_bytes[]){{storage.data, storage.capacity}}, 1))
    return TC_SCP_ARGUMENT;

  const int response = operation >= TC_SCP_RESPONSE_PROTECT;
  const int protect = operation == TC_SCP_COMMAND_PROTECT || operation == TC_SCP_RESPONSE_PROTECT;
  const TC_SCP_role role = protect != response ? TC_SCP_ROLE_HOST : TC_SCP_ROLE_CARD;
  if (!tc_scp_aes_session_active(session, role) || (session->pending_response != 0) != response)
    return TC_SCP_INVALID;
  if (response && !scp_aes_status_protected(status_word)) {
    if (protect && length != 0)
      return TC_SCP_ARGUMENT;
    *required = 0;
    return TC_SCP_OK;
  }

  const size_t mac_length = message_mac_length(session, response);
  if (!protect) {
    /* Leave authentication and rejection of short tags to the operation. */
    *required = length >= mac_length ? length - mac_length : 0;
    return TC_SCP_OK;
  }
  const unsigned encryption =
      response ? TC_SCP_SECURITY_R_ENCRYPTION : TC_SCP_SECURITY_C_ENCRYPTION;
  size_t capacity;
  const TC_SCP_result result =
      protected_capacity(length, session->security_level & encryption, mac_length, &capacity);
  if (result != TC_SCP_OK)
    return result;
  if (!response && capacity > 255u)
    return TC_SCP_ARGUMENT;
  *required = capacity;
  return TC_SCP_OK;
}

#if TC_SCP_ENABLE_03
TC_SCP_result TC_SCP03_message_capacity(TC_buffer storage, TC_SCP_message_operation operation,
                                        uint16_t status_word, size_t input_length, size_t* required)
{
  return scp_message_capacity(TC_SCP03_SESSION_MAGIC, storage, operation, status_word, input_length,
                              required);
}
#endif
#if TC_SCP_ENABLE_11
TC_SCP_result TC_SCP11_message_capacity(TC_buffer storage, TC_SCP_message_operation operation,
                                        uint16_t status_word, size_t input_length, size_t* required)
{
  return scp_message_capacity(TC_SCP11_SESSION_MAGIC, storage, operation, status_word, input_length,
                              required);
}
#endif

#include "scp_aes_command_internal.h"
#include "scp_aes_response_internal.h"

#if TC_SCP_ENABLE_03 && TC_SCP03_ENABLE_HOST
TC_SCP_result TC_SCP03_session_response_ne(TC_buffer storage, uint32_t clear_ne,
                                           uint32_t* protected_ne)
{
  return scp_aes_session_response_ne(TC_SCP03_SESSION_MAGIC, storage, clear_ne, protected_ne);
}
#endif
#if TC_SCP_ENABLE_11 && TC_SCP11_ENABLE_HOST
TC_SCP_result TC_SCP11_session_response_ne(TC_buffer storage, uint32_t clear_ne,
                                           uint32_t* protected_ne)
{
  return scp_aes_session_response_ne(TC_SCP11_SESSION_MAGIC, storage, clear_ne, protected_ne);
}
#endif

#if TC_SCP_ENABLE_03 && TC_SCP03_ENABLE_HOST
TC_SCP_result TC_SCP03_session_command_protect(TC_buffer storage, TC_SCP_command command,
                                               TC_buffer output, TC_SCP_command* protected_command,
                                               size_t* written)
{
  return scp_aes_session_command_protect(TC_SCP03_SESSION_MAGIC, storage, command, output,
                                         protected_command, written);
}
#endif

#if TC_SCP_ENABLE_11 && TC_SCP11_ENABLE_HOST
TC_SCP_result TC_SCP11_session_command_protect(TC_buffer storage, TC_SCP_command command,
                                               TC_buffer output, TC_SCP_command* protected_command,
                                               size_t* written)
{
  return scp_aes_session_command_protect(TC_SCP11_SESSION_MAGIC, storage, command, output,
                                         protected_command, written);
}
#endif

#if TC_SCP_ENABLE_03 && TC_SCP03_ENABLE_CARD
TC_SCP_result TC_SCP03_session_command_unprotect(TC_buffer storage,
                                                 TC_SCP_command protected_command,
                                                 TC_buffer clear_data, TC_SCP_command* command)
{
  return scp_aes_session_command_unprotect(TC_SCP03_SESSION_MAGIC, storage, protected_command,
                                           clear_data, command);
}
#endif

#if TC_SCP_ENABLE_11 && TC_SCP11_ENABLE_CARD
TC_SCP_result TC_SCP11_session_command_unprotect(TC_buffer storage,
                                                 TC_SCP_command protected_command,
                                                 TC_buffer clear_data, TC_SCP_command* command)
{
  return scp_aes_session_command_unprotect(TC_SCP11_SESSION_MAGIC, storage, protected_command,
                                           clear_data, command);
}
#endif

#if TC_SCP_ENABLE_03 && TC_SCP03_ENABLE_CARD
TC_SCP_result TC_SCP03_session_response_protect(TC_buffer storage, TC_bytes response_data,
                                                uint16_t status_word, TC_buffer output,
                                                size_t* written)
{
  return scp_aes_session_response_protect(TC_SCP03_SESSION_MAGIC, storage, response_data,
                                          status_word, output, written);
}
#endif

#if TC_SCP_ENABLE_11 && TC_SCP11_ENABLE_CARD
TC_SCP_result TC_SCP11_session_response_protect(TC_buffer storage, TC_bytes response_data,
                                                uint16_t status_word, TC_buffer output,
                                                size_t* written)
{
  return scp_aes_session_response_protect(TC_SCP11_SESSION_MAGIC, storage, response_data,
                                          status_word, output, written);
}
#endif

#if TC_SCP_ENABLE_03 && TC_SCP03_ENABLE_HOST
TC_SCP_result TC_SCP03_session_response_unprotect(TC_buffer storage,
                                                  TC_bytes protected_response_data,
                                                  uint16_t status_word, TC_buffer clear_data,
                                                  size_t* written)
{
  return scp_aes_session_response_unprotect(
      TC_SCP03_SESSION_MAGIC, storage, protected_response_data, status_word, clear_data, written);
}
#endif

#if TC_SCP_ENABLE_11 && TC_SCP11_ENABLE_HOST
TC_SCP_result TC_SCP11_session_response_unprotect(TC_buffer storage,
                                                  TC_bytes protected_response_data,
                                                  uint16_t status_word, TC_buffer clear_data,
                                                  size_t* written)
{
  return scp_aes_session_response_unprotect(
      TC_SCP11_SESSION_MAGIC, storage, protected_response_data, status_word, clear_data, written);
}
#endif

TC_SCP_result tc_scp_aes_session_clear(uint32_t protocol, TC_buffer storage)
{
#if TC_SCP_ENABLE_03 && TC_SCP_ENABLE_11
  const uint32_t other =
      protocol == TC_SCP03_SESSION_MAGIC ? TC_SCP11_SESSION_MAGIC : TC_SCP03_SESSION_MAGIC;
  if (tc_scp_aes_session_get(storage, other) != NULL)
    return TC_SCP_ARGUMENT;
#else
  (void)protocol;
#endif
  if (!tc_internal_span_valid(storage.data, storage.capacity))
    return TC_SCP_ARGUMENT;
  if (storage.capacity != 0)
    TC_secure_zero(storage.data, storage.capacity);
  return TC_SCP_OK;
}

void tc_scp_aes_session_abort(uint32_t protocol, TC_buffer storage)
{
  tc_scp_aes_session* session = tc_scp_aes_session_get(storage, protocol);
  uint32_t magic;
  size_t total;
  uint8_t key_length;
  uint8_t role;
  if (session == NULL) {
    tc_scp_aes_session_clear(protocol, storage);
    return;
  }
  magic = session->magic;
  total = session->total_size;
  key_length = session->key_length;
  role = session->role;
  TC_secure_zero(storage.data, total);
  session = (tc_scp_aes_session*)storage.data;
  session->magic = magic;
  session->total_size = total;
  session->key_length = key_length;
  session->role = role;
  session->state = TC_SCP_SESSION_ABORTED;
}

#if TC_SCP_ENABLE_03
void TC_SCP03_session_abort(TC_buffer storage)
{
  tc_scp_aes_session_abort(TC_SCP03_SESSION_MAGIC, storage);
}
#endif

#if TC_SCP_ENABLE_11
void TC_SCP11_session_abort(TC_buffer storage)
{
  tc_scp_aes_session_abort(TC_SCP11_SESSION_MAGIC, storage);
}
#endif

#if TC_SCP_ENABLE_03
void TC_SCP03_session_clear(TC_buffer storage)
{
  tc_scp_aes_session_clear(TC_SCP03_SESSION_MAGIC, storage);
}
#endif

#if TC_SCP_ENABLE_11
void TC_SCP11_session_clear(TC_buffer storage)
{
  tc_scp_aes_session_clear(TC_SCP11_SESSION_MAGIC, storage);
}
#endif

#endif
