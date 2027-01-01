#pragma once

#include "check.h"

typedef enum {
    ReadOk,
    ReadLink,
    ReadSelect,
    ReadAuth,
    ReadIntegrity,
    ReadFile,
    ReadSize,
    ReadFormat,
} ReadStatus;

// Only diagnostics safe to display. Never retain the APDU or its payload.
typedef struct {
    const char* stage;
    uint16_t sw;
    uint8_t length;
    bool received;
} ReadInfo;

// Input is fixed-length TD3: number (9), birth (6), expiry (6), no check digits.
char check_digit(const char* field, size_t n);
bool valid_date(const char* field);
void wipe(void* data, size_t n);

typedef size_t (*Exchange)(void* ctx, const uint8_t* tx, size_t n, uint8_t* rx, size_t cap);
typedef void (*Progress)(void* ctx, unsigned percent);

// entropy contains 8 fresh terminal nonce bytes and 16 fresh key bytes. Output
// must hold MAX_FILE bytes. Its owner clears it after interpreting EF.SOD.
ReadStatus read_sod(
    const char fields[21],
    const uint8_t entropy[24],
    Exchange exchange,
    Progress progress,
    void* ctx,
    uint8_t* out,
    size_t* out_len,
    ReadInfo* info);
