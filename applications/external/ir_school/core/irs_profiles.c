#include "irs_profiles.h"

#include <stddef.h>
#include <string.h>

#include "irs_frame.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

#define GROUP_READ_MAX 32

/* Nominal timings from the firmware's infrared_protocol_<name>_i.h files. */
#define NEC_HEADER_MARK_US      9000
#define NEC_HEADER_SPACE_US     4500
#define NEC_MARK_US             560
#define NEC_ZERO_SPACE_US       560
#define NEC_ONE_SPACE_US        1690
#define SAMSUNG_HEADER_US       4500
#define SAMSUNG_MARK_US         550
#define SAMSUNG_ZERO_SPACE_US   550
#define SAMSUNG_ONE_SPACE_US    1650
#define SIRC_HEADER_MARK_US     2400
#define SIRC_SPACE_US           600
#define SIRC_ZERO_MARK_US       600
#define SIRC_ONE_MARK_US        1200
#define RCA_HEADER_US           4000
#define RCA_MARK_US             500
#define RCA_ZERO_SPACE_US       1000
#define RCA_ONE_SPACE_US        2000
#define PIONEER_HEADER_MARK_US  8500
#define PIONEER_HEADER_SPACE_US 4225
#define PIONEER_MARK_US         500
#define PIONEER_ZERO_SPACE_US   500
#define PIONEER_ONE_SPACE_US    1500
#define RC5_HALF_BIT_US         888
#define RC6_HEADER_MARK_US      2666
#define RC6_HEADER_SPACE_US     889
#define RC6_HALF_BIT_US         444

/* ---- Why pages, shared where protocols share the idea ---- */

#define WHY_CARRIER \
    "While a mark is on, the\nLED blinks 38,000 times\na second. The TV only\nlistens for that beat,\nso lamps don't fool it."
#define WHY_NEC_BITS \
    "Every bit starts with a\nshort flash. A short gap\nafter it is a 0, a gap\nthree times as long is\na 1."
#define WHY_NEC_COPIES \
    "Address and command go\nout twice, the second\ncopy with every bit\nflipped. If the copies\ndisagree, the TV drops it."
#define WHY_NEC_REPEAT \
    "Hold a button and the\ncommand is not sent again.\nEvery 110 ms the remote\nsends a short repeat\ncode: still held."
#define WHY_ADDRESS_COMMAND \
    "The address names the\ndevice, so a TV ignores\nits soundbar. The command\nnames the button. Each\ngoes out LSB first."
#define WHY_TOGGLE \
    "A toggle bit flips with\neach new press, so the TV\ntells a held button from\ntwo presses. Flipper does\nnot report it: it shows ?"
#define WHY_MANCHESTER \
    "RC5 cuts every bit into\ntwo halves. Light off then\non is a 1, on then off is\na 0. This is Manchester\ncoding."

static const char* const nec_why[] = {WHY_CARRIER, WHY_NEC_BITS, WHY_NEC_COPIES, WHY_NEC_REPEAT};

static const char* const necext_why[] = {
    WHY_ADDRESS_COMMAND,
    "Extended NEC drops the\nflipped address copy, so\nthe address can be 16\nbits. Flipper reads the\ncommand as 16 bits too.",
    WHY_NEC_REPEAT,
};

static const char* const nec42_why[] = {
    "This NEC variant sends\n42 bits: a 13-bit address\nand an 8-bit command,\neach followed by a\nflipped copy.",
    WHY_NEC_BITS,
    WHY_NEC_REPEAT,
};

static const char* const nec42ext_why[] = {
    "The extended 42-bit NEC\nhas no flipped copies: a\n26-bit address and a\n16-bit command.",
    WHY_ADDRESS_COMMAND,
    WHY_NEC_REPEAT,
};

static const char* const samsung_why[] = {
    "Samsung sends the\naddress twice, unchanged,\nthen the command and its\nflipped copy.",
    "Bits work as in NEC: a\nlong gap after a flash is\na 1. The header is two\nequal 4.5 ms halves.",
    WHY_ADDRESS_COMMAND,
};

