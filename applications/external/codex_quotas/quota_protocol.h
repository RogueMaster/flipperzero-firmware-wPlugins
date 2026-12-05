#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define QUOTA_FRAME_SIZE        48
#define QUOTA_MAX_RESET_SECONDS 864000

typedef struct {
    int16_t used_percent;
    int32_t reset_seconds;
} QuotaWindow;

typedef enum {
    QuotaMessageInvalid,
    QuotaMessageRead,
    QuotaMessageDemo,
    QuotaMessageError,
    QuotaMessageProbe,
} QuotaMessage;

typedef struct {
    char line[QUOTA_FRAME_SIZE];
    size_t len;
    bool overflow;
} QuotaParser;

QuotaMessage quota_parse_byte(QuotaParser* parser, uint8_t byte, QuotaWindow windows[2]);
int quota_remaining_percent(int used_percent);
