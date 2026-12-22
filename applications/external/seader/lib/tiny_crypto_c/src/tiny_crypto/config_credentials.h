/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* Credential formats, data codecs and card commands.
 * Configuration: docs/configuration.md. Contracts: docs/api.md. */
#ifndef TINY_CRYPTO_CONFIG_RESOLVING
#include "config.h"
#else

#ifndef TC_ENABLE_KEY_CHALLENGE
#define TC_ENABLE_KEY_CHALLENGE TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_KEY_CHALLENGE != 0 && TC_ENABLE_KEY_CHALLENGE != 1
#error "TC_ENABLE_KEY_CHALLENGE must be 0 or 1"
#endif
#ifndef TC_KEY_CHALLENGE_ENABLE_ECDSA
#define TC_KEY_CHALLENGE_ENABLE_ECDSA TC_ENABLE_KEY_CHALLENGE
#endif
#ifndef TC_KEY_CHALLENGE_ENABLE_RSA_V15
#define TC_KEY_CHALLENGE_ENABLE_RSA_V15 TC_ENABLE_KEY_CHALLENGE
#endif
#ifndef TC_KEY_CHALLENGE_ENABLE_RSA_PSS
#define TC_KEY_CHALLENGE_ENABLE_RSA_PSS TC_ENABLE_KEY_CHALLENGE
#endif
#if (TC_KEY_CHALLENGE_ENABLE_ECDSA != 0 && TC_KEY_CHALLENGE_ENABLE_ECDSA != 1) ||                  \
    (TC_KEY_CHALLENGE_ENABLE_RSA_V15 != 0 && TC_KEY_CHALLENGE_ENABLE_RSA_V15 != 1) ||              \
    (TC_KEY_CHALLENGE_ENABLE_RSA_PSS != 0 && TC_KEY_CHALLENGE_ENABLE_RSA_PSS != 1)
#error "Key challenge scheme switches must be 0 or 1"
#endif
#define TC_KEY_CHALLENGE_RSA_V15_WIDTHS                                                            \
  (TC_KEY_CHALLENGE_ENABLE_RSA_V15 ? TC_RSA_ENCODE_V15_MASK : 0)
#define TC_KEY_CHALLENGE_RSA_PSS_WIDTHS                                                            \
  (TC_KEY_CHALLENGE_ENABLE_RSA_PSS ? TC_RSA_PSS_ENCODE_MASK : 0)
#define TC_KEY_CHALLENGE_RSA_WIDTHS                                                                \
  (TC_KEY_CHALLENGE_RSA_V15_WIDTHS | TC_KEY_CHALLENGE_RSA_PSS_WIDTHS)
#ifndef TC_ENABLE_GZIP
#define TC_ENABLE_GZIP TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_PIV_ENABLE_CERTIFICATE_GZIP
#define TC_PIV_ENABLE_CERTIFICATE_GZIP TC_PROFILE_VALUE(0, 0, 0, 0)
#endif
#define TC_GZIP_NEEDS_DECODER (TC_ENABLE_GZIP || TC_PIV_ENABLE_CERTIFICATE_GZIP)
#if TC_ENABLE_GZIP != 0 && TC_ENABLE_GZIP != 1
#error "TC_ENABLE_GZIP must be 0 or 1"
#endif
#ifndef TC_ENABLE_CRC
#define TC_ENABLE_CRC TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_CRC != 0 && TC_ENABLE_CRC != 1
#error "TC_ENABLE_CRC must be 0 or 1"
#endif
#ifndef TC_ENABLE_MD5
#define TC_ENABLE_MD5 TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_MD5_PUBLIC_ONESHOT
#define TC_MD5_PUBLIC_ONESHOT TC_ENABLE_MD5
#endif
#ifndef TC_MD5_PUBLIC_STREAM
#define TC_MD5_PUBLIC_STREAM TC_ENABLE_MD5
#endif
#if (TC_MD5_PUBLIC_ONESHOT || TC_MD5_PUBLIC_STREAM) && !TC_ENABLE_MD5
#error "Public MD5 requires its engine"
#endif
#if TC_ENABLE_MD5 != 0 && TC_ENABLE_MD5 != 1
#error "TC_ENABLE_MD5 must be 0 or 1"
#endif
#ifndef TC_ENABLE_TWIC_CCL
#define TC_ENABLE_TWIC_CCL TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_TWIC_CCL != 0 && TC_ENABLE_TWIC_CCL != 1
#error "TC_ENABLE_TWIC_CCL must be 0 or 1"
#endif

