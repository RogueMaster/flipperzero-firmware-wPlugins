/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
/* Detached OSDP Secure Channel cryptography for ACU and PD.
 * Standards: SIA OSDP v2.2 Annex D. The caller handles framing and transport.
 * Configuration: TC_ENABLE_OSDP_SC uses private AES-128 and CBC helpers.
 * Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_OSDP_SC_H_
#define TINY_CRYPTO_OSDP_SC_H_

#include <tiny_crypto/common.h>

#if TC_ENABLE_OSDP_SC
#ifdef __cplusplus
extern "C" {
#endif

/** Outcome of one secure channel step. Check success before advancing the exchange. */
typedef TC_result TC_OSDP_SC_result;
#define TC_OSDP_SC_OK TC_RESULT_OK
#define TC_OSDP_SC_ARGUMENT TC_RESULT_ARGUMENT
#define TC_OSDP_SC_LIMIT TC_RESULT_LIMIT
#define TC_OSDP_SC_STATE TC_RESULT_STATE
#define TC_OSDP_SC_AUTH TC_RESULT_AUTH

/** Selects the installation key or the individually provisioned secure channel base key. */
typedef enum { TC_OSDP_SC_PROVISIONED = 1, TC_OSDP_SC_INSTALLATION = 2 } TC_OSDP_SC_key_source;

/** Initialize with {0}. The fields of this storage are private. Treat a live
 * session as a single owner and call clear before reuse or release. */
typedef struct {
  uint8_t storage[546];
} TC_OSDP_SC_session;

/** Key selection for a cryptographic handshake. Installation mode uses
 * SCBK-D and an empty scbk. Provisioned mode uses a distinct 16-byte key. */
typedef struct {
  TC_OSDP_SC_key_source source;
  TC_bytes scbk;
} TC_OSDP_SC_key;

/* The application transports and validates handshake fields. Keep the
 * session and each output disjoint from one another and from all inputs.
 * Authentication failure clears the session. Clear explicitly if the
 * peer rejects authentication. */

/** Start an empty ACU session with a fresh eight-byte challenge. Retain
 * the session until the PD returns its random value and proof. */
TC_OSDP_SC_result TC_OSDP_SC_acu_start(TC_OSDP_SC_session* session, const TC_OSDP_SC_key* key,
                                       TC_bytes acu_random);

/** Start an empty PD session with the received eight-byte challenge and a
 * fresh eight-byte PD random value. Send the latter and the 16-byte
 * pd_proof to the ACU. */
TC_OSDP_SC_result TC_OSDP_SC_pd_start(TC_OSDP_SC_session* session, const TC_OSDP_SC_key* key,
                                      TC_bytes acu_random, TC_bytes pd_random, TC_buffer pd_proof);

/** Verify the PD's 16-byte proof using its eight-byte random value.
 * On success, send the 16-byte acu_proof and await the initial R-MAC. */
TC_OSDP_SC_result TC_OSDP_SC_acu_verify(TC_OSDP_SC_session* session, TC_bytes pd_random,
                                        TC_bytes pd_proof, TC_buffer acu_proof);

/** Verify the 16-byte ACU proof. On success, send the 16-byte initial_rmac.
 * The PD can then open the first command. */
TC_OSDP_SC_result TC_OSDP_SC_pd_complete(TC_OSDP_SC_session* session, TC_bytes acu_proof,
                                         TC_buffer initial_rmac);

/** Check the 16-byte initial R-MAC from the PD. On success, the ACU
 * can seal the first command. */
TC_OSDP_SC_result TC_OSDP_SC_acu_complete(TC_OSDP_SC_session* session, TC_bytes initial_rmac);

/** Return the padded size in bytes. Empty data needs zero bytes.
 * A NULL output or a size overflow returns TC_OSDP_SC_ARGUMENT. */
TC_OSDP_SC_result TC_OSDP_SC_ciphertext_size(size_t plaintext, size_t* ciphertext);

/* Authenticate prefix followed by ciphertext. The prefix contains the
 * application-encoded bytes covered by the MAC. For authentication without
 * encryption, put all authenticated bytes in the prefix and pass empty data.
 * The session, output buffers and length result must be mutually disjoint
 * and disjoint from the inputs. A failed authentication clears the session. */

/** Protect the next outgoing message. Provide the ciphertext capacity from
 * TC_OSDP_SC_ciphertext_size and at least four bytes for the tag. Success
 * advances the session to receive the peer's message. */
TC_OSDP_SC_result TC_OSDP_SC_seal(TC_OSDP_SC_session* session, TC_bytes prefix, TC_bytes plaintext,
                                  TC_buffer ciphertext, TC_buffer tag);

/** Verify a four-byte tag before decrypting. Provide plaintext capacity
 * for the full ciphertext. Only success sets *written to the unpadded
 * length and advances the session to send the next message. */
TC_OSDP_SC_result TC_OSDP_SC_open(TC_OSDP_SC_session* session, TC_bytes prefix, TC_bytes ciphertext,
                                  TC_bytes tag, TC_buffer plaintext, size_t* written);

/** Return 1 when the established session uses the default installation key
 * SCBK-D. Return 0 for a provisioned, pending, cleared or NULL session. */
int TC_OSDP_SC_uses_installation_key(const TC_OSDP_SC_session* session);

/** Wipe the session. NULL is ignored. */
void TC_OSDP_SC_clear(TC_OSDP_SC_session* session);

#ifdef __cplusplus
}
#endif
#endif
#endif
