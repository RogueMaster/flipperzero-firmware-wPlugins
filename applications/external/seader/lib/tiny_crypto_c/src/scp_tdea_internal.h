/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_SCP_TDEA_INTERNAL_H_
#define TC_SCP_TDEA_INTERNAL_H_

#include "scp_buffer_internal.h"
#include "des_internal.h"

static inline void tc_scp_tdea_activate(uint8_t* first_command, uint8_t* state, uint8_t* card,
                                        uint8_t* host)
{
  *first_command = 0;
  *state = TC_SCP_SESSION_ACTIVE;
  TC_secure_zero(card, TC_SCP_TDEA_CRYPTOGRAM_BYTES);
  TC_secure_zero(host, TC_SCP_TDEA_CRYPTOGRAM_BYTES);
}

int tc_scp_span_is(TC_bytes span, size_t length);
int tc_scp_disjoint(const void* output, size_t length, TC_bytes input);
int tc_scp_tdea_storage_disjoint(const void* session, size_t session_size,
                                 const TC_SCP_TDEA_workspace* workspace, const TC_bytes* buffers,
                                 size_t buffer_count);
int tc_scp_tdea_io_disjoint(const void* session, size_t session_size,
                            const TC_SCP_TDEA_workspace* workspace, const TC_bytes* writes,
                            size_t write_count, const TC_bytes* inputs, size_t input_count);
TC_status tc_scp_key_load(TC_SCP_TDEA_workspace* workspace, TC_bytes key);
void tc_scp_tdea_encrypt(TC_SCP_TDEA_workspace* workspace, uint8_t block[8]);
#if TC_SCP01_ENABLE_HOST || TC_SCP_ENABLE_02
TC_status tc_scp_tdea_cbc_encrypt(TC_SCP_TDEA_workspace* workspace, uint8_t* data, size_t length);
#endif
#if TC_SCP01_ENABLE_CARD || TC_SCP02_ENABLE_CARD
TC_status tc_scp_tdea_cbc_decrypt(TC_SCP_TDEA_workspace* workspace, uint8_t* data, size_t length);
#endif
TC_status tc_scp_full_mac(TC_SCP_TDEA_workspace* workspace, TC_bytes data, const uint8_t iv[8],
                          uint8_t tag[8]);
TC_status tc_scp_retail_mac(TC_SCP_TDEA_workspace* workspace, TC_bytes data, const uint8_t iv[8],
                            uint8_t tag[8]);
TC_status tc_scp_pad80(TC_bytes input, TC_buffer output, size_t prefix, size_t* written);
#if TC_SCP01_ENABLE_CARD
int tc_scp01_clear_length(const uint8_t* data, size_t length, size_t* clear_length);
#endif
TC_SCP_result tc_scp_command_mac(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                 const uint8_t chain[8], TC_SCP_command command, int retail,
                                 int encrypt_icv, int unmodified, size_t wire_length,
                                 uint8_t tag[8]);
uint8_t tc_scp_mac_cla(uint8_t cla, int protected_header);
uint8_t tc_scp_wire_cla(uint8_t cla);
#if TC_SCP01_ENABLE_CARD || TC_SCP02_ENABLE_CARD
uint8_t tc_scp_clear_cla(uint8_t cla);
#endif
int tc_scp_level_valid(uint8_t level, int rmac);

enum {
  TC_SCP_EXTERNAL_RETAIL = 1,
  TC_SCP_EXTERNAL_UNMODIFIED = 2,
};
int tc_scp_external_cla(uint8_t cla, int supplementary);
#if TC_SCP01_ENABLE_HOST || TC_SCP02_ENABLE_HOST
TC_SCP_result tc_scp_tdea_verify_peer(const void* session, size_t session_size,
                                      const TC_SCP_TDEA_workspace* workspace,
                                      const uint8_t expected[TC_SCP_TDEA_CRYPTOGRAM_BYTES],
                                      TC_bytes received, uint8_t* state);
TC_SCP_result tc_scp_external_build(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                    TC_SCP_command auth, unsigned mac_options, TC_buffer output,
                                    uint8_t tag[8], TC_SCP_command* command);
#endif
#if TC_SCP01_ENABLE_CARD || TC_SCP02_ENABLE_CARD
TC_SCP_result tc_scp_external_check(TC_SCP_TDEA_workspace* workspace, TC_bytes key,
                                    TC_SCP_command command, unsigned mac_options,
                                    const uint8_t host_cryptogram[8], uint8_t tag[8]);
#endif
TC_SCP_result tc_scp01_cryptogram(TC_SCP_TDEA_workspace* workspace, TC_bytes key, TC_bytes host,
                                  TC_bytes card, TC_buffer output, int host_cryptogram);
TC_SCP_result tc_scp02_cryptogram(TC_SCP_TDEA_workspace* workspace, TC_bytes key, TC_bytes host,
                                  TC_bytes sequence, TC_bytes card, TC_buffer output,
                                  int host_cryptogram);

TC_SCP_result
tc_scp02_session_keys_derive_for_counters(TC_SCP_TDEA_workspace* workspace,
                                          TC_bytes static_encryption, TC_bytes static_mac,
                                          TC_bytes static_data_encryption, TC_bytes command_counter,
                                          TC_bytes response_counter, TC_SCP02_session_keys* out);
TC_SCP_result tc_scp_compare(const uint8_t expected[8], TC_bytes received);

#endif
