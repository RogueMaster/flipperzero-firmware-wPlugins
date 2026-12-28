#pragma once
#include "../core/fp_types.h"

#define FP_IMPORT_VERSION      1u
#define FP_IMPORT_SECRET_SIZE  16u
#define FP_IMPORT_CODE_SIZE    32u
#define FP_IMPORT_SESSION_SIZE 16u
#define FP_IMPORT_HELLO_SIZE   22u
#define FP_IMPORT_HEADER_SIZE  36u
#define FP_IMPORT_PAYLOAD_MAX \
    (4u + FP_SERVICE_MAX + FP_LOGIN_MAX + FP_PASSWORD_MAX + FP_DOMAIN_MAX)
#define FP_IMPORT_FRAME_MAX  (FP_IMPORT_HEADER_SIZE + FP_IMPORT_PAYLOAD_MAX + FP_TAG_SIZE)
#define FP_IMPORT_TIMEOUT_MS 60000u

typedef enum {
    FpImportPassword = 1,
    FpImportRecord = 2,
} FpImportMode;

typedef struct {
    FpKey32 key;
    char code[FP_IMPORT_CODE_SIZE + 1];
    uint8_t session_id[FP_IMPORT_SESSION_SIZE];
    uint8_t frame[FP_IMPORT_FRAME_MAX];
    size_t length;
    FpImportMode mode;
    bool consumed;
    FpRecordView pending;
} FpImportSession;

FpStatus fp_import_begin(FpImportSession* session, FpImportMode mode);
void fp_import_hello(const FpImportSession* session, uint8_t out[FP_IMPORT_HELLO_SIZE]);
/* Validate the bounded public header before receiving the ciphertext. */
FpStatus fp_import_frame_size(const FpImportSession* session, size_t* size);
/* Authenticate only one frame per session, then discard the transport secrets. */
FpStatus fp_import_decode(FpImportSession* session);
void fp_import_clear(FpImportSession* session);
