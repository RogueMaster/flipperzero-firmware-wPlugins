#include "munit.h"
#include "credential_sio_label.h"
#include "hf_sam_response_view.h"
#include "pacs_bits.h"
#include "picopass_sio.h"
#include "vector_hex.h"
#include "wiegand_logic.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    size_t sam_tx_count;
    size_t sam_rx_count;
    size_t nfc_send_count;
    size_t card_exchange_count;
    uint8_t sio[128];
    size_t sio_len;
    uint8_t sio_start_block;
    SeaderPacsBits pacs;
} HfReplayResult;

typedef enum {
    HfReplayMutationNone,
    HfReplayMutationCardTx,
    HfReplayMutationSamLength,
} HfReplayMutation;

static bool contains_bytes(
    const uint8_t* haystack, size_t haystack_len, const uint8_t* needle, size_t needle_len) {
    if(!needle_len || needle_len > haystack_len) return false;
    for(size_t i = 0U; i <= haystack_len - needle_len; ++i) {
        if(memcmp(haystack + i, needle, needle_len) == 0) return true;
    }
    return false;
}

static bool pacs_from_sam_response(const uint8_t* apdu, size_t length, SeaderPacsBits* out) {
    /* The terminal SAM response is bd ... b3 ... a0 ... 80 <BIT STRING>.
       Bound every field before passing the captured value to production decode. */
    if(length < 16U || apdu[0] != 0x0AU || apdu[1] != 0x44U || apdu[8] != 0xB3U)
        return false;
    for(size_t i = 9U; i + 2U < length; ++i) {
        if(apdu[i] == 0x80U && (size_t)apdu[i + 1U] <= length - i - 2U) {
            return seader_pacs_bits_unpack(apdu + i + 2U, apdu[i + 1U], out);
        }
    }
    return false;
}

static bool replay_vector(
    const char* path, const char* kind, HfReplayMutation mutation, HfReplayResult* result) {
    FILE* stream = seader_test_vector_open(path);
    if(!stream) return false;
    char line[1024];
    uint8_t frame[384] = {0};
    uint8_t last_card_rx[384] = {0};
    size_t last_card_rx_len = 0U;
    uint8_t pending_data[384] = {0};
    size_t pending_data_len = 0U;
    bool nfc_pending = false;
    bool card_tx_seen = false;
    bool card_rx_seen = false;
    bool saw_expect = false;
    bool ok = false;
    memset(result, 0, sizeof(*result));

    if(!fgets(line, sizeof(line), stream)) goto done;
    char expected_header[80];
    if(snprintf(expected_header, sizeof(expected_header), "HFV1 %s\n", kind) < 0 ||
       strcmp(line, expected_header) != 0) goto done;
    while(fgets(line, sizeof(line), stream)) {
        char* separator = strchr(line, ' ');
        if(!separator) goto done;
        *separator++ = '\0';
        separator[strcspn(separator, "\r\n")] = '\0';
        if(strcmp(line, "EXPECT_PACS") == 0) {
            unsigned bits = 0U;
            unsigned long long value = 0ULL;
            if(sscanf(separator, "%u %llx", &bits, &value) != 2 ||
               !result->pacs.bit_length || result->pacs.bit_length != bits ||
               result->pacs.value != value || nfc_pending) goto done;
            saw_expect = true;
            break;
        }

        size_t frame_len = 0U;
        if(!seader_test_vector_hex_bytes(separator, strlen(separator), frame, sizeof(frame), &frame_len))
            goto done;
        if(strcmp(line, "SAM_TX") == 0) {
            if(mutation == HfReplayMutationSamLength && frame_len) frame[6] ^= 1U;
            if(frame_len < 7U || memcmp(frame, "\xA0\xDA\x02\x63\x00\x00", 6U) != 0 ||
               frame[6] != frame_len - 7U) goto done;
            if(nfc_pending && (frame_len < 14U || frame[7] != 0x14U || frame[8] != 0x0AU))
                goto done;
            if(last_card_rx_len &&
               !contains_bytes(frame, frame_len, last_card_rx, last_card_rx_len)) goto done;
            if(nfc_pending) {
                if(card_tx_seen != card_rx_seen) goto done;
                nfc_pending = false;
                card_tx_seen = false;
                card_rx_seen = false;
            }
            last_card_rx_len = 0U;
            ++result->sam_tx_count;
        } else if(strcmp(line, "SAM_RX") == 0) {
            if(nfc_pending) goto done;
            SeaderHfSamNfcSendView view = {0};
            if(seader_hf_sam_response_view_parse_nfc_send(frame, frame_len, &view)) {
                if(view.data_len > sizeof(pending_data)) goto done;
                memcpy(pending_data, view.data, view.data_len);
                pending_data_len = view.data_len;
                nfc_pending = true;
                ++result->nfc_send_count;
            } else if(pacs_from_sam_response(frame, frame_len, &result->pacs)) {
                if(result->pacs.bit_length == 0U) goto done;
            }
            ++result->sam_rx_count;
        } else if(strcmp(line, "CARD_TX") == 0) {
            if(mutation == HfReplayMutationCardTx && frame_len) frame[0] ^= 1U;
            if(!nfc_pending || card_tx_seen || frame_len != pending_data_len ||
               memcmp(frame, pending_data, frame_len) != 0) goto done;
            card_tx_seen = true;
        } else if(strcmp(line, "CARD_RX") == 0) {
            if(!card_tx_seen || card_rx_seen || frame_len > sizeof(last_card_rx)) goto done;
            memcpy(last_card_rx, frame, frame_len);
            last_card_rx_len = frame_len;
            card_rx_seen = true;
            ++result->card_exchange_count;
            if(pending_data_len >= 2U && pending_data[0] == 0x06U && frame_len > 2U &&
               (result->sio_len || frame[0] == 0x30U) &&
               !seader_picopass_sio_append(
                   result->sio, sizeof(result->sio), &result->sio_len,
                   &result->sio_start_block, pending_data[1], frame, frame_len - 2U)) goto done;
        } else {
            goto done;
        }
    }
    ok = saw_expect && result->sam_tx_count > 0U && result->sam_rx_count > 0U;
done:
    fclose(stream);
    return ok;
}

