#pragma once

/*
 * Scripted DESFire transport for tests: each step names the APDU the client
 * must send and the bytes the "card" answers with.
 */

#include "desfire/desfire_transport.h"

#define FAKE_TRANSPORT_MAX_STEPS (16U)
#define FAKE_TRANSPORT_MAX_FRAME (64U)

typedef struct {
    uint8_t expected_tx[FAKE_TRANSPORT_MAX_FRAME];
    size_t expected_tx_len;
    uint8_t rx[FAKE_TRANSPORT_MAX_FRAME];
    size_t rx_len;
    bool fail; /**< Simulate a transport error (card removed). */
} FakeTransportStep;

typedef struct {
    FakeTransportStep steps[FAKE_TRANSPORT_MAX_STEPS];
    size_t step_count;
    size_t next_step;
    bool unexpected_tx; /**< Set when the client sent something not in the script. */
    DesfireTransport transport;
} FakeTransport;

void fake_transport_init(FakeTransport* fake);

/** Expect tx and answer with rx. Lengths are given as byte counts. */
void fake_transport_expect(
    FakeTransport* fake,
    const uint8_t* tx,
    size_t tx_len,
    const uint8_t* rx,
    size_t rx_len);

/** Expect tx and fail the exchange on transport level. */
void fake_transport_expect_failure(FakeTransport* fake, const uint8_t* tx, size_t tx_len);

/** True if every scripted step was consumed and nothing unexpected was sent. */
bool fake_transport_done(const FakeTransport* fake);

#define FAKE_EXPECT(fake, tx, rx) fake_transport_expect((fake), (tx), sizeof(tx), (rx), sizeof(rx))
