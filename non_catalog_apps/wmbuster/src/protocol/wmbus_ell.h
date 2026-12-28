#pragma once
/*
 * Extended Link Layer (EN 13757-4 §13.2.11) unwrapping.
 *
 *   CI 0x8C: CC ACC | payload                       (never encrypted)
 *   CI 0x8D: CC ACC SN(4) | PayloadCRC(2) payload    (SN bits 29..31 =
 *            security: 0 none, 1 AES-128-CTR; the CRC is inside the
 *            encrypted part)
 *   CI 0x8E / 0x8F: the same with M2(2) A2(6) after ACC. The IV of 0x8F
 *            still takes the address of the link header.
 *
 * The payload starts with the inner CI (e.g. 0x78 full / 0x79 compact
 * frame). Layout and CRC rule as in wmbusmeters `parseELL` and
 * `decrypt_ELL_AES_CTR` (src/wmbus.cc, src/wmbus_utils.cc).
 */

#include "wmbus_link.h"

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Unwrap the ELL payload of `link` into `out` (cap >= payload length).
 * `key` is required when `link->ell_sec == 1` and ignored otherwise.
 * For 0x8D and 0x8F the payload CRC is checked after decryption: a mismatch
 * (wrong key or corrupted frame) returns false.
 *
 * On success `*inner` points into `out` at the inner CI byte and
 * `*inner_len` (>= 1) is the number of bytes from it. */
bool wmbus_ell_unwrap(
    const WmbusLinkFrame* link,
    const uint8_t key[16],
    uint8_t* out,
    size_t cap,
    const uint8_t** inner,
    size_t* inner_len);
