#pragma once

#include "card/campus_card.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Waits for a card in the NFC field and reads it.
 *
 * Adapts the Flipper NFC stack (ISO 14443-4A poller) to the DESFire transport
 * interface and runs campus_card_read() once a card has been activated.
 */
typedef struct CardScanner CardScanner;

/**
 * @brief Called once per scan with the outcome.
 *
 * Runs on the NFC worker thread: hand the result over to the GUI thread (e.g.
 * as a ViewDispatcher custom event) instead of touching the UI directly.
 */
typedef void (*CardScannerCallback)(CampusCardReadResult result, void* context);

/** Takes exclusive control of the NFC hardware until freed. */
CardScanner* card_scanner_alloc(void);

void card_scanner_free(CardScanner* scanner);

/**
 * @brief Start waiting for a card.
 *
 * @param scanner  scanner, must not be running
 * @param card     receives the card data; must stay valid until the callback ran
 *                 or card_scanner_stop() returned
 * @param callback invoked once with the result, after which scanning ends
 * @param context  passed to callback
 */
void card_scanner_start(
    CardScanner* scanner,
    CampusCard* card,
    CardScannerCallback callback,
    void* context);

/** Stop scanning. Safe to call when the scanner is not running. */
void card_scanner_stop(CardScanner* scanner);

#ifdef __cplusplus
}
#endif
