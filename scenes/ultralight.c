#include "ultralight.h"

#include <bit_lib.h>

const char* ultralight_type(const MfUltralightData* data) {
    // The first page that is up to the issuer of the ticket
    const uint8_t* header = data->page[4].data;

    // Nextfare: Compass in Vancouver, Ventra in Chicago
    if(header[0] == 0x0A && (header[1] == 0x04 || header[1] == 0x08) && header[2] == 0x00) {
        return "nextfare_ticket";
    }

    // Moscow, with the same data as in a sector of the Troika card
    uint16_t department = bit_lib_get_bits_16(header, 0, 10);
    if(department == 0x106 || department == 0x108 || department == 0x117) return "troika";

    return "trt"; // it has no header, the plugin has a look at the rest of the data
}
