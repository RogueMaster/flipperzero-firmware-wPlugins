#include "ticketing.h"

/* The purse of Calypso ("stored value"). How its two logs are written comes from the Keyple library of
 * the Calypso Networks Association, and was compared with three cards of Mexico City that are
 * attached to an issue of Metrodroid */

static int32_t purse_get_signed(const uint8_t* data, size_t size) {
    int32_t value = calypso_get_bits(data, 0, size * 8);
    return (data[0] & 0x80) ? value - (1 << (size * 8)) : value;
}

bool purse_get_entry(const CalypsoTicketing* card, size_t index, PurseEntry* entry) {
    const uint8_t* log;
    const uint8_t* date;
    const uint8_t* time;
    if(index == 0) {
        log = card->topup;
        date = &log[0];
        time = &log[11];
        entry->balance = purse_get_signed(&log[5], 3);
        entry->amount = purse_get_signed(&log[8], 3);
        entry->number = calypso_get_bits(&log[20], 0, 16);
    } else {
        log = card->payments[index - 1];
        date = &log[2];
        time = &log[4];
        entry->amount = purse_get_signed(&log[0], 2);
        entry->balance = purse_get_signed(&log[14], 3);
        entry->number = calypso_get_bits(&log[17], 0, 16);
    }
    uint32_t days = calypso_get_bits(date, 0, 16);
    entry->minutes = days * 24 * 60 + calypso_get_bits(time, 0, 16);
    return days != 0;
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

void purse_add_entry(FuriString* text, size_t index, const PurseEntry* entry, const char* currency) {
    if(index == 0) {
        purse_add_money(text, "Amount", currency, entry->amount);
    } else {
        // A payment that was cancelled gives the money back
        const char* label = entry->amount > 0 ? "Refund" : "Amount";
        purse_add_money(text, label, currency, abs(entry->amount));
    }
    purse_add_money(text, "Balance", currency, entry->balance);
}

void purse_add_balance(FuriString* text, const CalypsoTicketing* card, const char* currency) {
    // All entries are counted together: the last one of either log knows the balance
    PurseEntry topup, payment;
    bool has_topup = purse_get_entry(card, 0, &topup);
    bool has_payment = purse_get_entry(card, 1, &payment);
    if(!has_topup && !has_payment) return;

    bool was_topup = !has_payment || (has_topup && topup.number > payment.number);
    purse_add_money(text, "*Balance", currency, was_topup ? topup.balance : payment.balance);
}
