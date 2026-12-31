#include "common/card_plugin.h"

#include <nfc/protocols/mf_desfire/mf_desfire.h>

static const MfDesfireApplicationId myki_app_id = {.data = {0x00, 0x11, 0xf2}};
static const MfDesfireFileId myki_file_id = 0x0f;

static uint8_t myki_calculate_luhn(uint64_t number) {
    // https://en.wikipedia.org/wiki/Luhn_algorithm
    // Drop existing check digit to form payload
    uint64_t payload = number / 10;
    int sum = 0;
    int position = 0;

    while(payload > 0) {
        int digit = payload % 10;
        if(position % 2 == 0) {
            digit *= 2;
        }
        if(digit > 9) {
            digit = (digit / 10) + (digit % 10);
        }
        sum += digit;
        payload /= 10;
        position++;
    }

    return (10 - (sum % 10)) % 10;
}

/* Parse DESFire data and populate card view */
static bool myki_show(View* view, const NfcDeviceData* device_data) {
    const MfDesfireData* data = device_data;
    const MfDesfireApplication* mf_app = mf_desfire_get_application(data, &myki_app_id);
    if(mf_app == NULL) return false;

    typedef struct {
        uint32_t top;
        uint32_t bottom;
    } mykiFile;

    const MfDesfireFileSettings* file_settings =
        mf_desfire_get_file_settings(mf_app, &myki_file_id);

    if(file_settings == NULL || file_settings->type != MfDesfireFileTypeStandard ||
       file_settings->data.size < sizeof(mykiFile))
        return false;

    const MfDesfireFileData* file_data = mf_desfire_get_file_data(mf_app, &myki_file_id);
    // The data is missing when the card does not let anyone read the file
    if(file_data == NULL || simple_array_get_count(file_data->data) < sizeof(mykiFile))
        return false;

    const mykiFile* myki_file = simple_array_cget_data(file_data->data);

    // All myki card numbers are prefixed with "308425"
    if(myki_file->top != 308425UL) return false;
    // Card numbers are always 15 digits in length
    if(myki_file->bottom < 10000000UL || myki_file->bottom >= 100000000UL) return false;

    uint64_t card_number = myki_file->top * 1000000000ULL + myki_file->bottom * 10UL;
    // Stored card number doesn't include check digit
    card_number += myki_calculate_luhn(card_number);

    // Format the card number string
    char card_string[20];
    snprintf(card_string, sizeof(card_string), "%llu", card_number);

    // Stylise card number according to the physical card: 1 5 4 4 1
    char card_display[METROFLIP_CARD_VIEW_VALUE_LEN];
    snprintf(
        card_display,
        sizeof(card_display),
        "%c %c%c%c%c%c %c%c%c%c %c%c%c%c %c",
        card_string[0],
        card_string[1],
        card_string[2],
        card_string[3],
        card_string[4],
        card_string[5],
        card_string[6],
        card_string[7],
        card_string[8],
        card_string[9],
        card_string[10],
        card_string[11],
        card_string[12],
        card_string[13],
        card_string[14]);

    /* Page: Card Info */
    uint8_t p = metroflip_card_view_add_page(view, "Card Info");

    metroflip_card_view_add_field(view, p, "Card No.", card_display, false);

    return true;
}

const CardPlugin card_plugin = {
    .title = "myki",
    .protocol = NfcProtocolMfDesfire,
    .show = myki_show,
};
