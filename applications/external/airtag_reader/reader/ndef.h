#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief Find the first URI record in an NDEF message and expand it to a full URI.
 *
 * Bytes outside printable ASCII are replaced with '?', so the result is always safe to draw.
 *
 * @param[in] message raw NDEF message.
 * @param[in] message_len length of the message in bytes.
 * @param[out] uri buffer for the null-terminated URI.
 * @param[in] uri_size size of the buffer in bytes.
 * @return true if a URI record was found and fits the buffer.
 */
bool ndef_get_uri(const uint8_t* message, size_t message_len, char* uri, size_t uri_size);
