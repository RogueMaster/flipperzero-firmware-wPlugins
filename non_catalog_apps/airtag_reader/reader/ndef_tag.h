#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * Reading the NDEF message from NFC Forum Type 2 and Type 4 tags.
 *
 * The code only knows about commands and responses. The radio is reached through callbacks,
 * which keeps this part independent of the firmware and lets it run in host tests.
 */

/** Largest NDEF message the app accepts. A Find My link takes less than 400 bytes. */
#define NDEF_MESSAGE_MAX_SIZE (1024U)

#define TYPE_2_TAG_READ_SIZE (16U)

typedef enum {
    NdefTagErrorNone, /**< The message was read. */
    NdefTagErrorLink, /**< No valid response, the tag may have moved. Worth another try. */
    NdefTagErrorNoNdef, /**< The tag answered, but holds no readable NDEF message. */
} NdefTagError;

/**
 * @brief Send one APDU and receive the response, including the status word.
 *
 * @return true if a response was received and fits rx.
 */
typedef bool (*Type4TagExchange)(
    void* context,
    const uint8_t* tx,
    size_t tx_len,
    uint8_t* rx,
    size_t rx_size,
    size_t* rx_len);

/**
 * @brief Read four pages (16 bytes) starting from the given page.
 *
 * @return true if all of the data was received.
 */
typedef bool (*Type2TagRead)(void* context, uint8_t page, uint8_t data[TYPE_2_TAG_READ_SIZE]);

/**
 * @brief Read the NDEF message of a Type 4 (ISO-DEP) tag.
 *
 * @param[in] exchange function that performs an APDU exchange.
 * @param[in] context pointer passed to the exchange function.
 * @param[out] message buffer of NDEF_MESSAGE_MAX_SIZE bytes.
 * @param[out] message_len length of the message in bytes.
 */
NdefTagError type_4_tag_read_ndef(
    Type4TagExchange exchange,
    void* context,
    uint8_t* message,
    size_t* message_len);

/**
 * @brief Read the NDEF message of a Type 2 tag.
 *
 * @param[in] read function that performs a READ command.
 * @param[in] context pointer passed to the read function.
 * @param[out] message buffer of NDEF_MESSAGE_MAX_SIZE bytes.
 * @param[out] message_len length of the message in bytes.
 */
NdefTagError
    type_2_tag_read_ndef(Type2TagRead read, void* context, uint8_t* message, size_t* message_len);
