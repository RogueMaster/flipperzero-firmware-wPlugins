#include "irs_signal.h"

#include <string.h>

bool irs_is_frame_gap(int32_t pulse) {
    return pulse <= -IRS_FRAME_GAP_MIN_US;
}

uint16_t irs_hold_repeats(uint16_t frames_per_press, uint16_t frames_seen) {
    const uint16_t sent_anyway = frames_per_press ? frames_per_press : 1;
    return frames_seen > sent_anyway ? frames_seen - sent_anyway : 0;
}

uint16_t irs_last_frame_start(const int32_t* pulses, uint16_t pulse_count) {
    uint16_t end = pulse_count;
    if(end > 0 && irs_is_frame_gap(pulses[end - 1])) end--;
    for(uint16_t index = end; index > 0; index--) {
        if(irs_is_frame_gap(pulses[index - 1])) return index;
    }
    return 0;
}

void irs_keep_pulses_from(IrsCapture* capture, uint16_t first) {
    if(first == 0) return;
    if(first >= capture->pulse_count) {
        capture->pulse_count = 0;
        return;
    }
    capture->pulse_count -= first;
    memmove(capture->pulses, &capture->pulses[first], capture->pulse_count * sizeof(int32_t));
}
