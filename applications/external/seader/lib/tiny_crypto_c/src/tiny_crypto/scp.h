/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* GlobalPlatform Secure Channel Protocol cryptography and session state.
 *
 * SCP01 and SCP02 use two-key TDEA. SCP03 and SCP11 use AES for secure
 * messaging. The caller owns transport and storage.
 *
 * Standards: GlobalPlatform Card Specification v2.2.1 Appendix D (SCP01)
 * and v2.3.1 Appendix E (SCP02), Amendment D v1.2 (SCP03), and
 * Amendment F v1.4 (SCP11).
 * Configuration: TC_ENABLE_SCP and the protocol-specific TC_SCP_ENABLE_*
 * switches. Contracts: docs/api.md and docs/scp.md.
 */
#ifndef TINY_CRYPTO_SCP_H_
#define TINY_CRYPTO_SCP_H_

#include <tiny_crypto/common.h>
#include <tiny_crypto/des.h>
#if TC_SCP_ENABLE_11
#include <tiny_crypto/ec.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define TC_SCP_TDEA_KEY_BYTES 16u
#define TC_SCP_TDEA_CHALLENGE_BYTES 8u
#define TC_SCP02_SEQUENCE_COUNTER_BYTES 2u
#define TC_SCP02_CARD_CHALLENGE_BYTES 6u
#define TC_SCP_TDEA_CRYPTOGRAM_BYTES 8u
#define TC_SCP03_BLOCK_BYTES 16u

/** Chooses the S8 or S16 challenge and cryptogram length. */
typedef enum { TC_SCP03_S8 = 8, TC_SCP03_S16 = 16 } TC_SCP03_mode;

/** Identifies the SCP11 authentication variant used by both parties. */
typedef enum { TC_SCP11_A = 0x11, TC_SCP11_B = 0x12, TC_SCP11_C = 0x13 } TC_SCP11_variant;

/** Outcome of a GlobalPlatform session step or protected message operation. */
typedef TC_result TC_SCP_result;
#define TC_SCP_OK TC_RESULT_OK
#define TC_SCP_INVALID TC_RESULT_INVALID
#define TC_SCP_ARGUMENT TC_RESULT_ARGUMENT
#define TC_SCP_UNSUPPORTED TC_RESULT_UNSUPPORTED
#define TC_SCP_LIMIT TC_RESULT_LIMIT
#define TC_SCP_ERROR TC_RESULT_ERROR

/* Secure-messaging levels use the values carried in EXTERNAL AUTHENTICATE. */
#define TC_SCP_SECURITY_NONE 0x00u
#define TC_SCP_SECURITY_C_MAC 0x01u
#define TC_SCP_SECURITY_C_ENCRYPTION 0x02u
#define TC_SCP_SECURITY_R_MAC 0x10u
#define TC_SCP_SECURITY_R_ENCRYPTION 0x20u

/** Selects the host or card side of the exchange. */
typedef enum { TC_SCP_ROLE_HOST = 1, TC_SCP_ROLE_CARD = 2 } TC_SCP_role;

/** Current stage of secure channel establishment or messaging. */
typedef enum {
  TC_SCP_SESSION_EMPTY,
  TC_SCP_SESSION_INITIALIZED,
  TC_SCP_SESSION_PEER_AUTHENTICATED,
  TC_SCP_SESSION_RESPONSE_PENDING,
  TC_SCP_SESSION_ACTIVE,
  TC_SCP_SESSION_ABORTED
} TC_SCP_session_state;

/** A short APDU command before its C-MAC is appended. Le is intentionally
 * separate because neither SCP01 nor SCP02 includes it in C-MAC input. */
typedef struct {
  uint8_t cla;
  uint8_t ins;
  uint8_t p1;
  uint8_t p2;
  TC_bytes data;
} TC_SCP_command;

/** Reused TDEA schedule and scratch storage. A session borrows this workspace
 * from successful initialization until clear. Sequential sessions may share
 * it, including a host/card pair. Use separate workspaces for concurrent calls.
 * Keep it disjoint from all session, input and output storage. */
typedef struct {
  TC_DES_key_bundle key;
  uint8_t scratch[264];
} TC_SCP_TDEA_workspace;

/** SCP01 session keys. Each key is a two-key TDEA bundle K1 || K2. */
typedef struct {
  uint8_t encryption[TC_SCP_TDEA_KEY_BYTES];
  uint8_t command_mac[TC_SCP_TDEA_KEY_BYTES];
} TC_SCP01_session_keys;

/** SCP02 session keys. The data-encryption key is derived even when command
 * or response encryption is not selected, because PUT KEY may use it. */
typedef struct {
  uint8_t encryption[TC_SCP_TDEA_KEY_BYTES];
  uint8_t command_mac[TC_SCP_TDEA_KEY_BYTES];
  uint8_t response_mac[TC_SCP_TDEA_KEY_BYTES];
  uint8_t data_encryption[TC_SCP_TDEA_KEY_BYTES];
} TC_SCP02_session_keys;

/** State for one SCP01 exchange. Clear it before reusing the storage. */
typedef struct {
  TC_SCP01_session_keys keys;
  TC_SCP_TDEA_workspace* workspace;
  uint8_t card_cryptogram[TC_SCP_TDEA_CRYPTOGRAM_BYTES];
  uint8_t host_cryptogram[TC_SCP_TDEA_CRYPTOGRAM_BYTES];
  uint8_t command_icv[TC_SCP_TDEA_CRYPTOGRAM_BYTES];
  uint8_t implementation;
  uint8_t security_level;
  uint8_t role;
  uint8_t state;
  uint8_t first_command;
} TC_SCP01_session;

/** State for one SCP02 exchange, including active message authentication chains. */
typedef struct {
  TC_SCP02_session_keys keys;
  TC_SCP_TDEA_workspace* workspace;
  uint8_t card_cryptogram[TC_SCP_TDEA_CRYPTOGRAM_BYTES];
  uint8_t host_cryptogram[TC_SCP_TDEA_CRYPTOGRAM_BYTES];
  uint8_t command_icv[TC_SCP_TDEA_CRYPTOGRAM_BYTES];
  uint8_t response_icv[TC_SCP_TDEA_CRYPTOGRAM_BYTES];
  uint8_t initial_response_icv[TC_SCP_TDEA_CRYPTOGRAM_BYTES];
  uint8_t implementation;
  uint8_t security_level;
  uint8_t role;
  uint8_t state;
  uint8_t first_command;
  uint8_t rmac_active;
} TC_SCP02_session;

/** Caller-owned SCP03 session-key storage. Each buffer has the negotiated AES
 * width, so an AES-128-only session does not reserve AES-256 storage. */
typedef struct {
  TC_buffer encryption;
  TC_buffer command_mac;
  TC_buffer response_mac;
  size_t key_length;
} TC_SCP03_session_keys;

/** Caller-owned SCP11 key storage. Each buffer supplies the negotiated AES
 * width, 16, 24, or 32 bytes. The receipt key is short-lived and must be
 * cleared immediately after the authentication receipt is checked. */
