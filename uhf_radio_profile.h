#pragma once

#include "uhf_settings_fal/interface.h"

#include <stddef.h>

typedef bool (*SeaderUhfRadioExchange)(
    void* context,
    uint8_t command,
    const uint8_t* request,
    size_t request_len,
    uint8_t* response,
    size_t response_cap,
    size_t expected_len);

bool seader_uhf_radio_configure(
    const SeaderUhfSettings* settings,
    SeaderUhfRadioExchange exchange,
    void* context);
