/* SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef TC_KEY_CHALLENGE_INTERNAL_H_
#define TC_KEY_CHALLENGE_INTERNAL_H_
#include <tiny_crypto/key_challenge.h>

#if TC_ENABLE_TWIC_NEXGEN_KEY_PROOF
/* Prepare an RSA/SHA-256 proof by drawing and hashing the supplied message
 * scratch. Scratch is wiped after use, including on entropy failure. */
TC_key_challenge_result tc_key_challenge_prepare_random_message(
    const TC_X509_public_key* key, const TC_key_challenge_options* options, TC_random_source random,
    TC_buffer message, TC_key_challenge_workspace* workspace, TC_work_budget* work, TC_bytes* out);
#endif

#endif
