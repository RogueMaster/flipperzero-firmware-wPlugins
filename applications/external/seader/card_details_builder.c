#include "card_details_builder.h"

#include <FrameProtocol.h>
#include <string.h>

bool seader_card_details_view(
    SeaderCardDetailsView* view,
    uint8_t sak,
    const uint8_t* uid,
    uint8_t uid_len,
    const uint8_t* ats,
    uint8_t ats_len) {
    if(!view || !uid || !uid_len) return false;
    memset(view, 0, sizeof(*view));
    view->protocol[0] = 0;
    view->protocol[1] = ats || uid_len != 8U ? FrameProtocol_nfc : FrameProtocol_iclass;
    view->details.protocol =
        (OCTET_STRING_t){.buf = view->protocol, .size = sizeof(view->protocol)};
    view->details.csn = (OCTET_STRING_t){.buf = (uint8_t*)uid, .size = uid_len};
    if(ats || uid_len != 8U) {
        view->sak_byte = sak;
        view->sak = (OCTET_STRING_t){.buf = &view->sak_byte, .size = 1U};
        view->details.sak = &view->sak;
    }
    if(ats) {
        view->ats = (OCTET_STRING_t){.buf = (uint8_t*)ats, .size = ats_len};
        view->details.atsOrAtqbOrAtr = &view->ats;
    }
    return true;
}
