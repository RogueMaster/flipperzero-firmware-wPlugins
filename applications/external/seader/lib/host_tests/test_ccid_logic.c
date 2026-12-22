#include <stdint.h>
#include <string.h>

#include "ccid_logic.h"
#include "munit.h"

static MunitResult test_sec1210_atr_t1_parameters(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    const uint8_t atr[] = {
        0x3B, 0x95, 0x96, 0x80, 0xB1, 0xFE, 0x55, 0x1F,
        0xC7, 0x47, 0x72, 0x61, 0x63, 0x65, 0x13,
    };
    SeaderCcidT1Parameters t1 = {0};
    munit_assert_true(seader_ccid_t1_parameters_from_atr(atr, sizeof(atr), &t1));
    munit_assert_uint8(t1.fi_di, ==, 0x96);
    munit_assert_uint8(t1.ifsc, ==, 0xFE);
    munit_assert_uint8(t1.wait_ints, ==, 0x55);
    munit_assert_uint8(t1.guard_time, ==, 0x00);
    munit_assert_false(t1.crc);
    const uint8_t shifted[] = {0x3B, 0xB0, 0x96, 0x44, 0x80, 0xB1, 0xFE, 0x55, 0x1F, 0xC7};
    munit_assert_true(seader_ccid_t1_parameters_from_atr(shifted, sizeof(shifted), &t1));
    munit_assert_uint8(t1.ifsc, ==, 0xFE);
    munit_assert_false(seader_ccid_t1_parameters_from_atr(atr, 5U, &t1));
    const uint8_t with_global_ta2_tb2[] = {0x3B, 0x80, 0xB1, 0x10, 0x77, 0x31, 0x40, 0x33, 0x00};
    munit_assert_true(seader_ccid_t1_parameters_from_atr(
        with_global_ta2_tb2, sizeof(with_global_ta2_tb2), &t1));
    munit_assert_uint8(t1.ifsc, ==, 0x40);
    munit_assert_uint8(t1.wait_ints, ==, 0x33);
    uint8_t invalid_ifsc[sizeof(with_global_ta2_tb2)];
    memcpy(invalid_ifsc, with_global_ta2_tb2, sizeof(invalid_ifsc));
    invalid_ifsc[6] = 0xFFU;
    munit_assert_false(seader_ccid_t1_parameters_from_atr(invalid_ifsc, sizeof(invalid_ifsc), &t1));
    return MUNIT_OK;
}

static MunitResult test_sequence_advance_wraps(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* CCID says bSeq "is a monotonically increasing by one counter" and "rolls over to 00h after FFh." */
    uint8_t seq = 0;
    munit_assert_uint8(seader_ccid_sequence_advance(&seq), ==, 0);
    munit_assert_uint8(seq, ==, 1);

    seq = 254;
    munit_assert_uint8(seader_ccid_sequence_advance(&seq), ==, 254);
    munit_assert_uint8(seq, ==, 255);

    seq = 255;
    munit_assert_uint8(seader_ccid_sequence_advance(&seq), ==, 255);
    munit_assert_uint8(seq, ==, 0);
    return MUNIT_OK;
}

static MunitResult test_payload_fits_buffer(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* CCID says XfrBlock "should never exceed the dwMaxCCIDMessageLength-10" because the header is 10 bytes. */
    munit_assert_true(seader_ccid_payload_fits_frame(10, 300, 12));
    munit_assert_false(seader_ccid_payload_fits_frame(289, 300, 12));
    /* The serial bridge also appends a one-byte LRC. */
    munit_assert_false(seader_ccid_payload_fits_frame(288, 300, 12));
    munit_assert_true(seader_ccid_payload_fits_frame(287, 300, 12));
    munit_assert_false(seader_ccid_payload_fits_frame(0, 12, 12));
    return MUNIT_OK;
}

static MunitResult test_data_in_scratchpad(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* CCID says the 10-byte header provides "a constant offset at which message data begins across all messages." */
    uint8_t tx[64] = {0};
    munit_assert_true(seader_ccid_data_in_scratchpad(tx, sizeof(tx), 12, tx + 12, 1));
    munit_assert_true(seader_ccid_data_in_scratchpad(tx, sizeof(tx), 12, tx + 63, 1));
    munit_assert_false(seader_ccid_data_in_scratchpad(tx, sizeof(tx), 12, tx + 11, 1));
    munit_assert_false(seader_ccid_data_in_scratchpad(tx, sizeof(tx), 12, tx + 60, 8));
    return MUNIT_OK;
}

