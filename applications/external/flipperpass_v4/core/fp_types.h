#pragma once
#include "../fp_config.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FP_SERVICE_MAX  32u
#define FP_LOGIN_MAX    48u
#define FP_PASSWORD_MAX 64u
#define FP_DOMAIN_MAX   48u
#define FP_RECORD_PAGE  4u

typedef enum {
    FpStatusOk = 0,
    FpStatusLocked,
    FpStatusInvalid,
    FpStatusAuthFailed,
    FpStatusUnavailable,
    FpStatusDenied,
    FpStatusStorage,
    FpStatusCrypto,
    FpStatusNotFound,
    FpStatusCorrupt,
    FpStatusNeedsSetup,
    FpStatusRollback,
    FpStatusMismatch,
    FpStatusWeakMaster,
    FpStatusRetryLater,
    FpStatusCancelled,
    FpStatusArchiveExists
} FpStatus;
typedef enum {
    FpModeHigh = 0,
    FpModeStandard = 1
} FpSecurityMode;
typedef struct {
    _Alignas(4) uint8_t b[32];
} FpKey32;
typedef struct {
    uint8_t b[16];
} FpId16;

typedef struct {
    uint32_t id;
    char service[FP_SERVICE_MAX + 1];
    char login[FP_LOGIN_MAX + 1];
} FpRecordSummary;

typedef struct {
    uint32_t id;
    char service[FP_SERVICE_MAX + 1];
    char login[FP_LOGIN_MAX + 1];
    char password[FP_PASSWORD_MAX + 1];
    char expected_domain[FP_DOMAIN_MAX + 1];
    bool high_value;
} FpRecordView;

typedef struct {
    uint32_t id;
    char service[FP_SERVICE_MAX + 1];
    char login[FP_LOGIN_MAX + 1];
    char expected_domain[FP_DOMAIN_MAX + 1];
    bool high_value;
} FpRecordDetails;

typedef struct {
    uint32_t version;
    uint8_t digest[32];
} FpBackupView;

typedef struct {
    uint8_t data[FP_PASSWORD_MAX];
    uint16_t len;
} FpSecretBuffer;

typedef struct {
    uint8_t algorithm, version, slot;
    _Alignas(4) uint8_t iv[16];
    _Alignas(4) uint8_t ciphertext[32];
} FpDeviceBinding;

typedef struct {
    uint8_t type, version, aead;
    uint8_t nonce[12];
    uint8_t ciphertext[32];
    uint8_t tag[16];
} FpRootWrapper;

typedef struct {
    FpId16 vault_id;
    uint64_t vault_version;
    uint8_t format_revision;
    uint32_t record_count;
    uint32_t index_offset, index_size, records_offset, file_size;
    uint8_t kdf_id, kdf_version;
    uint8_t kdf_salt[32];
    uint32_t kdf_p1, kdf_p2, kdf_p3;
    FpDeviceBinding binding;
    FpRootWrapper normal;
    FpRootWrapper recovery;
} FpVaultHeader;
