// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#pragma once
#include <stdbool.h>
#include <stdint.h>

enum {
    BlockCount = 8,
    BlockSize = 4,
    PayloadSize = BlockCount * BlockSize
};

typedef struct {
    uint8_t bytes[PayloadSize];
    uint8_t status[BlockCount];
    bool has_status;
    // Negative indicates an invalid reply. Positive values are SDK errors.
    int status_error;
} Payload;

bool matches_slix_l(const uint8_t* uid);

typedef struct {
    uint8_t uid[8];
    uint16_t block_count;
    uint8_t block_size;
    Payload payload;
} TagReading;

typedef enum {
    IdentityUnknown,
    IdentitySame,
    IdentityDifferent
} TagIdentity;

typedef struct {
    TagIdentity identity;
    uint8_t different[BlockCount];
    unsigned different_count;
} Comparison;

typedef enum {
    CompareOk,
    CompareMissing,
    CompareIncompatible
} CompareResult;

bool valid_reading(const TagReading* reading);
char lock_mark(const Payload* payload, unsigned block);
CompareResult compare_readings(const TagReading* file, const TagReading* tag, Comparison* result);
// Raw backups contain no geometry or identity. Only the live tag can be validated.
CompareResult compare_payload(const Payload* reference, const TagReading* tag, Comparison* result);
