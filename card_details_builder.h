#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifndef ASN_EMIT_DEBUG
#define ASN_EMIT_DEBUG 0
#endif
#include <CardDetails.h>

typedef struct {
    CardDetails_t details;
    OCTET_STRING_t sak;
    OCTET_STRING_t ats;
    uint8_t protocol[2];
    uint8_t sak_byte;
} SeaderCardDetailsView;

// The view and input bytes must remain live until synchronous DER encoding ends.
bool seader_card_details_view(
    SeaderCardDetailsView* view,
    uint8_t sak,
    const uint8_t* uid,
    uint8_t uid_len,
    const uint8_t* ats,
    uint8_t ats_len);
