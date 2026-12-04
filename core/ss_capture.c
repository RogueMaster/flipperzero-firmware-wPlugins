#include "ss_capture.h"

static bool has_bits_above(uint64_t key, uint32_t bit_count) {
    return bit_count < SS_KEY_BITS_MAX && (key >> bit_count) != 0;
}

void ss_capture_set_key(SsCapture* capture, uint32_t reported_bits, uint64_t key) {
    const bool is_longer_than_key = reported_bits > SS_KEY_BITS_MAX;
    capture->key = key;
    capture->reported_bits = reported_bits;
    capture->key_is_partial = is_longer_than_key;
    capture->bit_count = (is_longer_than_key || has_bits_above(key, reported_bits)) ?
                             SS_KEY_BITS_MAX :
                             reported_bits;
}
