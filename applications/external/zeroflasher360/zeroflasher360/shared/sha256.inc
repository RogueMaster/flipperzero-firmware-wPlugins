/* SPDX-License-Identifier: GPL-2.0-only */
/* Use the same ARM compiler settings for the device benchmark and ZeroFlasher360.
 * Limit the extra code size to SHA-256, including both undo passes. */
#if defined(__GNUC__) && !defined(__clang__) && defined(__arm__)
#pragma GCC push_options
#pragma GCC optimize("O3", "unroll-loops")
#endif
#include "../../app/nand_sha256.c"
#if defined(__GNUC__) && !defined(__clang__) && defined(__arm__)
#pragma GCC pop_options
#endif
