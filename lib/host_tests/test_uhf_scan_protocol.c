#include <string.h>

#include "munit.h"
#include "uhf_frame.h"
#include "uhf_scan_protocol.h"
#include "uhf_scan_rf_state.h"
#include "vector_hex.h"

static size_t make_notice(uint8_t* out, const uint8_t* epc, size_t epc_len, int8_t rssi) {
    const size_t payload_len = epc_len + 5U;
    const size_t frame_len = payload_len + 7U;
    memset(out, 0, frame_len);
    out[0] = 0xBBU;
    out[1] = 0x02U;
    out[2] = 0x22U;
    out[4] = (uint8_t)payload_len;
    out[5] = (uint8_t)rssi;
    out[6] = (uint8_t)((epc_len / 2U) << 3U);
    memcpy(out + 8U, epc, epc_len);
    out[frame_len - 2U] = seader_uhf_frame_checksum(out + 1U, frame_len - 3U);
    out[frame_len - 1U] = 0x7EU;
    return frame_len;
}

static SeaderUhfScanEventType feed_bytes(
    SeaderUhfScanParser* parser,
    const uint8_t* bytes,
    size_t len,
    SeaderUhfScanEvent* event) {
    SeaderUhfScanEventType last = SeaderUhfScanEventNone;
    for(size_t i = 0; i < len; i++) {
        SeaderUhfScanEventType type = seader_uhf_scan_parser_feed(parser, bytes[i], event);
        if(type != SeaderUhfScanEventNone) last = type;
    }
    return last;
}

static MunitResult test_captured_tag_and_stop(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    // From the physical 30-second crowded-field capture, including RSSI and PC.
    const char* tag_hex = "bb02220011bd3000e200001d47190114081057390cba047e";
    const char* stop_hex = "bb01280001002a7e";
    uint8_t tag[64], stop[16];
    size_t tag_len = 0U, stop_len = 0U;
    munit_assert_true(seader_test_vector_hex_bytes(
        tag_hex, strlen(tag_hex), tag, sizeof(tag), &tag_len));
    munit_assert_true(seader_test_vector_hex_bytes(
        stop_hex, strlen(stop_hex), stop, sizeof(stop), &stop_len));
    SeaderUhfScanParser parser;
    seader_uhf_scan_parser_reset(&parser);
    SeaderUhfScanEvent event;
    munit_assert_int(
        feed_bytes(&parser, tag, tag_len - 1U, &event), ==, SeaderUhfScanEventNone);
    munit_assert_int(
        seader_uhf_scan_parser_feed(&parser, tag[tag_len - 1U], &event), ==,
        SeaderUhfScanEventTag);
    munit_assert_int(event.rssi, ==, -67);
    munit_assert_uint8(event.epc_len, ==, 12U);
    const uint8_t expected_epc[12] = {
        0xe2, 0x00, 0x00, 0x1d, 0x47, 0x19, 0x01, 0x14, 0x08, 0x10, 0x57, 0x39};
    munit_assert_memory_equal(sizeof(expected_epc), event.epc, expected_epc);
    munit_assert_int(feed_bytes(&parser, stop, stop_len, &event), ==, SeaderUhfScanEventStop);
    munit_assert_uint8(event.error_code, ==, 0U);
    munit_assert_uint32(parser.invalid_frames, ==, 0U);
    return MUNIT_OK;
}

static MunitResult test_max_epc_and_noise(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    uint8_t epc[32], frame[64];
    for(size_t i = 0U; i < sizeof(epc); i++) epc[i] = (uint8_t)i;
    const size_t frame_len = make_notice(frame, epc, sizeof(epc), -43);
    SeaderUhfScanParser parser;
    seader_uhf_scan_parser_reset(&parser);
    SeaderUhfScanEvent event;
    const uint8_t noise[] = {0U, 0x7EU, 0x11U};
    munit_assert_int(feed_bytes(&parser, noise, sizeof(noise), &event), ==,
                     SeaderUhfScanEventNone);
    munit_assert_int(feed_bytes(&parser, frame, frame_len, &event), ==,
                     SeaderUhfScanEventTag);
    munit_assert_uint8(event.epc_len, ==, 32U);
    munit_assert_memory_equal(sizeof(epc), event.epc, epc);
    munit_assert_int(event.rssi, ==, -43);
    return MUNIT_OK;
}

