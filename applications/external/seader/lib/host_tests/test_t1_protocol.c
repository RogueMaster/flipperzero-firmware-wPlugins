#include <string.h>

#include "munit.h"
#include "apdu_runner_logic.h"
#include "t_1_host_env.h"

static size_t test_hex_to_bytes(const char* hex, uint8_t* out, size_t out_size) {
    size_t len = 0U;
    int high_nibble = -1;

    for(const char* p = hex; *p; ++p) {
        int value = -1;
        if(*p >= '0' && *p <= '9') value = *p - '0';
        else if(*p >= 'A' && *p <= 'F') value = *p - 'A' + 10;
        else if(*p >= 'a' && *p <= 'f') value = *p - 'a' + 10;
        else continue;

        if(high_nibble < 0) {
            high_nibble = value;
        } else {
            munit_assert_size(len, <, out_size);
            out[len++] = (uint8_t)((high_nibble << 4) | value);
            high_nibble = -1;
        }
    }

    munit_assert_int(high_nibble, ==, -1);
    return len;
}

static void test_callback(uint32_t event, void* context) {
    (void)context;
    g_t1_host_test_state.callback_call_count++;
    g_t1_host_test_state.last_callback_event = event;
}

static Seader make_test_seader(SeaderUartBridge* uart, SeaderWorker* worker) {
    memset(uart, 0, sizeof(*uart));
    memset(worker, 0, sizeof(*worker));
    worker->uart = uart;
    worker->callback = test_callback;

    Seader seader = {.worker = worker};
    return seader;
}

static MunitResult test_recv_wtx_request_responds(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* ISO 7816-3 says "The interface device shall acknowledge by S(WTX response) with the same INF." */
    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);

    t1_host_test_reset();
    uint8_t s_wtx_req[] = {0x00, 0xC3, 0x01, 0x02, 0x00};
    seader_add_lrc(s_wtx_req, 4);
    CCID_Message message = {.payload = s_wtx_req, .dwLength = 5};

    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1);
    munit_assert_uint8(g_t1_host_test_state.last_frame[1], ==, 0xE3);
    return MUNIT_OK;
}

static MunitResult test_recv_malformed_wtx_rejected(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* ISO 7816-3 says "INF shall be present with a single byte in an S-block adjusting IFS and WTX." */
    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);

    t1_host_test_reset();
    uint8_t s_wtx_bad[] = {0x00, 0xC3, 0x00, 0x00};
    seader_add_lrc(s_wtx_bad, 3);
    CCID_Message message = {.payload = s_wtx_bad, .dwLength = 4};

    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1);
    munit_assert_uint8(g_t1_host_test_state.last_frame[1], ==, 0x81);
    return MUNIT_OK;
}

static MunitResult test_recv_resynch_request_resets_and_responds(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);
    t1_host_test_reset();
    uart.t1.send_pcb = 0x40U;
    uart.t1.recv_pcb = 0x40U;
    uint8_t request[] = {0x00U, 0xC0U, 0x00U, 0x00U};
    seader_add_lrc(request, 3U);
    CCID_Message message = {.payload = request, .dwLength = sizeof(request)};
    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_uint8(uart.t1.send_pcb, ==, SEADER_T1_PCB_SEQUENCE_BIT);
    munit_assert_uint8(uart.t1.recv_pcb, ==, 0U);
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1U);
    munit_assert_uint8(g_t1_host_test_state.last_frame[1], ==, 0xE0U);
    munit_assert_uint8(g_t1_host_test_state.last_frame[2], ==, 0U);
    return MUNIT_OK;
}

static MunitResult test_recv_unsolicited_s_block_response_is_ignored(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);
    t1_host_test_reset();
    uint8_t response[] = {0x00U, 0xE3U, 0x01U, 0x02U, 0x00U};
    seader_add_lrc(response, 4U);
    CCID_Message message = {.payload = response, .dwLength = sizeof(response)};
    munit_assert_true(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 0U);
    return MUNIT_OK;
}

