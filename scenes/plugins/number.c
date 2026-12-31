/* MIFARE DESFire cards that let everyone read their number, and nothing else.
 *
 * Based on Metrodroid (GPLv3+), Copyright 2015-2016 Michael Farrell, 2018-2022 Google. */
#include "common/card_plugin.h"
#include "common/card_file.h"
#include "common/pacific_time.h"

#define SECONDS_1970_TO_1997 852076800
#define HONOLULU_TO_UTC      (10 * 60 * 60)

typedef struct {
    uint32_t applications[4];
    const char* title;
    bool is_online; // the balance is not on the card
    // Returns false if the number could not be read
    bool (*add_number)(View* view, uint8_t page, const MfDesfireData* data);
} NumberCard;

// Four digits, a space, and so on
static void number_add(View* view, uint8_t page, const char* digits) {
    char text[METROFLIP_CARD_VIEW_VALUE_LEN];
    size_t length = 0;
    for(size_t i = 0; digits[i] && length < sizeof(text) - 2; i++) {
        if(i && i % 4 == 0) text[length++] = ' ';
        text[length++] = digits[i];
    }
    text[length] = '\0';
    card_add(view, page, "Number", "%s", text);
}

static bool istanbulkart_add(View* view, uint8_t page, const MfDesfireData* data) {
    CardFile file = card_file_get(data, 0x422201, 2);
    char digits[2 * 10 + 1];
    if(file.size < 8) return false;
    uid_to_string(file.data, 8, digits, sizeof(digits));
    number_add(view, page, digits);

    size_t uid_len;
    const uint8_t* uid = mf_desfire_get_uid(data, &uid_len);
    uid_to_string(uid, uid_len, digits, sizeof(digits));
    card_add(view, page, "2nd Number", "%s", digits);
    return true;
}

static bool at_hop_add(View* view, uint8_t page, const MfDesfireData* data) {
    CardFile file = card_file_get(data, 0xFFFFFF, 8);
    if(file.size < 12) return false;
    char digits[24];
    snprintf(digits, sizeof(digits), "78246702%011lu", card_file_get_bits(file, 61, 32));
    number_add(view, page, digits);
    return true;
}

static bool presto_add(View* view, uint8_t page, const MfDesfireData* data) {
    CardFile file = card_file_get(data, 0xFF30FF, 8);
    if(file.size < 14) return false;
    uint32_t number = card_file_get_bits(file, 85, 24);
    char digits[24];
    snprintf(
        digits, sizeof(digits), "312401 %04lu %04lu 00", number / 10000, number % 10000);
    card_add(view, page, "Number", "%s%u", digits, card_luhn_digit(digits));
    return true;
}

static bool hop_add(View* view, uint8_t page, const MfDesfireData* data) {
    CardFile file = card_file_get(data, 0xE010F2, 0);
    if(file.size < 16) return false;
    card_add(view, page, "Number", "01-001-%08lu-RA", card_file_get_bits(file, 12 * 8, 32));

    uint32_t issued = card_file_get_bits(card_file_get(data, 0xE010F2, 1), 8 * 8, 32);
    if(issued) {
        DateTime date;
        pacific_time(issued, &date);
        card_add_date(view, page, "Issued", &date, true);
    }
    return true;
}

static bool holo_add(View* view, uint8_t page, const MfDesfireData* data) {
    CardFile file = card_file_get(data, 0x6013F2, 0);
    if(file.size < 16) return false;
    // The first digits of the number are not on the card
    card_add(view, page, "Number", "31059300 1 ***** *%02X%02X", file.data[14], file.data[15]);

    CardFile use = card_file_get(data, 0x6013F2, 1);
    uint32_t last_use = card_file_get_bits(use, 8 * 8, 32);
    if(last_use) {
        DateTime date;
        datetime_timestamp_to_datetime(last_use - HONOLULU_TO_UTC, &date);
        card_add_date(view, page, "Last Use", &date, true);
    } else if(use.size >= 12) {
        card_add(view, page, "Last Use", "Never");
    }

    card_add(
        view,
        page,
        "Manufacturer ID",
        "1-001-%02X%02X%02X%lu-XA",
        file.data[8],
        file.data[9],
        file.data[10],
        card_file_get_bits(file, 11 * 8, 24));
    return true;
}

static void nortic_add_company(View* view, uint8_t page, const char* label, uint32_t company) {
    static const struct {
        uint8_t id;
        const char* name;
    } companies[] = {
        {1, "Ruter"},
        {120, "Lanstrafiken Norrbotten"},
        {121, "LLT Lulea"},
        {160, "AtB"},
        {190, "Troms fylkestrafikk"},
    };
    for(size_t i = 0; i < COUNT_OF(companies); i++) {
        if(companies[i].id == company) {
            card_add(view, page, label, "%s", companies[i].name);
            return;
        }
    }
    card_add(view, page, label, "%lu", company);
}