/* CCL row parsing, streaming import, lookup, and snapshot publication. */
#define TC_CCL_OP_ROW (1u << 0)
#define TC_CCL_OP_STREAM (1u << 1)
#define TC_CCL_OP_CSV_LOOKUP (1u << 2)
#define TC_CCL_OP_INDEX_SOURCE (1u << 3)
#define TC_CCL_OP_INDEX_MEMORY (1u << 4)
#define TC_CCL_OP_FRESHNESS (1u << 5)
#define TC_CCL_OP_SNAPSHOT (1u << 6)
#define TC_CCL_OP_ALL 127u
#ifndef TC_TWIC_CCL_OPERATIONS
#define TC_TWIC_CCL_OPERATIONS TC_CCL_OP_ALL
#endif
#if (TC_TWIC_CCL_OPERATIONS < 0 || TC_TWIC_CCL_OPERATIONS > TC_CCL_OP_ALL)
#error "Invalid TWIC canceled card list operation mask"
#endif
#define TC_CCL_SELECTED(op) (TC_ENABLE_TWIC_CCL && (TC_TWIC_CCL_OPERATIONS & TC_CCL_OP_##op))
#define TC_CCL_NEEDS_STREAM (TC_CCL_SELECTED(STREAM) || TC_CCL_SELECTED(CSV_LOOKUP))
#define TC_CCL_NEEDS_ROW (TC_CCL_SELECTED(ROW) || TC_CCL_NEEDS_STREAM)
#define TC_CCL_NEEDS_MEMORY (TC_CCL_SELECTED(INDEX_MEMORY) || TC_CCL_SELECTED(SNAPSHOT))
#define TC_CCL_HAS_INDEX (TC_CCL_SELECTED(INDEX_SOURCE) || TC_CCL_SELECTED(INDEX_MEMORY))
#define TC_CCL_NEEDS_INDEX (TC_CCL_HAS_INDEX || TC_CCL_SELECTED(SNAPSHOT))

/* TWIC Legacy and NEXGEN card support in the PIV modules (TWIC Part 2 v5):
 * the TWIC application, its card profiles and their object, key and
 * credential rules. */
#ifndef TC_ENABLE_TWIC
#define TC_ENABLE_TWIC TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_TWIC != 0 && TC_ENABLE_TWIC != 1
#error "TC_ENABLE_TWIC must be 0 or 1"
#endif

/* Standalone credential formats can be selected without certificate parsing. */
#ifndef TC_ENABLE_AAMVA
#define TC_ENABLE_AAMVA TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_FASCN
#define TC_ENABLE_FASCN TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_TWIC_UUID
#define TC_ENABLE_TWIC_UUID TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_ENABLE_TWIC_TPK
#define TC_ENABLE_TWIC_TPK TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if (TC_ENABLE_AAMVA != 0 && TC_ENABLE_AAMVA != 1) ||                                              \
    (TC_ENABLE_FASCN != 0 && TC_ENABLE_FASCN != 1) ||                                              \
    (TC_ENABLE_TWIC_UUID != 0 && TC_ENABLE_TWIC_UUID != 1) ||                                      \
    (TC_ENABLE_TWIC_TPK != 0 && TC_ENABLE_TWIC_TPK != 1)
