#include "card_format.h"

#include <inttypes.h>
#include <stdio.h>

#define CARD_FORMAT_DISPLAY_DECIMALS  (2U)
#define CARD_FORMAT_DECIMAL_SEPARATOR ','
#define CARD_FORMAT_BYTES_PER_KIB     (1024U)
#define CARD_FORMAT_CENTURY           (2000U)

static int64_t card_format_pow10(uint8_t exponent) {
    int64_t result = 1;
    while(exponent-- > 0) {
        result *= 10;
    }
    return result;
}

void card_format_amount(
    char* buffer,
    size_t size,
    int32_t amount,
    uint8_t decimals,
    const char* currency) {
    bool negative = amount < 0;
    int64_t magnitude = negative ? -(int64_t)amount : (int64_t)amount;

    /* Scale to hundredths, rounding half away from zero. */
    int64_t hundredths;
    if(decimals > CARD_FORMAT_DISPLAY_DECIMALS) {
        int64_t divisor = card_format_pow10(decimals - CARD_FORMAT_DISPLAY_DECIMALS);
        hundredths = (magnitude + divisor / 2) / divisor;
    } else {
        hundredths = magnitude * card_format_pow10(CARD_FORMAT_DISPLAY_DECIMALS - decimals);
    }

    snprintf(
        buffer,
        size,
        "%s%" PRId64 "%c%02" PRId64 " %s",
        negative && hundredths > 0 ? "-" : "",
        hundredths / 100,
        CARD_FORMAT_DECIMAL_SEPARATOR,
        hundredths % 100,
        currency);
}

void card_format_chip(char* buffer, size_t size, const DesfireVersion* version) {
    const char* generation = desfire_generation_get_name(desfire_version_get_generation(version));
    uint32_t storage_kib = desfire_version_get_storage_bytes(version) / CARD_FORMAT_BYTES_PER_KIB;

    if(storage_kib > 0) {
        snprintf(buffer, size, "DESFire %s %" PRIu32 "K", generation, storage_kib);
    } else {
        snprintf(buffer, size, "DESFire %s", generation);
    }
}

void card_format_uid(char* buffer, size_t size, const DesfireVersion* version) {
    size_t written = 0;
    buffer[0] = '\0';
    for(size_t i = 0; i < DESFIRE_UID_SIZE && written + 2 < size; i++) {
        written += (size_t)snprintf(&buffer[written], size - written, "%02X", version->uid[i]);
    }
}

static unsigned card_format_from_bcd(uint8_t bcd) {
    return (unsigned)(bcd >> 4) * 10U + (bcd & 0x0FU);
}

void card_format_production_date(char* buffer, size_t size, const DesfireVersion* version) {
    snprintf(
        buffer,
        size,
        "week %u/%u",
        card_format_from_bcd(version->production_week),
        CARD_FORMAT_CENTURY + card_format_from_bcd(version->production_year));
}
