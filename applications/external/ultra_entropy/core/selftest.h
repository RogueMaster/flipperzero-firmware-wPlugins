/*
 * Known-answer self-tests run at app start, before any output (in the spirit
 * of FIPS 140 power-on self-tests). The full NIST vector sets run on the
 * host in tests/.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>

typedef enum {
    SelftestOk = 0,
    SelftestFailSha256,
    SelftestFailHmac,
    SelftestFailDrbg,
    SelftestFailHealth,
} SelftestResult;

SelftestResult selftest_run(void);
const char* selftest_name(SelftestResult r);