static MunitResult test_recv_malformed_ifs_rejected(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* ISO 7816-3 says "INF shall be present with a single byte in an S-block adjusting IFS and WTX." */
    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);

    t1_host_test_reset();
    uint8_t s_ifs_bad[] = {0x00, 0xC1, 0x00, 0x00};
    seader_add_lrc(s_ifs_bad, 3);
    CCID_Message message = {.payload = s_ifs_bad, .dwLength = 4};

    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1);
    munit_assert_uint8(g_t1_host_test_state.last_frame[1], ==, 0x81);
    return MUNIT_OK;
}

static MunitResult test_recv_ifs_request_updates_ifsc(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* ISO 7816-3 says "The interface device assumes the new IFSC is valid as long as no other IFSC is indicated". */
    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);

    t1_host_test_reset();
    uart.t1.ifsc = 0x20;
    uint8_t s_ifs_req[] = {0x00, 0xC1, 0x01, 0x40, 0x00};
    seader_add_lrc(s_ifs_req, 4);
    CCID_Message message = {.payload = s_ifs_req, .dwLength = 5};

    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1);
    munit_assert_uint8(g_t1_host_test_state.last_frame[3], ==, 0x40);
    return MUNIT_OK;
}

static MunitResult test_recv_ifs_response_applies_pending_ifsd(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    /* ISO 7816-3 says "The card assumes the new IFSD is valid as long as no other IFSD is indicated". */
    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);

    t1_host_test_reset();
    uart.t1.ifsd = 0x10;
    uart.t1.ifsd_pending = 0x20;
    uint8_t s_ifs_res[] = {0x00, 0xE1, 0x01, 0x20, 0x00};
    seader_add_lrc(s_ifs_res, 4);
    CCID_Message message = {.payload = s_ifs_res, .dwLength = 5};

    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_uint8(uart.t1.ifsd, ==, 0x20);
    munit_assert_uint8(uart.t1.ifsd_pending, ==, 0x00);
    return MUNIT_OK;
}

static MunitResult test_recv_ifs_response_mismatch_rejected(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    /* ISO 7816-3 says the response acknowledges "with the same INF", so mismatched IFS bytes are invalid. */
    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);

    t1_host_test_reset();
    uart.t1.ifsd_pending = 0x20;
    uint8_t s_ifs_res_bad[] = {0x00, 0xE1, 0x01, 0x30, 0x00};
    seader_add_lrc(s_ifs_res_bad, 4);
    CCID_Message message = {.payload = s_ifs_res_bad, .dwLength = 5};

    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.send_version_call_count, ==, 0);
    munit_assert_size(g_t1_host_test_state.callback_call_count, ==, 0);
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1);
    munit_assert_uint8(g_t1_host_test_state.last_frame[1], ==, 0x81);
    return MUNIT_OK;
}

static MunitResult test_recv_i_block_too_large_rejected(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* ISO 7816-3 says each piece must have length "less than or equal to IFSC or IFSD". */
    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);

    t1_host_test_reset();
    uart.t1.ifsd = 2;
    uart.t1.recv_pcb = 0x00;
    uint8_t i_block[] = {0x00, 0x00, 0x03, 0xAA, 0xBB, 0xCC, 0x00};
    seader_add_lrc(i_block, 6);
    CCID_Message message = {.payload = i_block, .dwLength = 7};

    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.process_call_count, ==, 0);
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1);
    munit_assert_uint8(g_t1_host_test_state.last_frame[1], ==, 0x81);
    return MUNIT_OK;
}

static MunitResult test_recv_chained_i_block_oom_returns_error(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);
    uint8_t i_block_more[] = {0x00, 0x20, 0x02, 0xAA, 0xBB, 0x00};
    CCID_Message message = {.payload = i_block_more, .dwLength = sizeof(i_block_more)};

    t1_host_test_reset();
    uart.t1.ifsd = SEADER_T1_IFS_DEFAULT;
    uart.t1.recv_pcb = 0x00;
    seader_add_lrc(i_block_more, sizeof(i_block_more) - 1U);
    bit_buffer_test_fail_next_alloc(true);

    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_null(uart.t1.rx_buffer);
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 0);
    munit_assert_size(g_t1_host_test_state.process_call_count, ==, 0);
    munit_assert_size(g_t1_host_test_state.abort_call_count, ==, 1);
    munit_assert_int(
        seader.hf_read_failure_reason, ==, SeaderHfReadFailureReasonResourceExhausted);
    munit_assert_string_equal(seader.read_error, "SAM exchange memory error");
    return MUNIT_OK;
}

