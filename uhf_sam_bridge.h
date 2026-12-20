#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "uhf_interface_fal/uhf_interface.h"

bool seader_uhf_plugin_try_routed_apdu(
    void* plugin_ctx,
    bool relock_only,
    bool* relock_success,
    const uint8_t* apdu,
    size_t length,
    SeaderUhfSendDer send,
    void* send_context,
    bool* processed);
