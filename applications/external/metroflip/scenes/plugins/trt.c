// Flipper Zero parser for for Tianjin Railway Transit (TRT)
// https://en.wikipedia.org/wiki/Tianjin_Metro
// Reverse engineering and parser development by @Torron (Github: @zinongli) and added to Metroflip by @Lupin (Github: @luu176)

#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#define LATEST_SALE_MARKER        0x02
#define FULL_SALE_TIME_STAMP_PAGE 0x09
#define BALANCE_PAGE              0x08
#define SALE_RECORD_TIME_STAMP_A  0x0C
#define SALE_RECORD_TIME_STAMP_B  0x0E
#define SALE_YEAR_OFFSET          2000

static bool trt_show(View* view, const NfcDeviceData* device_data) {
    const MfUltralightData* data = device_data;
    furi_assert(data);

    uint8_t latest_sale_page = 0;

    // Look for sale record signature
    if(data->page[SALE_RECORD_TIME_STAMP_A].data[0] == LATEST_SALE_MARKER) {
        latest_sale_page = SALE_RECORD_TIME_STAMP_A;
    } else if(data->page[SALE_RECORD_TIME_STAMP_B].data[0] == LATEST_SALE_MARKER) {
        latest_sale_page = SALE_RECORD_TIME_STAMP_B;
    } else {
        return false;
    }

    // Check if the sale record was backed up
    const uint8_t* partial_record_pointer = &data->page[latest_sale_page - 1].data[0];
    const uint8_t* full_record_pointer = &data->page[FULL_SALE_TIME_STAMP_PAGE].data[0];
    uint32_t latest_sale_record = bit_lib_get_bits_32(partial_record_pointer, 3, 20);
    uint32_t latest_sale_full_record = bit_lib_get_bits_32(full_record_pointer, 0, 27);
    if(latest_sale_record != (latest_sale_full_record & 0xFFFFF))
        return false; // check if the copy matches
    if((latest_sale_record == 0) || (latest_sale_full_record == 0))
        return false; // prevent false positive

    // Parse date
    // yyy yyyymmmm dddddhhh hhnnnnnn
    uint16_t sale_year = ((latest_sale_full_record & 0x7F00000) >> 20) + SALE_YEAR_OFFSET;
    uint8_t sale_month = (latest_sale_full_record & 0xF0000) >> 16;
    uint8_t sale_day = (latest_sale_full_record & 0xF800) >> 11;
    uint8_t sale_hour = (latest_sale_full_record & 0x7C0) >> 6;
    uint8_t sale_minute = latest_sale_full_record & 0x3F;

    // Parse balance
    uint16_t balance = bit_lib_get_bits_16(&data->page[BALANCE_PAGE].data[2], 0, 16);
    uint16_t balance_yuan = balance / 100;
    uint8_t balance_cent = balance % 100;

    // Build card view
    char val[METROFLIP_CARD_VIEW_VALUE_LEN];

    uint8_t p = metroflip_card_view_add_page(view, "Ticket Info");

    metroflip_card_view_add_field(view, p, "Type", "Single-Use Ticket", false);

    snprintf(val, sizeof(val), "%u.%02u RMB", balance_yuan, balance_cent);
    metroflip_card_view_add_field(view, p, "Balance", val, true);

    snprintf(
        val,
        sizeof(val),
        "%04u-%02d-%02d %02d:%02d",
        sale_year,
        sale_month,
        sale_day,
        sale_hour,
        sale_minute);
    metroflip_card_view_add_field(view, p, "Sale Date", val, false);

    return true;
}

const CardPlugin card_plugin = {
    .title = "TRT Tianjin",
    .protocol = NfcProtocolMfUltralight,
    .show = trt_show,
};