static MunitResult test_response_seq_match(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* CCID says responses use "the exact same sequence number contained in the command". */
    munit_assert_false(seader_ccid_response_matches_pending(false, 0x00, 0xff));
    munit_assert_true(seader_ccid_response_matches_pending(true, 0x12, 0x12));
    munit_assert_false(seader_ccid_response_matches_pending(true, 0x12, 0x13));
    return MUNIT_OK;
}

static MunitResult test_sec1210_rx_bounds_and_nak(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    munit_assert_true(seader_ccid_rx_length_valid(259U, 272U));
    munit_assert_false(seader_ccid_rx_length_valid(260U, 272U));
    munit_assert_false(seader_ccid_rx_length_valid(UINT32_MAX, 272U));
    const uint8_t nak[] = {0x03U, 0x15U, 0x16U};
    const uint8_t bad_nak[] = {0x03U, 0x15U, 0xE8U};
    munit_assert_true(seader_ccid_nak_valid(nak));
    munit_assert_false(seader_ccid_nak_valid(bad_nak));
    uint8_t retries = 0;
    munit_assert_true(seader_ccid_take_retry(&retries));
    munit_assert_true(seader_ccid_take_retry(&retries));
    munit_assert_false(seader_ccid_take_retry(&retries));
    munit_assert_uint8(retries, ==, 2);
    return MUNIT_OK;
}

static MunitResult test_reply_policy_keeps_only_current_extension(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    munit_assert_int(
        seader_ccid_reply_decide(false, 4U, 4U, 0U, 0U), ==, SeaderCcidReplyStale);
    munit_assert_int(
        seader_ccid_reply_decide(true, 4U, 3U, 0U, 0U), ==, SeaderCcidReplyStale);
    munit_assert_int(
        seader_ccid_reply_decide(true, 4U, 4U, 0x80U, 2U), ==, SeaderCcidReplyWait);
    munit_assert_int(
        seader_ccid_reply_decide(true, 4U, 4U, 0x41U, 0U), ==, SeaderCcidReplyFailed);
    munit_assert_int(
        seader_ccid_reply_decide(true, 4U, 4U, 0x41U, 0xFEU), ==, SeaderCcidReplyFailed);
    munit_assert_int(
        seader_ccid_reply_decide(true, 4U, 4U, 0U, 0U), ==, SeaderCcidReplySuccess);
    return MUNIT_OK;
}

static MunitResult test_status_decode_ok(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* CCID says bmCommandStatus 0 means "Processed without error". */
    SeaderCcidStatus status_ok = seader_ccid_decode_status(0x00);
    munit_assert_uint8(status_ok.icc_status, ==, 0);
    munit_assert_int(status_ok.command_status, ==, SeaderCcidDecodedCommandStatusProcessed);
    return MUNIT_OK;
}

static MunitResult test_status_decode_failed(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* CCID says bmCommandStatus 1 means "Failed" and the slot error register carries the error code. */
    SeaderCcidStatus status_fail = seader_ccid_decode_status(0x41);
    munit_assert_uint8(status_fail.icc_status, ==, 1);
    munit_assert_int(status_fail.command_status, ==, SeaderCcidDecodedCommandStatusFailed);
    return MUNIT_OK;
}

static MunitResult test_status_decode_time_extension(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* CCID says bmCommandStatus 2 means "Time Extension is requested". */
    SeaderCcidStatus status_wait = seader_ccid_decode_status(0x80);
    munit_assert_uint8(status_wait.icc_status, ==, 0);
    munit_assert_int(
        status_wait.command_status, ==, SeaderCcidDecodedCommandStatusTimeExtension);
    return MUNIT_OK;
}

static MunitResult test_decode_le32_accepts_unaligned_bytes(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t frame[] = {0xAA, 0x78, 0x56, 0x34, 0x12, 0xBB};
    munit_assert_uint32(seader_ccid_decode_le32(frame + 1), ==, 0x12345678U);
    return MUNIT_OK;
}

