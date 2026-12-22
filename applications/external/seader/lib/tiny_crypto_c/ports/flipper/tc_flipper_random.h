/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#pragma once

#include <furi_hal_random.h>
#include <tiny_crypto/common.h>

static inline TC_status tc_flipper_random_fill(void* context, uint8_t* output, size_t length) {
    (void)context;
    if(length == 0) return TC_OK;
    if(!output) return TC_ERROR;
#if SIZE_MAX > UINT32_MAX
    if(length > UINT32_MAX) return TC_ERROR;
#endif
    furi_hal_random_fill_buf(output, (uint32_t)length);
    return TC_OK;
}

/** The Flipper HAL fills the entire buffer synchronously and returns void. */
static inline TC_random_source tc_flipper_random_source(void) {
    const TC_random_source source = {tc_flipper_random_fill, NULL};
    return source;
}
