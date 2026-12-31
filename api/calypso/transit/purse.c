#include "ticketing.h"

/* The purse of Calypso ("stored value"). How its two logs are written comes from the Keyple library of
 * the Calypso Networks Association, and was compared with three cards of Mexico City that are
 * attached to an issue of Metrodroid */

static int32_t purse_get_signed(const uint8_t* data, size_t size) {
    int32_t value = calypso_get_bits(data, 0, size * 8);
    return (data[0] & 0x80) ? value - (1 << (size * 8)) : value;
}

static bool purse_get_time(const uint8_t* date, const uint8_t* time, PurseEntry* entry) {
    uint32_t days = calypso_get_bits(date, 0, 16);
    entry->minutes = days * 24 * 60 + calypso_get_bits(time, 0, 16);
    return days != 0;
}

bool purse_get_topup(const CalypsoTicketing* card, PurseEntry* entry) {
    const uint8_t* log = card->topup;
    entry->balance = purse_get_signed(&log[5], 3);
    entry->amount = purse_get_signed(&log[8], 3);
    entry->number = calypso_get_bits(&log[20], 0, 16);
    return purse_get_time(&log[0], &log[11], entry);
}

bool purse_get_payment(const CalypsoTicketing* card, size_t index, PurseEntry* entry) {
    const uint8_t* log = card->payments[index];
    entry->amount = purse_get_signed(&log[0], 2);
    entry->balance = purse_get_signed(&log[14], 3);
    entry->number = calypso_get_bits(&log[17], 0, 16);
    return purse_get_time(&log[2], &log[4], entry);
}

void purse_add_money(FuriString* text, const char* label, const char* currency, int32_t amount) {
    furi_string_cat_printf(text, "%s: %s%s", label, amount < 0 ? "-" : "", currency);
    if(amount < 0) amount = -amount;
    if(currency[0]) {
        furi_string_cat_printf(text, "%ld.%02ld\n", amount / 100, amount % 100);
    } else {
        furi_string_cat_printf(text, "%ld\n", amount);
    }
}

void purse_add_balance(FuriString* text, const CalypsoTicketing* card, const char* currency) {
    // All entries are counted together: the last one of either log knows the balance
    PurseEntry topup, payment;
    bool has_topup = purse_get_topup(card, &topup);
    bool has_payment = purse_get_payment(card, 0, &payment);
    if(!has_topup && !has_payment) return;

    bool was_topup = !has_payment || (has_topup && topup.number > payment.number);
    purse_add_money(text, "*Balance", currency, was_topup ? topup.balance : payment.balance);
}