static MunitResult test_recv_chain_capacity_preserves_sequence(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    munit_assert_true(seader_t1_chain_fits(510U, 2U));
    munit_assert_false(seader_t1_chain_fits(510U, 3U));

    SeaderT1State t1 = {.ifsd = SEADER_T1_IFS_DEFAULT, .recv_pcb = 0U};
    uint8_t previous[510] = {0};
    t1.rx_buffer = bit_buffer_alloc(SEADER_T1_CHAIN_CAPACITY);
    munit_assert_not_null(t1.rx_buffer);
    bit_buffer_copy_bytes(t1.rx_buffer, previous, sizeof(previous));
    uint8_t final[] = {0x00U, 0x00U, 0x03U, 0xAAU, 0xBBU, 0xCCU, 0x00U};
    seader_add_lrc(final, sizeof(final) - 1U);
    uint8_t* apdu = NULL;
    size_t apdu_len = 0U;
    munit_assert_int(
        seader_t1_handle_block(&t1, final, sizeof(final), &apdu, &apdu_len),
        ==, SeaderT1ActionResourceExhausted);
    munit_assert_uint8(t1.recv_pcb, ==, 0U);
    munit_assert_size(bit_buffer_get_size_bytes(t1.rx_buffer), ==, sizeof(previous));
    bit_buffer_free(t1.rx_buffer);
    return MUNIT_OK;
}

static MunitResult test_send_allocation_failure_is_reported(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUartBridge uart = {0};
    uint8_t apdu[] = {0x00U, 0xA4U, 0x04U, 0x00U};
    t1_host_test_reset();
    bit_buffer_test_fail_next_alloc(true);
    munit_assert_false(seader_send_t1(&uart, apdu, sizeof(apdu)));
    munit_assert_null(uart.t1.tx_buffer);
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 0U);
    return MUNIT_OK;
}

static MunitResult test_recv_r_block_nack_retransmits(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;

    /* ISO 7816-3 says an invalid block leads to an R-block that "requests with its N(R) for the expected I-block". */
    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);

    t1_host_test_reset();
    seader_t_1_reset(&uart);
    uart.t1.ifsc = 2;
    uint8_t request[] = {0xA0, 0xA1, 0xA2};
    munit_assert_true(seader_send_t1(&uart, request, sizeof(request)));
    uint8_t sent[6];
    munit_assert_size(g_t1_host_test_state.last_frame_len, ==, sizeof(sent));
    memcpy(sent, g_t1_host_test_state.last_frame, sizeof(sent));
    munit_assert_uint8(sent[1], ==, SEADER_T1_PCB_I_BLOCK_MORE);
    t1_host_test_reset();
    uint8_t r_block[] = {0x00, 0x80, 0x00, 0x00};
    seader_add_lrc(r_block, 3);
    CCID_Message message = {.payload = r_block, .dwLength = 4};

    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1);
    munit_assert_size(g_t1_host_test_state.last_frame_len, ==, sizeof(sent));
    munit_assert_memory_equal(sizeof(sent), g_t1_host_test_state.last_frame, sent);
    munit_assert_size(uart.t1.tx_buffer_offset, ==, 2);
    seader_t_1_reset(&uart);
    return MUNIT_OK;
}