static const char* const sirc_why[] = {
    "Sony sends the command\nfirst, then the address,\nboth LSB first. The frame\ncan be 12, 15 or 20 bits.",
    "Sony uses pulse width:\na 1.2 ms flash is a 1,\na 0.6 ms flash is a 0.\nEvery gap is 0.6 ms.",
    "There is no repeat code.\nThe frame is sent again\nevery 45 ms, at least\nthree times. The LED\nblinks at 40 kHz.",
};

static const char* const rca_why[] = {
    "RCA sends a 4-bit\naddress and an 8-bit\ncommand, then both again\nwith every bit flipped.",
    "A 0 is a flash and a\n1 ms gap, a 1 a flash and\na 2 ms gap. The header is\ntwo 4 ms halves.",
    WHY_CARRIER,
};

static const char* const pioneer_why[] = {
    "Pioneer is laid out like\nNEC: address, command\nand their flipped copies,\nplus one last 0 bit.",
    "Its LED blinks at 40 kHz.\nHolding a button sends\nthe whole frame again,\nthere is no short repeat\ncode.",
};

static const char* const rc5_why[] = {
    WHY_MANCHESTER,
    WHY_TOGGLE,
    "Two start bits, a toggle,\na 5-bit address and a\n6-bit command, MSB first.\nThe LED blinks at 36 kHz.",
};

static const char* const rc5x_why[] = {
    "RC5X turns the second\nstart bit into a 7th\ncommand bit, flipped: 0\nmeans the upper 64\ncommands.",
    WHY_MANCHESTER,
    WHY_TOGGLE,
};

static const char* const rc6_why[] = {
    "RC6 uses Manchester bits\ntoo, but on then off is a\n1. A long 2.7 ms flash\nstarts the frame.",
    "After the start bit come\n3 mode bits, a toggle bit\ntwice as long as the rest,\nan 8-bit address and an\n8-bit command.",
    WHY_TOGGLE,
};

static const char* const generic_why[] = {
    "Flipper can decode this\nprotocol, but IR School\nhas no lesson for it yet.",
    "The card shows the\naddress and command as\nthe firmware reported\nthem.",
};

static const char* const unrecognized_why[] = {
    "No protocol Flipper knows\nmatches this signal. The\nguess reads bits from the\ngaps or from the flash\nlengths.",
    "Air conditioners send\ntheir whole state on every\npress: mode, temperature,\nfan. That makes frames of\n100 bits or more.",
};

/* ---- Bit groups, in send order ---- */

