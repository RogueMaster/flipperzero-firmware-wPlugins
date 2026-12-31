#pragma once

#include "../../../metroflip_i.h"
#include <nfc/protocols/mf_classic/mf_classic.h>

// Add the pages of a Podorozhnik (Saint Petersburg), which can also be a part of another card.
// Returns false if its balance could not be read
bool podorozhnik_add_pages(View* view, const MfClassicData* data);
