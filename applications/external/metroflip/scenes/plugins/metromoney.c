#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

// Of the sector with the balance
#define METROMONEY_KEY 0x9C616585E26D

static bool metromoney_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    const MfClassicSectorTrailer* trailer = mf_classic_get_sector_trailer_by_sector(data, 1);
    if(bit_lib_bytes_to_num_be(trailer->key_a.data, 6) != METROMONEY_KEY) return false;
    if(!mf_classic_is_block_read(data, 5)) return false;

    uint8_t page = metroflip_card_view_add_page(view, "Card Info");
    size_t size;
    const uint8_t* uid = mf_classic_get_uid(data, &size);
    uint32_t number = bit_lib_bytes_to_num_le(uid, 4);
    card_add(view, page, "Card Number", "%010lu", number);

    // The parser of the Flipper firmware takes one lari off, Metrodroid shows all of it
    int32_t balance = bit_lib_bytes_to_num_le(data->block[5].data, 4) - 100;
    card_add_money(view, page, "Balance", " GEL", balance);
    return true;
}

const CardPlugin card_plugin = {
    .title = "Metromoney",
    .protocol = NfcProtocolMfClassic,
    .show = metromoney_show,
};
