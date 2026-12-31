/*
 * The cards with a processor that say nothing about their kind when they are detected. They are
 * asked for all the applications in the list at the end.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#include "common/chip_cepas.h"
#include "common/chip_china.h"
#include "common/chip_tmoney.h"

#include <bit_lib.h>

/* ── Transcard (Astana, Kazakhstan) ──
 * From the card in issue #107. It has the name of an application that many cards have, but this one
 * has its number there three times: in digits in its description and in file 21, in binary in file 5 */

enum {
    TranscardFileNumber,
    TranscardFileInfo,
    TranscardPurse,
};

static const ChipCommand transcard_commands[] = {
    [TranscardFileNumber] = {{0x00, 0xB0, 0x80 | 5, 0x00, 0x00}, 0},
    [TranscardFileInfo] = {{0x00, 0xB0, 0x80 | 21, 0x00, 0x00}, 0},
    // The usual command for the balance on this kind of chip. Nobody has tried it yet
    [TranscardPurse] = {{0x80, 0x5C, 0x00, 0x02, 0x04}, 0},
};

static bool transcard_show(View* view, const char* answers, const ChipApplication* application) {
    uint8_t data[CHIP_ANSWER_SIZE];
    int size = chip_get_description(answers, application, data);
    const uint8_t* digits = chip_find_element(data, size, 0x9F0C, 5);
    if(!digits) return false;
    bool is_decimal;
    uint64_t number = bit_lib_bytes_to_num_bcd(digits, 5, &is_decimal);
    if(!is_decimal || number == 0) return false;

    if(chip_get_answer(answers, &transcard_commands[TranscardFileNumber], 0, data) != 10) {
        return false;
    }
    if(bit_lib_bytes_to_num_be(&data[2], 8) != number) return false;

    uint8_t page = chip_add_card_page(view, application->title);
    card_add(view, page, "Card Number", "%llu", number);
    card_add(view, page, "City", "Astana");
    if(chip_get_answer(answers, &transcard_commands[TranscardPurse], 0, data) >= 4) {
        card_add(
            view, page, "Purse (untested)", "%lu", (uint32_t)bit_lib_bytes_to_num_be(data, 4));
    }
    return true;
}

static const ChipApplication transcard_application = {
    .title = "Transcard",
    CHIP_NAME("1PAY.SYS.DDF01"),
    CHIP_COMMANDS(transcard_commands),
    .show = transcard_show,
};

// The list of all the applications on many cards. It is a help for a parser when a card is unknown
static const ChipApplication list_application = {CHIP_NAME("2PAY.SYS.DDF01"), .has_more = true};

const ChipApplication* const chip_applications[] = {
    &cepas_application, // before the others, it can be closed when another one is chosen
    &tmoney_application,
    &cashbee_application,
    &namane_application,
    &moiba_application,
    &kcash_application,
    &korea_application,
    // The local Chinese cards before T-Union, some of their purses close when that is chosen
    &lingnan_application,
    &shenzhen_application,
    &wuhan_application,
    &tianfu_application,
    &suzhou_application,
    &macau_application,
    &city_union_application,
    &tunion_application,
    &tunion_cash_application,
    &beijing_application,
    &transcard_application,
    &list_application,
    &macau_start, // the last one, other names can be refused after it
    NULL,
};
