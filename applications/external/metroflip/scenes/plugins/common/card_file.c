#include "card_file.h"
#include "card_fields.h"

static const MfDesfireApplication*
    card_get_application(const MfDesfireData* data, uint32_t application) {
    const MfDesfireApplicationId id = {.data = {application >> 16, application >> 8, application}};
    return mf_desfire_get_application(data, &id);
}

bool card_has_application(const MfDesfireData* data, uint32_t application) {
    return card_get_application(data, application) != NULL;
}

CardFile card_file_get(const MfDesfireData* data, uint32_t application, uint8_t file) {
    CardFile result = {NULL, 0};
    const MfDesfireApplication* app = card_get_application(data, application);
    if(app == NULL) return result;

    const MfDesfireFileData* file_data = mf_desfire_get_file_data(app, &file);
    if(file_data == NULL) return result;

    result.size = simple_array_get_count(file_data->data);
    if(result.size) result.data = simple_array_cget_data(file_data->data);
    return result;
}

uint32_t card_file_get_bits(CardFile file, size_t position, uint8_t length) {
    uint32_t value = 0;
    for(size_t i = position; i < position + length; i++) {
        uint8_t byte = i / 8 < file.size ? file.data[i / 8] : 0;
        value = value << 1 | ((byte >> (7 - i % 8)) & 1);
    }
    return value;
}

uint32_t card_file_get_minutes(CardFile file, size_t position) {
    uint32_t date = card_file_get_bits(file, position, 14);
    return date ? date * MINUTES_PER_DAY + card_file_get_bits(file, position + 14, 11) : 0;
}