static bool nortic_add(View* view, uint8_t page, const MfDesfireData* data) {
    CardFile file = card_file_get(data, 0x008057, 12);
    if(file.size < 15) return false;
    uint32_t number = card_file_get_bits(file, 32, 32);
    uint32_t owner = card_file_get_bits(file, 78, 20);

    char digits[24];
    int length = 0;
    if(owner == 1) {
        length = snprintf(digits, sizeof(digits), "02003%010lu", number);
    } else if(owner == 160 || owner == 190) {
        length = snprintf(digits, sizeof(digits), "%02lu%03lu%010lu", owner / 10, owner, number);
    }
    if(length) {
        // The prefix of Ruter does not count
        uint8_t check = card_luhn_digit(owner == 1 ? digits + 5 : digits);
        snprintf(digits + length, sizeof(digits) - length, "%u", check);
        number_add(view, page, digits);
    } else {
        card_add(view, page, "Number", "%lu", number);
    }

    nortic_add_company(view, page, "Company", owner);
    nortic_add_company(view, page, "Sold By", card_file_get_bits(file, 98, 20));
    uint32_t days = card_file_get_bits(file, 64, 14);
    if(days) {
        DateTime date;
        datetime_timestamp_to_datetime(SECONDS_1970_TO_1997 + days * 24 * 60 * 60, &date);
        card_add_date(view, page, "Valid Until", &date, false);
    }
    return true;
}

/* The cards of Vancouver, Atlanta, Miami and Philadelphia. The number is made of the one of the
 * chip. Some others have the same application, but not with this file in it and nothing else */
static bool nextfare_add(View* view, uint8_t page, const MfDesfireData* data) {
    card_add(view, page, "", "Compass, Breeze, EASY");
    card_add(view, page, "", "or FREEDOM card");

    const MfDesfireApplicationId id = {.data = {0x01, 0x00, 0x00}};
    const MfDesfireApplication* app = mf_desfire_get_application(data, &id);
    if(simple_array_get_count(data->application_ids) != 1 || app == NULL ||
       simple_array_get_count(app->file_ids) != 1) {
        return false;
    }
    const MfDesfireFileId file = 0;
    const MfDesfireFileSettings* settings = mf_desfire_get_file_settings(app, &file);
    if(settings == NULL || settings->type != MfDesfireFileTypeStandard ||
       settings->data.size != 384) {
        return false;
    }

    size_t uid_len;
    const uint8_t* uid = mf_desfire_get_uid(data, &uid_len);
    if(uid_len != 7) return false;
    uint64_t number = 0;
    for(size_t i = 1; i < uid_len; i++) {
        number = number << 8 | uid[i];
    }
    char digits[24];
    int length = snprintf(
        digits,
        sizeof(digits),
        "0164%06lu%09lu",
        (uint32_t)(number / 1000000000),
        (uint32_t)(number % 1000000000));
    snprintf(digits + length, sizeof(digits) - length, "%u", card_luhn_digit(digits));
    number_add(view, page, digits);
    return true;
}

static const NumberCard number_cards[] = {
    {{0x422201, 0x422204, 0x422205, 0x422206}, "Istanbulkart", false, istanbulkart_add},
    {{0x004055}, "AT HOP", false, at_hop_add},
    {{0x002000, 0xFF30FF}, "PRESTO", false, presto_add},
    {{0xE010F2}, "Hop Fastpass", true, hop_add},
    {{0x6013F2}, "HOLO", true, holo_add},
    {{0x008057, 0x018057}, "Nortic", false, nortic_add},
    {{0x010000}, "Nextfare", false, nextfare_add},
};

static bool number_has_application(const MfDesfireData* data, const uint32_t* applications) {
    for(size_t i = 0; i < COUNT_OF(number_cards[0].applications) && applications[i]; i++) {
        uint32_t aid = applications[i];
        const MfDesfireApplicationId id = {.data = {aid >> 16, aid >> 8, aid}};
        if(mf_desfire_get_application(data, &id)) return true;
    }
    return false;
}

static bool number_show(View* view, const NfcDeviceData* data) {
    const NumberCard* card = NULL;
    for(size_t i = 0; i < COUNT_OF(number_cards) && card == NULL; i++) {
        if(number_has_application(data, number_cards[i].applications)) card = &number_cards[i];
    }
    if(card == NULL) return false;

    metroflip_card_view_set_title(view, card->title);
    uint8_t p = metroflip_card_view_add_page(view, "Overview");
    if(!card->add_number(view, p, data)) card_add(view, p, "Number", "Locked");
    card_add(view, p, "Balance", card->is_online ? "Not on the card" : "Locked");
    return true;
}

const CardPlugin card_plugin = {
    .title = "Card Number",
    .protocol = NfcProtocolMfDesfire,
    .show = number_show,
};
