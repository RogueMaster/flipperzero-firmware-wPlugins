/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_stream.h"
#include <string.h>

/* Ring copy and frame append run during capture: keep them fast even in a debug
 * FAP. Everything else runs after it and leaves its RAM to the capture ring. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O3")
#define SNIFF_COLD __attribute__((noinline, optimize("Os")))
#else
#define SNIFF_COLD
#endif

void sniff_copy_samples(uint8_t* to, const volatile uint8_t* from, size_t count) {
    /* The DMA ring is malloc-aligned. Avoid a byte load/store loop on the MCU;
     * memcpy cannot express volatile source accesses. Never read past count. */
    while(count && ((uintptr_t)from & 3U)) {
        *to++ = *from++;
        count--;
    }
    /* Eight straight word copies amortize loop/branch overhead. The volatile
     * source still has explicit loads, and constant memcpy stores support any
     * destination alignment without aliasing casts. No speculative overread. */
    while(count >= 32U) {
        uint32_t word;
        word = *(const volatile uint32_t*)(const volatile void*)(from + 0);
        memcpy(to + 0, &word, 4);
        word = *(const volatile uint32_t*)(const volatile void*)(from + 4);
        memcpy(to + 4, &word, 4);
        word = *(const volatile uint32_t*)(const volatile void*)(from + 8);
        memcpy(to + 8, &word, 4);
        word = *(const volatile uint32_t*)(const volatile void*)(from + 12);
        memcpy(to + 12, &word, 4);
        word = *(const volatile uint32_t*)(const volatile void*)(from + 16);
        memcpy(to + 16, &word, 4);
        word = *(const volatile uint32_t*)(const volatile void*)(from + 20);
        memcpy(to + 20, &word, 4);
        word = *(const volatile uint32_t*)(const volatile void*)(from + 24);
        memcpy(to + 24, &word, 4);
        word = *(const volatile uint32_t*)(const volatile void*)(from + 28);
        memcpy(to + 28, &word, 4);
        from += 32U;
        to += 32U;
        count -= 32U;
    }
    while(count >= 4) {
        const uint32_t word = *(const volatile uint32_t*)(const volatile void*)from;
        memcpy(to, &word, sizeof(word));
        from += 4;
        to += 4;
        count -= 4;
    }
    while(count--)
        *to++ = *from++;
}

static uint16_t get16(const uint8_t* p) {
    return (uint16_t)p[0] | (uint16_t)p[1] << 8;
}

static void put16(uint8_t* p, uint16_t v) {
    p[0] = v;
    p[1] = v >> 8;
}

static uint16_t parity_count(const uint8_t* p, size_t size) {
    uint16_t count = 0;
    for(size_t i = 0; i < (size + 7U) / 8U; i++) {
        uint8_t v = p[i];
        if(i == size / 8U && size % 8U) v &= (1U << (size % 8U)) - 1U;
        v = (v & 0x55U) + ((v >> 1) & 0x55U);
        v = (v & 0x33U) + ((v >> 2) & 0x33U);
        count += (v + (v >> 4)) & 0x0FU;
    }
    return count;
}

uint16_t sniff_log_free(const SniffLog* log) {
    if(log->count > SNIFF_LOG_FRAMES || log->used > SNIFF_LOG_BYTES - log->count * SNIFF_LOG_INDEX)
        return 0;
    return SNIFF_LOG_BYTES - log->used - log->count * SNIFF_LOG_INDEX;
}

typedef struct {
    uint64_t start;
    uint32_t duration;
    uint16_t bits;
    uint16_t size;
    uint8_t flags;
    const uint8_t* payload;
    const uint8_t* parity;
} LogView;

static bool log_view(const SniffLog* log, size_t i, LogView* view) {
    if(i >= log->count || log->count > SNIFF_LOG_FRAMES ||
       log->used > SNIFF_LOG_BYTES - log->count * SNIFF_LOG_INDEX)
        return false;
    const uint16_t offset = get16(log->data + SNIFF_LOG_BYTES - (i + 1U) * SNIFF_LOG_INDEX);
    const uint16_t end = i + 1U < log->count ?
                             get16(log->data + SNIFF_LOG_BYTES - (i + 2U) * SNIFF_LOG_INDEX) :
                             log->used;
    if(end > log->used || (size_t)offset + SNIFF_LOG_HEADER > end) return false;
    const uint8_t* p = log->data + offset;
    view->flags = p[0];
    view->start = 0;
    for(size_t k = 0; k < 8; k++)
        view->start |= (uint64_t)p[1 + k] << (8U * k);
    view->duration = (uint32_t)get16(p + 9) | (uint32_t)get16(p + 11) << 16;
    view->bits = get16(p + 13);
    view->size = (view->bits + 7U) / 8U;
    const size_t parity_bytes = p[0] & 0x80U ? (view->size + 7U) / 8U : 0;
    if(view->size > SNIFF_LONG_FRAME_BYTES ||
       (size_t)offset + SNIFF_LOG_HEADER + view->size + parity_bytes != end || (p[0] & 3U) == 3U ||
       ((p[0] >> 3) & 3U) > SniffIntegrityDiff || ((p[0] >> 5) & 3U) > SniffIntegrityDiff ||
       view->start > UINT64_MAX - view->duration)
        return false;
    if(!(p[0] & 3U) && (p[0] || view->size || view->duration)) return false;
    if((p[0] & 3U) && !view->size) return false;
    view->payload = p + SNIFF_LOG_HEADER;
    view->parity = parity_bytes ? view->payload + view->size : NULL;
    return true;
}

