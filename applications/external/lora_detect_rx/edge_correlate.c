#include "edge_correlate.h"
#include "payload.h"
#include <string.h>

#define N LORA_PAYLOAD_SAMPLES
_Static_assert((N & (N - 1)) == 0, "cyclic correlation requires a power-of-two grid");

bool lora_edge_correlate(float* samples, const int32_t* prefix, unsigned template_count) {
    if(!samples || !prefix || !template_count) return false;
    uint16_t edges[64];
    unsigned count = 0;
    int first = samples[0] > 0 ? 1 : -1;
    int last = first;
    int32_t score = 0, slope = 0;
    for(unsigned i = 0; i < N; ++i) {
        int level = samples[i] > 0 ? 1 : -1;
        if(i && level != last) {
            if(count == 64) return false;
            edges[count++] = i;
        }
        last = level;
        int32_t value = prefix[i + 1] - prefix[i];
        unsigned next = (i + 1) & (N - 1);
        int32_t next_value = prefix[next + 1] - prefix[next];
        score += level * value;
        slope += level * (next_value - value);
    }
    /* score(x) = sum_i samples(i) * template(i+x). Its second difference
     * changes only when an edge of the shifted signal crosses a template
     * edge. Each crossing adds one impulse to the slope-change vector. */
    memset(samples, 0, N * sizeof(*samples));
    int wrap_delta = first - last;
    for(unsigned k = 0; k < N; ++k) {
        int32_t value = prefix[k + 1] - prefix[k];
        int32_t previous = prefix[((k + N - 1) & (N - 1)) + 1] - prefix[(k + N - 1) & (N - 1)];
        int32_t delta = value - previous;
        if(!delta) continue;
        if(wrap_delta) samples[(k + N - 1) & (N - 1)] -= delta * wrap_delta;
        int before = first;
        for(unsigned j = 0; j < count; ++j) {
            int change = -2 * before;
            samples[(k + N - edges[j] - 1) & (N - 1)] -= delta * change;
            before = -before;
        }
    }
    for(unsigned x = 0; x < N; ++x) {
        int32_t change = (int32_t)samples[x];
        samples[x] = (float)score / template_count;
        score += slope;
        slope += change;
    }
    return true;
}
