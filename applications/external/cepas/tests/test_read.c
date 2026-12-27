#include "../cepas_read.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c)                                        \
    do {                                                \
        if(!(c)) {                                      \
            printf("FAIL line %d: %s\n", __LINE__, #c); \
            fails++;                                    \
        }                                               \
    } while(0)

#define MAX_CMDS 300

typedef struct {
    size_t records;
    size_t page_max;
    size_t reply_max;
    int purse_len;
    uint16_t select_sw;
    uint16_t purse_sw;
    uint16_t history_sw;
    bool history_any_le;
    bool history_without_le;
    uint16_t overread_sw;
    size_t torn;
    bool exact_le;
    bool get_response;
    bool endless;
    int fault_at;
    int fault_count;
    CepasLinkStatus fault;

    uint8_t purse[95];
    uint8_t log[64 * 16];
    uint8_t cmds[MAX_CMDS][8];
    size_t cmd_lens[MAX_CMDS];
    int sent;
    uint8_t reply[258];
    uint8_t pending[256];
    size_t pending_len;
} Card;

static Card card_new(size_t records) {
    Card c = {
        .records = records,
        .page_max = 15,
        .reply_max = 256,
        .select_sw = 0x9000,
        .purse_sw = 0x9000,
        .fault_at = -1,
        .fault_count = 1,
    };
    c.purse[0] = 2;
    c.purse[3] = 0x04;
    c.purse[4] = 0xD2;
    memcpy(&c.purse[8], "\x10\x09\x12\x34\x56\x78\x90\x12", 8);
    c.purse[40] = (uint8_t)records;
    for(size_t i = 0; i < records; i++) {
        uint8_t* r = &c.log[i * 16];
        r[0] = 49;
        r[3] = (uint8_t)(i + 1);
        memcpy(&r[8], "BUS118  ", 8);
    }
    return c;
}

static CepasLinkStatus
    finish(Card* c, const void* data, size_t len, uint16_t sw, const uint8_t** resp, size_t* out) {
    if(len > c->reply_max) return CepasLinkRetry;
    if(len) memcpy(c->reply, data, len);
    c->reply[len] = sw >> 8;
    c->reply[len + 1] = (uint8_t)sw;
    *resp = c->reply;
    *out = len + 2;
    return CepasLinkOk;
}

static CepasLinkStatus deliver(
    Card* c,
    const uint8_t* data,
    size_t len,
    uint8_t le,
    const uint8_t** resp,
    size_t* out) {
    if(c->get_response) {
        memcpy(c->pending, data, len);
        c->pending_len = len;
        return finish(c, NULL, 0, 0x6100 | (uint8_t)len, resp, out);
    }
    if(c->exact_le && le != len) return finish(c, NULL, 0, 0x6C00 | (uint8_t)len, resp, out);
    if(le && len > le) len = le;
    return finish(c, data, len, 0x9000, resp, out);
}

static CepasLinkStatus
    transceive(void* context, const uint8_t* cmd, size_t len, const uint8_t** resp, size_t* out) {
    Card* c = context;
    int n = c->sent++;
    memcpy(c->cmds[n], cmd, len);
    c->cmd_lens[n] = len;
    if(c->fault_at >= 0 && n >= c->fault_at && n < c->fault_at + c->fault_count) return c->fault;

    if(cmd[1] == 0xA4) return finish(c, "NEST-CEPAS", 10, c->select_sw, resp, out);
    if(cmd[1] == 0xC0) {
        if(c->endless) return finish(c, "x", 1, 0x6101, resp, out);
        return finish(c, c->pending, c->pending_len, 0x9000, resp, out);
    }
    if(len < 6 || cmd[4] != 1) {
        bool exact = c->exact_le && cmd[len - 1] == sizeof(c->purse);
        if(c->purse_len && (int)len != c->purse_len && !exact)
            return finish(c, NULL, 0, 0x6700, resp, out);
        if(c->purse_sw != 0x9000) return finish(c, NULL, 0, c->purse_sw, resp, out);
        return deliver(c, c->purse, sizeof(c->purse), len > 4 ? cmd[len - 1] : 0, resp, out);
    }
    if(c->history_sw) return finish(c, NULL, 0, c->history_sw, resp, out);
    uint8_t le = len == 7 ? cmd[6] : 0;
    if((c->history_any_le && le != 0) || (c->history_without_le && len != 6))
        return finish(c, NULL, 0, 0x6700, resp, out);
    size_t first = cmd[5];
    if(first >= c->records) return finish(c, NULL, 0, 0x6A83, resp, out);
    size_t count = c->records - first;
    if(c->overread_sw && le > count * 16) return finish(c, NULL, 0, c->overread_sw, resp, out);
    if(count > c->page_max) count = c->page_max;
    return deliver(c, &c->log[first * 16], count * 16 - c->torn, le, resp, out);
}

static CepasReadStatus read(Card* c, CepasCard* card, uint16_t* sw) {
    return cepas_read_card(transceive, c, card, sw);
}

static bool sent(const Card* c, int n, const char* bytes, size_t len) {
    return n < c->sent && c->cmd_lens[n] == len && memcmp(c->cmds[n], bytes, len) == 0;
}
#define SENT(c, n, s) sent(&(c), n, s, sizeof(s) - 1)

int main(void) {
    CepasCard card;
    uint16_t sw = 0;

    Card c = card_new(30);
    c.reply_max = 120;
    CHECK(read(&c, &card, &sw) == CepasReadOk);
    CHECK(card.txn_count == 30 && card.history == CepasHistoryComplete);
    CHECK(card.purse.balance == 1234 && card.issuer == CepasIssuerEzLink);
    CHECK(
        card.raw_purse_len == sizeof(c.purse) &&
        !memcmp(card.raw_purse, c.purse, sizeof(c.purse)));
    CHECK(card.raw_history_len == 30 * 16 && !memcmp(card.raw_history, c.log, 30 * 16));
    for(size_t i = 0; i < 30; i++)
        CHECK(card.txns[i].amount == (int32_t)i + 1);
    CHECK(c.sent == 7);
    CHECK(SENT(c, 0, "\x00\xA4\x00\x00\x02\x40\x00\x00"));
    CHECK(SENT(c, 1, "\x90\x32\x03\x00\x00"));
    CHECK(SENT(c, 2, "\x90\x32\x03\x00\x01\x00\x70"));
    CHECK(SENT(c, 5, "\x90\x32\x03\x00\x01\x15\x70"));
    CHECK(SENT(c, 6, "\x90\x32\x03\x00\x01\x1C\x20"));

    static const uint16_t overread_sws[] = {0x6700, 0x6A83, 0x6A86, 0x6F00};
    for(size_t i = 0; i < 4; i++) {
        for(size_t records = 1; records <= CEPAS_MAX_TXNS; records++) {
            c = card_new(records);
            c.reply_max = 120;
            c.overread_sw = overread_sws[i];
            CHECK(read(&c, &card, &sw) == CepasReadOk);
            CHECK(card.txn_count == records && card.history == CepasHistoryComplete);
            CHECK(c.sent == 2 + (int)(records + 6) / 7);
        }
        c = card_new(28);
        c.purse[40] = 30;
        c.overread_sw = overread_sws[i];
        CHECK(read(&c, &card, &sw) == CepasReadOk);
        CHECK(card.txn_count == 28 && card.history == CepasHistoryPartial);
    }

    c = card_new(3);
    c.purse_len = 6;
    CHECK(read(&c, &card, &sw) == CepasReadOk && card.txn_count == 3 && c.sent == 4);
    CHECK(SENT(c, 2, "\x90\x32\x03\x00\x00\x00"));
    c = card_new(3);
    c.purse_len = 4;
    CHECK(read(&c, &card, &sw) == CepasReadOk && c.sent == 5);
    CHECK(SENT(c, 3, "\x90\x32\x03\x00"));
    c = card_new(3);
    c.purse_len = 99;
    CHECK(read(&c, &card, &sw) == CepasReadRefused && sw == 0x6700 && c.sent == 4);

    c = card_new(0);
    c.select_sw = 0x6A82;
    c.purse_sw = 0x6E00;
    CHECK(read(&c, &card, &sw) == CepasReadNotCepas && sw == 0x6E00 && c.sent == 2);
    c = card_new(0);
    c.purse_sw = 0x6A82;
    CHECK(read(&c, &card, &sw) == CepasReadRefused && sw == 0x6A82 && c.sent == 2);
    c = card_new(1);
    c.select_sw = 0x6A82;
    CHECK(read(&c, &card, &sw) == CepasReadOk && card.txn_count == 1);

    c = card_new(3);
    c.fault_at = 1;
    c.fault = CepasLinkRetry;
    CHECK(read(&c, &card, &sw) == CepasReadOk && card.txn_count == 3 && c.sent == 4);
    c = card_new(3);
    c.fault_at = 1;
    c.fault_count = 3;
    c.fault = CepasLinkRetry;
    CHECK(read(&c, &card, &sw) == CepasReadNoAnswer && c.sent == 4);
    c = card_new(3);
    c.fault_at = 1;
    c.fault = CepasLinkCardLost;
    CHECK(read(&c, &card, &sw) == CepasReadCardLost && c.sent == 2);
    c = card_new(3);
    c.fault_at = 0;
    c.fault = CepasLinkFailed;
    CHECK(read(&c, &card, &sw) == CepasReadNoAnswer && c.sent == 1);

    c = card_new(30);
    c.fault_at = 3;
    c.fault = CepasLinkCardLost;
    CHECK(read(&c, &card, &sw) == CepasReadOk);
    CHECK(card.txn_count == 7 && card.history == CepasHistoryPartial);
    c.sent = 0;
    c.fault_at = 2;
    CHECK(read(&c, &card, &sw) == CepasReadOk);
    CHECK(card.txn_count == 0 && card.history == CepasHistoryMissing);
    c = card_new(3);
    c.history_sw = 0x6985;
    CHECK(read(&c, &card, &sw) == CepasReadOk && card.history == CepasHistoryMissing);
    c = card_new(3);
    c.torn = 5;
    CHECK(read(&c, &card, &sw) == CepasReadOk);
    CHECK(card.txn_count == 2 && card.history == CepasHistoryPartial);

    c = card_new(0);
    CHECK(read(&c, &card, &sw) == CepasReadOk);
    CHECK(card.txn_count == 0 && card.history == CepasHistoryComplete);
    CHECK(c.sent == 2);
    c = card_new(9);
    c.purse[40] = 30;
    CHECK(read(&c, &card, &sw) == CepasReadOk);
    CHECK(card.txn_count == 9 && card.history == CepasHistoryPartial);
    c = card_new(9);
    memset(&c.log[16], 0x00, 16);
    memset(&c.log[128], 0xFF, 16);
    CHECK(read(&c, &card, &sw) == CepasReadOk);
    CHECK(card.txn_count == 7 && card.history == CepasHistoryComplete);
    CHECK(card.txns[1].amount == 3);
    c = card_new(50);
    CHECK(read(&c, &card, &sw) == CepasReadOk && card.txn_count == CEPAS_MAX_TXNS);

    c = card_new(20);
    c.page_max = 7;
    c.exact_le = true;
    CHECK(read(&c, &card, &sw) == CepasReadOk && card.txn_count == 20);
    CHECK(SENT(c, 2, "\x90\x32\x03\x00\x5F"));
    c = card_new(3);
    c.exact_le = true;
    c.purse_len = 4;
    CHECK(read(&c, &card, &sw) == CepasReadOk && SENT(c, 4, "\x90\x32\x03\x00\x5F"));
    c = card_new(20);
    c.get_response = true;
    CHECK(read(&c, &card, &sw) == CepasReadOk && card.txn_count == 20);
    CHECK(SENT(c, 2, "\x00\xC0\x00\x00\x5F"));
    c = card_new(3);
    c.get_response = c.endless = true;
    CHECK(read(&c, &card, &sw) == CepasReadNoAnswer && c.sent == 6);
    c = card_new(20);
    c.history_any_le = true;
    CHECK(read(&c, &card, &sw) == CepasReadOk);
    CHECK(card.txn_count == 20 && card.history == CepasHistoryComplete);
    CHECK(SENT(c, 3, "\x90\x32\x03\x00\x01\x00\x00"));
    c = card_new(20);
    c.history_without_le = true;
    CHECK(read(&c, &card, &sw) == CepasReadOk);
    CHECK(card.txn_count == 20 && card.history == CepasHistoryComplete);
    CHECK(SENT(c, 4, "\x90\x32\x03\x00\x01\x00"));

    c = card_new(0);
    c.purse[8] = 0x99;
    CHECK(read(&c, &card, &sw) == CepasReadOk && card.issuer == CepasIssuerNets);

    printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails != 0;
}