static const IrsBitGroup nec_groups[] = {
    {"Address", 0, 8, false},
    {"Inverted address", 8, 8, false},
    {"Command", 16, 8, false},
    {"Inverted command", 24, 8, false},
};
static const IrsBitGroup necext_groups[] = {
    {"Address", 0, 16, false},
    {"Command", 16, 16, false},
};
static const IrsBitGroup nec42_groups[] = {
    {"Address", 0, 13, false},
    {"Inverted address", 13, 13, false},
    {"Command", 26, 8, false},
    {"Inverted command", 34, 8, false},
};
static const IrsBitGroup nec42ext_groups[] = {
    {"Address", 0, 26, false},
    {"Command", 26, 16, false},
};
static const IrsBitGroup samsung_groups[] = {
    {"Address", 0, 8, false},
    {"Address again", 8, 8, false},
    {"Command", 16, 8, false},
    {"Inverted command", 24, 8, false},
};
static const IrsBitGroup sirc12_groups[] = {
    {"Command", 0, 7, false},
    {"Address", 7, 5, false},
};
static const IrsBitGroup sirc15_groups[] = {
    {"Command", 0, 7, false},
    {"Address", 7, 8, false},
};
static const IrsBitGroup sirc20_groups[] = {
    {"Command", 0, 7, false},
    {"Address", 7, 13, false},
};
static const IrsBitGroup rca_groups[] = {
    {"Address", 0, 4, false},
    {"Command", 4, 8, false},
    {"Inverted address", 12, 4, false},
    {"Inverted command", 16, 8, false},
};
static const IrsBitGroup pioneer_groups[] = {
    {"Address", 0, 8, false},
    {"Inverted address", 8, 8, false},
    {"Command", 16, 8, false},
    {"Inverted command", 24, 8, false},
    {"End bit", 32, 1, false},
};
static const IrsBitGroup rc5_groups[] = {
    {"Start", 0, 2, false},
    {"Toggle", 2, 1, true},
    {"Address", 3, 5, false},
    {"Command", 8, 6, false},
};
static const IrsBitGroup rc5x_groups[] = {
    {"Start", 0, 1, false},
    {"Field", 1, 1, false},
    {"Toggle", 2, 1, true},
    {"Address", 3, 5, false},
    {"Command", 8, 6, false},
};
static const IrsBitGroup rc6_groups[] = {
    {"Start", 0, 1, false},
    {"Mode", 1, 3, false},
    {"Toggle", 4, 1, true},
    {"Address", 5, 8, false},
    {"Command", 13, 8, false},
};
static const IrsBitGroup generic_groups[] = {
    {"Frame", 0, 0, false},
};

/* ---- Profiles ---- */

#define PROFILE_GROUPS(array) .groups = (array), .group_count = COUNT_OF(array)
#define PROFILE_WHY(array)    .why_pages = (array), .why_count = COUNT_OF(array)

#define NEC_TIMINGS                                                                              \
    .coding = IrsCodingDistance, .fields_lsb_first = true, .header_mark_us = NEC_HEADER_MARK_US, \
    .header_space_us = NEC_HEADER_SPACE_US, .zero = {NEC_MARK_US, -NEC_ZERO_SPACE_US},           \
    .one = {NEC_MARK_US, -NEC_ONE_SPACE_US}
#define SIRC_TIMINGS                                                                           \
    .coding = IrsCodingWidth, .fields_lsb_first = true, .header_mark_us = SIRC_HEADER_MARK_US, \
    .header_space_us = SIRC_SPACE_US, .zero = {SIRC_ZERO_MARK_US, -SIRC_SPACE_US},             \
    .one = {SIRC_ONE_MARK_US, -SIRC_SPACE_US}
#define RC5_TIMINGS                                           \
    .coding = IrsCodingManchester, .fields_lsb_first = false, \
    .zero = {RC5_HALF_BIT_US, -RC5_HALF_BIT_US}, .one = {-RC5_HALF_BIT_US, RC5_HALF_BIT_US}