typedef struct {
  TC_buffer receipt;
  TC_buffer encryption;
  TC_buffer command_mac;
  TC_buffer response_mac;
  TC_buffer data_encryption;
  size_t key_length;
} TC_SCP11_session_keys;

#if TC_SCP_ENABLE_01
/** SCP01 permits only implementation options 05 and 15. */
TC_SCP_result TC_SCP01_implementation_check(uint8_t implementation);

/** Derive SCP01 S-ENC and S-MAC session keys. static_encryption and
 * static_mac are 16-byte two-key TDEA bundles. host_challenge and
 * card_challenge are exactly eight bytes. Inputs and output must be
 * disjoint. The operation wipes the workspace after use. On success out
 * owns secret key material and must be cleared. */
TC_SCP_result TC_SCP01_session_keys_derive(TC_SCP_TDEA_workspace* workspace,
                                           TC_bytes static_encryption, TC_bytes static_mac,
                                           TC_bytes host_challenge, TC_bytes card_challenge,
                                           TC_SCP01_session_keys* out);

#if TC_SCP01_ENABLE_CARD
/** Generate the eight-byte card or host authentication cryptogram. Card
 * authentication orders host || card. Host authentication orders card ||
 * host. Keep the workspace, inputs, and output disjoint. The operation wipes
 * the workspace after use. A valid output span shorter than eight bytes
 * returns TC_SCP_LIMIT. */
TC_SCP_result TC_SCP01_card_cryptogram(TC_SCP_TDEA_workspace* workspace,
                                       TC_bytes session_encryption, TC_bytes host_challenge,
                                       TC_bytes card_challenge, TC_buffer cryptogram);
#endif
#if TC_SCP01_ENABLE_HOST
/** Generate the host proof from the session keys and the challenges of this exchange. */
TC_SCP_result TC_SCP01_host_cryptogram(TC_SCP_TDEA_workspace* workspace,
                                       TC_bytes session_encryption, TC_bytes host_challenge,
                                       TC_bytes card_challenge, TC_buffer cryptogram);
#endif

#if TC_SCP01_ENABLE_HOST
/** Verify a peer cryptogram in constant time. A different cryptogram returns
 * TC_SCP_INVALID. Argument failures return TC_SCP_ARGUMENT. */
TC_SCP_result TC_SCP01_card_cryptogram_verify(TC_SCP_TDEA_workspace* workspace,
                                              TC_bytes session_encryption, TC_bytes host_challenge,
                                              TC_bytes card_challenge, TC_bytes cryptogram);
#endif
#if TC_SCP01_ENABLE_CARD
/** Check the host cryptogram against the challenges from this exchange before accepting the
 * peer. */
TC_SCP_result TC_SCP01_host_cryptogram_verify(TC_SCP_TDEA_workspace* workspace,
                                              TC_bytes session_encryption, TC_bytes host_challenge,
                                              TC_bytes card_challenge, TC_bytes cryptogram);
#endif

/** Wipe an SCP01 session key set. NULL is a no-op. */
void TC_SCP01_session_keys_clear(TC_SCP01_session_keys* keys);

/** Configuration and challenge inputs for starting an SCP01 session. */
typedef struct {
  TC_SCP_role role;
  uint8_t implementation;
  TC_bytes static_encryption;
  TC_bytes static_mac;
  TC_bytes host_challenge;
  TC_bytes card_challenge;
} TC_SCP01_session_request;

/** Pass a zero-initialized session on first use. Clear it before reusing it
 * with a different workspace. The request and its inputs are borrowed only
 * for the call. */
TC_SCP_result TC_SCP01_session_init(TC_SCP01_session* session,
                                    const TC_SCP01_session_request* request,
                                    TC_SCP_TDEA_workspace* workspace);
#if TC_SCP01_ENABLE_HOST
/** Verify the card cryptogram against the challenges supplied at init. */
TC_SCP_result TC_SCP01_session_authenticate_peer(TC_SCP01_session* session,
                                                 TC_bytes card_cryptogram);
/** Build EXTERNAL AUTHENTICATE using authenticated session keys. Pass the
 * secure-messaging CLA. A successful command borrows 16 bytes of output
 * through its data span. Finish the host when the card status arrives. */
TC_SCP_result TC_SCP01_host_external_command(TC_SCP01_session* session, uint8_t cla,
                                             uint8_t security_level, TC_buffer output,
                                             TC_SCP_command* command);
/** Finish host authentication with the status word returned for EXTERNAL AUTHENTICATE. */
TC_SCP_result TC_SCP01_host_external_finish(TC_SCP01_session* session, uint16_t status_word);
#endif
#if TC_SCP01_ENABLE_CARD
/** Write the eight-byte cryptogram for INITIALIZE UPDATE. Accept a complete
 * EXTERNAL AUTHENTICATE command, including its C-MAC, to activate the card.
 * A failed authentication aborts the channel and wipes its keys. */
TC_SCP_result TC_SCP01_card_session_cryptogram(const TC_SCP01_session* session, TC_buffer output);
/** Verify EXTERNAL AUTHENTICATE on the card side before accepting protected commands. */
TC_SCP_result TC_SCP01_card_external_accept(TC_SCP01_session* session, TC_SCP_command command);
#endif
#if TC_SCP01_ENABLE_HOST
/** Secure APDU helpers require C-MAC. Send plain APDUs through the transport
 * directly at levels without C-MAC. Output and result descriptors must be
 * disjoint from input and each other. Receive publishes results on success. */
TC_SCP_result TC_SCP01_command_protect(TC_SCP01_session* session, TC_SCP_command command,
                                       TC_buffer output, size_t* written);
#endif
#if TC_SCP01_ENABLE_CARD
/** Process the incoming command at the negotiated security level. Use the recovered data only
 * on success. */
TC_SCP_result TC_SCP01_command_unprotect(TC_SCP01_session* session, TC_bytes protected_command,
                                         TC_buffer clear_data, TC_SCP_command* command);
#endif
/** Abort the exchange and clear the active session before starting another handshake. */
void TC_SCP01_session_abort(TC_SCP01_session* session);
/** Wipe session keys and the borrowed workspace. */
void TC_SCP01_session_clear(TC_SCP01_session* session);
#endif

#if TC_SCP_ENABLE_03 || TC_SCP_ENABLE_11
/** Identifies the direction and protection operation for a message capacity query. */
typedef enum {
  TC_SCP_COMMAND_PROTECT = 1,
  TC_SCP_COMMAND_UNPROTECT,
  TC_SCP_RESPONSE_PROTECT,
  TC_SCP_RESPONSE_UNPROTECT
} TC_SCP_message_operation;

#if TC_SCP_ENABLE_03
/** Measure the output capacity for a message in the current session state.
 * For decryption this includes padding until authentication completes.
 * The query does not authenticate the input or advance the session. The
 * status word applies only to responses. Required changes only on OK. */
TC_SCP_result TC_SCP03_message_capacity(TC_buffer storage, TC_SCP_message_operation operation,
                                        uint16_t status_word, size_t input_length,
                                        size_t* required);
