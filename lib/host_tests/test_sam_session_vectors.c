#include "munit.h"
#include "uhf_logic.h"
#include "uhf_routed.h"
#include "sam_response_policy.h"
#include "pacs_bits.h"
#include "uhf_snmp_probe.h"
#include "vector_hex.h"

#include <stdio.h>
#include <string.h>

static bool read_apdu(FILE* vector, const char* direction,
                      uint8_t* apdu, size_t capacity, size_t* length) {
    char line[700];
    if(!fgets(line, sizeof(line), vector)) return false;
    const size_t direction_len = strlen(direction);
    if(strncmp(line, direction, direction_len) != 0 || line[direction_len] != ' ') return false;
    char* hex = line + direction_len + 1U;
    hex[strcspn(hex, "\r\n")] = '\0';
    return seader_test_vector_hex_bytes(hex, strlen(hex), apdu, capacity, length);
}

static bool contains_bytes(
    const uint8_t* data, size_t data_len, const uint8_t* expected, size_t expected_len) {
    if(!expected_len || expected_len > data_len) return false;
    for(size_t offset = 0U; offset <= data_len - expected_len; ++offset) {
        if(memcmp(data + offset, expected, expected_len) == 0) return true;
    }
    return false;
}

static const uint8_t* find_snmp(const uint8_t* apdu, size_t length, size_t* snmp_len) {
    for(size_t i = 6U; i + 4U <= length; ++i) {
        if(apdu[i] == 0x30U && apdu[i + 1U] == 0x82U) {
            const size_t encoded_len = ((size_t)apdu[i + 2U] << 8U) | apdu[i + 3U];
            if(encoded_len + 4U == length - i) {
                *snmp_len = encoded_len + 4U;
                return apdu + i;
            }
        }
    }
    return NULL;
}

static MunitResult test_sam_startup_capability_conversation(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    FILE* vector = seader_test_vector_open("lib/host_tests/vectors/sam_startup.samvec");
    munit_assert_not_null(vector);
    char header[80];
    munit_assert_not_null(fgets(header, sizeof(header), vector));
    munit_assert_string_equal(header, "SAMV1 startup\n");
    SeaderUhfSnmpProbe probe = {0};
    seader_uhf_snmp_probe_init(&probe);
    uint8_t tx[384];
    uint8_t rx[384];
    size_t tx_len = 0U;
    size_t rx_len = 0U;
    for(size_t exchange = 0U; exchange < 7U; ++exchange) {
        munit_assert_true(read_apdu(vector, "TX", tx, sizeof(tx), &tx_len));
        munit_assert_true(read_apdu(vector, "RX", rx, sizeof(rx), &rx_len));
        munit_assert_size(tx_len, >, 13U);
        munit_assert_size(rx_len, >, 8U);
        munit_assert_memory_equal(4U, tx, (const uint8_t*)"\xA0\xDA\x02\x63");
        munit_assert_uint8(tx[6], ==, tx_len - 7U);
        if(exchange == 0U) {
            munit_assert_int(
                seader_sam_response_action(SeaderSamStateSerialPending, SeaderSamIntentNone),
                ==, SeaderSamResponseActionParseSerial);
        } else if(exchange == 1U) {
            munit_assert_int(
                seader_sam_response_action(SeaderSamStateVersionPending, SeaderSamIntentNone),
                ==, SeaderSamResponseActionParseVersion);
        } else {
            uint8_t scratch[384];
            uint8_t request[384];
            size_t request_len = 0U;
            munit_assert_true(seader_uhf_snmp_probe_build_next_request(
                &probe, scratch, sizeof(scratch), request, sizeof(request), &request_len));
            munit_assert_true(contains_bytes(tx, tx_len, request, request_len));
            if(rx[6] == 0xBEU) {
                static const uint8_t access_denied[] = {0x69U, 0x82U};
                munit_assert_true(seader_uhf_snmp_probe_consume_error(
                    &probe, 0x06U, access_denied, sizeof(access_denied)));
            } else {
                size_t snmp_len = 0U;
                const uint8_t* snmp = find_snmp(rx, rx_len, &snmp_len);
                munit_assert_not_null(snmp);
                munit_assert_true(seader_uhf_snmp_probe_consume_response(&probe, snmp, snmp_len));
            }
        }
    }
    char expect[80];
    munit_assert_not_null(fgets(expect, sizeof(expect), vector));
    munit_assert_string_equal(expect, "EXPECT_EXCHANGES 7\n");
    munit_assert_null(fgets(expect, sizeof(expect), vector));
    fclose(vector);
    munit_assert_int(probe.stage, ==, SeaderUhfSnmpProbeStageDone);
    munit_assert_true(probe.supports_uhf);
    munit_assert_true(probe.has_monza4qt);
    munit_assert_true(probe.has_higgs3);
    return MUNIT_OK;
}

