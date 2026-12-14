#include "irs_frame.h"

#include <stddef.h>
#include <string.h>

#include "irs_profiles.h"

#define COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

#define BITS_PER_BYTE 8
#define BYTE_MSB      0x80u
#define BYTE_MASK     0xFFu
#define WIRE_READ_MAX 32

/* Field layouts follow the *_reset functions in the firmware's
 * lib/infrared/encoder_decoder/<protocol>/infrared_encoder_<protocol>.c. The
 * firmware fills a little-endian buffer and sends it from bit 0 upwards, so bit
 * n of the buffer is the nth bit on the wire. */
#define NEC_FRAME_BITS              32
#define NEC_ADDRESS_INVERSE_SHIFT   8
#define NEC_COMMAND_SHIFT           16
#define NEC_COMMAND_INVERSE_SHIFT   24
#define NECEXT_FIELD_MASK           0xFFFFu
#define NECEXT_COMMAND_SHIFT        16
#define NEC42_FRAME_BITS            42
#define NEC42_ADDRESS_MASK          0x1FFFu
#define NEC42_ADDRESS_INVERSE_SHIFT 13
#define NEC42_COMMAND_SHIFT         26
#define NEC42_COMMAND_INVERSE_SHIFT 34
#define NEC42EXT_ADDRESS_MASK       0x3FFFFFFu
#define NEC42EXT_COMMAND_MASK       0xFFFFu
#define SAMSUNG_FRAME_BITS          32
#define SAMSUNG_ADDRESS_COPY_SHIFT  8
#define SIRC_COMMAND_MASK           0x7Fu
#define SIRC_ADDRESS_SHIFT          7
#define SIRC12_ADDRESS_MASK         0x1Fu
#define SIRC15_ADDRESS_MASK         0xFFu
#define SIRC20_ADDRESS_MASK         0x1FFFu
#define SIRC12_FRAME_BITS           12
#define SIRC15_FRAME_BITS           15
#define SIRC20_FRAME_BITS           20
#define RCA_FRAME_BITS              24
#define RCA_ADDRESS_MASK            0xFu
#define RCA_COMMAND_SHIFT           4
#define RCA_ADDRESS_INVERSE_SHIFT   12
#define RCA_COMMAND_INVERSE_SHIFT   16
/* Pioneer sends a 33rd bit that is always 0 (data[4] = 0 in the encoder). */
#define PIONEER_FRAME_BITS          33
#define RC5_FRAME_BITS              14
#define RC5_START_BIT               0x01u
#define RC5_FIELD_BIT               0x02u /* second start bit, 0 in RC5X */
#define RC5_ADDRESS_SHIFT           3
#define RC5_ADDRESS_BITS            5
#define RC5_COMMAND_SHIFT           8
#define RC5_COMMAND_BITS            6
#define RC6_FRAME_BITS              21
#define RC6_START_BIT               0x01u /* the three mode bits after it stay 0 */
#define RC6_ADDRESS_SHIFT           5
#define RC6_COMMAND_SHIFT           13
#define RC6_FIELD_BITS              8

/* A frame as the firmware's encoder buffer holds it: bit 0 goes out first. */
typedef struct {
    uint64_t buffer;
    uint8_t bit_count;
} EncoderData;

typedef EncoderData (*FrameBuilder)(uint32_t address, uint32_t command);

typedef struct {
    const char* protocol;
    FrameBuilder build;
} FrameLayout;

static uint64_t inverted(uint32_t value, uint32_t mask) {
    return ~value & mask;
}

/* Address, its inverse, command, its inverse: one byte each. */
static uint64_t checked_bytes(uint32_t address, uint32_t command) {
    return (uint64_t)(address & BYTE_MASK) |
           inverted(address, BYTE_MASK) << NEC_ADDRESS_INVERSE_SHIFT |
           (uint64_t)(command & BYTE_MASK) << NEC_COMMAND_SHIFT |
           inverted(command, BYTE_MASK) << NEC_COMMAND_INVERSE_SHIFT;
}