static MunitResult test_corrupt_and_oversize_recovery(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t epc[12] = {0xe2, 0x00, 0x01};
    uint8_t frame[64];
    const size_t frame_len = make_notice(frame, epc, sizeof(epc), -60);
    SeaderUhfScanParser parser;
    seader_uhf_scan_parser_reset(&parser);
    SeaderUhfScanEvent event;
    frame[frame_len - 2U] ^= 1U;
    munit_assert_int(feed_bytes(&parser, frame, frame_len, &event), ==,
                     SeaderUhfScanEventNone);
    frame[frame_len - 2U] ^= 1U;
    frame[6U] = 0U; // PC disagrees with 12 EPC bytes.
    frame[frame_len - 2U] = seader_uhf_frame_checksum(frame + 1U, frame_len - 3U);
    munit_assert_int(feed_bytes(&parser, frame, frame_len, &event), ==,
                     SeaderUhfScanEventNone);
    frame[6U] = 0x30U;
    frame[frame_len - 2U] = seader_uhf_frame_checksum(frame + 1U, frame_len - 3U);
    const uint8_t oversized[] = {0xBBU, 0x02U, 0x22U, 0xFFU, 0xFFU};
    munit_assert_int(feed_bytes(&parser, oversized, sizeof(oversized), &event), ==,
                     SeaderUhfScanEventNone);
    munit_assert_int(feed_bytes(&parser, frame, frame_len, &event), ==,
                     SeaderUhfScanEventTag);
    munit_assert_uint32(parser.invalid_frames, >=, 3U);
    return MUNIT_OK;
}

static MunitResult test_errors_and_unknown_frame(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUhfScanParser parser;
    seader_uhf_scan_parser_reset(&parser);
    SeaderUhfScanEvent event;
    const uint8_t error[] = {0xBB, 0x01, 0xFF, 0x00, 0x01, 0x09, 0x0A, 0x7E};
    const uint8_t failed_stop[] = {0xBB, 0x01, 0x28, 0x00, 0x01, 0x01, 0x2B, 0x7E};
    const uint8_t unknown[] = {0xBB, 0x01, 0x03, 0x00, 0x01, 0x00, 0x05, 0x7E};
    const uint8_t inventory_miss[] = {0xBB, 0x01, 0xFF, 0x00, 0x01, 0x15, 0x16, 0x7E};
    munit_assert_int(feed_bytes(&parser, error, sizeof(error), &event), ==,
                     SeaderUhfScanEventError);
    munit_assert_uint8(event.error_code, ==, 9U);
    munit_assert_int(feed_bytes(&parser, failed_stop, sizeof(failed_stop), &event), ==,
                     SeaderUhfScanEventError);
    munit_assert_uint8(event.error_code, ==, 1U);
    munit_assert_int(feed_bytes(&parser, unknown, sizeof(unknown), &event), ==,
                     SeaderUhfScanEventNone);
    munit_assert_int(feed_bytes(&parser, inventory_miss, sizeof(inventory_miss), &event), ==,
                     SeaderUhfScanEventNone);
    munit_assert_uint32(parser.invalid_frames, ==, 0U);
    return MUNIT_OK;
}

typedef struct {
    const bool* replies;
    size_t reply_count;
    size_t calls;
} RfOffReplies;

static bool rf_off_reply(void* context) {
    RfOffReplies* replies = context;
    if(replies->calls >= replies->reply_count) return false;
    return replies->replies[replies->calls++];
}

static MunitResult test_rf_off_ack_state(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const bool missing[] = {false, false, false};
    RfOffReplies replies = {missing, 3U, 0U};
    bool confirmed = true;
    munit_assert_false(seader_uhf_scan_confirm_rf_off(&confirmed, rf_off_reply, &replies));
    munit_assert_false(confirmed);
    munit_assert_size(replies.calls, ==, 3U);

    const bool delayed[] = {false, false, true};
    replies = (RfOffReplies){delayed, 3U, 0U};
    munit_assert_true(seader_uhf_scan_confirm_rf_off(&confirmed, rf_off_reply, &replies));
    munit_assert_true(confirmed);
    munit_assert_size(replies.calls, ==, 3U);

    const bool immediate[] = {true};
    replies = (RfOffReplies){immediate, 1U, 0U};
    munit_assert_true(seader_uhf_scan_confirm_rf_off(&confirmed, rf_off_reply, &replies));
    munit_assert_size(replies.calls, ==, 1U);
    return MUNIT_OK;
}

static MunitTest test_uhf_scan_protocol_cases[] = {
    {(char*)"/captured-tag-stop", test_captured_tag_and_stop, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/max-epc-noise", test_max_epc_and_noise, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/corrupt-recovery", test_corrupt_and_oversize_recovery, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/errors-unknown", test_errors_and_unknown_frame, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/rf-off-ack-state", test_rf_off_ack_state, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_uhf_scan_protocol_suite = {
    "", test_uhf_scan_protocol_cases, NULL, 1, MUNIT_SUITE_OPTION_NONE,
};
