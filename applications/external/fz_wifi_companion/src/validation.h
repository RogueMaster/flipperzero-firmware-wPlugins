#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FW_VALIDATION_KEYS 64
/* RSN suite types use OUI 00:0f:ac. Zero fields mean not carried by this message. */
typedef struct {
    uint8_t descriptor_type, descriptor_version, group, pairwise, akm, pmf;
    uint8_t management[4]; /* Optional raw group-management selector. */
    bool management_present;
} FwSecurityProfile;
typedef struct {
    uint64_t time_us, replay;
    uint32_t record;
    uint8_t nonce[32], client[6], message, attempt;
    FwSecurityProfile profile;
} FwKey;
typedef struct {
    uint8_t bssid[6], ssid[32], ssid_size;
    bool ambiguous_ssid, overflow;
    unsigned count;
    FwKey keys[FW_VALIDATION_KEYS];
} FwValidation;
typedef enum {
    FwValidationNotRun,
    FwValidationMissingSsid,
    FwValidationAmbiguousSsid,
    FwValidationKeyLimit,
    FwValidationNoPair,
    FwValidationAmbiguousNonce,
    FwValidationAmbiguousProfile,
    FwValidationPair
} FwValidationState;
typedef struct {
    FwValidationState state;
    uint32_t m2_record, peer_record;
    uint8_t attempt, peer_message;
    FwSecurityProfile profile;
} FwValidationResult;
void fw_validation_init(FwValidation*, const uint8_t bssid[6]);
/* Checked, FCS-free 802.11 frames from durable PCAP records; no dynamic allocation. */
void fw_validation_packet(FwValidation*, const uint8_t*, size_t, uint64_t time_us, uint32_t record,
                          unsigned attempt);
FwValidationResult fw_validation_find(const FwValidation*, const uint8_t client[6]);
/* Filter to the descriptor family of the selected cumulative indicator entry. */
FwValidationResult fw_validation_find_for(const FwValidation*, const uint8_t client[6],
                                          uint8_t descriptor, uint8_t version);
const char* fw_cipher_name(uint8_t suite);
const char* fw_validation_name(FwValidationState);
