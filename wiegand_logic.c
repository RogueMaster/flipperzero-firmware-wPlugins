#include "wiegand_logic.h"

#include <inttypes.h>
#include <stdio.h>

typedef struct {
    uint8_t length;
    uint32_t top;
    uint32_t mid;
    uint32_t bot;
} SeaderWiegandMessage;

static uint8_t seader_wiegand_parity(uint32_t value) {
    value ^= value >> 16;
    value ^= value >> 8;
    value ^= value >> 4;
    return (0x6996U >> (value & 0xFU)) & 1U;
}

static uint8_t seader_wiegand_even_parity(uint32_t value) {
    return !seader_wiegand_parity(value);
}

static uint8_t seader_wiegand_odd_parity(uint32_t value) {
    return seader_wiegand_parity(value);
}

static uint8_t seader_wiegand_get_bit(const SeaderWiegandMessage* data, uint8_t position) {
    if(!data || position >= data->length) return 0U;
    position = (data->length - position) - 1U;
    if(position > 95U) return 0U;
    if(position > 63U) return (data->top >> (position - 64U)) & 1U;
    if(position > 31U) return (data->mid >> (position - 32U)) & 1U;
    return (data->bot >> position) & 1U;
}

static uint64_t seader_wiegand_get_field(
    const SeaderWiegandMessage* data,
    uint8_t first_bit,
    uint8_t length) {
    uint64_t result = 0U;
    for(uint8_t i = 0U; i < length; i++) {
        result = (result << 1U) | seader_wiegand_get_bit(data, first_bit + i);
    }
    return result;
}

static SeaderWiegandMessage seader_wiegand_message(uint8_t bit_length, uint64_t bits) {
    return (SeaderWiegandMessage){
        .length = bit_length,
        .top = 0U,
        .mid = (uint32_t)(bits >> 32U),
        .bot = (uint32_t)bits,
    };
}

typedef bool (*SeaderWiegandParser)(
    uint8_t bit_length,
    uint64_t bits,
    char* description,
    size_t description_size);

static bool seader_wiegand_h10301(
    uint8_t bit_length,
    uint64_t bits,
    char* description,
    size_t description_size) {
    if(bit_length != 26U) return false;
    const uint8_t even_bit = (uint8_t)((bits & 0x02000000U) >> 25U);
    const uint8_t odd_bit = (uint8_t)(bits & 1U);
    const bool valid =
        (seader_wiegand_even_parity((uint32_t)(bits & 0x01FFE000U) >> 13U) == even_bit) &&
        (seader_wiegand_odd_parity((uint32_t)(bits & 0x00001FFEU) >> 1U) == odd_bit);
    if(!valid) return false;
    const uint16_t card_number = (uint16_t)((bits & 0x1FFFEU) >> 1U);
    const uint16_t facility_code = (uint16_t)((bits & 0x1FE0000U) >> 17U);
    if(description && description_size > 0U) {
        snprintf(
            description,
            description_size,
            "H10301\nFC: %u CN: %u\n",
            facility_code,
            card_number);
    }
    return true;
}

static bool seader_wiegand_c1k35s(
    uint8_t bit_length,
    uint64_t bits,
    char* description,
    size_t description_size) {
    SeaderWiegandMessage value = seader_wiegand_message(bit_length, bits);
    if(value.length != 35U) return false;
    const uint32_t card_number = (value.bot >> 1U) & 0x000FFFFFU;
    const uint32_t facility_code = ((value.mid & 1U) << 11U) | (value.bot >> 21U);
    const bool valid =
        (seader_wiegand_even_parity((value.mid & 1U) ^ (value.bot & 0xB6DB6DB6U)) ==
         ((value.mid >> 1U) & 1U)) &&
        (seader_wiegand_odd_parity((value.mid & 3U) ^ (value.bot & 0x6DB6DB6CU)) ==
         (value.bot & 1U)) &&
        (seader_wiegand_odd_parity((value.mid & 3U) ^ value.bot) ==
         ((value.mid >> 2U) & 1U));
    if(!valid) return false;
    if(description && description_size > 0U) {
        snprintf(
            description,
            description_size,
            "C1k35s\nFC: %" PRIu32 " CN: %" PRIu32 "\n",
            facility_code,
            card_number);
    }
    return true;
}

static bool seader_wiegand_h10302(
    uint8_t bit_length,
    uint64_t bits,
    char* description,
    size_t description_size) {
    SeaderWiegandMessage value = seader_wiegand_message(bit_length, bits);
    if(value.length != 37U) return false;
    const uint64_t card_number = seader_wiegand_get_field(&value, 1U, 35U);
    const bool valid =
        (seader_wiegand_get_bit(&value, 0U) ==
         seader_wiegand_even_parity((uint32_t)seader_wiegand_get_field(&value, 1U, 18U))) &&
        (seader_wiegand_get_bit(&value, 36U) ==
         seader_wiegand_odd_parity((uint32_t)seader_wiegand_get_field(&value, 18U, 18U)));
    if(!valid) return false;
    if(description && description_size > 0U) {
        snprintf(description, description_size, "H10302\nCN: %" PRIu64 "\n", card_number);
    }
    return true;
}

static bool seader_wiegand_h10304(
    uint8_t bit_length,
    uint64_t bits,
    char* description,
    size_t description_size) {
    SeaderWiegandMessage value = seader_wiegand_message(bit_length, bits);
    if(value.length != 37U) return false;
    const uint32_t facility_code = (uint32_t)seader_wiegand_get_field(&value, 1U, 16U);
    const uint32_t card_number = (uint32_t)seader_wiegand_get_field(&value, 17U, 19U);
    const bool valid =
        (seader_wiegand_get_bit(&value, 0U) ==
         seader_wiegand_even_parity((uint32_t)seader_wiegand_get_field(&value, 1U, 18U))) &&
        (seader_wiegand_get_bit(&value, 36U) ==
         seader_wiegand_odd_parity((uint32_t)seader_wiegand_get_field(&value, 18U, 18U)));
    if(!valid) return false;
    if(description && description_size > 0U) {
        snprintf(
            description,
            description_size,
            "H10304\nFC: %" PRIu32 " CN: %" PRIu32 "\n",
            facility_code,
            card_number);
    }
    return true;
}

static const SeaderWiegandParser seader_wiegand_parsers[] = {
    seader_wiegand_h10301,
    seader_wiegand_c1k35s,
    seader_wiegand_h10302,
    seader_wiegand_h10304,
};

size_t seader_wiegand_match_count(uint8_t bit_length, uint64_t bits) {
    size_t count = 0U;
    for(size_t i = 0U; i < sizeof(seader_wiegand_parsers) / sizeof(seader_wiegand_parsers[0]); i++) {
        if(seader_wiegand_parsers[i](bit_length, bits, NULL, 0U)) count++;
    }
    return count;
}

bool seader_wiegand_describe_match(
    uint8_t bit_length,
    uint64_t bits,
    size_t index,
    char* description,
    size_t description_size) {
    if(description && description_size > 0U) description[0] = '\0';
    size_t match_index = 0U;
    for(size_t i = 0U; i < sizeof(seader_wiegand_parsers) / sizeof(seader_wiegand_parsers[0]); i++) {
        if(!seader_wiegand_parsers[i](bit_length, bits, NULL, 0U)) continue;
        if(match_index++ != index) continue;
        return seader_wiegand_parsers[i](
            bit_length, bits, description, description_size);
    }
    return false;
}