static MunitResult test_sam_uhf_access_conversation(
    const MunitParameter params[], void* fixture) {
    (void)params;
    (void)fixture;
    FILE* vector = seader_test_vector_open("lib/host_tests/vectors/uhf_sam_access.samvec");
    munit_assert_not_null(vector);
    char line[512];
    munit_assert_not_null(fgets(line, sizeof(line), vector));
    munit_assert_string_equal(line, "SAMV1 uhf-access\n");

    size_t request_count = 0U;
    size_t response_count = 0U;
    uint32_t access_password = 0U;
    SeaderPacsBits pacs = {0};
    bool saw_password = false;
    bool saw_pacs = false;
    while(fgets(line, sizeof(line), vector)) {
        char* delimiter = strchr(line, ' ');
        munit_assert_not_null(delimiter);
        *delimiter++ = '\0';
        delimiter[strcspn(delimiter, "\r\n")] = '\0';
        if(strcmp(line, "EXPECT_PASSWORD") == 0) {
            unsigned expected = 0U;
            munit_assert_int(sscanf(delimiter, "%x", &expected), ==, 1);
            munit_assert_uint32(access_password, ==, expected);
            saw_password = true;
            continue;
        }
        if(strcmp(line, "EXPECT_PACS") == 0) {
            unsigned bits = 0U;
            unsigned long long value = 0ULL;
            munit_assert_int(sscanf(delimiter, "%u %llx", &bits, &value), ==, 2);
            munit_assert_uint8(pacs.bit_length, ==, bits);
            munit_assert_uint64(pacs.value, ==, value);
            saw_pacs = true;
            continue;
        }
        if(strcmp(line, "RX") == 0) {
            char* sw = strchr(delimiter, ' ');
            munit_assert_not_null(sw);
            *sw++ = '\0';
            munit_assert_string_equal(sw, "9000");
        }
        uint8_t apdu[256];
        size_t apdu_len = 0U;
        munit_assert_true(seader_test_vector_hex_bytes(
            delimiter, strlen(delimiter), apdu, sizeof(apdu), &apdu_len));
        munit_assert_size(apdu_len, >, 6U);
        if(strcmp(line, "TX") == 0) {
            if(request_count == 0U) {
                munit_assert_int(
                    seader_sam_response_action(SeaderSamStateDetectPending, SeaderSamIntentReadPacs2),
                    ==, SeaderSamResponseActionRequestPacs);
                static const uint8_t public_tid_prefix[] = {0xE2, 0x80, 0x11, 0x05};
                static const uint8_t public_epc[] = {
                    0x00, 0x00, 0x72, 0x38, 0x00, 0x00,
                    0x78, 0xC6, 0xF7, 0x63, 0x08, 0xD8};
                uint8_t calculated_csn[SEADER_UHF_NORMALIZED_CSN_LEN] = {0};
                size_t csn_len = 0U;
                munit_assert_true(seader_uhf_build_sam_csn(
                    public_tid_prefix, sizeof(public_tid_prefix), public_epc,
                    sizeof(public_epc), calculated_csn, sizeof(calculated_csn), &csn_len));
                munit_assert_size(csn_len, ==, 16U);
                munit_assert_memory_equal(csn_len, apdu + apdu_len - csn_len, calculated_csn);
            }
            munit_assert_uint8(apdu[0], ==, request_count >= 2U && request_count <= 4U ? 0x2EU : 0x44U);
            ++request_count;
        } else if(strcmp(line, "RX") == 0) {
            if(response_count == 0U) {
                static const uint8_t detected_ack[] = {0xBD, 0x02, 0x8A, 0x00};
                munit_assert_memory_equal(sizeof(detected_ack), apdu + 6U, detected_ack);
            } else if(response_count <= 3U) {
                SeaderUhfRoutedFrame command = {0};
                munit_assert_true(seader_uhf_routed_try_parse_apdu(apdu, apdu_len, &command));
                munit_assert_uint32(command.bus_address, ==, 0x2EU);
                if(response_count == 1U) {
                    munit_assert_int(command.command, ==, SeaderUhfRoutedCommandGetProperties);
                } else if(response_count == 2U) {
                    munit_assert_int(command.command, ==, SeaderUhfRoutedCommandSetAccessPassword);
                    munit_assert_size(command.command_value_len, ==, 4U);
                    access_password = ((uint32_t)command.command_value[0] << 24U) |
                                      ((uint32_t)command.command_value[1] << 16U) |
                                      ((uint32_t)command.command_value[2] << 8U) |
                                      command.command_value[3];
                } else {
                    munit_assert_int(command.command, ==, SeaderUhfRoutedCommandGetPrivateData);
                }
            } else if(response_count == 4U) {
                static const uint8_t deactivate[] = {0x0AU, 0x14U, 0x0AU, 0x00U, 0x00U, 0x00U};
                munit_assert_memory_equal(sizeof(deactivate), apdu, deactivate);
            } else {
                static const uint8_t pacs_marker[] = {0x80U, 0x05U};
                const uint8_t* packed = NULL;
                for(size_t i = 0U; i + 7U <= apdu_len; ++i) {
                    if(memcmp(apdu + i, pacs_marker, sizeof(pacs_marker)) == 0) {
                        packed = apdu + i + sizeof(pacs_marker);
                        break;
                    }
                }
                munit_assert_not_null(packed);
                munit_assert_true(seader_pacs_bits_unpack(packed, 5U, &pacs));
            }
            ++response_count;
        } else {
            munit_error("unknown SAM vector step");
        }
    }
    fclose(vector);
    munit_assert_size(request_count, ==, 6U);
    munit_assert_size(response_count, ==, 6U);
    munit_assert_true(saw_password);
    munit_assert_true(saw_pacs);
    uint8_t qt_command[SEADER_UHF_QT_COMMAND_LEN] = {0};
    static const uint8_t expected_password[] = {0xAF, 0x73, 0xDB, 0xB2};
    munit_assert_true(seader_uhf_build_qt_write_command(
        access_password, 0U, qt_command));
    munit_assert_memory_equal(sizeof(expected_password), qt_command, expected_password);
    munit_assert_uint8(qt_command[5], ==, 1U);
    return MUNIT_OK;
}

static MunitTest cases[] = {
    {(char*)"/startup-capabilities", test_sam_startup_capability_conversation, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {(char*)"/uhf-access", test_sam_uhf_access_conversation, NULL, NULL, MUNIT_TEST_OPTION_NONE, NULL},
    {NULL, NULL, NULL, NULL, 0, NULL},
};

MunitSuite test_sam_session_vectors_suite = {"", cases, NULL, 1, MUNIT_SUITE_OPTION_NONE};
