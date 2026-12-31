#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

// Of the sector with the balance
#define METROMONEY_KEY 0x9C616585E26D

/* Parse Metromoney data and populate card view. Returns true on success. */
static bool metromoney_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    // Verify key
    const uint8_t ticket_sector_number = 1;
    const uint8_t ticket_block_number = 1;

    const MfClassicSectorTrailer* sec_tr =
        mf_classic_get_sector_trailer_by_sector(data, ticket_sector_number);

    const uint64_t key =
        bit_lib_bytes_to_num_be(sec_tr->key_a.data, COUNT_OF(sec_tr->key_a.data));
    if(key != METROMONEY_KEY) return false;

    // Parse data
    const uint8_t start_block_num =
        mf_classic_get_first_block_num_of_sector(ticket_sector_number);

    const uint8_t* block_start_ptr =
        &data->block[start_block_num + ticket_block_number].data[0];

    uint32_t balance = bit_lib_bytes_to_num_le(block_start_ptr, 4) - 100;

    uint32_t balance_lari = balance / 100;
    uint8_t balance_tetri = balance % 100;

    size_t uid_len = 0;
    const uint8_t* uid = mf_classic_get_uid(data, &uid_len);
    uint32_t card_number = bit_lib_bytes_to_num_le(uid, 4);

    /* Page: Card Info */
    uint8_t p = metroflip_card_view_add_page(view, "Card Info");
    char val[METROFLIP_CARD_VIEW_VALUE_LEN];

    snprintf(val, sizeof(val), "%lu", card_number);
    metroflip_card_view_add_field(view, p, "Card Number", val, false);

    snprintf(val, sizeof(val), "%lu.%02u GEL", balance_lari, balance_tetri);
    metroflip_card_view_add_field(view, p, "Balance", val, true);

    return true;
}

const CardPlugin card_plugin = {
    .title = "Metromoney",
    .protocol = NfcProtocolMfClassic,
    .show = metromoney_show,
};
