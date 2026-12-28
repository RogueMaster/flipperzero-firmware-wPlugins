/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_decoder.h"
#include <flipper_application/flipper_application.h>

/* The plugin's side of sniff_decoder.h, the same for every protocol. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

static const SniffDecoderHost* sniff_host;

static void sniff_plugin_attach(const SniffDecoderHost* host) {
    sniff_host = host;
}
bool sniff_log_append_data(SniffLog* log, const SniffLogView* view) {
    return sniff_host->append(log, view);
}
bool sniff_log_get(const SniffLog* log, size_t index, SniffLogView* view) {
    return sniff_host->get(log, index, view);
}
void sniff_log_mark(SniffLog* log, size_t index, SniffIntegrity crc, SniffIntegrity bcc) {
    sniff_host->mark(log, index, crc, bcc);
}

static const SniffDecoder sniff_plugin = {
    .attach = sniff_plugin_attach,
    .init = sniff_packed_stream_init,
    .input = sniff_packed_stream_input,
    .position = sniff_packed_stream_position,
    .feed = sniff_packed_stream_feed,
    .gap = sniff_packed_stream_gap,
    .finish = sniff_packed_stream_finish,
    .validate = sniff_packed_stream_validate,
    .validate_log = sniff_log_validate,
    .login_step = sniff_log_login_step,
    .title = sniff_log_title};

const FlipperAppPluginDescriptor* sniff_plugin_entry(void) {
    static const FlipperAppPluginDescriptor descriptor = {
        .appid = SNIFF_DECODER_APP,
        .ep_api_version = SNIFF_DECODER_VERSION,
        .entry_point = &sniff_plugin};
    return &descriptor;
}
