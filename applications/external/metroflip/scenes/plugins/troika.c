#include "common/card_plugin.h"
#include "common/troika_pages.h"

#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

static bool troika_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    const TroikaSection sections[] = {
        {"Metro", troika_get_section(data, 32)},
        {"Ediny", troika_get_section(data, 28)},
        {"TAT", troika_get_section(data, 16)},
    };
    return troika_add_pages(view, sections, COUNT_OF(sections), true);
}

// The data of a paper ticket starts with the first page after the ones for the lock bits
static bool troika_show_ticket(View* view, const MfUltralightData* data) {
    const TroikaSection ticket = {"Ticket", data->page[4].data};
    return troika_add_pages(view, &ticket, 1, true);
}

const CardPlugin card_plugin = {
    .title = "Troika",
    .protocol = NfcProtocolMfClassic,
    .show = troika_show,
    .show_paper_ticket = troika_show_ticket,
};
