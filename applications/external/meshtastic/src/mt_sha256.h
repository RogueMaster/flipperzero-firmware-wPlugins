// SHA-256 (FIPS 180-4), small: the firmware's mbedtls has one, but does not lend it to apps.
// Pure C, host-tested against the standard's vectors.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stddef.h>
#include <stdint.h>

void mt_sha256(const uint8_t* data, size_t len, uint8_t out[32]);
