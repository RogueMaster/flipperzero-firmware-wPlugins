/* The MIFARE Classic cards that have no plugin of their own. Each one is a file classic_*.c in the
 * folder "common", see classic_card.h. */
#include "common/card_plugin.h"
#include "common/classic_card.h"

static const ClassicCard* const classic_cards[] = {
    &kazan_card,
    &moscow_card,
    &suburban_card,
    &umarsh_card,
    &korona_card,
    &touch_n_go_card,
    &ricaricami_card,
    &metro_q_card,
    &warsaw_card,
    &oyster_card,
    &bilhete_card,
    &cadiz_card,
};

static bool classic_show(View* view, const NfcDeviceData* data) {
    for(size_t i = 0; i < COUNT_OF(classic_cards); i++) {
        metroflip_card_view_set_title(view, classic_cards[i]->title);
        if(classic_cards[i]->show(view, data)) return true;
    }
    return false;
}

const CardPlugin card_plugin = {
    .title = "MIFARE Classic",
    .protocol = NfcProtocolMfClassic,
    .show = classic_show,
};