#endif
#if TC_SCP_ENABLE_11
/** Determine the required output capacity before processing an SCP11 message. */
TC_SCP_result TC_SCP11_message_capacity(TC_buffer storage, TC_SCP_message_operation operation,
                                        uint16_t status_word, size_t input_length,
                                        size_t* required);
#endif
#endif

#if TC_SCP_ENABLE_03
/** Validate the SCP03 i bitmap from Amendment D v1.2 Table 5-1. */
TC_SCP_result TC_SCP03_implementation_check(uint8_t implementation);

/** Derive a pseudo-random card challenge from the incremented, nonzero
 * three-byte sequence counter and the invoking application AID (5 to 16 bytes).
 * A valid output span shorter than the selected mode returns TC_SCP_LIMIT. */
TC_SCP_result TC_SCP03_pseudorandom_card_challenge(TC_bytes static_encryption, TC_SCP03_mode mode,
                                                   TC_bytes sequence_counter,
                                                   TC_bytes application_aid,
                                                   TC_buffer card_challenge);

/** Initialize caller-owned session-key storage. All buffers must have the same
 * capacity: 16, 24 or 32 bytes. Their contents are cleared. */
TC_SCP_result TC_SCP03_session_keys_init(TC_SCP03_session_keys* keys, TC_buffer encryption,
                                         TC_buffer command_mac, TC_buffer response_mac);

/** Derive S-ENC, S-MAC and S-RMAC for SCP03 Amendment D v1.2. Static keys
 * have the same AES width, 16, 24 or 32 bytes. Challenges are both eight
 * bytes in S8 or both sixteen bytes in S16. */
TC_SCP_result TC_SCP03_session_keys_derive(TC_bytes static_encryption, TC_bytes static_mac,
                                           TC_SCP03_mode mode, TC_bytes host_challenge,
                                           TC_bytes card_challenge, TC_SCP03_session_keys* out);

#if TC_SCP03_ENABLE_CARD
/** Generate and verify the S8 or S16 authentication cryptograms. The mode
 * selects the challenge and output lengths. */
TC_SCP_result TC_SCP03_card_cryptogram(TC_bytes session_mac, TC_SCP03_mode mode,
                                       TC_bytes host_challenge, TC_bytes card_challenge,
                                       TC_buffer cryptogram);
#endif
#if TC_SCP03_ENABLE_HOST
/** Generate the host proof from the session keys and the challenges of this exchange. */
TC_SCP_result TC_SCP03_host_cryptogram(TC_bytes session_mac, TC_SCP03_mode mode,
                                       TC_bytes host_challenge, TC_bytes card_challenge,
                                       TC_buffer cryptogram);
/** Check the card cryptogram against the challenges from this exchange before accepting the
 * peer. */
TC_SCP_result TC_SCP03_card_cryptogram_verify(TC_bytes session_mac, TC_SCP03_mode mode,
                                              TC_bytes host_challenge, TC_bytes card_challenge,
                                              TC_bytes cryptogram);
#endif
#if TC_SCP03_ENABLE_CARD
/** Check the host cryptogram against the challenges from this exchange before accepting the
 * peer. */
TC_SCP_result TC_SCP03_host_cryptogram_verify(TC_bytes session_mac, TC_SCP03_mode mode,
                                              TC_bytes host_challenge, TC_bytes card_challenge,
                                              TC_bytes cryptogram);
#endif
/** Wipe the SCP03 session keys state before releasing or reusing its storage. */
void TC_SCP03_session_keys_clear(TC_SCP03_session_keys* keys);

/** Compute a command C-MAC over the canonical basic-channel header. command
 * data is already encrypted when C-ENCRYPTION applies. chaining_value is the
 * previous full 16-byte C-MAC. next_chaining_value receives the new full
 * value while mac receives its S8 or S16 wire prefix. */
TC_SCP_result TC_SCP03_command_mac(TC_bytes session_mac, TC_SCP03_mode mode,
                                   TC_bytes chaining_value, TC_SCP_command command, TC_buffer mac,
                                   TC_buffer next_chaining_value);

/** Compute an R-MAC over chaining_value || response_data || status_word.
 * Error status words outside 9000, 62xx, and 63xx return UNSUPPORTED because
 * SCP03 sends those responses without secure messaging. */
TC_SCP_result TC_SCP03_response_mac(TC_bytes session_rmac, TC_SCP03_mode mode,
                                    TC_bytes chaining_value, TC_bytes response_data,
                                    uint16_t status_word, TC_buffer mac);

/** Encrypt one command or response data field with the per-command counter.
 * The helpers add ISO 7816-4 80 00... padding. Empty data remains empty.
 * command_counter starts at one after EXTERNAL AUTHENTICATE. */
TC_SCP_result TC_SCP03_command_encrypt(TC_bytes session_encryption, uint32_t command_counter,
                                       TC_bytes plaintext, TC_buffer ciphertext, size_t* written);
/** Encrypt the response using the session keys and the counter for the corresponding command. */
TC_SCP_result TC_SCP03_response_encrypt(TC_bytes session_encryption, uint32_t command_counter,
                                        TC_bytes plaintext, TC_buffer ciphertext, size_t* written);

/** Decrypt and remove ISO 7816-4 padding in place. *written is the plaintext
 * length. Authentication must succeed before a caller releases plaintext. */
TC_SCP_result TC_SCP03_command_decrypt(TC_bytes session_encryption, uint32_t command_counter,
                                       TC_buffer ciphertext, size_t* written);
/** Decrypt the response with the matching command counter after checking its authentication. */
TC_SCP_result TC_SCP03_response_decrypt(TC_bytes session_encryption, uint32_t command_counter,
                                        TC_buffer ciphertext, size_t* written);

/** Reusable SCP03 credentials. The implementation selects the S8 or S16
 * challenge and MAC width. Key spans are borrowed only during begin. */
typedef struct {
  uint8_t implementation;
  TC_bytes static_encryption;
  TC_bytes static_mac;
} TC_SCP03_configuration;

/** Host and card challenges from the same authentication exchange. */
typedef struct {
  TC_bytes host;
  TC_bytes card;
} TC_SCP03_challenges;

/** Opaque caller-owned session state. Query the exact size for the selected
 * AES width. After preflight, begin clears the supplied storage capacity.
 * Keep storage disjoint from inputs and outputs, including their descriptors.
 * Clear the previous session through its original buffer before reusing a
 * smaller view of the same allocation. */
size_t TC_SCP03_session_size(size_t key_length);
/** Return the required alignment of the session storage in bytes. */
size_t TC_SCP03_session_alignment(void);

#if TC_SCP03_ENABLE_HOST
/** Verify the card cryptogram from INITIALIZE UPDATE and prepare the host
 * for EXTERNAL AUTHENTICATE. Challenges and configuration may be released
 * after this call. Failed peer authentication aborts the session. */
TC_SCP_result TC_SCP03_host_begin(TC_buffer storage, const TC_SCP03_configuration* configuration,
                                  TC_SCP03_challenges challenges, TC_bytes card_cryptogram);

/** Build EXTERNAL AUTHENTICATE. The returned command borrows output and
 * has no Le. Finish with the response status before sending protected
 * commands. An unsuccessful status aborts the session. */
