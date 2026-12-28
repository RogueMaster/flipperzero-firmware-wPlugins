/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "sniff_names.h"
#include "sniff_packed_decode.h"

/* Each protocol is a plugin inside the app file, so only the chosen one takes memory:
 *   protocols/iso14443a/  decoder, message names and checksums
 *   protocols/iso14443b/  the same for this protocol
 *   protocols/iso15693/   and for this one
 *   protocols/felica/     and for this one
 *   protocols/plugin.c    the plugin side of this interface, built into each of them
 * The plugins know nothing of each other. The app calls the loaded one by the names in
 * sniff_packed_decode.h, sniff_names.h and sniff_stream.h: sniff_decoder.c passes those
 * calls on, and plugin.c passes calls to the message log back to the app. Raise the
 * version after any change here or to a type used here. */
#define SNIFF_DECODER_APP     "nfc_sniff"
#define SNIFF_DECODER_VERSION 2U

typedef struct {
    bool (*append)(SniffLog* log, const SniffLogView* view);
    bool (*get)(const SniffLog* log, size_t index, SniffLogView* view);
    void (*mark)(SniffLog* log, size_t index, SniffIntegrity crc, SniffIntegrity bcc);
} SniffDecoderHost;

typedef struct {
    void (*attach)(const SniffDecoderHost* host); /* before anything else */
    SniffPackedStream* (*init)(void* memory, size_t size, SniffLog* log, SniffNativeStats* stats);
    uint8_t* (*input)(SniffPackedStream* stream);
    uint64_t (*position)(const SniffPackedStream* stream);
    bool (*feed)(SniffPackedStream* stream, const uint8_t* bytes, size_t count);
    void (*gap)(SniffPackedStream* stream, uint64_t next_byte);
    bool (*finish)(SniffPackedStream* stream);
    bool (*validate)(SniffPackedStream* stream);
    bool (*validate_log)(SniffLog* log);
    unsigned (*login_step)(const SniffLog* log, size_t index, const SniffLogView* view);
    void (*title)(const SniffLog* log, size_t index, const SniffLogView* view, char* title);
} SniffDecoder;

/* NULL if the file is missing, damaged, of another version, or does not fit in
 * memory. Load before reserving the capture memory. */
void* sniff_decoder_load(const char* path);
void sniff_decoder_unload(void* decoder);
