#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Port through which the DESFire client talks to a card.
 *
 * The client only knows how to build and interpret ISO 7816-4 wrapped DESFire
 * commands. How the bytes reach the card (Flipper NFC poller, a test double,
 * ...) is up to the implementation behind this interface.
 */
typedef struct {
    /**
     * @brief Send one APDU and receive the card's answer.
     *
     * @param context     implementation specific context
     * @param tx          APDU to send
     * @param tx_len      length of tx in bytes
     * @param rx          buffer for the response (data followed by SW1 SW2)
     * @param rx_capacity size of rx in bytes
     * @param rx_len      receives the number of bytes written to rx
     * @return false if the exchange failed below the APDU level, e.g. the card
     *         left the field or did not answer in time
     */
    bool (*transceive)(
        void* context,
        const uint8_t* tx,
        size_t tx_len,
        uint8_t* rx,
        size_t rx_capacity,
        size_t* rx_len);
    void* context;
} DesfireTransport;

#ifdef __cplusplus
}
#endif