TC_SCP_result TC_SCP03_host_external_command(TC_buffer storage, uint8_t cla, uint8_t security_level,
                                             TC_buffer output, TC_SCP_command* command);
/** Finish host authentication with the status word returned for EXTERNAL AUTHENTICATE. */
TC_SCP_result TC_SCP03_host_external_finish(TC_buffer storage, uint16_t status_word);
#endif

#if TC_SCP03_ENABLE_CARD
/** Prepare the card's INITIALIZE UPDATE cryptogram and the matching
 * handshake state. The returned cryptogram borrows output. Challenges
 * and configuration may be released after this call. */
TC_SCP_result TC_SCP03_card_begin(TC_buffer storage, const TC_SCP03_configuration* configuration,
                                  TC_SCP03_challenges challenges, TC_buffer output,
                                  TC_bytes* card_cryptogram);

/** Verify EXTERNAL AUTHENTICATE and activate the card. Authentication
 * failure aborts the session. */
TC_SCP_result TC_SCP03_card_external_accept(TC_buffer storage, TC_SCP_command command);
#endif

#if TC_SCP03_ENABLE_HOST
/** Protect the outgoing command at the negotiated security level. Keep the resulting session
 * state for the next exchange. */
TC_SCP_result TC_SCP03_session_command_protect(TC_buffer storage, TC_SCP_command command,
                                               TC_buffer output, TC_SCP_command* protected_command,
                                               size_t* written);
#endif
#if TC_SCP03_ENABLE_CARD
/** Process the incoming command at the negotiated security level. Use the recovered data only
 * on success. */
TC_SCP_result TC_SCP03_session_command_unprotect(TC_buffer storage,
                                                 TC_SCP_command protected_command,
                                                 TC_buffer clear_data, TC_SCP_command* command);
/** Protect the outgoing response at the negotiated security level. Keep the resulting session
 * state for the next exchange. */
TC_SCP_result TC_SCP03_session_response_protect(TC_buffer storage, TC_bytes response_data,
                                                uint16_t status_word, TC_buffer output,
                                                size_t* written);
#endif
#if TC_SCP03_ENABLE_HOST
/** Return the maximum protected short-APDU Ne for the requested clear Ne
 * (0 to 256). The result excludes SW1 and SW2 and is capped at 256.
 * The host must separately enforce the clear Ne after verification. */
TC_SCP_result TC_SCP03_session_response_ne(TC_buffer storage, uint32_t clear_ne,
                                           uint32_t* protected_ne);
/** Process the incoming response at the negotiated security level. Use the recovered data
 * only on success. */
TC_SCP_result TC_SCP03_session_response_unprotect(TC_buffer storage,
                                                  TC_bytes protected_response_data,
                                                  uint16_t status_word, TC_buffer clear_data,
                                                  size_t* written);
#endif
/** Start response authentication with the selected response security level. */
TC_SCP_result TC_SCP03_session_begin_rmac(TC_buffer storage, uint8_t response_security_level);
/** End response authentication for the established session. */
TC_SCP_result TC_SCP03_session_end_rmac(TC_buffer storage);
/** Abort an initialized session and wipe its keys. If its header is
 * invalid, wipe the supplied storage span. */
void TC_SCP03_session_abort(TC_buffer storage);
/** Wipe the supplied storage span, including unused capacity. Leave a
 * recognized session for the other protocol intact. */
void TC_SCP03_session_clear(TC_buffer storage);
#endif

#if TC_SCP_ENABLE_11
enum { TC_SCP11_SUPPORT_A = 1u << 0, TC_SCP11_SUPPORT_B = 1u << 1, TC_SCP11_SUPPORT_C = 1u << 2 };

enum {
  TC_SCP11_PERSISTENT_OCE_KEY = 1u << 0,
  TC_SCP11_CERTIFICATE_CHAIN = 1u << 1,
  TC_SCP11_BF20_A = 1u << 2,
  TC_SCP11_BF20_C = 1u << 3,
  TC_SCP11_GP_CERTIFICATES = 1u << 4,
  TC_SCP11_X509_CERTIFICATES = 1u << 5
};

/** Selects the SCP11 implementation options used during key agreement. */
typedef struct {
  uint8_t variants;
  uint8_t capabilities;
  TC_SCP03_mode mode;
} TC_SCP11_implementation;

/** Decode the one- or two-octet implementation option from the protocol OID.
 * Pass only the encoded option octets. The output is cleared on failure. */
TC_SCP_result TC_SCP11_implementation_parse(TC_bytes encoded, TC_SCP11_implementation* out);

/** Identifies the certificate encoding selected for the exchange. */
typedef enum { TC_SCP11_CERTIFICATE_GP, TC_SCP11_CERTIFICATE_X509 } TC_SCP11_certificate_format;

/** Leaf and concatenated intermediates borrowed from the SCP11 certificate response. */
typedef struct {
  TC_SCP11_certificate_format format;
  size_t count;
  TC_bytes intermediates;
  TC_bytes leaf;
} TC_SCP11_certificate_store;

/** Parse one complete BF21 response data field, excluding APDU status bytes.
 * The leaf is the final certificate. Intermediates are concatenated in wire
 * order, starting closest to the trust anchor. Both spans borrow the input,
 * which must remain unchanged. This checks framing and format consistency.
 * The caller validates the chain before using the key. Failure leaves out intact. */
TC_SCP_result TC_SCP11_certificate_store_parse(TC_bytes encoded, size_t max_certificates,
                                               TC_SCP11_certificate_store* out);

/** Write one borrowed span per certificate in anchor-to-leaf wire order.
 * Pass the resulting X.509 spans to TC_X509_path_validate. The input must
 * remain unchanged. On a framing or capacity failure, outputs stay intact. */
TC_SCP_result TC_SCP11_certificate_store_chain(TC_bytes encoded, TC_bytes* chain, size_t capacity,
                                               size_t* count);

/** Intended use of a GlobalPlatform certificate key. */
typedef enum { TC_SCP11_GP_KEY_AGREEMENT, TC_SCP11_GP_SIGNATURE_VERIFICATION } TC_SCP11_gp_usage;

/** Parsed GlobalPlatform certificate fields, retaining the original signed representation. */
typedef struct {
  TC_SCP11_gp_usage usage;
  TC_bytes serial;
  TC_bytes issuer;
  TC_bytes subject;
  TC_bytes effective_date;
  TC_bytes expiration_date;
  TC_bytes authorizations;
  TC_bytes point;
  TC_bytes key_parameter_reference;
  TC_bytes signature;
  TC_bytes signed_data;
} TC_SCP11_gp_certificate;

/** Parse the fields of a GP certificate. Spans borrow the input. The signed
 * span excludes the outer header and signature field, and retains the
 * original TLV encodings. Check trust, dates, and key parameters before
 * using the point. Failure leaves out intact. */
TC_SCP_result TC_SCP11_gp_certificate_parse(TC_bytes encoded, TC_SCP11_gp_certificate* out);

#if TC_EC_VERIFY_MASK
/** Verify a fixed-width r || s GP certificate signature with the already
 * trusted issuer key and its SHA-2 algorithm. The caller verifies the chain, dates,
 * identity, and key usage before treating the subject as authorized. */
