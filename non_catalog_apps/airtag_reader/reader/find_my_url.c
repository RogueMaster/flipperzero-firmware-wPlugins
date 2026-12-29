#include "find_my_url.h"

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FIND_MY_HOST        "https://found.apple.com/"
#define FIND_MY_PATH_AIRTAG "airtag"

#define BLUETOOTH_ADDRESS_HEX_LEN (12U)

static const struct {
    const char* key;
    const char* label;
} find_my_labels[] = {
    {"sr", "Serial"},
    {"bt", "BT"},
    {"b", "Battery"},
    {"fv", "Firmware ID"},
    {"pid", "Product ID"},
    {"pt", "Vendor ID"},
    {"pi", "Public ID"},
    {"e", "Encrypted ID"},
    {"op", "Context"},
};

static bool find_my_param_has_key(const FindMyParam* param, const char* key) {
    return param->key_len == strlen(key) && memcmp(param->key, key, param->key_len) == 0;
}

static bool find_my_param_parse_hex(const FindMyParam* param, uint32_t* number) {
    if(param->value_len == 0 || param->value_len > 8) return false;

    *number = 0;
    for(size_t i = 0; i < param->value_len; i++) {
        const char c = param->value[i];
        uint8_t digit;
        if(c >= '0' && c <= '9') {
            digit = c - '0';
        } else if(c >= 'a' && c <= 'f') {
            digit = c - 'a' + 10;
        } else if(c >= 'A' && c <= 'F') {
            digit = c - 'A' + 10;
        } else {
            return false;
        }
        *number = (*number << 4) | digit;
    }
    return true;
}

FindMyItem find_my_url_get_item(const char* url) {
    if(strncmp(url, FIND_MY_HOST, strlen(FIND_MY_HOST)) != 0) return FindMyItemNone;

    const char* path = url + strlen(FIND_MY_HOST);
    const size_t path_len = strcspn(path, "?/#");
    const bool is_airtag = path_len == strlen(FIND_MY_PATH_AIRTAG) &&
                           memcmp(path, FIND_MY_PATH_AIRTAG, path_len) == 0;
    return is_airtag ? FindMyItemAirTag : FindMyItemAccessory;
}

FindMyState find_my_url_get_state(const char* url) {
    FindMyParam param;
    if(find_my_url_get_param(url, "pi", &param) || find_my_url_get_param(url, "e", &param)) {
        return FindMyStatePaired;
    }
    if(find_my_url_get_param(url, "sr", &param)) return FindMyStateUnpaired;
    return FindMyStateUnknown;
}

bool find_my_url_next_param(const char** cursor, FindMyParam* param) {
    const char* start = *cursor;

    // The first call gets the whole URL, later calls continue at a '&', '#' or the end
    if(*start != '&') {
        start += strcspn(start, "?#");
        if(*start != '?') return false;
    }

    do {
        start++;
        const size_t pair_len = strcspn(start, "&#");
        const char* separator = memchr(start, '=', pair_len);

        param->key = start;
        param->key_len = separator ? (size_t)(separator - start) : pair_len;
        param->value = separator ? separator + 1 : start + pair_len;
        param->value_len = (size_t)(start + pair_len - param->value);

        start += pair_len;
        // Skip empty pairs, such as in "?a=1&&b=2"
    } while(param->key_len == 0 && *start == '&');

    *cursor = start;
    return param->key_len > 0;
}

bool find_my_url_get_param(const char* url, const char* key, FindMyParam* param) {
    const char* cursor = url;
    while(find_my_url_next_param(&cursor, param)) {
        if(find_my_param_has_key(param, key)) return true;
    }
    return false;
}

const char* find_my_param_get_label(const FindMyParam* param) {
    for(size_t i = 0; i < sizeof(find_my_labels) / sizeof(find_my_labels[0]); i++) {
        if(find_my_param_has_key(param, find_my_labels[i].key)) return find_my_labels[i].label;
    }
    return NULL;
}

void find_my_param_format_value(const FindMyParam* param, char* text, size_t text_size) {
    static const char* const battery_levels[] = {"Full", "Medium", "Low", "Critically low"};

    const char* value = param->value;
    const int value_len = param->value_len;
    uint32_t number = 0;

    if(find_my_param_has_key(param, "b") && find_my_param_parse_hex(param, &number) &&
       number < sizeof(battery_levels) / sizeof(battery_levels[0])) {
        snprintf(text, text_size, "%s", battery_levels[number]);
    } else if(find_my_param_has_key(param, "bt") && value_len == BLUETOOTH_ADDRESS_HEX_LEN) {
        snprintf(
            text,
            text_size,
            "%.2s:%.2s:%.2s:%.2s:%.2s:%.2s",
            value,
            value + 2,
            value + 4,
            value + 6,
            value + 8,
            value + 10);
    } else if(
        find_my_param_has_key(param, "pt") && find_my_param_parse_hex(param, &number) &&
        number == 0x004C) {
        snprintf(text, text_size, "%.*s (Apple)", value_len, value);
    } else if(find_my_param_has_key(param, "e")) {
        // Meaningless without Apple's key and too long for the screen
        snprintf(text, text_size, "%d bytes", value_len / 2);
    } else {
        snprintf(text, text_size, "%.*s", value_len, value);
    }
}

bool find_my_airtag_format_firmware(const FindMyParam* param, char* text, size_t text_size) {
    uint32_t number = 0;
    if(param->value_len != 8 || !find_my_param_parse_hex(param, &number)) return false;

    const uint32_t major = number >> 20;
    const uint32_t minor = (number >> 16) & 0x0F;
    const uint32_t revision = (number >> 4) & 0x0FFF;
    if(major == 0 || (number & 0x0F) != 0) return false;

    snprintf(text, text_size, "%" PRIu32 ".%" PRIu32 ".%" PRIu32, major, minor, revision);
    return true;
}