static const IrsProfile known_profiles[] = {
    {.protocol = "NEC", NEC_TIMINGS, PROFILE_GROUPS(nec_groups), PROFILE_WHY(nec_why)},
    {.protocol = "NECext", NEC_TIMINGS, PROFILE_GROUPS(necext_groups), PROFILE_WHY(necext_why)},
    {.protocol = "NEC42", NEC_TIMINGS, PROFILE_GROUPS(nec42_groups), PROFILE_WHY(nec42_why)},
    {.protocol = "NEC42ext",
     NEC_TIMINGS,
     PROFILE_GROUPS(nec42ext_groups),
     PROFILE_WHY(nec42ext_why)},
    {
        .protocol = "Samsung32",
        .coding = IrsCodingDistance,
        .fields_lsb_first = true,
        .header_mark_us = SAMSUNG_HEADER_US,
        .header_space_us = SAMSUNG_HEADER_US,
        .zero = {SAMSUNG_MARK_US, -SAMSUNG_ZERO_SPACE_US},
        .one = {SAMSUNG_MARK_US, -SAMSUNG_ONE_SPACE_US},
        PROFILE_GROUPS(samsung_groups),
        PROFILE_WHY(samsung_why),
    },
    {.protocol = "SIRC", SIRC_TIMINGS, PROFILE_GROUPS(sirc12_groups), PROFILE_WHY(sirc_why)},
    {.protocol = "SIRC15", SIRC_TIMINGS, PROFILE_GROUPS(sirc15_groups), PROFILE_WHY(sirc_why)},
    {.protocol = "SIRC20", SIRC_TIMINGS, PROFILE_GROUPS(sirc20_groups), PROFILE_WHY(sirc_why)},
    {
        .protocol = "RCA",
        .coding = IrsCodingDistance,
        .fields_lsb_first = true,
        .header_mark_us = RCA_HEADER_US,
        .header_space_us = RCA_HEADER_US,
        .zero = {RCA_MARK_US, -RCA_ZERO_SPACE_US},
        .one = {RCA_MARK_US, -RCA_ONE_SPACE_US},
        PROFILE_GROUPS(rca_groups),
        PROFILE_WHY(rca_why),
    },
    {
        .protocol = "Pioneer",
        .coding = IrsCodingDistance,
        .fields_lsb_first = true,
        .header_mark_us = PIONEER_HEADER_MARK_US,
        .header_space_us = PIONEER_HEADER_SPACE_US,
        .zero = {PIONEER_MARK_US, -PIONEER_ZERO_SPACE_US},
        .one = {PIONEER_MARK_US, -PIONEER_ONE_SPACE_US},
        PROFILE_GROUPS(pioneer_groups),
        PROFILE_WHY(pioneer_why),
    },
    {.protocol = "RC5", RC5_TIMINGS, PROFILE_GROUPS(rc5_groups), PROFILE_WHY(rc5_why)},
    {.protocol = "RC5X", RC5_TIMINGS, PROFILE_GROUPS(rc5x_groups), PROFILE_WHY(rc5x_why)},
    {
        .protocol = "RC6",
        .coding = IrsCodingManchester,
        .fields_lsb_first = false,
        .header_mark_us = RC6_HEADER_MARK_US,
        .header_space_us = RC6_HEADER_SPACE_US,
        .zero = {-RC6_HALF_BIT_US, RC6_HALF_BIT_US},
        .one = {RC6_HALF_BIT_US, -RC6_HALF_BIT_US},
        PROFILE_GROUPS(rc6_groups),
        PROFILE_WHY(rc6_why),
    },
    {.protocol = IRS_PROTOCOL_UNRECOGNIZED, PROFILE_WHY(unrecognized_why)},
};

static const IrsProfile generic_profile = {
    .protocol = "",
    PROFILE_GROUPS(generic_groups),
    PROFILE_WHY(generic_why),
};

const IrsProfile* irs_profile_find(const char* protocol) {
    for(size_t i = 0; i < COUNT_OF(known_profiles); i++) {
        if(strcmp(known_profiles[i].protocol, protocol) == 0) return &known_profiles[i];
    }
    return &generic_profile;
}

uint16_t irs_group_length(const IrsBitGroup* group, const IrsWire* wire) {
    return group->length ? group->length : wire->bit_count;
}

bool irs_group_fits(const IrsProfile* profile, const IrsWire* wire, uint8_t group_index) {
    if(group_index >= profile->group_count) return false;
    const IrsBitGroup* group = &profile->groups[group_index];
    const uint16_t length = irs_group_length(group, wire);
    return length > 0 && length <= GROUP_READ_MAX && group->first_bit + length <= wire->bit_count;
}

uint32_t irs_group_value(const IrsProfile* profile, const IrsWire* wire, uint8_t group_index) {
    if(!irs_group_fits(profile, wire, group_index)) return 0;
    const IrsBitGroup* group = &profile->groups[group_index];
    const uint8_t length = (uint8_t)irs_group_length(group, wire);
    const uint32_t as_sent = irs_wire_read(wire, group->first_bit, length);
    return profile->fields_lsb_first ? irs_reverse_bits(as_sent, length) : as_sent;
}