TC_SCP_result TC_SCP11_gp_certificate_verify_signature(TC_bytes encoded, TC_EC_curve issuer_curve,
                                                       TC_hash_algorithm hash,
                                                       TC_bytes issuer_point,
                                                       TC_ECDSA_workspace* workspace,
                                                       TC_work_budget* work);
#endif

#if TC_EC_VERIFY_MASK && TC_EC_VALIDATE_MASK
/** Trusted issuer information for checking GlobalPlatform certificates. */
typedef struct {
  TC_bytes identifier;
  TC_bytes point;
  TC_EC_curve curve;
} TC_SCP11_gp_anchor;

/** Verify a BF21 GP chain against a trusted CA key. Supply today's date as
 * YYYYMMDD and the expected end-entity subject identifier. The verified
 * leaf borrows the store bytes. Apply the deployment's revocation or
 * serial allowlist policy before using the leaf. Failure leaves out intact. */
TC_SCP_result TC_SCP11_gp_store_authorize(TC_bytes encoded, size_t max_certificates,
                                          const TC_SCP11_gp_anchor* anchor,
                                          TC_bytes expected_subject, uint32_t today,
                                          TC_ECDSA_workspace* workspace, TC_work_budget* work,
                                          TC_SCP11_gp_certificate* out);
#endif

/** Authorization data used to check privileges and permitted operations. */
typedef struct {
  TC_bytes registry;
  TC_bytes system;
} TC_SCP11_authorizations;

/** Parse the BF20 value from a GP certificate or the decoded SCP11
 * authorization extension from an X.509 certificate. Returned spans
 * borrow the template contents. Validate the certificate and apply its
 * authorization rules before accepting commands. Failure leaves out intact. */
TC_SCP_result TC_SCP11_authorizations_parse(TC_bytes value, TC_SCP11_authorizations* out);

/** Identifies the GlobalPlatform extension carried by an X.509 certificate. */
typedef enum { TC_SCP11_X509_AUTHORIZATION, TC_SCP11_X509_SUBJECT_ID } TC_SCP11_x509_extension_kind;

/** Parsed GlobalPlatform extension value for certificate authorization checks. */
typedef struct {
  TC_SCP11_x509_extension_kind kind;
  TC_SCP11_authorizations authorizations;
  TC_bytes subject_id;
} TC_SCP11_x509_extension;

/** Decode one SCP11-specific critical extension. Pass the OID contents and
 * extnValue contents returned by the X.509 extension reader. The parsed
 * spans borrow value. Unknown OIDs return UNSUPPORTED. Failure leaves out
 * intact. The caller must validate the X.509 path before using the result. */
TC_SCP_result TC_SCP11_x509_extension_parse(TC_bytes oid, int critical, TC_bytes value,
                                            TC_SCP11_x509_extension* out);

/** Selects the application identifier matching rule for an authorization check. */
typedef enum {
  TC_SCP11_AID_LEGACY_INSTALL = 0x8a,
  TC_SCP11_AID_DELETE = 0x8e,
  TC_SCP11_AID_UPGRADE = 0x8f,
  TC_SCP11_AID_APPLICATION = 0x90,
  TC_SCP11_AID_LOAD_FILE = 0x91
} TC_SCP11_aid_rule;

/** Check a 5- to 16-byte AID against the selected BF20 prefix rule. Missing
 * rules, nonmatching prefixes and malformed rules return INVALID.
 * The caller selects which rules apply to the command and verifies any
 * additional requirements such as privileges or load-file identity. */
TC_SCP_result TC_SCP11_authorizations_match_aid(const TC_SCP11_authorizations* rules,
                                                TC_SCP11_aid_rule rule, TC_bytes aid);

/** Check a validated three-byte GlobalPlatform privilege field against the
 * BF20 grant. The Security Domain must also enforce its own privileges.
 * Missing, duplicate, malformed, or insufficient grants return INVALID. */
TC_SCP_result TC_SCP11_authorizations_check_privileges(const TC_SCP11_authorizations* rules,
                                                       TC_bytes requested);

/** Selects the memory category for an authorization limit. */
typedef enum {
  TC_SCP11_MEMORY_VOLATILE = 0x82,
  TC_SCP11_MEMORY_NONVOLATILE = 0x83
} TC_SCP11_memory_kind;

/** Check a new Security Domain's effective cumulative memory grant against
 * the BF20 ceiling. Supply the requested or inherited grant in bytes, or
 * NULL if neither exists. A ceiling requires a grant within its limit.
 * The caller resolves the Security Domain hierarchy before this check. */
TC_SCP_result TC_SCP11_authorizations_check_memory(const TC_SCP11_authorizations* rules,
                                                   TC_SCP11_memory_kind kind,
                                                   const uint32_t* effective_grant);

/** Identifies how STORE DATA objects are framed for authorization checks. */
typedef enum { TC_SCP11_STORE_DATA_DGI, TC_SCP11_STORE_DATA_TLV } TC_SCP11_store_data_format;

/** Check a complete, reassembled STORE DATA field targeting a Security Domain
 * when BF20 applies. Every top-level item must appear in the applicable
 * allowlist. Missing lists, empty data, and malformed fields return INVALID. */
TC_SCP_result TC_SCP11_authorizations_store_data(const TC_SCP11_authorizations* rules,
                                                 TC_SCP11_store_data_format format, TC_bytes data);

/** Parameters shared by the two sides of an SCP11 authentication exchange. */
typedef struct {
  TC_SCP11_variant variant;
  uint8_t key_usage;
  uint8_t key_length;
  uint8_t key_version;
  TC_bytes host_id;
  TC_bytes ca_klcc_id;
} TC_SCP11_auth_parameters;

/** Encode the MUTUAL or INTERNAL AUTHENTICATE data field. The leading
 * crt_length bytes are the encoded A6 object used for the receipt.
 * The encoder checks that the curve is enabled and the uncompressed SEC 1
 * encoding has its point width. The caller validates curve membership.
 * Output storage and inputs must be separate. Failure leaves outputs intact.
 * Pass {NULL, 0} as output to measure the command and CRT without encoding. */
TC_SCP_result TC_SCP11_auth_command_data(TC_EC_curve curve,
                                         const TC_SCP11_auth_parameters* parameters,
                                         TC_bytes oce_ephemeral_public, TC_buffer output,
                                         size_t* written, size_t* crt_length);

/** Security domain public key and receipt from the authentication reply. */
typedef struct {
  TC_bytes sd_public;
  TC_bytes receipt;
} TC_SCP11_auth_response;

/** Parsed authentication request and key agreement inputs. */
typedef struct {
  TC_SCP11_auth_parameters parameters;
  TC_bytes crt;
  TC_bytes oce_ephemeral_public;
} TC_SCP11_auth_command;

/** Parse authentication command data with the key version from APDU P1.
 * Returned spans borrow the input. The CRT retains its original encoding
 * for receipt verification. Validate the curve point before using it.
 * Failure leaves out intact. */
