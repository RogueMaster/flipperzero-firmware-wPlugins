#pragma once

#include <flipper_application.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#include "../../../metroflip_plugins.h"
#include "card_fields.h"

/* What the plugins that only show a card have in common: with it, a plugin is the function that
 * adds the pages of its card, and the "card_plugin" below.
 *
 * The card is already in app->nfc_device when such a plugin starts. The scene that found out which
 * card it is has read it, from the antenna or from a saved file. */
typedef struct {
    const char* title;
    NfcProtocol protocol;
    // Add the pages of the card. Returns false if it turns out to be another card, or if there is
    // nothing to show because its data could not be read
    bool (*show)(View* view, const NfcDeviceData* data);
    // The same for a MIFARE Ultralight ticket, if there are any
    bool (*show_paper_ticket)(View* view, const MfUltralightData* data);
} CardPlugin;

// Defined by the plugin
extern const CardPlugin card_plugin;
