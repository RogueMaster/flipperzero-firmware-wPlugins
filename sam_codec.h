#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifndef ASN_EMIT_DEBUG
#define ASN_EMIT_DEBUG 0
#endif
#include <Payload.h>
#include "der_writer.h"

// Build from the end of a caller-owned workspace so nested length fields
// never require a second buffer. The result is at buffer + offset.
bool seader_sam_encode_payload(
    const Payload_t* payload,
    uint8_t* buffer,
    size_t capacity,
    size_t* offset,
    size_t* length);

// Optional decoded members point into this stack-owned holder. All byte spans
// borrow the input APDU until the caller finishes dispatch.
typedef struct {
    Payload_t payload;
    OCTET_STRING_t bits;
    OCTET_STRING_t oid;
    OCTET_STRING_t format;
    SoMediaEdgeType_t media_type;
} SeaderDecodedPayload;

bool seader_sam_decode_payload(SeaderDecodedPayload* decoded, const uint8_t* bytes, size_t length);
bool seader_sam_decode_version(const uint8_t* bytes, size_t length, uint8_t version[2]);