TC_SCP_result TC_SCP11_auth_command_parse(TC_EC_curve curve, uint8_t key_version, TC_bytes input,
                                          TC_SCP11_auth_command* out);

/** Encoded authentication reply size, or zero for an unavailable curve. */
size_t TC_SCP11_auth_response_size(TC_EC_curve curve);

/** Encode response data without the APDU status word. The SD supplies the
 * ephemeral point for SCP11a/b and the static point for SCP11c. Output
 * storage and inputs must be separate. Failure leaves outputs intact. */
TC_SCP_result TC_SCP11_auth_response_data(TC_EC_curve curve, TC_bytes sd_public, TC_bytes receipt,
                                          TC_buffer output, size_t* written);

/** Parse response data without the APDU status word. Returned spans borrow
 * the input, which must remain unchanged. Validate the point and verify
 * the receipt before accepting the peer. Failure leaves out intact. */
TC_SCP_result TC_SCP11_auth_response_parse(TC_EC_curve curve, TC_bytes input,
                                           TC_SCP11_auth_response* out);

/** Build X9.63 SharedInfo from authentication parameters. With a HostID,
 * supply SIN and SDIN for SCP11a/b, or the Card Group ID as sin_or_group
 * and an empty sdin for SCP11c. Without a HostID, pass both spans empty.
 * Inputs and output storage must be separate. Failure leaves outputs intact. */
TC_SCP_result TC_SCP11_shared_info_encode(const TC_SCP11_auth_parameters* parameters,
                                          TC_bytes sin_or_group, TC_bytes sdin, TC_buffer output,
                                          size_t* written);

/** Exact scratch capacity in bytes for host confirmation or a card reply.
 * Each identifier has the same presence and size rules as SharedInfo.
 * The result includes both ECDH outputs. Failure leaves required intact. */
TC_SCP_result TC_SCP11_handshake_scratch_size(TC_EC_curve curve, TC_SCP11_variant variant,
                                              size_t host_id_length, size_t sin_or_group_length,
                                              size_t sdin_length, size_t* required);

/** X9.63 KDF with SHA-256 as required by SCP11 v1.4 section 3.1.2. The
 * requested output length selects how many counter blocks are generated.
 * Inputs and output must be disjoint. */
TC_SCP_result TC_SCP11_x963_sha256(TC_bytes shared_secret, TC_bytes shared_info,
                                   TC_buffer key_data);

/** Calculate or verify the full 16-byte MUTUAL/INTERNAL AUTHENTICATE receipt.
 * crt_tlv is the exact encoded A6 object from the command. Public keys are
 * uncompressed SEC 1 points. This helper supplies their 5F49 TLV headers.
 * Receipt generation returns TC_SCP_LIMIT for a valid output span shorter
 * than 16 bytes. */
TC_SCP_result TC_SCP11_receipt(TC_bytes receipt_key, TC_bytes crt_tlv,
                               TC_bytes oce_ephemeral_public, TC_bytes sd_public,
                               TC_buffer receipt);
/** Check the receipt against the authentication command and response before using session
 * keys. */
TC_SCP_result TC_SCP11_receipt_verify(TC_bytes receipt_key, TC_bytes crt_tlv,
                                      TC_bytes oce_ephemeral_public, TC_bytes sd_public,
                                      TC_bytes receipt);

/** Bind five caller buffers to one SCP11 key set and clear their contents.
 * TC_SCP11_AES_WIDTHS selects the accepted key widths. A disabled width
 * returns TC_SCP_UNSUPPORTED before the descriptor or buffers are changed.
 * Buffers must be pairwise disjoint and have the same AES key capacity. */
TC_SCP_result TC_SCP11_session_keys_init(TC_SCP11_session_keys* keys, TC_buffer receipt,
                                         TC_buffer encryption, TC_buffer command_mac,
                                         TC_buffer response_mac, TC_buffer data_encryption);

/** Keys and algorithm choices for one SCP11 key agreement. */
typedef struct {
  TC_SCP11_variant variant;
  TC_SCP_role role;
  TC_EC_curve curve;
  TC_bytes local_static_private;
  TC_bytes local_ephemeral_private;
  TC_bytes peer_static_public;
  TC_bytes peer_ephemeral_public;
  TC_bytes shared_info;
} TC_SCP11_key_agreement_request;

/** Keep each request and its borrowed bytes readable through its call and
 * disjoint from writable storage.
 *
 * Run both ECDH operations for SCP11a, b, or c and derive the receipt key,
 * S-ENC, S-MAC, S-RMAC, and S-DEK. Key roles determine which local private
 * key is paired with each peer public key. scratch needs two curve-coordinate
 * widths and is wiped before return. Keys, workspace, work budget, scratch,
 * and every input must be disjoint. */
TC_SCP_result TC_SCP11_session_keys_derive(const TC_SCP11_key_agreement_request* request,
                                           TC_SCP11_session_keys* keys, TC_EC_workspace* workspace,
                                           TC_work_budget* work, TC_buffer scratch);

/** Reusable parameters for an SCP11 Security Domain. The identifier spans
 * remain borrowed and must stay valid for each handshake using this configuration. */
typedef struct {
  TC_EC_curve curve;
  uint8_t key_version;
  TC_bytes sin_or_group;
  TC_bytes sdin;
} TC_SCP11_configuration;

#if TC_SCP11_ENABLE_HOST
/** Host inputs for validating the card's authentication response. */
typedef struct {
  TC_bytes command;
  TC_bytes response;
  TC_bytes trusted_sd_public;
  TC_bytes local_static_private;
  TC_bytes local_ephemeral_private;
} TC_SCP11_host_confirm_request;

/** Verify the SD response and retain the confirmed session keys. The caller
 * authorizes trusted_sd_public and supplies the exact command data it sent.
 * Pass an empty local_static_private for SCP11b. Supply card identifiers as
 * for TC_SCP11_shared_info_encode. Scratch holds two coordinate widths plus
 * the encoded SharedInfo. Keep configuration, request and their borrowed
 * spans separate from writable storage.
 * Once storage is validated, any failure clears the keys. Derivation wipes
 * scratch, and successful verification wipes the receipt key. If supplied,
 * verified_receipt receives the authenticated span borrowed from response
 * on success. Keep its descriptor in separate writable storage. */
TC_SCP_result TC_SCP11_host_confirm(const TC_SCP11_configuration* configuration,
                                    const TC_SCP11_host_confirm_request* request,
                                    TC_SCP11_session_keys* keys, TC_EC_workspace* workspace,
                                    TC_work_budget* work, TC_buffer scratch,
                                    TC_bytes* verified_receipt);
#endif

#if TC_SCP11_ENABLE_CARD
/** Card inputs for establishing session keys and constructing the authentication reply. */
typedef struct {
  TC_bytes command;
  TC_bytes peer_static_public;
  TC_bytes local_static_private;
  TC_bytes local_ephemeral_private;
  TC_bytes local_public;
} TC_SCP11_card_reply_request;

/** The caller supplies output. The reply fields borrow its bytes on success. */
typedef struct {
  TC_buffer output;
  TC_bytes encoded;
  TC_bytes receipt;
} TC_SCP11_card_response;

