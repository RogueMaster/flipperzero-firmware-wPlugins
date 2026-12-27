#include "../cepas_text.h"

#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(cond)                                        \
    do {                                                   \
        if(!(cond)) {                                      \
            printf("FAIL line %d: %s\n", __LINE__, #cond); \
            fails++;                                       \
        }                                                  \
    } while(0)

static bool date_is(uint32_t wallclock, const char* expected) {
    char date[16], time[8], buf[32];
    cepas_format_date(wallclock, date, sizeof(date));
    cepas_format_time(wallclock, time, sizeof(time));
    snprintf(buf, sizeof(buf), "%s %s", date, time);
    if(strcmp(buf, expected) == 0) return true;
    printf("got '%s'\n", buf);
    return false;
}

static CepasCard sample_card(void) {
    static const uint8_t can[8] = {0x10, 0x00, 0x56, 0x78, 0x90, 0x12, 0x34, 0x56};
    static const uint8_t txn[CEPAS_TXN_SIZE] = {
        0x30,
        0xFF,
        0xFF,
        0x61,
        0x3A,
        0x1A,
        0xC1,
        0xF8,
        'J',
        'U',
        'R',
        '-',
        'O',
        'R',
        'C',
        ' ',
    };
    CepasCard card = {.uid = {0x01, 0x02, 0x03, 0x04}, .uid_len = 4};
    card.raw_purse_len = 62;
    card.raw_purse[0] = 2;
    card.raw_purse[1] = CEPAS_STATUS_ENABLED;
    card.raw_purse[3] = 0x04;
    card.raw_purse[4] = 0xCE;
    memcpy(&card.raw_purse[8], can, sizeof(can));
    card.raw_purse[24] = 0x32;
    card.raw_purse[25] = 0xC3;
    card.raw_purse[40] = 1;
    memcpy(&card.raw_purse[46], txn, sizeof(txn));
    memcpy(card.raw_history, txn, sizeof(txn));
    card.raw_history_len = sizeof(txn);
    return card;
}

int main(void) {
    CHECK(date_is(0, "1 Jan 1970 00:00"));
    CHECK(date_is(CEPAS_EPOCH_WALLCLOCK, "1 Jan 1995 00:00"));
    CHECK(date_is(951782399, "28 Feb 2000 23:59"));
    CHECK(date_is(951782400, "29 Feb 2000 00:00"));
    CHECK(date_is(951868800, "1 Mar 2000 00:00"));
    CHECK(date_is(1740787199, "28 Feb 2025 23:59"));
    CHECK(date_is(4107542400, "1 Mar 2100 00:00"));
    CHECK(date_is(UINT32_MAX, "7 Feb 2106 06:28"));

    CepasCard card = sample_card();
    CHECK(cepas_card_decode(&card));
    CHECK(card.issuer == CepasIssuerEzLink && card.txn_count == 1);

    char text[CEPAS_RAW_TEXT_SIZE];
    cepas_format_info(&card, false, "", text, CEPAS_INFO_SIZE);
    CHECK(strncmp(text, "\e#EZ-Link\nCAN:\n\e*1000 5678 9012 3456\n", 37) == 0);
    CHECK(strstr(text, "\nBalance: S$12.30\nPurse: enabled\nAuto-load: off\n"));
    CHECK(strstr(text, "\nExpires: 2030-07-31\nIssued: 1995-01-01\n"));
    CHECK(strstr(
        text, "\nHistory: 1 record\nLog records: 1\nLast: MRT -S$1.59\n2025-11-21 18:42\nUID:"));
    CHECK(strstr(text, "\nUID:\n\e*01 02 03 04\nCSN:\n\e*0000000000000000\n"));
    card.nfc_type = 'B';
    card.read_ms = 62;
    cepas_format_info(&card, false, "", text, CEPAS_INFO_SIZE);
    CHECK(strstr(text, "\nRead over Type B\nRead in 62 ms\nUID:"));
    card.read_ms = 1290;
    cepas_format_info(&card, false, "", text, CEPAS_INFO_SIZE);
    CHECK(strstr(text, "\nRead in 1.2s\n"));

    card.raw_purse[1] = CEPAS_STATUS_AUTOLOAD;
    card.raw_purse[6] = 0x13;
    card.raw_purse[7] = 0x88;
    card.history = CepasHistoryPartial;
    CHECK(cepas_card_decode(&card));
    cepas_format_info(&card, true, "2026-12-25 10:20:30", text, CEPAS_INFO_SIZE);
    CHECK(strstr(text, "\nSaved: 2026-12-25\nUID:"));
    CHECK(strstr(text, "\nPurse: disabled\nAuto-load: S$50.00\nExpired: 2030-07-31\n"));
    CHECK(strstr(text, "\nHistory: 1 (partial)\n"));

    cepas_format_raw(&card, text, sizeof(text));
    CHECK(strncmp(text, "Purse (62 bytes):\n0202 0004 CE00 1388\n1000 ", 43) == 0);
    CHECK(strstr(
        text,
        "\n\nHistory (16 bytes):\n30FF FF61 3A1A C1F8\n4A55 522D 4F52 4320\n\nUID:\n0102 0304\n"));
    card.history = CepasHistoryMissing;
    cepas_format_raw(&card, text, sizeof(text));
    CHECK(strstr(text, "\n\nHistory: not read\n\nUID:\n"));
    card.raw_purse[1] = 0;
    memset(&card.raw_purse[46], 0, 16);
    CHECK(cepas_card_decode(&card));
    cepas_format_info(&card, false, "", text, CEPAS_INFO_SIZE);
    CHECK(strstr(text, "\nAuto-load: off\n(amount S$50.00)\n"));
    CHECK(strstr(text, "\nLast: none\n"));
    CHECK(strstr(text, "\nHistory: not read\n"));

    CepasCard big = card;
    big.history = CepasHistoryPartial;
    big.uid_len = sizeof(big.uid);
    big.raw_purse_len = sizeof(big.raw_purse);
    big.raw_history_len = sizeof(big.raw_history);
    big.purse.balance = big.purse.autoload = big.purse.last_txn.amount = -8388608;
    big.purse.has_last_txn = true;
    big.nfc_type = 'B';
    big.read_ms = UINT32_MAX;
    char name[64];
    memset(name, 'W', sizeof(name));
    name[63] = '\0';
    cepas_format_raw(&big, text, sizeof(text));
    CHECK(strcmp(&text[strlen(text) - 5], "0000\n") == 0);
    cepas_format_info(&big, true, name, text, CEPAS_INFO_SIZE);
    CHECK(strcmp(&text[strlen(text) - 34], "Status byte: 0x00\nIssuer data: 0 B") == 0);
    cepas_format_info(&big, true, name, text, 40);
    CHECK(strlen(text) == 39);

    cepas_default_name(&card, 0, name, CEPAS_NAME_SIZE);
    CHECK(strcmp(name, "CEPAS_3456") == 0);
    cepas_default_name(&card, 12, name, CEPAS_NAME_SIZE);
    CHECK(strcmp(name, "CEPAS_3456_12") == 0);

    CHECK(!cepas_name_error("CEPAS_3456"));
    CHECK(!cepas_name_error("My card-2.old"));
    CHECK(cepas_name_error(""));
    CHECK(cepas_name_error("a/b"));
    CHECK(cepas_name_error("caf\xC3\xA9"));
    CHECK(cepas_name_error(".hidden"));
    CHECK(cepas_name_error("card "));

    printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails != 0;
}
