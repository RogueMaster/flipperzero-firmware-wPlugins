/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_decoder.h"
#include <flipper_application/flipper_application.h>
#include <furi.h>
#include <loader/firmware_api/firmware_api.h>
#include <storage/storage.h>
#include <string.h>

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

static const SniffDecoder* sniff_decoder;
static const SniffDecoderHost sniff_decoder_host = {
    .append = sniff_log_append_data,
    .get = sniff_log_get,
    .mark = sniff_log_mark};

void* sniff_decoder_load(const char* path) {
    FlipperApplication* plugin =
        flipper_application_alloc(furi_record_open(RECORD_STORAGE), firmware_api_interface);
    const FlipperAppPluginDescriptor* found = NULL;
    if(flipper_application_preload(plugin, path) == FlipperApplicationPreloadStatusSuccess &&
       flipper_application_is_plugin(plugin) &&
       flipper_application_map_to_memory(plugin) == FlipperApplicationLoadStatusSuccess)
        found = flipper_application_plugin_get_descriptor(plugin);
    furi_record_close(RECORD_STORAGE);
    if(!found || strcmp(found->appid, SNIFF_DECODER_APP) ||
       found->ep_api_version != SNIFF_DECODER_VERSION) {
        flipper_application_free(plugin);
        return NULL;
    }
    sniff_decoder = found->entry_point;
    sniff_decoder->attach(&sniff_decoder_host);
    return plugin;
}

void sniff_decoder_unload(void* decoder) {
    sniff_decoder = NULL;
    if(decoder) flipper_application_free(decoder);
}

SniffPackedStream*
    sniff_packed_stream_init(void* memory, size_t size, SniffLog* log, SniffNativeStats* stats) {
    return sniff_decoder->init(memory, size, log, stats);
}
uint8_t* sniff_packed_stream_input(SniffPackedStream* stream) {
    return sniff_decoder->input(stream);
}
uint64_t sniff_packed_stream_position(const SniffPackedStream* stream) {
    return sniff_decoder->position(stream);
}
bool sniff_packed_stream_feed(SniffPackedStream* stream, const uint8_t* bytes, size_t count) {
    return sniff_decoder->feed(stream, bytes, count);
}
void sniff_packed_stream_gap(SniffPackedStream* stream, uint64_t next_byte) {
    sniff_decoder->gap(stream, next_byte);
}
bool sniff_packed_stream_finish(SniffPackedStream* stream) {
    return sniff_decoder->finish(stream);
}
bool sniff_packed_stream_validate(SniffPackedStream* stream) {
    return sniff_decoder->validate(stream);
}
bool sniff_log_validate(SniffLog* log) {
    return sniff_decoder->validate_log(log);
}
unsigned sniff_log_login_step(const SniffLog* log, size_t index, const SniffLogView* view) {
    return sniff_decoder->login_step(log, index, view);
}
void sniff_log_title(
    const SniffLog* log,
    size_t index,
    const SniffLogView* view,
    char title[SNIFF_TITLE_BYTES]) {
    sniff_decoder->title(log, index, view, title);
}
