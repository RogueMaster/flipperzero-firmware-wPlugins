#pragma once

#include <stdbool.h>
#include <stddef.h>

/**
 * Decoding of the link that AirTags and other Find My items show over NFC.
 *
 * Sources:
 *  - https://adamcatley.com/AirTag.html (AirTag link in both states)
 *  - Find My Network Accessory Specification R1, section 8 (accessory link, field meanings)
 *  - draft-ietf-dult-accessory-protocol, table 15 (battery levels)
 */

typedef enum {
    FindMyItemNone, /**< The link does not point to Apple's Find My service. */
    FindMyItemAirTag,
    FindMyItemAccessory, /**< Third party item, or an Apple item the app does not know. */
} FindMyItem;

typedef enum {
    FindMyStateUnknown,
    FindMyStateUnpaired, /**< The link carries the serial number. */
    FindMyStatePaired, /**< The link carries an anonymous identifier. */
} FindMyState;

/** One key=value pair of the query string. Points into the URL, not null-terminated. */
typedef struct {
    const char* key;
    size_t key_len;
    const char* value;
    size_t value_len;
} FindMyParam;

#define FIND_MY_VALUE_SIZE (128U)

/**
 * @brief Tell what kind of item a link belongs to.
 */
FindMyItem find_my_url_get_item(const char* url);

/**
 * @brief Tell whether the item is paired to an Apple Account.
 */
FindMyState find_my_url_get_state(const char* url);

/**
 * @brief Step through the query string.
 *
 * @param[in,out] cursor set to the URL before the first call.
 * @param[out] param the next key=value pair.
 * @return false if there are no more pairs.
 */
bool find_my_url_next_param(const char** cursor, FindMyParam* param);

/**
 * @brief Look up a key in the query string.
 */
bool find_my_url_get_param(const char* url, const char* key, FindMyParam* param);

/**
 * @brief Get a readable name for a key.
 *
 * @return NULL if the meaning of the key is not known.
 */
const char* find_my_param_get_label(const FindMyParam* param);

/**
 * @brief Write a readable form of the value, for example "Full" for b=00.
 *
 * Values that do not have the expected format are copied as they are.
 */
void find_my_param_format_value(const FindMyParam* param, char* text, size_t text_size);

/**
 * @brief Decode the firmware version of an AirTag from the fv value.
 *
 * The encoding is not documented. The layout used here is derived from one published link:
 * fv=00100e10 came from a tag of the time when 1.0.225 was the current version.
 *
 * @return false if the value does not have the expected layout.
 */
bool find_my_airtag_format_firmware(const FindMyParam* param, char* text, size_t text_size);