static MunitResult test_recv_r_block_invalid_retransmit_state_errors(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    /* ISO 7816-3 ties R-block recovery to "the expected I-block"; without a prior chunk, retransmit state is invalid. */
    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);

    t1_host_test_reset();
    uart.t1.send_pcb = 0x00;
    uart.t1.tx_buffer = bit_buffer_alloc(8);
    uart.t1.tx_buffer_offset = 0;
    uart.t1.last_tx_len = 2;
    uint8_t r_block[] = {0x00, 0x91, 0x00, 0x00};
    seader_add_lrc(r_block, 3);
    CCID_Message message = {.payload = r_block, .dwLength = 4};

    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 0);
    munit_assert_null(uart.t1.tx_buffer);
    munit_assert_size(g_t1_host_test_state.abort_call_count, ==, 1);
    return MUNIT_OK;
}

static MunitResult test_recv_live_uhf_config_chained_blocks(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    static const char* expected_apdu_hex =
        "0A4400000000BD81FB8A81F8308200F40201033082000E02010002010004020000020201010482003A30820036041B2B0601040181E438010103050F8C9088CDA2A8D885C0B298D7FF7F020105020103040D2B0601040181E438010104080F040004003082009D041B2B0601040181E438010103050F8C9088CDA2A8D885C0B298D7FF7F040D2B0601040181E438010104080FA282006D020100020100020100308200603082005C0606030107030B00045204E2003412112B0601040181E438010102012201010101112B0601040181E43801010201220101020104E2801105112B0601040181E438010102011E01010101112B0601040181E438010102011E010102019000";

    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);
    uint8_t first_block[300] = {0};
    uint8_t final_block[64] = {0};
    uint8_t expected_apdu[300] = {0};
    CCID_Message first_message = {0};
    CCID_Message final_message = {0};
    size_t expected_apdu_len = 0U;
    const size_t first_inf_len = 0xECU;
    const size_t final_inf_len = 0x1AU;

    t1_host_test_reset();
    g_t1_host_test_state.reset_link_on_process = true;
    uart.t1.ifsd = 0xFE;
    uart.t1.recv_pcb = 0x00;

    expected_apdu_len =
        test_hex_to_bytes(expected_apdu_hex, expected_apdu, sizeof(expected_apdu));
    munit_assert_size(expected_apdu_len, ==, first_inf_len + final_inf_len);

    first_block[0] = 0x00;
    first_block[1] = 0x20;
    first_block[2] = (uint8_t)first_inf_len;
    memcpy(first_block + 3, expected_apdu, first_inf_len);
    seader_add_lrc(first_block, 3 + first_inf_len);

    final_block[0] = 0x00;
    final_block[1] = 0x40;
    final_block[2] = (uint8_t)final_inf_len;
    memcpy(final_block + 3, expected_apdu + first_inf_len, final_inf_len);
    seader_add_lrc(final_block, 3 + final_inf_len);

    first_message.payload = first_block;
    first_message.dwLength = 3 + first_inf_len + 1;
    munit_assert_false(seader_recv_t1(&seader, &first_message));
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1);
    munit_assert_uint8(g_t1_host_test_state.last_frame[0], ==, 0x00);
    munit_assert_uint8(g_t1_host_test_state.last_frame[1], ==, 0x90);
    munit_assert_uint8(g_t1_host_test_state.last_frame[2], ==, 0x00);

    final_message.payload = final_block;
    final_message.dwLength = 3 + final_inf_len + 1;
    munit_assert_true(seader_recv_t1(&seader, &final_message));
    munit_assert_size(g_t1_host_test_state.process_call_count, ==, 1);
    munit_assert_size(g_t1_host_test_state.last_apdu_len, ==, expected_apdu_len);
    munit_assert_memory_equal(
        expected_apdu_len, g_t1_host_test_state.last_apdu, expected_apdu);
    munit_assert_null(uart.t1.rx_buffer);
    return MUNIT_OK;
}