#error "Standalone credential format switches must be 0 or 1"
#endif
/* Formats retain any private readers needed by typed credential parsers. */
#define TC_FORMAT_OP_AAMVA_SUBFILE (1u << 0)
#define TC_FORMAT_OP_AAMVA_FIELD (1u << 1)
#define TC_FORMAT_OP_FASCN_READ (1u << 2)
#define TC_FORMAT_OP_FASCN_WRITE (1u << 3)
#define TC_FORMAT_OP_TWIC_UUID_READ (1u << 4)
#define TC_FORMAT_OP_TWIC_UUID_WRITE (1u << 5)
#define TC_FORMAT_OP_TWIC_UUID_MATCH (1u << 6)
#define TC_FORMAT_OP_TWIC_TPK_CARD (1u << 7)
#define TC_FORMAT_OP_TWIC_TPK_BARCODE (1u << 8)
#define TC_FORMAT_OP_TWIC_TPK_CONTENTS (1u << 9)
#define TC_FORMAT_OP_ALL_ENABLED (1u << 10)
#ifndef TC_CREDENTIAL_FORMAT_OPERATIONS
#define TC_CREDENTIAL_FORMAT_OPERATIONS TC_FORMAT_OP_ALL_ENABLED
#endif
#define TC_FORMAT_SELECTED(op)                                                                     \
  (TC_CREDENTIAL_FORMAT_OPERATIONS == TC_FORMAT_OP_ALL_ENABLED ||                                  \
   (TC_CREDENTIAL_FORMAT_OPERATIONS & TC_FORMAT_OP_##op))
#if !TC_ENABLE_AAMVA &&                                                                            \
    (TC_CREDENTIAL_FORMAT_OPERATIONS & (TC_FORMAT_OP_AAMVA_SUBFILE | TC_FORMAT_OP_AAMVA_FIELD))
#error "Selected AAMVA operations require TC_ENABLE_AAMVA"
#endif
#if !TC_ENABLE_FASCN &&                                                                            \
    (TC_CREDENTIAL_FORMAT_OPERATIONS & (TC_FORMAT_OP_FASCN_READ | TC_FORMAT_OP_FASCN_WRITE))
#error "Selected FASCN operations require TC_ENABLE_FASCN"
#endif
#if !TC_ENABLE_TWIC_UUID &&                                                                        \
    (TC_CREDENTIAL_FORMAT_OPERATIONS &                                                             \
     (TC_FORMAT_OP_TWIC_UUID_READ | TC_FORMAT_OP_TWIC_UUID_WRITE | TC_FORMAT_OP_TWIC_UUID_MATCH))
#error "Selected TWIC-UUID operations require TC_ENABLE_TWIC_UUID"
#endif
#if !TC_ENABLE_TWIC_TPK && (TC_CREDENTIAL_FORMAT_OPERATIONS &                                      \
                            (TC_FORMAT_OP_TWIC_TPK_CARD | TC_FORMAT_OP_TWIC_TPK_BARCODE |          \
                             TC_FORMAT_OP_TWIC_TPK_CONTENTS))
#error "Selected TWIC-TPK operations require TC_ENABLE_TWIC_TPK"
#endif
#if TC_CREDENTIAL_FORMAT_OPERATIONS < 0 ||                                                         \
    TC_CREDENTIAL_FORMAT_OPERATIONS > TC_FORMAT_OP_ALL_ENABLED
#error "Invalid credential format operation selection"
#endif
#if TC_ENABLE_TWIC_TPK && !TC_ENABLE_TLV
#error "TWIC TPK parsing requires TLV support"
#endif

#ifndef TC_ENABLE_PIV_CHUID
#define TC_ENABLE_PIV_CHUID TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_PIV_CHUID_ENABLE_PIV
#define TC_PIV_CHUID_ENABLE_PIV TC_ENABLE_PIV_CHUID
#endif
#ifndef TC_PIV_CHUID_ENABLE_PIV_LEGACY
#define TC_PIV_CHUID_ENABLE_PIV_LEGACY TC_ENABLE_PIV_CHUID
#endif
#ifndef TC_PIV_CHUID_ENABLE_TWIC_SIGNED
#define TC_PIV_CHUID_ENABLE_TWIC_SIGNED TC_ENABLE_TWIC
#endif
#ifndef TC_PIV_CHUID_ENABLE_TWIC_UNSIGNED
#define TC_PIV_CHUID_ENABLE_TWIC_UNSIGNED TC_ENABLE_TWIC
#endif
#if TC_ENABLE_PIV_CHUID != 0 && TC_ENABLE_PIV_CHUID != 1
#error "TC_ENABLE_PIV_CHUID must be 0 or 1"
#endif
#if (TC_PIV_CHUID_ENABLE_PIV != 0 && TC_PIV_CHUID_ENABLE_PIV != 1) ||                              \
    (TC_PIV_CHUID_ENABLE_PIV_LEGACY != 0 && TC_PIV_CHUID_ENABLE_PIV_LEGACY != 1) ||                \
    (TC_PIV_CHUID_ENABLE_TWIC_SIGNED != 0 && TC_PIV_CHUID_ENABLE_TWIC_SIGNED != 1) ||              \
    (TC_PIV_CHUID_ENABLE_TWIC_UNSIGNED != 0 && TC_PIV_CHUID_ENABLE_TWIC_UNSIGNED != 1)
#error "CHUID profile switches must be 0 or 1"
#endif
#if TC_ENABLE_PIV_CHUID && !TC_ENABLE_TLV
#error "CHUID parsing requires TLV"
#endif
#if TC_ENABLE_PIV_CHUID && !(TC_PIV_CHUID_ENABLE_PIV || TC_PIV_CHUID_ENABLE_PIV_LEGACY ||          \
                             TC_PIV_CHUID_ENABLE_TWIC_SIGNED || TC_PIV_CHUID_ENABLE_TWIC_UNSIGNED)