/** Process authentication command data and produce the SD response. For
 * SCP11a/c peer_static_public must come from the authorized OCE certificate.
 * For SCP11b pass an empty peer_static_public. Supply the public point
 * paired with the SD ephemeral scalar for SCP11a/b or static scalar for
 * SCP11c. Keys remain provisional until the first protected command.
 * Scratch holds two coordinate widths plus the encoded SharedInfo.
 * Keep configuration, request and their borrowed spans separate from
 * writable storage. Keep the response descriptor separate from all inputs
 * and writable buffers. On failure the descriptor retains its input values. */
TC_SCP_result TC_SCP11_card_reply(const TC_SCP11_configuration* configuration,
                                  const TC_SCP11_card_reply_request* request,
                                  TC_SCP11_session_keys* keys, TC_EC_workspace* workspace,
                                  TC_work_budget* work, TC_buffer scratch,
                                  TC_SCP11_card_response* response);
#endif

/** Wipe every key buffer while preserving its address and capacity. */
void TC_SCP11_session_keys_clear(TC_SCP11_session_keys* keys);

/** Initialize SCP03-format messaging with confirmed SCP11a/b keys and the
 * exact authentication receipt. Use the SCP11 session size, alignment,
 * message and cleanup APIs. The card establishes peer possession when
 * it verifies the first protected command. Storage must be separate from
 * the inputs. SCP11c requires replay authorization and returns UNSUPPORTED. */
TC_SCP_result TC_SCP11_messaging_init(TC_buffer storage, TC_SCP_role role, TC_SCP03_mode mode,
                                      const TC_SCP11_auth_parameters* parameters,
                                      const TC_SCP11_session_keys* keys, TC_bytes receipt);

/** The card calls this after authenticating and decrypting a command. Only
 * OK permits dispatch. Borrow the command for the call and do not reenter
 * the session. The caller keeps the policy context alive until cleanup. */
typedef TC_SCP_result (*TC_SCP11_command_policy)(void* context, const TC_SCP_command* command);

/** SCP11c card sessions require a policy that applies the Security Domain's
 * authorization and transaction state. A denial aborts the session. A card
 * can also supply a policy for SCP11a. Share one active SCP11c session per
 * Security Domain at the application boundary. After preflight, initialization
 * clears the supplied storage capacity. Keep storage disjoint from the inputs
 * and their descriptors. Clear the previous session through its original
 * buffer before reusing a smaller view of the same allocation. */
TC_SCP_result TC_SCP11_messaging_init_with_policy(TC_buffer storage, TC_SCP_role role,
                                                  TC_SCP03_mode mode,
                                                  const TC_SCP11_auth_parameters* parameters,
                                                  const TC_SCP11_session_keys* keys,
                                                  TC_bytes receipt, TC_SCP11_command_policy policy,
                                                  void* policy_context);

/** Allocate the queried capacity at the reported alignment before calling
 * TC_SCP11_messaging_init. A zero size means the AES width is unavailable.
 * Process each response before the next command during online messaging.
 * SCP11c command-only sessions can process consecutive protected commands.
 * Keep input, output and session storage disjoint. Pass the response status
 * word separately.
 * Abort wipes keys and leaves the session terminal. Clear wipes and
 * invalidates the storage so it can be released or initialized again. */
size_t TC_SCP11_session_size(size_t key_length);
/** Return the required alignment of the session storage in bytes. */
size_t TC_SCP11_session_alignment(void);
#if TC_SCP11_ENABLE_HOST
/** Protect the outgoing command at the negotiated security level. Keep the resulting session
 * state for the next exchange. */
TC_SCP_result TC_SCP11_session_command_protect(TC_buffer storage, TC_SCP_command command,
                                               TC_buffer output, TC_SCP_command* protected_command,
                                               size_t* written);
#endif
#if TC_SCP11_ENABLE_CARD
/** Process the incoming command at the negotiated security level. Use the recovered data only
 * on success. */
TC_SCP_result TC_SCP11_session_command_unprotect(TC_buffer storage,
                                                 TC_SCP_command protected_command,
                                                 TC_buffer clear_data, TC_SCP_command* command);
#endif
#if TC_SCP11_ENABLE_CARD
/** Protect the outgoing response at the negotiated security level. Keep the resulting session
 * state for the next exchange. */
TC_SCP_result TC_SCP11_session_response_protect(TC_buffer storage, TC_bytes response_data,
                                                uint16_t status_word, TC_buffer output,
                                                size_t* written);
#endif
#if TC_SCP11_ENABLE_HOST
/** Return the maximum protected short-APDU Ne for the requested clear Ne
 * (0 to 256). The result excludes SW1 and SW2 and is capped at 256.
 * Enforce the clear Ne after verification. SCP11c command-only sessions
 * have no response Ne and return TC_SCP_INVALID. */
TC_SCP_result TC_SCP11_session_response_ne(TC_buffer storage, uint32_t clear_ne,
                                           uint32_t* protected_ne);
/** Process the incoming response at the negotiated security level. Use the recovered data
 * only on success. */
TC_SCP_result TC_SCP11_session_response_unprotect(TC_buffer storage,
                                                  TC_bytes protected_response_data,
                                                  uint16_t status_word, TC_buffer clear_data,
                                                  size_t* written);
#endif
/** Abort an initialized session and wipe its keys. If its header is
 * invalid, wipe the supplied storage span. */
void TC_SCP11_session_abort(TC_buffer storage);
/** Wipe the supplied storage span, including unused capacity. Leave a
 * recognized session for the other protocol intact. */
void TC_SCP11_session_clear(TC_buffer storage);
#endif

#if TC_SCP_ENABLE_02
/** Validate the SCP02 i bitmap. Bit b8 is reserved. Both mandatory explicit
 * and implicit combinations, plus their defined bitmap variants, are
 * accepted when their fields are internally consistent. */
TC_SCP_result TC_SCP02_implementation_check(uint8_t implementation);
/** Derive explicit-initiation SCP02 S-ENC, S-MAC, S-RMAC and S-DEK keys from
 * three 16-byte static keys and the two-byte card sequence counter. A card
 * with one base key passes the same span for all three static-key inputs.
 * Keep the workspace, inputs, and output disjoint. The operation wipes the
 * workspace after use. */
TC_SCP_result TC_SCP02_session_keys_derive(TC_SCP_TDEA_workspace* workspace,
                                           TC_bytes static_encryption, TC_bytes static_mac,
                                           TC_bytes static_data_encryption,
                                           TC_bytes sequence_counter, TC_SCP02_session_keys* out);

#if TC_SCP02_ENABLE_CARD
/** Generate explicit-initiation SCP02 authentication cryptograms. The card
 * form authenticates host || sequence-counter || card. The host form
 * authenticates sequence-counter || card || host. Keep the workspace, inputs,
 * and output disjoint. The operation wipes the workspace after use. A valid
 * output span shorter than eight bytes returns TC_SCP_LIMIT. */
TC_SCP_result TC_SCP02_card_cryptogram(TC_SCP_TDEA_workspace* workspace,
                                       TC_bytes session_encryption, TC_bytes host_challenge,
                                       TC_bytes sequence_counter, TC_bytes card_challenge,
                                       TC_buffer cryptogram);