static MunitResult test_find_start_skips_nak_triplet(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* Bridge framing invariant: skip the serial NAK triplet before looking for the next sync/control framed packet. */
    const uint8_t sync = 0x03;
    const uint8_t ctrl = 0x06;
    const uint8_t nak = 0x15;
    const uint8_t frame_stream[] = {
        0x03,
        0x15,
        0x16,
        0x99,
        0x03,
        0x06,
        0x80,
    };

    munit_assert_size(
        seader_ccid_find_frame_start(frame_stream, sizeof(frame_stream), sync, ctrl, nak), ==, 4);
    return MUNIT_OK;
}

static MunitResult test_find_start_noise_only(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* The bridge must not invent a CCID frame start when the sync/control header is incomplete. */
    const uint8_t sync = 0x03;
    const uint8_t ctrl = 0x06;
    const uint8_t nak = 0x15;
    const uint8_t noise_only[] = {0x01, 0x02, 0x03};

    munit_assert_size(
        seader_ccid_find_frame_start(noise_only, sizeof(noise_only), sync, ctrl, nak),
        ==,
        sizeof(noise_only));
    return MUNIT_OK;
}

static MunitResult test_pending_timeout_helper(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* CCID says when Time Extension is set the host should "wait for a new response with the same bSeq number". */
    munit_assert_false(seader_ccid_pending_timed_out(false, 100, 200, 50));
    munit_assert_false(seader_ccid_pending_timed_out(true, 0, 200, 50));
    munit_assert_false(seader_ccid_pending_timed_out(true, 100, 149, 50));
    munit_assert_false(seader_ccid_pending_timed_out(true, 100, 150, 50));
    munit_assert_true(seader_ccid_pending_timed_out(true, 100, 151, 50));
    munit_assert_false(seader_ccid_pending_timed_out(true, 100, 200, 0));
    uint32_t started = UINT32_MAX - 15U;
    const uint32_t first = started;
    munit_assert_true(seader_ccid_extend_deadline(&started, first, 9, 30, 90));
    munit_assert_uint32(started, ==, 9);
    munit_assert_false(seader_ccid_extend_deadline(&started, first, 40, 30, 90));
    munit_assert_uint32(started, ==, 9);
    started = 100U;
    munit_assert_true(seader_ccid_extend_deadline(&started, 100U, 125U, 30U, 90U));
    munit_assert_true(seader_ccid_extend_deadline(&started, 100U, 150U, 30U, 90U));
    munit_assert_true(seader_ccid_extend_deadline(&started, 100U, 176U, 30U, 90U));
    munit_assert_false(seader_ccid_extend_deadline(&started, 100U, 191U, 30U, 90U));
    munit_assert_uint32(started, ==, 176U);
    return MUNIT_OK;
}

static MunitResult test_data_block_route(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* CCID says "bSlot identifies which ICC slot is being addressed"; protocol 00h is T=0 and 01h is T=1. */
    munit_assert_int(seader_ccid_route_data_block(true, 0, 0, 0), ==, SeaderCcidDataRouteSamT0);
    munit_assert_int(seader_ccid_route_data_block(true, 0, 0, 1), ==, SeaderCcidDataRouteSamT1);
    munit_assert_int(seader_ccid_route_data_block(true, 1, 1, 1), ==, SeaderCcidDataRouteSamT1);
    munit_assert_int(
        seader_ccid_route_data_block(false, 0, 0, 1), ==, SeaderCcidDataRouteAtrRecognition);
    munit_assert_int(
        seader_ccid_route_data_block(true, 0, 1, 1), ==, SeaderCcidDataRouteWrongSlotError);
    return MUNIT_OK;
}

