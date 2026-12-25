#include "reader/find_my_url.h"
#include "reader/ndef.h"
#include "reader/ndef_tag.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Links published in https://adamcatley.com/AirTag.html
#define AIRTAG_QUERY    "airtag?pid=5500&b=00&pt=004c&fv=00100e10&dg=00&z=00"
#define AIRTAG_UNPAIRED "found.apple.com/" AIRTAG_QUERY "&bt=A0B1C2D3E4F5&sr=ABCDEF123456&bp=0015"
#define AIRTAG_PAIRED \
    "found.apple.com/" AIRTAG_QUERY "&pi=793f8d9fccaa91c3c177f32acf47160656873168d72f070cd925ce97"

static int checks = 0;

#define CHECK(condition)                                                            \
    do {                                                                            \
        checks++;                                                                   \
        if(!(condition)) {                                                          \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
            exit(1);                                                                \
        }                                                                           \
    } while(0)

#define CHECK_STR(actual, expected)                                                             \
    do {                                                                                        \
        checks++;                                                                               \
        if(strcmp(actual, expected) != 0) {                                                     \
            fprintf(stderr, "%s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, actual, expected); \
            exit(1);                                                                            \
        }                                                                                       \
    } while(0)

/** Build an NDEF message with one "https://" URI record. */
static size_t make_uri_message(uint8_t* message, const char* link) {
    const size_t payload_len = strlen(link) + 1;
    size_t pos = 0;
    message[pos++] = payload_len < 256 ? 0xD1 : 0xC1;
    message[pos++] = 1;
    if(payload_len < 256) {
        message[pos++] = payload_len;
    } else {
        message[pos++] = 0;
        message[pos++] = 0;
        message[pos++] = payload_len >> 8;
        message[pos++] = payload_len & 0xFF;
    }
    message[pos++] = 'U';
    message[pos++] = 0x04;
    memcpy(&message[pos], link, payload_len - 1);
    return pos + payload_len - 1;
}

/* Simulated Type 4 tag */

typedef struct {
    uint8_t cc[15];
    uint8_t ndef_file[2 + NDEF_MESSAGE_MAX_SIZE + 16];
    size_t ndef_file_len;
    size_t max_response;
    int fail_after; /**< Number of exchanges until the tag stops to answer, -1 for never. */
    bool app_selected;
    uint16_t file;
    int exchanges;
} SimType4;

static void sim_type_4_init(SimType4* sim, const uint8_t* message, size_t message_len) {
    memset(sim, 0, sizeof(*sim));
    static const uint8_t cc[] = {
        0x00, 0x0F, 0x20, 0x00, 0xF6, 0x00, 0xF6, 0x04, 0x06, 0xE1, 0x04, 0x04, 0x00, 0x00, 0xFF};
    memcpy(sim->cc, cc, sizeof(cc));
    sim->ndef_file[0] = message_len >> 8;
    sim->ndef_file[1] = message_len & 0xFF;
    memcpy(&sim->ndef_file[2], message, message_len);
    sim->ndef_file_len = message_len + 2;
    sim->max_response = 0xF6;
    sim->fail_after = -1;
}

static bool sim_type_4_exchange(
    void* context,
    const uint8_t* tx,
    size_t tx_len,
    uint8_t* rx,
    size_t rx_size,
    size_t* rx_len) {
    SimType4* sim = context;
    if(sim->fail_after >= 0 && sim->exchanges >= sim->fail_after) return false;
    sim->exchanges++;

    static const uint8_t select_app[] = {
        0x00, 0xA4, 0x04, 0x00, 0x07, 0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01, 0x00};
    uint16_t status = 0x6A82;
    size_t len = 0;

    if(tx_len == sizeof(select_app) && memcmp(tx, select_app, tx_len) == 0) {
        sim->app_selected = true;
        status = 0x9000;
    } else if(sim->app_selected && tx_len == 7 && memcmp(tx, "\x00\xA4\x00\x0C\x02", 5) == 0) {
        const uint16_t file = tx[5] << 8 | tx[6];
        if(file == 0xE103 || file == 0xE104) {
            sim->file = file;
            status = 0x9000;
        }
    } else if(sim->file && tx_len == 5 && tx[0] == 0x00 && tx[1] == 0xB0) {
        const uint8_t* data = sim->file == 0xE103 ? sim->cc : sim->ndef_file;
        const size_t data_len = sim->file == 0xE103 ? sizeof(sim->cc) : sim->ndef_file_len;
        const size_t offset = tx[2] << 8 | tx[3];
        len = tx[4];
        CHECK(len <= sim->max_response);
        if(offset + len <= data_len) {
            CHECK(len + 2 <= rx_size);
            memcpy(rx, data + offset, len);
            status = 0x9000;
        } else {
            len = 0;
            status = 0x6B00;
        }
    }

    rx[len] = status >> 8;
    rx[len + 1] = status & 0xFF;
    *rx_len = len + 2;
    return true;
}

static void test_type_4(void) {
    uint8_t message[NDEF_MESSAGE_MAX_SIZE];
    uint8_t result[NDEF_MESSAGE_MAX_SIZE];
    size_t result_len = 0;
    char url[NDEF_MESSAGE_MAX_SIZE];
    SimType4 sim;

    const char* const links[] = {AIRTAG_UNPAIRED, AIRTAG_PAIRED};
    for(size_t i = 0; i < 2; i++) {
        const size_t len = make_uri_message(message, links[i]);
        sim_type_4_init(&sim, message, len);
        CHECK(
            type_4_tag_read_ndef(sim_type_4_exchange, &sim, result, &result_len) ==
            NdefTagErrorNone);
        CHECK(result_len == len && memcmp(result, message, len) == 0);
        CHECK(ndef_get_uri(result, result_len, url, sizeof(url)));
        CHECK(strncmp(url, "https://", 8) == 0);
        CHECK_STR(url + 8, links[i]);

        // The tag disappears after any number of exchanges
        const int total = sim.exchanges;
        for(int n = 0; n < total; n++) {
            sim_type_4_init(&sim, message, len);
            sim.fail_after = n;
            CHECK(
                type_4_tag_read_ndef(sim_type_4_exchange, &sim, result, &result_len) ==
                NdefTagErrorLink);
        }

        // The smallest response size that the specification allows
        sim_type_4_init(&sim, message, len);
        sim.cc[3] = 0;
        sim.cc[4] = 15;
        sim.max_response = 15;
        CHECK(
            type_4_tag_read_ndef(sim_type_4_exchange, &sim, result, &result_len) ==
            NdefTagErrorNone);
        CHECK(result_len == len && memcmp(result, message, len) == 0);
    }

    // Empty, oversized and longer than the file
    sim_type_4_init(&sim, message, 0);
    CHECK(
        type_4_tag_read_ndef(sim_type_4_exchange, &sim, result, &result_len) ==
        NdefTagErrorNoNdef);
    sim.ndef_file[0] = 0xFF;
    CHECK(
        type_4_tag_read_ndef(sim_type_4_exchange, &sim, result, &result_len) ==
        NdefTagErrorNoNdef);
    sim.ndef_file[0] = 0;
    sim.ndef_file[1] = 50;
    CHECK(
        type_4_tag_read_ndef(sim_type_4_exchange, &sim, result, &result_len) ==
        NdefTagErrorNoNdef);

    // Capability Container without an NDEF file, or with no usable response size
    sim_type_4_init(&sim, message, 20);
    sim.cc[7] = 0x05;
    CHECK(
        type_4_tag_read_ndef(sim_type_4_exchange, &sim, result, &result_len) ==
        NdefTagErrorNoNdef);
    sim_type_4_init(&sim, message, 20);
    sim.cc[3] = sim.cc[4] = 0;
    CHECK(
        type_4_tag_read_ndef(sim_type_4_exchange, &sim, result, &result_len) ==
        NdefTagErrorNoNdef);
}

/* Simulated Type 2 tag */

typedef struct {
    uint8_t memory[1024];
    size_t memory_len;
    int fail_after;
    int reads;
} SimType2;

static bool sim_type_2_read(void* context, uint8_t page, uint8_t data[TYPE_2_TAG_READ_SIZE]) {
    SimType2* sim = context;
    if(sim->fail_after >= 0 && sim->reads >= sim->fail_after) return false;
    sim->reads++;
    if(page * 4U >= sim->memory_len) return false;
    for(size_t i = 0; i < TYPE_2_TAG_READ_SIZE; i++) {
        data[i] = sim->memory[(page * 4U + i) % sim->memory_len];
    }
    return true;
}

static size_t sim_type_2_init(SimType2* sim, const uint8_t* message, size_t message_len) {
    memset(sim, 0, sizeof(*sim));
    sim->memory_len = 540; // NTAG215
    sim->fail_after = -1;
    size_t pos = 12;
    const uint8_t header[] = {
        0xE1,
        0x10,
        0x3E,
        0x00, // Capability Container
        0x01,
        0x03,
        0xA0,
        0x0C,
        0x34, // Lock Control TLV
        0x00, // NULL TLV
        0x03, // NDEF Message TLV
    };
    memcpy(&sim->memory[pos], header, sizeof(header));
    pos += sizeof(header);
    if(message_len < 255) {
        sim->memory[pos++] = message_len;
    } else {
        sim->memory[pos++] = 0xFF;
        sim->memory[pos++] = message_len >> 8;
        sim->memory[pos++] = message_len & 0xFF;
    }
    memcpy(&sim->memory[pos], message, message_len);
    pos += message_len;
    sim->memory[pos] = 0xFE;
    return pos;
}

static void test_type_2(void) {
    uint8_t message[NDEF_MESSAGE_MAX_SIZE];
    uint8_t result[NDEF_MESSAGE_MAX_SIZE];
    size_t result_len = 0;
    char url[NDEF_MESSAGE_MAX_SIZE];
    SimType2 sim;

    // Paired accessory: the encrypted identifier makes the message longer than 255 bytes
    char link[400] = "found.apple.com/accessory?pid=1234&b=02&pt=0123&fv=00010203&e=";
    memset(link + strlen(link), 'a', 282);
    strcat(link, "&op=tap");

    const char* const links[] = {AIRTAG_UNPAIRED, link};
    for(size_t i = 0; i < 2; i++) {
        const size_t len = make_uri_message(message, links[i]);
        sim_type_2_init(&sim, message, len);
        CHECK(
            type_2_tag_read_ndef(sim_type_2_read, &sim, result, &result_len) == NdefTagErrorNone);
        CHECK(result_len == len && memcmp(result, message, len) == 0);
        CHECK(ndef_get_uri(result, result_len, url, sizeof(url)));
        CHECK_STR(url + 8, links[i]);

        const int total = sim.reads;
        for(int n = 0; n < total; n++) {
            sim_type_2_init(&sim, message, len);
            sim.fail_after = n;
            CHECK(
                type_2_tag_read_ndef(sim_type_2_read, &sim, result, &result_len) ==
                NdefTagErrorLink);
        }
    }

    // Blank tag, message that runs out of the data area, no NDEF TLV
    memset(&sim.memory, 0, sizeof(sim.memory));
    sim.fail_after = -1;
    CHECK(type_2_tag_read_ndef(sim_type_2_read, &sim, result, &result_len) == NdefTagErrorNoNdef);
    sim_type_2_init(&sim, message, 200);
    sim.memory[14] = 4;
    CHECK(type_2_tag_read_ndef(sim_type_2_read, &sim, result, &result_len) == NdefTagErrorNoNdef);
    sim_type_2_init(&sim, message, 200);
    sim.memory[16] = 0xFE;
    CHECK(type_2_tag_read_ndef(sim_type_2_read, &sim, result, &result_len) == NdefTagErrorNoNdef);
}

static void test_ndef(void) {
    char uri[64];

    // Text record before the URI record, URI record with an ID
    const uint8_t second[] = {
        0x91, 1, 4, 'T', 2, 'e', 'n', 'x', 0x59, 1, 4, 2, 'U', 'i', 'd', 0x03, 'a', '.', 'b'};
    CHECK(ndef_get_uri(second, sizeof(second), uri, sizeof(uri)));
    CHECK_STR(uri, "http://a.b");
    for(size_t len = 0; len < sizeof(second); len++) {
        CHECK(!ndef_get_uri(second, len, uri, sizeof(uri)));
    }

    // Control characters must not reach the screen, unknown prefix codes are ignored
    const uint8_t unsafe[] = {0xD1, 1, 5, 'U', 0x24, 'a', 0x1B, '#', 0xFF};
    CHECK(ndef_get_uri(unsafe, sizeof(unsafe), uri, sizeof(uri)));
    CHECK_STR(uri, "a?#?");

    // Exact fit and one byte short
    const uint8_t fit[] = {0xD1, 1, 4, 'U', 0x00, 'a', 'b', 'c'};
    CHECK(ndef_get_uri(fit, sizeof(fit), uri, 4));
    CHECK_STR(uri, "abc");
    CHECK(!ndef_get_uri(fit, sizeof(fit), uri, 3));

    const uint8_t huge[] = {0xC1, 1, 0xFF, 0xFF, 0xFF, 0xFF, 'U', 0x04, 'a'};
    CHECK(!ndef_get_uri(huge, sizeof(huge), uri, sizeof(uri)));
    const uint8_t chunked[] = {0xF1, 1, 2, 'U', 0x04, 'a'};
    CHECK(!ndef_get_uri(chunked, sizeof(chunked), uri, sizeof(uri)));
}

static void check_param(const char* url, const char* key, const char* label, const char* value) {
    FindMyParam param;
    char text[FIND_MY_VALUE_SIZE];
    CHECK(find_my_url_get_param(url, key, &param));
    const char* actual_label = find_my_param_get_label(&param);
    if(label) {
        CHECK(actual_label);
        CHECK_STR(actual_label, label);
    } else {
        CHECK(!actual_label);
    }
    find_my_param_format_value(&param, text, sizeof(text));
    CHECK_STR(text, value);
}

static void test_find_my_url(void) {
    const char* unpaired = "https://" AIRTAG_UNPAIRED;
    const char* paired = "https://" AIRTAG_PAIRED;
    FindMyParam param;
    char text[FIND_MY_VALUE_SIZE];

    CHECK(find_my_url_get_item(unpaired) == FindMyItemAirTag);
    CHECK(find_my_url_get_state(unpaired) == FindMyStateUnpaired);
    check_param(unpaired, "sr", "Serial", "ABCDEF123456");
    check_param(unpaired, "bt", "BT", "A0:B1:C2:D3:E4:F5");
    check_param(unpaired, "b", "Battery", "Full");
    check_param(unpaired, "pid", "Product ID", "5500");
    check_param(unpaired, "pt", "Vendor ID", "004c (Apple)");
    check_param(unpaired, "bp", NULL, "0015");

    CHECK(find_my_url_get_item(paired) == FindMyItemAirTag);
    CHECK(find_my_url_get_state(paired) == FindMyStatePaired);
    CHECK(!find_my_url_get_param(paired, "sr", &param));
    check_param(
        paired, "pi", "Public ID", "793f8d9fccaa91c3c177f32acf47160656873168d72f070cd925ce97");

    CHECK(find_my_url_get_param(paired, "fv", &param));
    CHECK(find_my_airtag_format_firmware(&param, text, sizeof(text)));
    CHECK_STR(text, "1.0.225");
    CHECK(find_my_url_get_param("https://x/?fv=00200490", "fv", &param));
    CHECK(find_my_airtag_format_firmware(&param, text, sizeof(text)));
    CHECK_STR(text, "2.0.73");
    const char* const bad_versions[] = {
        "?fv=03020101", "?fv=00000e10", "?fv=0010", "?fv=", "?fv=0010zz10", "?fv"};
    for(size_t i = 0; i < sizeof(bad_versions) / sizeof(bad_versions[0]); i++) {
        CHECK(find_my_url_get_param(bad_versions[i], "fv", &param));
        CHECK(!find_my_airtag_format_firmware(&param, text, sizeof(text)));
    }

    // All parameters are visited in order
    const char* const keys[] = {"pid", "b", "pt", "fv", "dg", "z", "bt", "sr", "bp"};
    const char* cursor = unpaired;
    for(size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        CHECK(find_my_url_next_param(&cursor, &param));
        CHECK(param.key_len == strlen(keys[i]) && !memcmp(param.key, keys[i], param.key_len));
    }
    CHECK(!find_my_url_next_param(&cursor, &param));
    CHECK(!find_my_url_next_param(&cursor, &param));

    const char* accessory = "https://found.apple.com/accessory?b=07&bt=12&e=aabbcc&op=tap#x=1";
    CHECK(find_my_url_get_item(accessory) == FindMyItemAccessory);
    CHECK(find_my_url_get_state(accessory) == FindMyStatePaired);
    check_param(accessory, "b", "Battery", "07");
    check_param(accessory, "bt", "BT", "12");
    check_param(accessory, "e", "Encrypted ID", "3 bytes");
    check_param(accessory, "op", "Context", "tap");
    CHECK(!find_my_url_get_param(accessory, "x", &param));

    CHECK(find_my_url_get_item("https://found.apple.com/airtags") == FindMyItemAccessory);
    CHECK(find_my_url_get_item("https://found.apple.com.example/airtag") == FindMyItemNone);
    CHECK(find_my_url_get_item("https://example.com/?u=found.apple.com") == FindMyItemNone);
    CHECK(find_my_url_get_state("https://found.apple.com/airtag") == FindMyStateUnknown);

    const char* const odd[] = {"", "?", "?&&", "?=", "?&=1&a", "?a=1&&b=2&"};
    const int odd_params[] = {0, 0, 0, 0, 1, 2};
    for(size_t i = 0; i < sizeof(odd) / sizeof(odd[0]); i++) {
        int count = 0;
        cursor = odd[i];
        while(find_my_url_next_param(&cursor, &param))
            count++;
        CHECK(count == odd_params[i]);
    }

    // A value longer than the buffer is cut
    char long_url[400] = "?sr=";
    memset(long_url + 4, 'A', 300);
    CHECK(find_my_url_get_param(long_url, "sr", &param));
    find_my_param_format_value(&param, text, sizeof(text));
    CHECK(strlen(text) == sizeof(text) - 1);
}

int main(void) {
    test_ndef();
    test_type_4();
    test_type_2();
    test_find_my_url();
    printf("%d checks passed\n", checks);
    return 0;
}
