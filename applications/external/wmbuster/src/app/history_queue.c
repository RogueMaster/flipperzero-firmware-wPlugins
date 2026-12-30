#include "history_queue.h"
#include "water_history.h"

void history_queue_mark(HistoryQueue* q, unsigned i, uint32_t ts) {
    q->at[i] = ts;
    q->marks |= 1u << i;
}

int history_queue_take(HistoryQueue* q, uint32_t now_ms) {
    if(q->failed && now_ms - q->failed_at >= HISTORY_RETRY_MS) q->failed = 0;
    for(uint32_t left; (left = q->marks & ~q->failed) != 0;) {
        const unsigned i = (unsigned)__builtin_ctz(left);
        const uint16_t day = WATER_HISTORY_DAY(q->at[i]);
        q->marks &= ~(1u << i);
        if(day >= WATER_HISTORY_FIRST_DAY && day != q->day[i]) return (int)i;
    }
    return -1;
}

void history_queue_done(HistoryQueue* q, unsigned i, uint32_t ts, bool ok, uint32_t now_ms) {
    if(ok) {
        q->day[i] = WATER_HISTORY_DAY(ts);
        return;
    }
    q->marks |= 1u << i;
    q->failed |= 1u << i;
    q->failed_at = now_ms;
}