#endif
#if TC_SCP02_ENABLE_HOST
/** Generate the host proof from the session keys and the challenges of this exchange. */
TC_SCP_result TC_SCP02_host_cryptogram(TC_SCP_TDEA_workspace* workspace,
                                       TC_bytes session_encryption, TC_bytes host_challenge,
                                       TC_bytes sequence_counter, TC_bytes card_challenge,
                                       TC_buffer cryptogram);
#endif
#if TC_SCP02_ENABLE_HOST
/** Check the card cryptogram against the challenges from this exchange before accepting the
 * peer. */
TC_SCP_result TC_SCP02_card_cryptogram_verify(TC_SCP_TDEA_workspace* workspace,
                                              TC_bytes session_encryption, TC_bytes host_challenge,
                                              TC_bytes sequence_counter, TC_bytes card_challenge,
                                              TC_bytes cryptogram);
#endif
#if TC_SCP02_ENABLE_CARD
/** Check the host cryptogram against the challenges from this exchange before accepting the
 * peer. */
TC_SCP_result TC_SCP02_host_cryptogram_verify(TC_SCP_TDEA_workspace* workspace,
                                              TC_bytes session_encryption, TC_bytes host_challenge,
                                              TC_bytes sequence_counter, TC_bytes card_challenge,
                                              TC_bytes cryptogram);
#endif

/** Wipe an SCP02 session key set. NULL is a no-op. */
void TC_SCP02_session_keys_clear(TC_SCP02_session_keys* keys);

#if TC_SCP02_ENABLE_CARD
/** Write the six-byte challenge. Keep the workspace and output separate
 * from each other and from the inputs. The operation wipes the workspace
 * after use. */
TC_SCP_result TC_SCP02_pseudorandom_challenge(TC_SCP_TDEA_workspace* workspace,
                                              TC_bytes command_mac_key, TC_bytes application_aid,
                                              TC_buffer challenge);
#endif
/** Configuration and challenge inputs for starting an SCP02 session. */
typedef struct {
  TC_SCP_role role;
  uint8_t implementation;
  TC_bytes static_encryption;
  TC_bytes static_mac;
  TC_bytes static_data_encryption;
  TC_bytes sequence_counter;
  TC_bytes application_aid;
  /* Explicit initiation uses eight host bytes and six card bytes. */
  TC_bytes host_challenge;
  TC_bytes card_challenge;
} TC_SCP02_session_request;

/** Pass a zero-initialized session on first use. Clear it before reusing it
 * with a different workspace. The request and its inputs are borrowed only
 * for the call. */
TC_SCP_result TC_SCP02_session_init(TC_SCP02_session* session,
                                    const TC_SCP02_session_request* request,
                                    TC_SCP_TDEA_workspace* workspace);
#if TC_SCP02_ENABLE_HOST
/** Verify the card cryptogram against the challenges supplied at init. */
TC_SCP_result TC_SCP02_session_authenticate_peer(TC_SCP02_session* session,
                                                 TC_bytes card_cryptogram);
/** Build EXTERNAL AUTHENTICATE using authenticated session keys. Pass the
 * secure-messaging CLA. A successful command borrows 16 bytes of output
 * through its data span. Finish the host when the card status arrives. */
TC_SCP_result TC_SCP02_host_external_command(TC_SCP02_session* session, uint8_t cla,
                                             uint8_t security_level, TC_buffer output,
                                             TC_SCP_command* command);
/** Finish host authentication with the status word returned for EXTERNAL AUTHENTICATE. */
TC_SCP_result TC_SCP02_host_external_finish(TC_SCP02_session* session, uint16_t status_word);
#endif
#if TC_SCP02_ENABLE_CARD
/** Write the eight-byte cryptogram for INITIALIZE UPDATE. Accept a complete
 * EXTERNAL AUTHENTICATE command, including its C-MAC, to activate the card.
 * A failed authentication aborts the channel and wipes its keys. */
TC_SCP_result TC_SCP02_card_session_cryptogram(const TC_SCP02_session* session, TC_buffer output);
/** Verify EXTERNAL AUTHENTICATE on the card side before accepting protected commands. */
TC_SCP_result TC_SCP02_card_external_accept(TC_SCP02_session* session, TC_SCP_command command);
#endif
#if TC_SCP02_ENABLE_HOST
/** Secure APDU helpers require C-MAC. Send plain APDUs through the transport
 * directly at levels without C-MAC. Output and result descriptors must be
 * disjoint from input and each other. Receive publishes results on success. */
TC_SCP_result TC_SCP02_command_protect(TC_SCP02_session* session, TC_SCP_command command,
                                       TC_buffer output, size_t* written);
#endif
#if TC_SCP02_ENABLE_CARD
/** Process the incoming command at the negotiated security level. Use the recovered data only
 * on success. */
TC_SCP_result TC_SCP02_command_unprotect(TC_SCP02_session* session, TC_bytes protected_command,
                                         TC_buffer clear_data, TC_SCP_command* command);
/** Protect the outgoing response at the negotiated security level. Keep the resulting session
 * state for the next exchange. */
TC_SCP_result TC_SCP02_response_protect(TC_SCP02_session* session, TC_SCP_command stripped_command,
                                        TC_bytes response_data, uint16_t status_word,
                                        TC_buffer output, size_t* written);
#endif
#if TC_SCP02_ENABLE_HOST
/** Process the incoming response at the negotiated security level. Use the recovered data
 * only on success. */
TC_SCP_result TC_SCP02_response_unprotect(TC_SCP02_session* session,
                                          TC_SCP_command stripped_command,
                                          TC_bytes protected_response, TC_buffer clear_data,
                                          size_t* written, uint16_t* status_word);
#endif
/** After protecting or accepting BEGIN R-MAC, enable MAC protection starting
 * with its response. P1=0x10 selects every response. P1=0x00 is unsupported. */
TC_SCP_result TC_SCP02_begin_rmac(TC_SCP02_session* session, TC_SCP_command command);
#if TC_SCP02_ENABLE_CARD
/** After accepting END R-MAC, write the current eight-byte MAC for the response.
 * P2=0x01 keeps the response chain open. P2=0x03 closes it. */
TC_SCP_result TC_SCP02_card_end_rmac(TC_SCP02_session* session, TC_SCP_command command,
                                     TC_buffer current_rmac);
#endif
#if TC_SCP02_ENABLE_HOST
/** Verify SW=0x9000 and the eight-byte END R-MAC response before applying P2.
 * A rejected response returns TC_SCP_INVALID and wipes the session keys. */
TC_SCP_result TC_SCP02_host_end_rmac(TC_SCP02_session* session, TC_SCP_command command,
                                     uint16_t status_word, TC_bytes received_rmac);
#endif
/** Abort the exchange and clear the active session before starting another handshake. */
void TC_SCP02_session_abort(TC_SCP02_session* session);
/** Wipe session keys and the borrowed workspace. */
void TC_SCP02_session_clear(TC_SCP02_session* session);
#endif

#ifdef __cplusplus
}
#endif
#endif
