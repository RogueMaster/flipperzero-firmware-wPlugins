#pragma once
/*
 * Decrypt the TPL payload of an OMS frame: security mode 5 (AES-128-CBC,
 * IV from the link header) and mode 7 (AES-128-CBC, IV 0, key derived
 * from the meter key by AES-CMAC). Plain C, built by the host tests too.
 */

#include "wmbus_link.h"

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* Decrypt `link`'s payload with the meter key `key` into `out` (`cap` bytes).
 * On success, which needs the 2F 2F filler at the start of the cleartext
 * (Sanxing KPL,01,02: 60 9B, and 2F 2F at the end), `*plain` / `*plain_len`
 * give the data after the filler and true is returned. When the CW counts
 * fewer encrypted blocks than the frame holds, the rest follows in clear;
 * `*enc_end` (may be NULL) gets where the decrypted part ends, counted from
 * `*plain`. Returns false for other modes, a frame too short for one block,
 * a mode 7 frame without the OMS KDF or an AFL counter, or a wrong key. */
bool wmbus_tpl_decrypt(
    const WmbusLinkFrame* link,
    const uint8_t key[16],
    uint8_t* out,
    size_t cap,
    const uint8_t** plain,
    size_t* plain_len,
    size_t* enc_end);
