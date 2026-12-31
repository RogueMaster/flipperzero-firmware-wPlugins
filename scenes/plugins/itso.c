/* itso.c - Parser for ITSO cards (United Kingdom). */
#include "common/card_plugin.h"

#include <nfc/protocols/mf_desfire/mf_desfire.h>
#include <lib/toolbox/strint.h>

static const MfDesfireApplicationId itso_app_id = {.data = {0x16, 0x02, 0xa0}};
static const MfDesfireFileId itso_file_id = 0x0f;

int64_t swap_int64(int64_t val) {
    val = ((val << 8) & 0xFF00FF00FF00FF00ULL) | ((val >> 8) & 0x00FF00FF00FF00FFULL);
    val = ((val << 16) & 0xFFFF0000FFFF0000ULL) | ((val >> 16) & 0x0000FFFF0000FFFFULL);
    return (val << 32) | ((val >> 32) & 0xFFFFFFFFULL);
}

uint64_t swap_uint64(uint64_t val) {
    val = ((val << 8) & 0xFF00FF00FF00FF00ULL) | ((val >> 8) & 0x00FF00FF00FF00FFULL);
    val = ((val << 16) & 0xFFFF0000FFFF0000ULL) | ((val >> 16) & 0x0000FFFF0000FFFFULL);
    return (val << 32) | (val >> 32);
}

/* Parse DESFire data and populate card view */
static bool itso_show(View* view, const NfcDeviceData* device_data) {
    const MfDesfireData* data = device_data;
    const MfDesfireApplication* mf_app = mf_desfire_get_application(data, &itso_app_id);
    if(mf_app == NULL) return false;

    typedef struct {
        uint64_t part1;
        uint64_t part2;
        uint64_t part3;
        uint64_t part4;
    } ItsoFile;

    const MfDesfireFileSettings* file_settings =
        mf_desfire_get_file_settings(mf_app, &itso_file_id);

    if(file_settings == NULL || file_settings->type != MfDesfireFileTypeStandard ||
       file_settings->data.size < sizeof(ItsoFile))
        return false;

    const MfDesfireFileData* file_data = mf_desfire_get_file_data(mf_app, &itso_file_id);
    // The data is missing when the card does not let anyone read the file
    if(file_data == NULL || simple_array_get_count(file_data->data) < sizeof(ItsoFile))
        return false;

    const ItsoFile* itso_file = simple_array_cget_data(file_data->data);

    uint64_t x1 = swap_uint64(itso_file->part1);
    uint64_t x2 = swap_uint64(itso_file->part2);

    char cardBuff[32];
    char dateBuff[18];

    snprintf(cardBuff, sizeof(cardBuff), "%llx%llx", x1, x2);
    snprintf(dateBuff, sizeof(dateBuff), "%llx", x2);

    char* cardp = cardBuff + 4;
    cardp[18] = '\0';

    // All itso card numbers are prefixed with "633597"
    if(strncmp(cardp, "633597", 6) != 0) return false;

    char* datep = dateBuff + 12;
    dateBuff[17] = '\0';

    // DateStamp is defined in BS EN 1545 - Days passed since 01/01/1997
    uint32_t dateStamp;
    if(strint_to_uint32(datep, NULL, &dateStamp, 16) != StrintParseNoError) {
        return false;
    }
    uint32_t unixTimestamp = dateStamp * 24 * 60 * 60 + 852076800U;

    // Format the card number: 6 4 4 4
    char card_top[METROFLIP_CARD_VIEW_VALUE_LEN];
    char card_bottom[METROFLIP_CARD_VIEW_VALUE_LEN];

    snprintf(
        card_top,
        sizeof(card_top),
        "%c%c%c%c%c%c %c%c%c%c",
        cardp[0],
        cardp[1],
        cardp[2],
        cardp[3],
        cardp[4],
        cardp[5],
        cardp[6],
        cardp[7],
        cardp[8],
        cardp[9]);

    snprintf(
        card_bottom,
        sizeof(card_bottom),
        "%c%c%c%c %c%c%c%c",
        cardp[10],
        cardp[11],
        cardp[12],
        cardp[13],
        cardp[14],
        cardp[15],
        cardp[16],
        cardp[17]);

    // Format expiry date
    DateTime timestamp = {0};
    datetime_timestamp_to_datetime(unixTimestamp, &timestamp);

    FuriString* timestamp_str = furi_string_alloc();
    locale_format_date(timestamp_str, &timestamp, locale_get_date_format(), "-");

    char expiry_val[METROFLIP_CARD_VIEW_VALUE_LEN];
    snprintf(expiry_val, sizeof(expiry_val), "%s", furi_string_get_cstr(timestamp_str));
    furi_string_free(timestamp_str);

    /* Page: Card Info */
    uint8_t p = metroflip_card_view_add_page(view, "Card Info");

    metroflip_card_view_add_field(view, p, "Card No.", card_top, false);
    metroflip_card_view_add_field(view, p, "", card_bottom, false);
    metroflip_card_view_add_field(view, p, "Expiry", expiry_val, true);

    return true;
}

const CardPlugin card_plugin = {
    .title = "ITSO",
    .protocol = NfcProtocolMfDesfire,
    .show = itso_show,
};
