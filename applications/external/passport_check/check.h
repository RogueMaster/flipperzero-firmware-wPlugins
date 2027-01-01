#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MAX_FILE 8192

typedef enum {
    CheckInvalid, // Includes unsupported layouts and ambiguous signer IDs
    CheckOtherIssuer,
    CheckIncident,
    CheckOtherRevoked,
    CheckNotListed,
    CheckConflict,
} CheckStatus;

typedef struct {
    CheckStatus status;
    char serial[41];
    uint8_t fingerprint[32];
    const char* issue; // Static parser stage, no document contents
} CheckResult;

// True for a complete, supported length header even if the body hasn't arrived.
size_t sod_length(const uint8_t* data, size_t available);
void check_document(const uint8_t* data, size_t size, bool allow_bare, CheckResult* out);
const char* snapshot_date(void);
