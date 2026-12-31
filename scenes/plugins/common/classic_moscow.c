#include "classic_card.h"
#include "troika_pages.h"

/* The social card of Moscow (Russia). Based on the parser of the official firmware (GPLv3).
 *
 * It also has the number of the holder's health insurance, which is nobody else's business and
 * not shown. */

static bool moscow_show(View* view, const MfClassicData* data) {
    const uint8_t* card = classic_get_block(data, 15, 0);
    if(!card ||
       (!classic_has_key(data, 15, 0x7DE02A7F6025) && !classic_has_key(data, 1, 0x2735FC181807))) {
        return false;
    }

    // The number: 19 digits
    char digits[24];
    size_t length = 0;
    bool is_empty = true;
    for(size_t i = 0; i < 19; i++) {
        uint8_t digit = bit_lib_get_bits(card, 8 + i * 4, 4);
        if(digit > 9) return false;
        if(digit) is_empty = false;
        if(i && i % 4 == 0) digits[length++] = ' ';
        digits[length++] = '0' + digit;
    }
    digits[length] = '\0';
    char check = digits[length - 1];
    digits[length - 1] = '\0';
    if(is_empty || check != '0' + card_luhn_digit(digits)) return false;
    digits[length - 1] = check;

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    card_add(view, page, "Number", "%s", digits);
    if(card[12] >= 0x01 && card[12] <= 0x12) {
        card_add(view, page, "Valid Until", "%02X/20%02X", card[12], card[11]);
    }

    // The same tickets as on a Troika, each has two blocks
    TroikaSection sections[2];
    size_t count = 0;
    if(classic_get_block(data, 1, 0) && classic_get_block(data, 1, 1)) {
        sections[count++] = (TroikaSection){"Metro", data->block[4].data};
    }
    if(classic_get_block(data, 4, 0) && classic_get_block(data, 4, 1)) {
        sections[count++] = (TroikaSection){"Ground", data->block[16].data};
    }
    troika_add_pages(view, sections, count, false);
    return true;
}

const ClassicCard moscow_card = {.title = "Moscow Social Card", .show = moscow_show};