static MunitResult test_picopass_ordered_vector(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    HfReplayResult result = {0};
    munit_assert_true(replay_vector(
        "lib/host_tests/vectors/iclass_picopass.hfvec", "picopass-direct",
        HfReplayMutationNone, &result));
    munit_assert_size(result.card_exchange_count, ==, 6U);
    munit_assert_size(result.sio_len, ==, 56U);
    munit_assert_uint8(result.sio_start_block, ==, 10U);
    munit_assert_uint8(result.pacs.bit_length, ==, 26U);
    munit_assert_uint64(result.pacs.value, ==, 0xC82AC7ULL);
    char description[64];
    munit_assert_true(seader_wiegand_describe_match(
        result.pacs.bit_length, result.pacs.value, 0U, description, sizeof(description)));
    munit_assert_string_equal(description, "H10301\nFC: 100 CN: 5475\n");
    char label[16] = {0};
    munit_assert_true(seader_sio_label_format(
        result.sio[0] == 0x30U, true, result.sio_start_block, label, sizeof(label)));
    munit_assert_string_equal(label, "+SIO(SR)");
    return MUNIT_OK;
}

static MunitResult test_seos_ordered_vector(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    HfReplayResult result = {0};
    munit_assert_true(replay_vector(
        "lib/host_tests/vectors/iclass_seos.hfvec", "seos-sam-derived",
        HfReplayMutationNone, &result));
    munit_assert_size(result.nfc_send_count, ==, 9U);
    munit_assert_size(result.card_exchange_count, ==, 9U);
    munit_assert_uint8(result.pacs.bit_length, ==, 35U);
    munit_assert_uint64(result.pacs.value, ==, 0x1897468D2ULL);
    char description[64];
    munit_assert_size(
        seader_wiegand_match_count(result.pacs.bit_length, result.pacs.value), ==, 1U);
    munit_assert_true(seader_wiegand_describe_match(
        result.pacs.bit_length, result.pacs.value, 0U, description, sizeof(description)));
    munit_assert_string_equal(description, "C1k35s\nFC: 3147 CN: 668777\n");
    return MUNIT_OK;
}

static MunitResult test_rejects_divergent_card_tx(const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    HfReplayResult result = {0};
    munit_assert_false(replay_vector(
        "lib/host_tests/vectors/iclass_picopass.hfvec", "picopass-direct",
        HfReplayMutationCardTx, &result));
    munit_assert_false(replay_vector(
        "lib/host_tests/vectors/iclass_seos.hfvec", "seos-sam-derived",
        HfReplayMutationSamLength, &result));
    return MUNIT_OK;
}

static MunitTest cases[] = {
    {(char*)"/picopass", test_picopass_ordered_vector, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/seos", test_seos_ordered_vector, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/divergent-card-tx", test_rejects_divergent_card_tx, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_hf_session_vectors_suite = {"", cases, NULL, 1, MUNIT_SUITE_OPTION_NONE};