static EncoderData nec(uint32_t address, uint32_t command) {
    return (EncoderData){checked_bytes(address, command), NEC_FRAME_BITS};
}

/* Extended NEC carries 16-bit fields and no inverted copies. */
static EncoderData necext(uint32_t address, uint32_t command) {
    const uint64_t buffer = (uint64_t)(address & NECEXT_FIELD_MASK) |
                            (uint64_t)(command & NECEXT_FIELD_MASK) << NECEXT_COMMAND_SHIFT;
    return (EncoderData){buffer, NEC_FRAME_BITS};
}

static EncoderData nec42(uint32_t address, uint32_t command) {
    const uint64_t buffer = (uint64_t)(address & NEC42_ADDRESS_MASK) |
                            inverted(address, NEC42_ADDRESS_MASK) << NEC42_ADDRESS_INVERSE_SHIFT |
                            (uint64_t)(command & BYTE_MASK) << NEC42_COMMAND_SHIFT |
                            inverted(command, BYTE_MASK) << NEC42_COMMAND_INVERSE_SHIFT;
    return (EncoderData){buffer, NEC42_FRAME_BITS};
}

/* The 26-bit address and 16-bit command fill the slots NEC42 uses for copies. */
static EncoderData nec42ext(uint32_t address, uint32_t command) {
    const uint64_t buffer = (uint64_t)(address & NEC42EXT_ADDRESS_MASK) |
                            (uint64_t)(command & NEC42EXT_COMMAND_MASK) << NEC42_COMMAND_SHIFT;
    return (EncoderData){buffer, NEC42_FRAME_BITS};
}

/* Samsung repeats the address unchanged, then the command and its inverse. */
static EncoderData samsung32(uint32_t address, uint32_t command) {
    const uint64_t buffer = (uint64_t)(address & BYTE_MASK) |
                            (uint64_t)(address & BYTE_MASK) << SAMSUNG_ADDRESS_COPY_SHIFT |
                            (uint64_t)(command & BYTE_MASK) << NEC_COMMAND_SHIFT |
                            inverted(command, BYTE_MASK) << NEC_COMMAND_INVERSE_SHIFT;
    return (EncoderData){buffer, SAMSUNG_FRAME_BITS};
}

/* Sony puts the command first. */
static EncoderData sirc_with(uint32_t address, uint32_t command, uint32_t mask, uint8_t bits) {
    const uint64_t buffer = (uint64_t)(command & SIRC_COMMAND_MASK) | (uint64_t)(address & mask)
                                                                          << SIRC_ADDRESS_SHIFT;
    return (EncoderData){buffer, bits};
}

static EncoderData sirc12(uint32_t address, uint32_t command) {
    return sirc_with(address, command, SIRC12_ADDRESS_MASK, SIRC12_FRAME_BITS);
}

static EncoderData sirc15(uint32_t address, uint32_t command) {
    return sirc_with(address, command, SIRC15_ADDRESS_MASK, SIRC15_FRAME_BITS);
}

static EncoderData sirc20(uint32_t address, uint32_t command) {
    return sirc_with(address, command, SIRC20_ADDRESS_MASK, SIRC20_FRAME_BITS);
}

static EncoderData rca(uint32_t address, uint32_t command) {
    const uint64_t buffer = (uint64_t)(address & RCA_ADDRESS_MASK) |
                            (uint64_t)(command & BYTE_MASK) << RCA_COMMAND_SHIFT |
                            inverted(address, RCA_ADDRESS_MASK) << RCA_ADDRESS_INVERSE_SHIFT |
                            inverted(command, BYTE_MASK) << RCA_COMMAND_INVERSE_SHIFT;
    return (EncoderData){buffer, RCA_FRAME_BITS};
}

static EncoderData pioneer(uint32_t address, uint32_t command) {
    return (EncoderData){checked_bytes(address, command), PIONEER_FRAME_BITS};
}

/* The firmware stores RC5 bytes inverted and encodes them with the halves
 * swapped, which cancels out: the bits here are the RC5 bits as defined, where
 * 1 is light off then on. Address and command go out MSB first. */
