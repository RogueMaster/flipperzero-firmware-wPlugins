#pragma once
#include "protocol.h"

typedef struct {
    char bytes[FW_LINE_MAX];
    size_t used;
    bool overflow;
} FwLines;
typedef void (*FwLineCallback)(void*, const char*);
typedef void (*FwPromptCallback)(void*);
typedef void (*FwOverflowCallback)(void*);
/* Only for the first, empty UART probe before accepting terminal input. */
size_t fw_startup_skip(const uint8_t* data, size_t size);
void fw_lines_feed(
    FwLines*,
    const uint8_t*,
    size_t,
    void*,
    FwLineCallback,
    FwPromptCallback,
    FwOverflowCallback);