bool sniff_log_append_data(SniffLog* log, const SniffLogView* f) {
    if(f->size > SNIFF_LONG_FRAME_BYTES || f->size != (f->bits + 7U) / 8U ||
       (unsigned)f->crc > SniffIntegrityDiff || (unsigned)f->bcc > SniffIntegrityDiff ||
       (f->direction != 'R' && f->direction != 'C' && f->direction != '!') || f->end < f->start ||
       f->end - f->start > UINT32_MAX ||
       (f->parity_bad ? parity_count(f->parity_bad, f->size) : 0) != f->parity_errors ||
       (f->size && !f->data))
        return false;
    if(f->direction == '!' ? (f->size || f->start != f->end || f->truncated || f->crc || f->bcc) :
                             !f->size)
        return false;
    if(log->full) return false;
    const size_t parity_bytes = f->parity_errors ? (f->size + 7U) / 8U : 0;
    const size_t record_bytes = SNIFF_LOG_HEADER + f->size + parity_bytes;
    if(record_bytes + SNIFF_LOG_INDEX > sniff_log_free(log)) {
        log->full = true;
        return false;
    }
    uint8_t* p = log->data + log->used;
    p[0] = (f->direction == 'R' ? 1U :
            f->direction == 'C' ? 2U :
                                  0U) |
           (f->truncated ? 4U : 0U) | ((unsigned)f->crc << 3) | ((unsigned)f->bcc << 5) |
           (parity_bytes ? 0x80U : 0U);
    for(size_t k = 0; k < 8; k++)
        p[1 + k] = f->start >> (8U * k);
    const uint32_t duration = f->end - f->start;
    put16(p + 9, duration);
    put16(p + 11, duration >> 16);
    put16(p + 13, f->bits);
    if(f->size) memmove(p + SNIFF_LOG_HEADER, f->data, f->size);
    if(parity_bytes) {
        uint8_t* parity = p + SNIFF_LOG_HEADER + f->size;
        memmove(parity, f->parity_bad, parity_bytes);
        if(f->size % 8U) parity[parity_bytes - 1] &= (1U << (f->size % 8U)) - 1U;
    }
    put16(log->data + SNIFF_LOG_BYTES - (log->count + 1U) * SNIFF_LOG_INDEX, log->used);
    log->used += record_bytes;
    log->payload_bytes += f->size;
    log->count++;
    if(f->direction == 'R')
        log->readers++;
    else if(f->direction == 'C')
        log->cards++;
    if(sniff_log_free(log) < SNIFF_LOG_HEADER + SNIFF_LOG_INDEX) log->full = true;
    return true;
}

SNIFF_COLD bool sniff_log_get(const SniffLog* log, size_t i, SniffLogView* v) {
    memset(v, 0, sizeof(*v));
    LogView p;
    if(!log_view(log, i, &p)) return false;
    v->start = p.start;
    v->end = p.start + p.duration;
    v->size = p.size;
    v->bits = p.bits;
    v->direction = (p.flags & 3U) == 1U ? 'R' : (p.flags & 3U) == 2U ? 'C' : '!';
    v->truncated = p.flags & 4U;
    v->crc = (p.flags >> 3) & 3U;
    v->bcc = (p.flags >> 5) & 3U;
    v->data = p.payload;
    v->parity_bad = p.parity;
    v->parity_errors = p.parity ? parity_count(p.parity, p.size) : 0;
    return true;
}

SNIFF_COLD void sniff_log_mark(SniffLog* log, size_t i, SniffIntegrity crc, SniffIntegrity bcc) {
    if(i >= log->count) return;
    const uint16_t at = get16(log->data + SNIFF_LOG_BYTES - (i + 1U) * SNIFF_LOG_INDEX);
    log->data[at] = (log->data[at] & ~0x78U) | (unsigned)crc << 3 | (unsigned)bcc << 5;
}
