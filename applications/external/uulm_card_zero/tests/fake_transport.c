#include "fake_transport.h"

#include <string.h>

static bool fake_transport_transceive(
    void* context,
    const uint8_t* tx,
    size_t tx_len,
    uint8_t* rx,
    size_t rx_capacity,
    size_t* rx_len) {
    FakeTransport* fake = context;
    if(fake->next_step >= fake->step_count) {
        fake->unexpected_tx = true;
        return false;
    }

    const FakeTransportStep* step = &fake->steps[fake->next_step++];
    if(step->expected_tx_len != tx_len || memcmp(step->expected_tx, tx, tx_len) != 0) {
        fake->unexpected_tx = true;
        return false;
    }
    if(step->fail || step->rx_len > rx_capacity) return false;

    memcpy(rx, step->rx, step->rx_len);
    *rx_len = step->rx_len;
    return true;
}

void fake_transport_init(FakeTransport* fake) {
    memset(fake, 0, sizeof(*fake));
    fake->transport.transceive = fake_transport_transceive;
    fake->transport.context = fake;
}

static FakeTransportStep*
    fake_transport_add_step(FakeTransport* fake, const uint8_t* tx, size_t tx_len) {
    FakeTransportStep* step = &fake->steps[fake->step_count++];
    memcpy(step->expected_tx, tx, tx_len);
    step->expected_tx_len = tx_len;
    return step;
}

void fake_transport_expect(
    FakeTransport* fake,
    const uint8_t* tx,
    size_t tx_len,
    const uint8_t* rx,
    size_t rx_len) {
    FakeTransportStep* step = fake_transport_add_step(fake, tx, tx_len);
    memcpy(step->rx, rx, rx_len);
    step->rx_len = rx_len;
}

void fake_transport_expect_failure(FakeTransport* fake, const uint8_t* tx, size_t tx_len) {
    fake_transport_add_step(fake, tx, tx_len)->fail = true;
}

bool fake_transport_done(const FakeTransport* fake) {
    return !fake->unexpected_tx && fake->next_step == fake->step_count;
}
