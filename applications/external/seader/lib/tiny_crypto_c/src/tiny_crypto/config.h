/*
 * SPDX-FileCopyrightText: Mistial Dev
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* Build configuration. Each TC_* macro selects an algorithm, mode or
 * implementation, with defaults from the resource profile in
 * resource_profile.h. Each section checks ranges and dependencies as its
 * inputs become available.
 * Configuration: cmake/features.json registers each feature macro here. Its
 * CMake option is TINY_CRYPTO_ followed by the macro name without TC_.
 * Contracts: docs/api.md. Options: docs/configuration.md. */
#ifndef TINY_CRYPTO_CONFIG_H_
#define TINY_CRYPTO_CONFIG_H_
/* Direct-source consumers share one header across all translation units. */
#ifdef TC_USER_CONFIG
#include TC_USER_CONFIG
#endif

/* An installed library records its configuration here, so installed headers
 * match the archive without -D definitions. The quoted form selects the file
 * beside this header. A second include at the end of this header checks
 * consumer definitions against the recorded values. */
#include "build_config.h"
#include <tiny_crypto/resource_profile.h>

/* Resolve providers before checking the operations that use them. CMake
 * reads the same include list to collect profile defaults and track changes. */
#define TINY_CRYPTO_CONFIG_RESOLVING 1
#include "config_algorithms.h"
#include "config_readers.h"
#include "config_credentials.h"
#include "config_trust.h"
#include "config_objects.h"
#include "config_kdf.h"
#include "config_rsa.h"
#include "config_ec.h"
#include "config_primitives.h"
#include "config_aes.h"
#include "config_des.h"
#include "config_cmac.h"
#include "config_channels.h"
#include "config_card.h"
#undef TINY_CRYPTO_CONFIG_RESOLVING

/* DRBG mechanism dependencies, checked after every option is defined. */
#if TC_ENABLE_DRBG
#if !TC_DRBG_ENABLE_HASH && !TC_DRBG_ENABLE_HMAC && !TC_DRBG_ENABLE_CTR
#error "DRBG requires at least one mechanism"
#endif
#if TC_DRBG_ENABLE_HASH && !TC_DRBG_HAVE_HASH
#error "Hash_DRBG requires a SHA algorithm"
#endif
#if TC_DRBG_ENABLE_HMAC && !TC_ENABLE_HMAC
#error "HMAC_DRBG requires TC_ENABLE_HMAC"
#elif TC_DRBG_ENABLE_HMAC && !TC_DRBG_HAVE_HMAC
#error "HMAC_DRBG requires a SHA algorithm"
#endif
#if TC_DRBG_ENABLE_CTR && !TC_DRBG_HAVE_CTR
#error "CTR_DRBG requires AES and a selected key width"
#endif
#endif

/* Check the selected header and its resolved defaults before exposing ABI types. */
#ifdef TC_EXPECTED_CONFIG_FINGERPRINT
#ifndef TC_CONFIG_FINGERPRINT
#error "missing TC_CONFIG_FINGERPRINT in application configuration"
#elif TC_CONFIG_FINGERPRINT != TC_EXPECTED_CONFIG_FINGERPRINT
#error "tiny_crypto_c configuration fingerprint mismatch"
#endif
#endif
#ifdef TC_USER_CONFIG_CHECK
#include TC_USER_CONFIG_CHECK
#endif

/* Reject a consumer definition that differs from the installed archive. The
 * check runs last, after every symbolic value above is defined. */
#define TC_BUILD_CONFIG_VERIFY 1
#include "build_config.h"
#undef TC_BUILD_CONFIG_VERIFY

#endif
