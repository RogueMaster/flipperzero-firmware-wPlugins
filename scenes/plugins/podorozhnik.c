#include "common/card_plugin.h"
#include "common/podorozhnik_pages.h"

static bool podorozhnik_show(View* view, const NfcDeviceData* data) {
    return podorozhnik_add_pages(view, data);
}

const CardPlugin card_plugin = {
    .title = "Podorozhnik",
    .protocol = NfcProtocolMfClassic,
    .show = podorozhnik_show,
};
