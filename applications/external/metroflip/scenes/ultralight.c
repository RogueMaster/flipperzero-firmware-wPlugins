#include "ultralight.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight_poller_sync.h>

bool read_ultralight(Nfc* nfc, MfUltralightData* data) {
    MfUltralightData* before = mf_ultralight_alloc();
    bool success = false;
    for(uint8_t i = 0; i < 5 && !success; i++) {
        if(mf_ultralight_poller_sync_read_card(nfc, data, NULL) != MfUltralightErrorNone) break;
        if(!data->pages_read) break;

        if(data->type == MfUltralightTypeOrigin || data->type == MfUltralightTypeNTAG203) {
            // These have no version. So it may be another one that missed the question for it
            success = mf_ultralight_is_equal(data, before);
        } else {
            // The last two pages are the password, which can not be read. There may be other pages
            // that are locked, but the same number of them each time. If not, the ticket was moved
            success = data->pages_read + 2 >= data->pages_total ||
                      (data->type == before->type && data->pages_read == before->pages_read);
        }
        mf_ultralight_copy(before, data);
    }
    mf_ultralight_free(before);
    return success;
}

const char* ultralight_type(const MfUltralightData* data) {
    // The first page that is up to the issuer of the ticket
    const uint8_t* header = data->page[4].data;

    // Nextfare: Compass in Vancouver, Ventra in Chicago
    if(header[0] == 0x0A && (header[1] == 0x04 || header[1] == 0x08) && header[2] == 0x00) {
        return "nextfare_ticket";
    }

    // Clipper of San Francisco: adult, senior, disabled or youth
    if(header[0] == 0x13 && (header[1] & 0x3F) == 0x04) return "clipper";

    // Moscow, with the same data as in a sector of the Troika card
    uint16_t department = bit_lib_get_bits_16(header, 0, 10);
    if(department == 0x106 || department == 0x108 || department == 0x117) return "troika";

    // Helsinki and Tampere, the version of the data and the first digits of the number
    if((header[0] >> 4 == 1 || header[0] >> 4 == 2) && header[1] == 0x92 && header[2] == 0x46 &&
       header[3] == 0x21) {
        return "hsl";
    }

    // Venice writes one of these to the page that can only be written once
    static const uint16_t venezia_marks[] = {0x30DE, 0x3186, 0x4CA8, 0x6221};
    uint16_t mark = bit_lib_bytes_to_num_be(data->page[3].data, 2);
    for(size_t i = 0; i < COUNT_OF(venezia_marks); i++) {
        if(mark == venezia_marks[i]) return "italy_ticket";
    }

    // Pisa, the number of its network: Italy, 100
    if(header[0] == 0x38 && header[1] == 0x01 && header[2] == 0x00) return "italy_ticket";

    // Atlanta. Nobody knows what the rest of the data means
    if(memcmp(&header[1], "ATL", 3) == 0) return "ATL breeze ticket";

    return "trt"; // it has no header, the plugin has a look at the rest of the data
}