static MunitResult test_recv_live_sam_card_detected(
    const MunitParameter params[],
    void* fixture) {
    (void)params;
    (void)fixture;

    static const char* expected_apdu_hex =
        "0A4400000000BD028A009000";

    SeaderUartBridge uart = {0};
    SeaderWorker worker = {0};
    Seader seader = make_test_seader(&uart, &worker);
    uint8_t rx_block[64] = {0};
    uint8_t expected_apdu[64] = {0};
    CCID_Message message = {0};
    size_t expected_apdu_len = 0U;
    const size_t inf_len = 12;

    t1_host_test_reset();
    uart.t1.ifsd = 0xFE;
    uart.t1.recv_pcb = 0x00;

    expected_apdu_len =
        test_hex_to_bytes(expected_apdu_hex, expected_apdu, sizeof(expected_apdu));
    munit_assert_size(expected_apdu_len, ==, inf_len);

    rx_block[0] = 0x00;
    rx_block[1] = 0x00;
    rx_block[2] = (uint8_t)inf_len;
    memcpy(rx_block + 3, expected_apdu, inf_len);
    seader_add_lrc(rx_block, 3 + inf_len);

    message.payload = rx_block;
    message.dwLength = 3 + inf_len + 1;
    munit_assert_true(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.process_call_count, ==, 1);
    munit_assert_size(g_t1_host_test_state.last_apdu_len, ==, expected_apdu_len);
    munit_assert_memory_equal(
        expected_apdu_len, g_t1_host_test_state.last_apdu, expected_apdu);
    return MUNIT_OK;
}

static MunitResult test_send_full_chunk_lengths(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUartBridge uart = {0};
    uint8_t chunk[SEADER_T1_IFS_MAX];
    memset(chunk, 0xA5, sizeof(chunk));
    const size_t lengths[] = {251U, 252U, 254U};
    for(size_t i = 0U; i < sizeof(lengths) / sizeof(lengths[0]); i++) {
        t1_host_test_reset();
        seader_send_t1_chunk(&uart, 0x20U, chunk, lengths[i]);
        munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1U);
        munit_assert_size(g_t1_host_test_state.last_frame_len, ==, lengths[i] + 4U);
        munit_assert_uint8(g_t1_host_test_state.last_frame[2], ==, lengths[i]);
        munit_assert_memory_equal(lengths[i], g_t1_host_test_state.last_frame + 3U, chunk);
        munit_assert_true(seader_validate_lrc(
            g_t1_host_test_state.last_frame, g_t1_host_test_state.last_frame_len));
    }
    return MUNIT_OK;
}

static MunitResult test_wrong_sequence_and_resynch(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUartBridge uart;
    SeaderWorker worker;
    Seader seader = make_test_seader(&uart, &worker);
    seader_t_1_reset(&uart);
    t1_host_test_reset();
    uint8_t block[] = {0, 0x40, 0, 0};
    seader_add_lrc(block, 3);
    CCID_Message message = {.payload = block, .dwLength = sizeof(block)};
    for(size_t i = 0; i < 3; ++i) {
        munit_assert_false(seader_recv_t1(&seader, &message));
        munit_assert_uint8(g_t1_host_test_state.last_frame[1], ==, (i < 2 ? 0x82 : 0xC0));
        munit_assert_uint8(uart.t1.recv_pcb, ==, 0);
        munit_assert_size(g_t1_host_test_state.process_call_count, ==, 0);
    }
    block[1] = 0xE0;
    seader_add_lrc(block, 3);
    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 3);
    munit_assert_size(g_t1_host_test_state.abort_call_count, ==, 1);
    munit_assert_uint8(uart.t1.send_pcb, ==, SEADER_T1_PCB_SEQUENCE_BIT);
    return MUNIT_OK;
}

static MunitResult test_scratch_retry(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUartBridge uart;
    SeaderWorker worker;
    Seader seader = make_test_seader(&uart, &worker);
    seader_t_1_reset(&uart);
    t1_host_test_reset();
    uint8_t* apdu = uart.tx_buf + 25;
    memset(apdu, 0x2C, 30);
    munit_assert_true(seader_send_t1(&uart, apdu, 30));
    munit_assert_null(uart.t1.tx_buffer);
    uint8_t sent[34];
    memcpy(sent, g_t1_host_test_state.last_frame, sizeof(sent));
    uint8_t nack[] = {0, 0x81, 0, 0};
    seader_add_lrc(nack, 3);
    CCID_Message message = {.payload = nack, .dwLength = sizeof(nack)};
    for(size_t i = 1; i <= 2; ++i) {
        munit_assert_false(seader_recv_t1(&seader, &message));
        munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1 + i);
        munit_assert_memory_equal(sizeof(sent), g_t1_host_test_state.last_frame, sent);
    }
    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_uint8(g_t1_host_test_state.last_frame[1], ==, 0xC0);
    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.abort_call_count, ==, 1);
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 4);
    return MUNIT_OK;
}

