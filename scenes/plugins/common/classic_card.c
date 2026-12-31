#include "classic_card.h"

const uint8_t* classic_get_block(const MfClassicData* data, uint8_t sector, uint8_t block) {
    uint8_t number = mf_classic_get_first_block_num_of_sector(sector) + block;
    return mf_classic_is_block_read(data, number) ? data->block[number].data : NULL;
}

bool classic_has_key(const MfClassicData* data, uint8_t sector, uint64_t key) {
    const MfClassicSectorTrailer* keys = mf_classic_get_sector_trailer_by_sector(data, sector);
    return bit_lib_bytes_to_num_be(keys->key_a.data, sizeof(MfClassicKey)) == key ||
           bit_lib_bytes_to_num_be(keys->key_b.data, sizeof(MfClassicKey)) == key;
}

bool classic_is_empty(const uint8_t* block) {
    static const uint8_t counter[MF_CLASSIC_BLOCK_SIZE] = {
        [4 ... 7] = 0xFF, [13] = 0xFF, [15] = 0xFF};
    if(memcmp(block, counter, sizeof(counter)) == 0) return true;
    for(size_t i = 0; i < MF_CLASSIC_BLOCK_SIZE; i++) {
        if(block[i] != block[0]) return false;
    }
    return block[0] == 0x00 || block[0] == 0xFF;
}

uint32_t classic_get_bits_reversed(const uint8_t* block, size_t position, uint8_t length) {
    uint32_t value = 0;
    for(size_t i = 0; i < length; i++) {
        size_t bit = position + i;
        if(FURI_BIT(block[bit / 8], bit % 8)) FURI_BIT_SET(value, i);
    }
    return value;
}

void classic_get_text(const uint8_t* bytes, size_t size, char* text) {
    size_t length = 0;
    for(size_t i = 0; i < size; i++) {
        if(bytes[i] > ' ' && bytes[i] < 0x7F) text[length++] = bytes[i];
    }
    text[length] = '\0';
}

void classic_add_time(View* view, uint8_t page, const char* label, DateTime date, bool time) {
    if(date.month < 1 || date.month > 12 || date.day < 1 || date.day > 31) return;
    if(date.hour > 23 || date.minute > 59) return;
    card_add_date(view, page, label, &date, time);
}

void classic_add_seconds(View* view, uint8_t page, const char* label, uint32_t seconds, bool time) {
    if(seconds == 0) return;
    DateTime date;
    datetime_timestamp_to_datetime(seconds, &date);
    card_add_date(view, page, label, &date, time);
}
