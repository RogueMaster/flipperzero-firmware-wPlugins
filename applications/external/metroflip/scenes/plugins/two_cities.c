#include "common/card_plugin.h"
#include "common/podorozhnik_pages.h"
#include "common/troika_pages.h"

// A Podorozhnik (Saint Petersburg) and a Troika (Moscow) in one card
static bool two_cities_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    const TroikaSection troika = {"Troika", troika_get_section(data, 32)};

    bool has_podorozhnik = podorozhnik_add_pages(view, data);
    return troika_add_pages(view, &troika, 1, false) || has_podorozhnik;
}

const CardPlugin card_plugin = {
    .title = "Two Cities",
    .protocol = NfcProtocolMfClassic,
    .show = two_cities_show,
};