static MunitResult test_scratch_retry_after_wtx(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUartBridge uart;
    SeaderWorker worker;
    Seader seader = make_test_seader(&uart, &worker);
    seader_t_1_reset(&uart);
    t1_host_test_reset();
    uint8_t* apdu = uart.tx_buf + 3;
    memset(apdu, 0x55, 30);
    munit_assert_true(seader_send_t1(&uart, apdu, 30));
    uint8_t sent[34];
    memcpy(sent, g_t1_host_test_state.last_frame, sizeof(sent));
    uint8_t wtx[] = {0, 0xC3, 1, 2, 0};
    seader_add_lrc(wtx, 4);
    CCID_Message message = {.payload = wtx, .dwLength = sizeof(wtx)};
    munit_assert_false(seader_recv_t1(&seader, &message));
    memset(uart.tx_buf, 0, sizeof(uart.tx_buf));
    uint8_t nack[] = {0, 0x81, 0, 0};
    seader_add_lrc(nack, 3);
    message = (CCID_Message){.payload = nack, .dwLength = sizeof(nack)};
    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 3);
    munit_assert_memory_equal(sizeof(sent), g_t1_host_test_state.last_frame, sent);
    seader_t_1_reset(&uart);
    return MUNIT_OK;
}

static MunitResult test_get_response_framing(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUartBridge uart = {0};
    t1_host_test_reset();
    seader_t_1_reset(&uart);
    munit_assert_true(seader_send_get_response(&uart, 0));
    munit_assert_size(g_t1_host_test_state.last_frame_len, ==, 5);
    const uint8_t command[] = {0, 0xC0, 0, 0, 0};
    munit_assert_memory_equal(sizeof(command), g_t1_host_test_state.last_frame, command);
    uart.T = 1;
    munit_assert_true(seader_send_get_response(&uart, 7));
    munit_assert_size(g_t1_host_test_state.last_frame_len, ==, 9);
    const uint8_t block[] = {0, 0, 5, 0, 0xC0, 0, 0, 7};
    munit_assert_memory_equal(sizeof(block), g_t1_host_test_state.last_frame, block);
    munit_assert_true(seader_validate_lrc(g_t1_host_test_state.last_frame, 9));
    seader_t_1_reset(&uart);
    munit_assert_false(seader_send_t1(&uart, uart.tx_buf + 20, 0));
    munit_assert_false(seader_send_t1(&uart, uart.tx_buf + sizeof(uart.tx_buf) - 1, 2));
    munit_assert_false(seader_send_t1(&uart, NULL, 0));
    return MUNIT_OK;
}

static bool test_hex_pair(char hi, char lo, uint8_t* byte) {
    if(hi < '0' || hi > '9' || lo < '0' || lo > '9') return false;
    *byte = (uint8_t)(((hi - '0') << 4) | (lo - '0'));
    return true;
}