#error "CHUID parsing requires at least one profile"
#endif
#ifndef TC_TLV_ENABLE_BER
#define TC_TLV_ENABLE_BER TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#ifndef TC_TLV_ENABLE_STREAM
#define TC_TLV_ENABLE_STREAM TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if (TC_ENABLE_TLV != 0 && TC_ENABLE_TLV != 1) || (TC_ENABLE_DER != 0 && TC_ENABLE_DER != 1) ||    \
    (TC_TLV_ENABLE_BER != 0 && TC_TLV_ENABLE_BER != 1) ||                                          \
    (TC_TLV_ENABLE_STREAM != 0 && TC_TLV_ENABLE_STREAM != 1)
#error "TLV feature switches must be 0 or 1"
#endif
#if !TC_ENABLE_TLV && (TC_ENABLE_DER || TC_TLV_ENABLE_BER || TC_TLV_ENABLE_STREAM)
#error "DER, BER, and incremental parsing require TC_ENABLE_TLV"
#endif
/* The five low bits correspond to TC_TLV_profile. Bit 5 follows the legacy
 * profile switches. Operation masks do not restrict typed internal readers. */
#define TC_TLV_PROFILES_ALL_ENABLED 32
#ifndef TC_TLV_HEADER_PROFILES
#define TC_TLV_HEADER_PROFILES TC_TLV_PROFILES_ALL_ENABLED
#endif
#ifndef TC_TLV_READ_PROFILES
#define TC_TLV_READ_PROFILES TC_TLV_PROFILES_ALL_ENABLED
#endif
#ifndef TC_TLV_CURSOR_PROFILES
#define TC_TLV_CURSOR_PROFILES TC_TLV_PROFILES_ALL_ENABLED
#endif
#ifndef TC_TLV_TREE_PROFILES
#define TC_TLV_TREE_PROFILES TC_TLV_PROFILES_ALL_ENABLED
#endif
#ifndef TC_TLV_WALK_PROFILES
#define TC_TLV_WALK_PROFILES TC_TLV_PROFILES_ALL_ENABLED
#endif
#ifndef TC_TLV_STREAM_PROFILES
#define TC_TLV_STREAM_PROFILES TC_TLV_PROFILES_ALL_ENABLED
#endif
#ifndef TC_TLV_ENCODE_PROFILES
#define TC_TLV_ENCODE_PROFILES 0
#endif
#define TC_TLV_CHECK_PROFILES(mask, enabled)                                                       \
  ((mask) == TC_TLV_PROFILES_ALL_ENABLED ||                                                        \
   ((mask) >= 0 && (mask) < TC_TLV_PROFILES_ALL_ENABLED && (!(mask) || (enabled)) &&               \
    (!((mask) & 4) || TC_TLV_ENABLE_BER)))
