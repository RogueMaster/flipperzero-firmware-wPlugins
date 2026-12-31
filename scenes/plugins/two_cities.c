#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

// Of the sector with the balance of the Podorozhnik
#define PODOROZHNIK_KEY 0xE56AC127DD45

static bool two_cities_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    // Verify key
    MfClassicSectorTrailer* sec_tr = mf_classic_get_sector_trailer_by_sector(data, 4);
    uint64_t key = bit_lib_bytes_to_num_be(sec_tr->key_a.data, 6);
    if(key != PODOROZHNIK_KEY) return false;

    // =====
    // PLANTAIN
    // =====

    // Point to block 0 of sector 4, value 0
    const uint8_t* temp_ptr = data->block[16].data;
    // Read first 4 bytes of block 0 of sector 4 from last to first and convert them to uint32_t
    // 38 18 00 00 becomes 00 00 18 38, and equals to 6200 decimal
    uint32_t balance =
        ((temp_ptr[3] << 24) | (temp_ptr[2] << 16) | (temp_ptr[1] << 8) | temp_ptr[0]) / 100;
    // Read card number
    // Point to block 0 of sector 0, value 0
    temp_ptr = data->block[0].data;
    // Read first 7 bytes of block 0 of sector 0 from last to first and convert them to uint64_t
    // 04 31 16 8A 23 5C 80 becomes 80 5C 23 8A 16 31 04, and equals to 36130104729284868 decimal
    uint8_t card_number_arr[7];
    for(size_t i = 0; i < 7; i++) {
        card_number_arr[i] = temp_ptr[6 - i];
    }
    // Copy card number to uint64_t
    uint64_t card_number = 0;
    for(size_t i = 0; i < 7; i++) {
        card_number = (card_number << 8) | card_number_arr[i];
    }

    // =====
    // --PLANTAIN--
    // =====
    // TROIKA
    // =====

    const uint8_t* troika_temp_ptr = &data->block[33].data[5];
    uint16_t troika_balance = ((troika_temp_ptr[0] << 8) | troika_temp_ptr[1]) / 25;
    troika_temp_ptr = &data->block[32].data[2];
    uint32_t troika_number = 0;
    for(size_t i = 0; i < 4; i++) {
        troika_number <<= 8;
        troika_number |= troika_temp_ptr[i];
    }
    troika_number >>= 4;

    char val[METROFLIP_CARD_VIEW_VALUE_LEN];

    /* Page: Plantain */
    uint8_t p = metroflip_card_view_add_page(view, "Plantain");

    snprintf(val, sizeof(val), "%lluX", card_number);
    metroflip_card_view_add_field(view, p, "Number", val, false);

    snprintf(val, sizeof(val), "%lu rub", balance);
    metroflip_card_view_add_field(view, p, "Balance", val, true);

    /* Page: Troika */
    p = metroflip_card_view_add_page(view, "Troika");

    snprintf(val, sizeof(val), "%lu", troika_number);
    metroflip_card_view_add_field(view, p, "Number", val, false);

    snprintf(val, sizeof(val), "%u rub", troika_balance);
    metroflip_card_view_add_field(view, p, "Balance", val, true);

    return true;
}

const CardPlugin card_plugin = {
    .title = "Troika+Plantain",
    .protocol = NfcProtocolMfClassic,
    .show = two_cities_show,
};