static MunitResult test_payload_match_requires_exact_length(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    const uint8_t expected[] = {0x3b, 0x90, 0x96, 0x91};
    const uint8_t exact[] = {0x3b, 0x90, 0x96, 0x91};
    const uint8_t short_payload_with_matching_prefix[] = {0x3b, 0x90, 0x96, 0x91};
    const uint8_t long_payload[] = {0x3b, 0x90, 0x96, 0x91, 0x00};
    const uint8_t wrong_payload[] = {0x3b, 0x90, 0x96, 0x92};

    munit_assert_true(seader_ccid_payload_matches_exact(
        exact, sizeof(exact), expected, sizeof(expected)));
    munit_assert_false(seader_ccid_payload_matches_exact(
        short_payload_with_matching_prefix, sizeof(short_payload_with_matching_prefix) - 1U, expected, sizeof(expected)));
    munit_assert_false(seader_ccid_payload_matches_exact(
        long_payload, sizeof(long_payload), expected, sizeof(expected)));
    munit_assert_false(seader_ccid_payload_matches_exact(
        wrong_payload, sizeof(wrong_payload), expected, sizeof(expected)));
    munit_assert_false(
        seader_ccid_payload_matches_exact(NULL, sizeof(exact), expected, sizeof(expected)));
    munit_assert_false(
        seader_ccid_payload_matches_exact(exact, sizeof(exact), NULL, sizeof(expected)));
    return MUNIT_OK;
}

static MunitResult test_control_frame_size_includes_transport_header(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    munit_assert_size(seader_ccid_control_frame_size(0U), ==, 12U);
    munit_assert_size(seader_ccid_control_frame_size(5U), ==, 17U);
    munit_assert_size(seader_ccid_control_frame_size(7U), ==, 19U);
    return MUNIT_OK;
}

static SeaderCcidScanStep scan_step(SeaderCcidSlotScan* scan, SeaderCcidSlotOutcome outcome) {
    return seader_ccid_slot_scan_next(scan, outcome, 2U);
}

/* SAM in the second slot: the first slot's card, empty holder or mute card must not end the
   search. Before this the search stopped at the first slot unless it was empty. */
static MunitResult
    test_slot_scan_reaches_second_slot(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    static const SeaderCcidSlotOutcome first[] = {
        SeaderCcidSlotEmpty, SeaderCcidSlotMute, SeaderCcidSlotOtherCard};
    for(size_t i = 0; i < 3U; i++) {
        SeaderCcidSlotScan scan;
        seader_ccid_slot_scan_begin(&scan);
        munit_assert_true(scan.active);
        munit_assert_uint8(scan.slot, ==, 0U);
        munit_assert_int(scan_step(&scan, first[i]), ==, SeaderCcidScanQuery);
        munit_assert_uint8(scan.slot, ==, 1U);
        munit_assert_false(scan.pause);
    }
    return MUNIT_OK;
}

static MunitResult test_slot_scan_empty_reader_is_asked_twice(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    SeaderCcidSlotScan scan;
    seader_ccid_slot_scan_begin(&scan);
    munit_assert_int(scan_step(&scan, SeaderCcidSlotEmpty), ==, SeaderCcidScanQuery);
    // Both empty: one more pass after a pause, starting at the first slot again.
    munit_assert_int(scan_step(&scan, SeaderCcidSlotEmpty), ==, SeaderCcidScanQuery);
    munit_assert_true(scan.pause);
    munit_assert_uint8(scan.slot, ==, 0U);
    munit_assert_int(scan_step(&scan, SeaderCcidSlotEmpty), ==, SeaderCcidScanQuery);
    munit_assert_false(scan.pause);
    munit_assert_uint8(scan.slot, ==, 1U);
    munit_assert_int(scan_step(&scan, SeaderCcidSlotEmpty), ==, SeaderCcidScanMissing);
    munit_assert_false(scan.active);
    return MUNIT_OK;
}

static MunitResult
    test_slot_scan_reports_what_it_found(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderCcidSlotScan scan;
    // A card that is not a SAM anywhere: "unsupported", with no second pass.
    seader_ccid_slot_scan_begin(&scan);
    munit_assert_int(scan_step(&scan, SeaderCcidSlotOtherCard), ==, SeaderCcidScanQuery);
    munit_assert_int(scan_step(&scan, SeaderCcidSlotEmpty), ==, SeaderCcidScanWrong);
    seader_ccid_slot_scan_begin(&scan);
    munit_assert_int(scan_step(&scan, SeaderCcidSlotEmpty), ==, SeaderCcidScanQuery);
    munit_assert_int(scan_step(&scan, SeaderCcidSlotOtherCard), ==, SeaderCcidScanWrong);
    // A mute card has had its cold reset: it is not asked again, and it is not "unsupported".
    seader_ccid_slot_scan_begin(&scan);
    munit_assert_int(scan_step(&scan, SeaderCcidSlotMute), ==, SeaderCcidScanQuery);
    munit_assert_int(scan_step(&scan, SeaderCcidSlotEmpty), ==, SeaderCcidScanMissing);
    munit_assert_false(scan.active);
    // A reader with one slot.
    seader_ccid_slot_scan_begin(&scan);
    munit_assert_int(
        seader_ccid_slot_scan_next(&scan, SeaderCcidSlotEmpty, 1U), ==, SeaderCcidScanQuery);
    munit_assert_true(scan.pause);
    munit_assert_int(
        seader_ccid_slot_scan_next(&scan, SeaderCcidSlotEmpty, 1U), ==, SeaderCcidScanMissing);
    return MUNIT_OK;
}