#if !TC_TLV_CHECK_PROFILES(TC_TLV_HEADER_PROFILES, TC_ENABLE_TLV) ||                               \
    !TC_TLV_CHECK_PROFILES(TC_TLV_READ_PROFILES, TC_ENABLE_TLV) ||                                 \
    !TC_TLV_CHECK_PROFILES(TC_TLV_CURSOR_PROFILES, TC_ENABLE_TLV) ||                               \
    !TC_TLV_CHECK_PROFILES(TC_TLV_TREE_PROFILES, TC_ENABLE_TLV) ||                                 \
    !TC_TLV_CHECK_PROFILES(TC_TLV_WALK_PROFILES, TC_ENABLE_TLV) ||                                 \
    !TC_TLV_CHECK_PROFILES(TC_TLV_STREAM_PROFILES, TC_TLV_ENABLE_STREAM) ||                        \
    !TC_TLV_CHECK_PROFILES(TC_TLV_ENCODE_PROFILES, TC_ENABLE_TLV)
#error "Invalid TLV operation profiles or a required TLV, BER, or stream switch is disabled"
#endif
#undef TC_TLV_CHECK_PROFILES
/* ISO/IEC 7816-4 command and response APDUs with a bounded exchange channel.
 * The codec depends on no other module. */
#ifndef TC_ENABLE_APDU
#define TC_ENABLE_APDU TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_APDU != 0 && TC_ENABLE_APDU != 1
#error "TC_ENABLE_APDU must be 0 or 1"
#endif
#ifndef TC_APDU_ENABLE_COMMAND
#define TC_APDU_ENABLE_COMMAND TC_ENABLE_APDU
#endif
#ifndef TC_APDU_ENABLE_RESPONSE
#define TC_APDU_ENABLE_RESPONSE TC_ENABLE_APDU
#endif
#ifndef TC_APDU_ENABLE_STATUS
#define TC_APDU_ENABLE_STATUS TC_ENABLE_APDU
#endif
#ifndef TC_APDU_ENABLE_CHANNEL
#define TC_APDU_ENABLE_CHANNEL TC_ENABLE_APDU
#endif
#if (TC_APDU_ENABLE_COMMAND != 0 && TC_APDU_ENABLE_COMMAND != 1) ||                                \
    (TC_APDU_ENABLE_COMMAND && !TC_ENABLE_APDU)
#error "TC_APDU_ENABLE_COMMAND must be 0 or 1 and requires TC_ENABLE_APDU when enabled"
#endif
#if (TC_APDU_ENABLE_RESPONSE != 0 && TC_APDU_ENABLE_RESPONSE != 1) ||                              \
    (TC_APDU_ENABLE_RESPONSE && !TC_ENABLE_APDU)
#error "TC_APDU_ENABLE_RESPONSE must be 0 or 1 and requires TC_ENABLE_APDU when enabled"
#endif
#if (TC_APDU_ENABLE_STATUS != 0 && TC_APDU_ENABLE_STATUS != 1) ||                                  \
    (TC_APDU_ENABLE_STATUS && !TC_ENABLE_APDU)
#error "TC_APDU_ENABLE_STATUS must be 0 or 1 and requires TC_ENABLE_APDU when enabled"
#endif
#if (TC_APDU_ENABLE_CHANNEL != 0 && TC_APDU_ENABLE_CHANNEL != 1) ||                                \
    (TC_APDU_ENABLE_CHANNEL && !TC_ENABLE_APDU)
#error "TC_APDU_ENABLE_CHANNEL must be 0 or 1 and requires TC_ENABLE_APDU when enabled"
#endif
/* PIV and TWIC card commands (SELECT, GET DATA, VERIFY) over the APDU
 * channel. */
