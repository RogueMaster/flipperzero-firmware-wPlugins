#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_desfire/mf_desfire.h>

#define NOL_FILE_SIZE 64

static const MfDesfireApplicationId nol_app_id = {.data = {0xff, 0xff, 0xff}};
static const MfDesfireFileId nol_file_id = 0x08;

static bool nol_show(View* view, const NfcDeviceData* device_data) {
    const MfDesfireData* data = device_data;
    const MfDesfireApplication* mf_app = mf_desfire_get_application(data, &nol_app_id);
    if(mf_app == NULL) return false;

    const MfDesfireFileSettings* file_settings =
        mf_desfire_get_file_settings(mf_app, &nol_file_id);

    if(file_settings == NULL || file_settings->type != MfDesfireFileTypeStandard ||
       file_settings->data.size < NOL_FILE_SIZE)
        return false;

    const MfDesfireFileData* file_data = mf_desfire_get_file_data(mf_app, &nol_file_id);
    // The data is missing when the card does not let anyone read the file
    if(file_data == NULL || simple_array_get_count(file_data->data) < NOL_FILE_SIZE) return false;

    const uint8_t* nol_file = simple_array_cget_data(file_data->data);
    uint32_t nol_serial_number = bit_lib_get_bits_32(nol_file, 61, 32);

    uint32_t first_group = (nol_serial_number / 10000000U) % 1000U;
    uint32_t middle_group = (nol_serial_number / 10000U) % 1000U;
    uint32_t last_group = nol_serial_number % 10000U;

    uint8_t p = metroflip_card_view_add_page(view, "Card Info");
    char val[METROFLIP_CARD_VIEW_VALUE_LEN];

    snprintf(val, sizeof(val), "%03lu %03lu %04lu", first_group, middle_group, last_group);
    metroflip_card_view_add_field(view, p, "Serial No.", val, true);
    return true;
}

const CardPlugin card_plugin = {
    .title = "nol",
    .protocol = NfcProtocolMfDesfire,
    .show = nol_show,
};
