#include "rd_signal.h"

#include <string.h>

void rd_signal_reset(RdSignal* signal) {
    memset(signal, 0, sizeof(*signal));
}

uint16_t rd_signal_garbled_frames(const RdSignal* signal) {
    const uint16_t frames = signal->meter.frame_count;
    return frames > signal->decoded_frames ? frames - signal->decoded_frames : 0;
}