#ifndef TC_ENABLE_PIV_COMMAND
#define TC_ENABLE_PIV_COMMAND TC_PROFILE_VALUE(0, 0, 0, 1)
#endif
#if TC_ENABLE_PIV_COMMAND != 0 && TC_ENABLE_PIV_COMMAND != 1
#error "TC_ENABLE_PIV_COMMAND must be 0 or 1"
#endif
#if TC_ENABLE_PIV_COMMAND && (!TC_ENABLE_APDU || !TC_ENABLE_TLV)
#error "PIV card commands require the APDU and TLV engines"
#endif

#define TC_PIV_CMD_OP_LINK_STATE (1u << 0)
#define TC_PIV_CMD_OP_PIV_APPLICATION (1u << 1)
#define TC_PIV_CMD_OP_TWIC_APPLICATION (1u << 2)
#define TC_PIV_CMD_OP_PIV_SELECT (1u << 3)
#define TC_PIV_CMD_OP_TWIC_SELECT (1u << 4)
#define TC_PIV_CMD_OP_PIV_GET_DATA (1u << 5)
#define TC_PIV_CMD_OP_TWIC_GET_DATA (1u << 6)
#define TC_PIV_CMD_OP_VERIFY_STATUS (1u << 7)
#define TC_PIV_CMD_OP_PIN_VERIFY (1u << 8)
#define TC_PIV_CMD_OP_PIV_STATUS (1u << 9)
#define TC_PIV_CMD_OP_TWIC_STATUS (1u << 10)
#define TC_PIV_CMD_OP_ALL_ENABLED (1u << 11)
#ifndef TC_PIV_COMMAND_OPERATIONS
#define TC_PIV_COMMAND_OPERATIONS TC_PIV_CMD_OP_ALL_ENABLED
#endif
#define TC_PIV_COMMAND_SELECTED(op)                                                                \
  (TC_PIV_COMMAND_OPERATIONS == TC_PIV_CMD_OP_ALL_ENABLED ||                                       \
   (TC_PIV_COMMAND_OPERATIONS & TC_PIV_CMD_OP_##op))
#if TC_PIV_COMMAND_OPERATIONS < 0 || TC_PIV_COMMAND_OPERATIONS > TC_PIV_CMD_OP_ALL_ENABLED ||      \
    (TC_PIV_COMMAND_OPERATIONS && TC_PIV_COMMAND_OPERATIONS != TC_PIV_CMD_OP_ALL_ENABLED &&        \
     !TC_ENABLE_PIV_COMMAND)
#error "Invalid PIV command selection or PIV command support is disabled"
#endif
#if !TC_ENABLE_TWIC &&                                                                             \
    (TC_PIV_COMMAND_OPERATIONS & (TC_PIV_CMD_OP_TWIC_APPLICATION | TC_PIV_CMD_OP_TWIC_SELECT |     \
                                  TC_PIV_CMD_OP_TWIC_GET_DATA | TC_PIV_CMD_OP_TWIC_STATUS))
#error "Selected TWIC command operations require TC_ENABLE_TWIC"
#endif
#define TC_PIV_COMMAND_NEEDS_LINK                                                                  \
  (TC_ENABLE_PIV_COMMAND &&                                                                        \
   (TC_PIV_COMMAND_SELECTED(LINK_STATE) || TC_PIV_COMMAND_SELECTED(PIV_SELECT) ||                  \
    TC_PIV_COMMAND_SELECTED(TWIC_SELECT) || TC_PIV_COMMAND_SELECTED(PIV_GET_DATA) ||               \
    TC_PIV_COMMAND_SELECTED(TWIC_GET_DATA) || TC_PIV_COMMAND_SELECTED(VERIFY_STATUS) ||            \
    TC_PIV_COMMAND_SELECTED(PIN_VERIFY) || TC_ENABLE_PIV_SM_APDU || TC_PIV_NEEDS_INVENTORY ||      \
    TC_ENABLE_PIV_VCI || TC_PIV_NEEDS_KEY_PROOF || TC_ENABLE_PIV_CARD_CHECK))

#endif