static MunitResult test_apdu_line_bounds(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    char line[2 * SEADER_APDU_MAX_LEN + 2];
    memset(line, '1', sizeof(line));
    uint8_t status[2];
    size_t max = 2 * SEADER_APDU_MAX_LEN;
    memcpy(line + max - 4, "9000", 4);
    munit_assert_true(seader_apdu_decode_line(line, max, test_hex_pair, status, sizeof(status), true));
    munit_assert_uint8(status[0], ==, 0x90);
    munit_assert_uint8(status[1], ==, 0x00);
    munit_assert_false(seader_apdu_decode_line(line, max + 2, test_hex_pair, status, sizeof(status), true));
    munit_assert_false(seader_apdu_decode_line(line, 2, test_hex_pair, status, sizeof(status), true));
    munit_assert_false(seader_apdu_decode_line(line, 3, test_hex_pair, status, sizeof(status), true));
    munit_assert_false(seader_apdu_decode_line(line, 0, test_hex_pair, status, sizeof(status), false));
    munit_assert_true(seader_apdu_decode_line(line, 4, test_hex_pair, status, sizeof(status), false));
    munit_assert_false(seader_apdu_decode_line(line, 6, test_hex_pair, status, sizeof(status), false));
    line[0] = '!';
    munit_assert_false(seader_apdu_decode_line(line, max, test_hex_pair, status, sizeof(status), true));
    return MUNIT_OK;
}

static MunitResult test_corrupt_scratch_retry(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    SeaderUartBridge uart;
    SeaderWorker worker;
    Seader seader = make_test_seader(&uart, &worker);
    seader_t_1_reset(&uart);
    t1_host_test_reset();
    munit_assert_true(seader_send_t1(&uart, uart.tx_buf, 5));
    memset(uart.tx_buf, 0, sizeof(uart.tx_buf));
    uint8_t wtx[] = {0, 0xC3, 1, 2, 0};
    seader_add_lrc(wtx, 4);
    CCID_Message message = {.payload = wtx, .dwLength = sizeof(wtx)};
    munit_assert_false(seader_recv_t1(&seader, &message));
    munit_assert_size(g_t1_host_test_state.abort_call_count, ==, 1);
    munit_assert_null(uart.t1.tx_buffer);
    munit_assert_size(g_t1_host_test_state.xfrblock_call_count, ==, 1);
    return MUNIT_OK;
}

static MunitTest test_t1_regression_cases[] = {
    {(char*)"/recv/reject-corrupt-retry", test_corrupt_scratch_retry, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/apdu/log-bounds", test_apdu_line_bounds, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/send/get-response", test_get_response_framing, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/recv/wrong-sequence-resynch", test_wrong_sequence_and_resynch, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/recv/scratch-retry", test_scratch_retry, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/recv/scratch-retry-after-wtx", test_scratch_retry_after_wtx, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/send/full-chunk-lengths", test_send_full_chunk_lengths, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/send/allocation-failure", test_send_allocation_failure_is_reported, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/receive/chain-capacity", test_recv_chain_capacity_preserves_sequence, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/recv/wtx-request-responds",
     test_recv_wtx_request_responds,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/recv/malformed-wtx-len-zero-rejected",
     test_recv_malformed_wtx_rejected,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/recv/resynch-request", test_recv_resynch_request_resets_and_responds, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/recv/unsolicited-s-response", test_recv_unsolicited_s_block_response_is_ignored, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/recv/malformed-ifs-len-zero-rejected",
     test_recv_malformed_ifs_rejected,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/recv/ifs-request-updates-ifsc",
     test_recv_ifs_request_updates_ifsc,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/recv/ifs-response-applies-pending-ifsd",
     test_recv_ifs_response_applies_pending_ifsd,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/recv/ifs-response-mismatch-rejected",
     test_recv_ifs_response_mismatch_rejected,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/recv/i-block-too-large-rejected",
     test_recv_i_block_too_large_rejected,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/recv/chained-i-block-oom-errors",
     test_recv_chained_i_block_oom_returns_error,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/recv/r-block-nack-retransmits",
     test_recv_r_block_nack_retransmits,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/recv/r-block-invalid-retransmit-state-errors",
     test_recv_r_block_invalid_retransmit_state_errors,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/recv/live-uhf-config-chained-blocks",
     test_recv_live_uhf_config_chained_blocks,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {(char*)"/recv/live-sam-card-detected",
     test_recv_live_sam_card_detected,
     NULL,
     NULL,
     MUNIT_TEST_OPTION_NONE,
     NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_t1_protocol_suite = {
    "",
    test_t1_regression_cases,
    NULL,
    1,
    MUNIT_SUITE_OPTION_NONE,
};
