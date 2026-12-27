#include "cepas_read.h"

#include <string.h>

#define LINK_RETRIES     2
#define GET_RESPONSE_MAX 4

/* Records per page: a reply over 120 bytes may need a second NFC frame and get lost. */
#define HISTORY_PAGE 7

typedef struct {
    CepasTransceive transceive;
    void* context;
    uint8_t data[CEPAS_PURSE_MAX_LEN];
    size_t len;
    uint16_t sw;
} Session;

static CepasLinkStatus transmit(Session* s, const uint8_t* cmd, size_t cmd_len) {
    CepasLinkStatus link = CepasLinkRetry;
    for(int attempt = 0; attempt <= LINK_RETRIES && link == CepasLinkRetry; attempt++) {
        const uint8_t* resp = NULL;
        size_t resp_len = 0;
        link = s->transceive(s->context, cmd, cmd_len, &resp, &resp_len);
        if(link != CepasLinkOk) continue;
        if(resp_len < 2) {
            link = CepasLinkRetry;
            continue;
        }
        size_t n = resp_len - 2;
        s->sw = (uint16_t)((resp[n] << 8) | resp[n + 1]);
        if(n > sizeof(s->data) - s->len) n = sizeof(s->data) - s->len;
        memcpy(&s->data[s->len], resp, n);
        s->len += n;
    }
    return link;
}

static CepasLinkStatus exchange(Session* s, const uint8_t* cmd, size_t cmd_len) {
    s->len = 0;
    CepasLinkStatus link = transmit(s, cmd, cmd_len);

    if(link == CepasLinkOk && (s->sw >> 8) == 0x6C) {
        uint8_t retry[8];
        bool no_le = cmd_len == 4 || (cmd_len == 6 && cmd[1] == 0x32 && cmd[4] == 1);
        size_t le_pos = no_le ? cmd_len : cmd_len - 1;
        memcpy(retry, cmd, le_pos);
        retry[le_pos] = (uint8_t)s->sw;
        s->len = 0;
        link = transmit(s, retry, le_pos + 1);
    }

    for(int i = 0; link == CepasLinkOk && (s->sw >> 8) == 0x61; i++) {
        if(i == GET_RESPONSE_MAX) return CepasLinkFailed;
        const uint8_t get_response[] = {0x00, 0xC0, 0x00, 0x00, (uint8_t)s->sw};
        link = transmit(s, get_response, sizeof(get_response));
    }
    return link;
}

static CepasReadStatus link_error(CepasLinkStatus link) {
    return link == CepasLinkCardLost ? CepasReadCardLost : CepasReadNoAnswer;
}

/* NETS cards name themselves "NEST-CEPAS" in the SELECT reply. */
static bool names_nets(const Session* s) {
    for(size_t i = 0; i + 4 <= s->len; i++) {
        if(memcmp(&s->data[i], "NEST", 4) == 0 || memcmp(&s->data[i], "NETS", 4) == 0) return true;
    }
    return false;
}

static CepasReadStatus read_purse(Session* s, bool selected, CepasCard* card) {
    static const uint8_t cmd[] = {0x90, 0x32, CEPAS_PURSE_ID, 0x00, 0x00, 0x00};
    static const uint8_t cmd_lens[] = {5, 6, 4};

    for(size_t i = 0; i < sizeof(cmd_lens); i++) {
        CepasLinkStatus link = exchange(s, cmd, cmd_lens[i]);
        if(link != CepasLinkOk) return link_error(link);
        if(s->sw != 0x6700) break;
    }
    if(s->sw != 0x9000 || s->len == 0) return selected ? CepasReadRefused : CepasReadNotCepas;
    memcpy(card->raw_purse, s->data, s->len);
    card->raw_purse_len = s->len;
    return cepas_card_decode(card) ? CepasReadOk : CepasReadBadData;
}

static void read_history(Session* s, CepasCard* card) {
    size_t want = cepas_log_size(&card->purse);
    size_t read = 0;
    enum {
        HistorySized,
        HistoryAnyLength,
        HistoryWithoutLe
    } request = HistorySized;

    while(read < want) {
        size_t ask = want - read < HISTORY_PAGE ? want - read : HISTORY_PAGE;
        uint8_t le = request == HistorySized ? ask * CEPAS_TXN_SIZE : 0;
        const uint8_t cmd[] = {0x90, 0x32, CEPAS_PURSE_ID, 0x00, 0x01, (uint8_t)read, le};
        size_t cmd_len = request == HistoryWithoutLe ? sizeof(cmd) - 1 : sizeof(cmd);
        if(exchange(s, cmd, cmd_len) != CepasLinkOk) break;
        if(s->sw == 0x6700 && request != HistoryWithoutLe) {
            request = request == HistorySized ? HistoryAnyLength : HistoryWithoutLe;
            continue;
        }
        if(s->sw != 0x9000 || s->len == 0) break;

        size_t len = s->len - s->len % CEPAS_TXN_SIZE;
        size_t space = sizeof(card->raw_history) - card->raw_history_len;
        if(len > space) len = space;
        memcpy(&card->raw_history[card->raw_history_len], s->data, len);
        card->raw_history_len += len;
        read += s->len / CEPAS_TXN_SIZE;
        if(s->len % CEPAS_TXN_SIZE) break;
    }
    if(read < want) card->history = read ? CepasHistoryPartial : CepasHistoryMissing;
}

CepasReadStatus cepas_read_card(
    CepasTransceive transceive,
    void* context,
    CepasCard* card,
    uint16_t* purse_sw) {
    static const uint8_t select[] = {0x00, 0xA4, 0x00, 0x00, 0x02, 0x40, 0x00, 0x00};
    Session s = {.transceive = transceive, .context = context};
    memset(card, 0, sizeof(*card));

    CepasLinkStatus link = exchange(&s, select, sizeof(select));
    *purse_sw = s.sw;
    if(link != CepasLinkOk) return link_error(link);
    bool selected = s.sw == 0x9000;
    if(names_nets(&s)) card->issuer = CepasIssuerNets;

    CepasReadStatus status = read_purse(&s, selected, card);
    *purse_sw = s.sw;
    if(status != CepasReadOk) return status;

    read_history(&s, card);
    cepas_card_decode(card);
    return CepasReadOk;
}
