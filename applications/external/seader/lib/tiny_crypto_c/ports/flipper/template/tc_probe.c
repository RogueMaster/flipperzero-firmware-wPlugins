/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <tc_flipper_random.h>
#include "tc_probe.h"

int32_t tc_probe_app(void* context) {
    (void)context;
    const TC_random_source random = tc_flipper_random_source();
    uint8_t sample[16];
    TC_status status = random.fill(random.context, sample, sizeof(sample));
    TC_secure_zero(sample, sizeof(sample));
    if(status != TC_OK) return 1;
    return tc_probe() == TC_OK ? 0 : 1;
}
