/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define NAND_SESSION_PATH       256u
#define NAND_SESSION_RECORD     352u
#define NAND_SESSION_STORE_PATH 112u
#include "nand_paths.h"
#define NAND_SESSION_ROOT ZF_DATA_DIR "/sessions"
typedef struct {
    char source[NAND_SESSION_PATH];
    uint8_t sha256[32];
    uint32_t source_bytes, generation;
} NandSession;
/* Version 1 records only immutable source identity. No CPU key, live handles,
 * physical-write, backup qualification or boot state is serialized. */
bool nand_session_source_valid(const char*);
bool nand_session_path(const char* source, unsigned slot, char out[NAND_SESSION_STORE_PATH]);
bool nand_session_key_path(const char* source, char out[NAND_SESSION_STORE_PATH]);
bool nand_session_encode(const NandSession*, uint8_t out[NAND_SESSION_RECORD]);
bool nand_session_decode(const uint8_t*, size_t, NandSession*);