static EncoderData rc5_with(uint32_t address, uint32_t command, bool is_extended) {
    uint64_t buffer = RC5_START_BIT | (is_extended ? 0 : RC5_FIELD_BIT);
    buffer |= (uint64_t)irs_reverse_bits(address, RC5_ADDRESS_BITS) << RC5_ADDRESS_SHIFT;
    buffer |= (uint64_t)irs_reverse_bits(command, RC5_COMMAND_BITS) << RC5_COMMAND_SHIFT;
    return (EncoderData){buffer, RC5_FRAME_BITS};
}

static EncoderData rc5(uint32_t address, uint32_t command) {
    return rc5_with(address, command, false);
}

static EncoderData rc5x(uint32_t address, uint32_t command) {
    return rc5_with(address, command, true);
}

static EncoderData rc6(uint32_t address, uint32_t command) {
    uint64_t buffer = RC6_START_BIT;
    buffer |= (uint64_t)irs_reverse_bits(address, RC6_FIELD_BITS) << RC6_ADDRESS_SHIFT;
    buffer |= (uint64_t)irs_reverse_bits(command, RC6_FIELD_BITS) << RC6_COMMAND_SHIFT;
    return (EncoderData){buffer, RC6_FRAME_BITS};
}

static const FrameLayout layouts[] = {
    {"NEC", nec},
    {"NECext", necext},
    {"NEC42", nec42},
    {"NEC42ext", nec42ext},
    {"Samsung32", samsung32},
    {"SIRC", sirc12},
    {"SIRC15", sirc15},
    {"SIRC20", sirc20},
    {"RCA", rca},
    {"Pioneer", pioneer},
    {"RC5", rc5},
    {"RC5X", rc5x},
    {"RC6", rc6},
};

static const FrameLayout* find_layout(const char* protocol) {
    for(size_t i = 0; i < COUNT_OF(layouts); i++) {
        if(strcmp(layouts[i].protocol, protocol) == 0) return &layouts[i];
    }
    return NULL;
}

bool irs_frame_build(const char* protocol, uint32_t address, uint32_t command, IrsWire* wire) {
    memset(wire, 0, sizeof(*wire));
    const FrameLayout* layout = find_layout(protocol);
    if(!layout) return false;

    const EncoderData data = layout->build(address, command);
    for(uint8_t i = 0; i < data.bit_count; i++)
        irs_wire_append(wire, (data.buffer >> i) & 1);

    const IrsProfile* profile = irs_profile_find(protocol);
    wire->coding = profile->coding;
    wire->header_mark_us = profile->header_mark_us;
    wire->header_space_us = profile->header_space_us;
    return true;
}

bool irs_wire_bit(const IrsWire* wire, uint16_t index) {
    if(index >= wire->bit_count) return false;
    return wire->bits[index / BITS_PER_BYTE] & (BYTE_MSB >> (index % BITS_PER_BYTE));
}

bool irs_wire_append(IrsWire* wire, bool bit) {
    if(wire->bit_count >= IRS_WIRE_BITS_MAX) return false;
    const uint16_t index = wire->bit_count++;
    const uint8_t mask = BYTE_MSB >> (index % BITS_PER_BYTE);
    if(bit) {
        wire->bits[index / BITS_PER_BYTE] |= mask;
    } else {
        wire->bits[index / BITS_PER_BYTE] &= (uint8_t)~mask;
    }
    return true;
}

uint32_t irs_wire_read(const IrsWire* wire, uint16_t first_bit, uint8_t length) {
    if(length > WIRE_READ_MAX || first_bit + length > wire->bit_count) return 0;
    uint32_t value = 0;
    for(uint8_t i = 0; i < length; i++)
        value = (value << 1) | irs_wire_bit(wire, first_bit + i);
    return value;
}

uint32_t irs_reverse_bits(uint32_t value, uint8_t count) {
    uint32_t reversed = 0;
    for(uint8_t i = 0; i < count; i++) {
        reversed = (reversed << 1) | (value & 1);
        value >>= 1;
    }
    return reversed;
}