/* Flippermeister on battery, bridge just powered: slot 1 reads empty, then the bridge
   reports the card while slot 2 is being asked (rx 50 03), and slot 1 then reads present.
   Powering the slot from the notice went unanswered and left the search stalled. */
static MunitResult
    test_slot_scan_card_reported_mid_search(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderCcidSlotScan scan;
    seader_ccid_slot_scan_begin(&scan);
    munit_assert_int(
        seader_ccid_slot_scan_next(&scan, SeaderCcidSlotEmpty, 2U), ==, SeaderCcidScanQuery);
    munit_assert_uint8(scan.slot, ==, 1U);
    // the search keeps the notice for itself
    munit_assert_true(seader_ccid_slot_scan_card_in(&scan));
    munit_assert_int(
        seader_ccid_slot_scan_next(&scan, SeaderCcidSlotEmpty, 2U), ==, SeaderCcidScanQuery);
    munit_assert_uint8(scan.slot, ==, 0U);
    munit_assert_true(scan.pause);
    munit_assert_true(scan.active);

    // a contact that keeps bouncing does not keep the search alive for ever
    unsigned queries = 0U;
    while(scan.active && queries < 100U) {
        munit_assert_true(seader_ccid_slot_scan_card_in(&scan));
        if(seader_ccid_slot_scan_next(&scan, SeaderCcidSlotEmpty, 2U) != SeaderCcidScanQuery)
            break;
        queries++;
    }
    munit_assert_false(scan.active);
    munit_assert_uint(queries, <, 20U);

    // with no search running the notice is the caller's to act on
    munit_assert_false(seader_ccid_slot_scan_card_in(&scan));
    return MUNIT_OK;
}

static MunitTest test_ccid_cases[] = {
    {(char*)"/slot-scan/card-reported-mid-search", test_slot_scan_card_reported_mid_search, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/slot-scan/reaches-second-slot", test_slot_scan_reaches_second_slot, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/slot-scan/empty-reader-asked-twice", test_slot_scan_empty_reader_is_asked_twice, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/slot-scan/reports-what-it-found", test_slot_scan_reports_what_it_found, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/response/current-extension-policy", test_reply_policy_keeps_only_current_extension, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/frame/rx-bounds-and-nak", test_sec1210_rx_bounds_and_nak, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/atr/sec1210-t1-parameters",
     test_sec1210_atr_t1_parameters,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/sequence/advance-wraps-through-ff",
     test_sequence_advance_wraps,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/frame/payload-fits-buffer",
     test_payload_fits_buffer,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/frame/data-in-scratchpad",
     test_data_in_scratchpad,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/pending/response-seq-match",
     test_response_seq_match,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/status/decode-ok", test_status_decode_ok, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/status/decode-failed",
     test_status_decode_failed,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/status/decode-time-extension",
     test_status_decode_time_extension,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/frame/decode-le32-unaligned",
     test_decode_le32_accepts_unaligned_bytes,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/frame/find-start-skips-nak-triplet",
     test_find_start_skips_nak_triplet,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/frame/find-start-noise-only",
     test_find_start_noise_only,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/pending/timeout-helper",
     test_pending_timeout_helper,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/routing/data-block-route",
     test_data_block_route,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/payload/match-requires-exact-length",
     test_payload_match_requires_exact_length,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/frame/control-size-includes-header",
     test_control_frame_size_includes_transport_header,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_ccid_logic_suite = {
    "",
    test_ccid_cases,
    NULL,
    1,
    MUNIT_SUITE_OPTION_NONE,
};
