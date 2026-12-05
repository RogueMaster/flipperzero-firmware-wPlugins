#include "card_scanner.h"

#include <furi.h>
#include <nfc/nfc.h>
#include <nfc/nfc_poller.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a_poller.h>
#include <toolbox/bit_buffer.h>

#define TAG "CardScanner"

#define CARD_SCANNER_BUFFER_SIZE (256U)

struct CardScanner {
    Nfc* nfc;
    NfcPoller* poller; /**< Non-NULL while scanning. */
    BitBuffer* tx_buffer;
    BitBuffer* rx_buffer;

    /** Only valid inside the poller callback. */
    Iso14443_4aPoller* iso_poller;

    CampusCard* card;
    CardScannerCallback callback;
    void* context;
};

static bool card_scanner_transceive(
    void* context,
    const uint8_t* tx,
    size_t tx_len,
    uint8_t* rx,
    size_t rx_capacity,
    size_t* rx_len) {
    CardScanner* scanner = context;
    furi_check(scanner->iso_poller);

    bit_buffer_copy_bytes(scanner->tx_buffer, tx, tx_len);
    Iso14443_4aError error =
        iso14443_4a_poller_send_block(scanner->iso_poller, scanner->tx_buffer, scanner->rx_buffer);
    if(error != Iso14443_4aErrorNone) {
        FURI_LOG_D(TAG, "Exchange failed: %d", error);
        return false;
    }

    size_t received = bit_buffer_get_size_bytes(scanner->rx_buffer);
    if(received > rx_capacity) return false;

    bit_buffer_write_bytes(scanner->rx_buffer, rx, received);
    *rx_len = received;
    return true;
}

static NfcCommand card_scanner_poller_callback(NfcGenericEvent event, void* context) {
    CardScanner* scanner = context;
    furi_check(event.protocol == NfcProtocolIso14443_4a);

    const Iso14443_4aPollerEvent* poller_event = event.event_data;
    if(poller_event->type != Iso14443_4aPollerEventTypeReady) {
        /* Activation failed, e.g. the card was moved in too quickly: keep polling. */
        return NfcCommandContinue;
    }

    scanner->iso_poller = event.instance;
    const DesfireTransport transport = {
        .transceive = card_scanner_transceive,
        .context = scanner,
    };
    CampusCardReadResult result = campus_card_read(&transport, scanner->card);
    scanner->iso_poller = NULL;

    FURI_LOG_I(TAG, "Read finished: %d", result);
    scanner->callback(result, scanner->context);
    return NfcCommandStop;
}

CardScanner* card_scanner_alloc(void) {
    CardScanner* scanner = malloc(sizeof(CardScanner));
    scanner->nfc = nfc_alloc();
    scanner->poller = NULL;
    scanner->tx_buffer = bit_buffer_alloc(CARD_SCANNER_BUFFER_SIZE);
    scanner->rx_buffer = bit_buffer_alloc(CARD_SCANNER_BUFFER_SIZE);
    scanner->iso_poller = NULL;
    scanner->card = NULL;
    scanner->callback = NULL;
    scanner->context = NULL;
    return scanner;
}

void card_scanner_free(CardScanner* scanner) {
    furi_check(scanner);
    card_scanner_stop(scanner);

    bit_buffer_free(scanner->rx_buffer);
    bit_buffer_free(scanner->tx_buffer);
    nfc_free(scanner->nfc);
    free(scanner);
}

void card_scanner_start(
    CardScanner* scanner,
    CampusCard* card,
    CardScannerCallback callback,
    void* context) {
    furi_check(scanner);
    furi_check(card);
    furi_check(callback);
    furi_check(scanner->poller == NULL);

    scanner->card = card;
    scanner->callback = callback;
    scanner->context = context;

    scanner->poller = nfc_poller_alloc(scanner->nfc, NfcProtocolIso14443_4a);
    nfc_poller_start(scanner->poller, card_scanner_poller_callback, scanner);
}

void card_scanner_stop(CardScanner* scanner) {
    furi_check(scanner);
    if(scanner->poller == NULL) return;

    nfc_poller_stop(scanner->poller);
    nfc_poller_free(scanner->poller);
    scanner->poller = NULL;
}
