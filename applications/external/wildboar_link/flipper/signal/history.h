#ifndef WILDBOAR_SIGNAL_HISTORY_H
#define WILDBOAR_SIGNAL_HISTORY_H

#include <stdbool.h>
#include <stdint.h>

enum {
    SignalHistoryCapacity = 60,
    SignalMissing = -129
};
typedef struct {
    uint32_t elapsed_ms;
    int16_t rssi;
} SignalSample;

typedef struct {
    SignalSample samples[SignalHistoryCapacity];
    uint8_t start, count;
    int16_t peak;
} SignalHistory;

typedef struct {
    int16_t minimum, maximum, average;
    uint8_t valid;
} SignalStats;

static inline void signal_history_push(SignalHistory* history, uint32_t elapsed_ms, int16_t rssi) {
    const unsigned pos = (history->start + history->count) % SignalHistoryCapacity;
    history->samples[pos] = (SignalSample){elapsed_ms, rssi};
    if(!history->count) history->peak = SignalMissing;
    if(rssi != SignalMissing && (history->peak == SignalMissing || rssi > history->peak)) {
        history->peak = rssi;
    }
    if(history->count == SignalHistoryCapacity) {
        history->start = (history->start + 1) % SignalHistoryCapacity;
    } else {
        ++history->count;
    }
}

static inline SignalSample signal_history_at(const SignalHistory* history, uint8_t pos) {
    return history->samples[(history->start + pos) % SignalHistoryCapacity];
}

static inline SignalStats signal_history_stats(const SignalHistory* history) {
    SignalStats stats = {SignalMissing, SignalMissing, SignalMissing, 0};
    int sum = 0;
    for(uint8_t i = 0; i < history->count; ++i) {
        const int16_t rssi = signal_history_at(history, i).rssi;
        if(rssi == SignalMissing) continue;
        if(!stats.valid || rssi < stats.minimum) stats.minimum = rssi;
        if(!stats.valid || rssi > stats.maximum) stats.maximum = rssi;
        ++stats.valid;
        sum += rssi;
    }
    if(stats.valid) stats.average = sum / stats.valid;
    return stats;
}
#endif
