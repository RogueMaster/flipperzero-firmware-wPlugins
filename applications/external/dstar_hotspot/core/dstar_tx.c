#include "dstar_tx.h"

#include <string.h>

#define TAIL_BITS 16u

void dstar_tx_init(DStarTx* tx) {
    memset(tx, 0, sizeof(*tx));
    tx->state = DStarTxIdle;
    tx->pending = -1;
    dstar_tx_set_preamble_ms(tx, 100);
}

void dstar_tx_set_preamble_ms(DStarTx* tx, unsigned ms) {
    unsigned bits = ms * DSTAR_BIT_RATE / 1000u;
    if(bits < 64) bits = 64;
    if(bits > 2400) bits = 2400; // 500 ms
    tx->preamble_bits = bits & ~1u; // whole 10 pairs
}

static inline uint32_t queued(const DStarTx* tx) {
    uint32_t n = tx->head - tx->tail;
    __atomic_signal_fence(__ATOMIC_SEQ_CST); // read items only after seeing them published
    return n;
}

static inline const DStarTxItem* peek(const DStarTx* tx, uint32_t k) {
    return &tx->q[(tx->tail + k) % DSTAR_TX_QUEUE];
}

unsigned dstar_tx_queued(const DStarTx* tx) {
    return queued(tx);
}

unsigned dstar_tx_space(const DStarTx* tx) {
    return DSTAR_TX_QUEUE - queued(tx);
}

static bool push(DStarTx* tx, uint8_t type, const uint8_t* data, size_t n) {
    if(queued(tx) >= DSTAR_TX_QUEUE) {
        tx->dropped++;
        return false;
    }
    DStarTxItem* it = &tx->q[tx->head % DSTAR_TX_QUEUE];
    it->type = type;
    if(n) memcpy(it->data, data, n);
    __atomic_signal_fence(__ATOMIC_SEQ_CST); // the item is written before it is published
    tx->head++;
    return true;
}

bool dstar_tx_push_header(DStarTx* tx, const uint8_t header[DSTAR_HEADER_LEN]) {
    // A header while one is open ends the open one (the host skipped its end).
    if(tx->open) push(tx, DStarItemEnd, NULL, 0);
    if(!push(tx, DStarItemHeader, header, DSTAR_HEADER_LEN)) return false;
    tx->open = true;
    return true;
}

bool dstar_tx_push_frame(DStarTx* tx, const uint8_t frame[DSTAR_FRAME_LEN]) {
    if(!tx->open) {
        tx->dropped++;
        return false;
    }
    return push(tx, DStarItemFrame, frame, DSTAR_FRAME_LEN);
}

void dstar_tx_push_eot(DStarTx* tx) {
    if(!tx->open) return;
    if(push(tx, DStarItemEnd, NULL, 0)) tx->open = false;
}

bool dstar_tx_pending(const DStarTx* tx) {
    return queued(tx) > 0 && peek(tx, 0)->type == DStarItemHeader;
}

bool dstar_tx_ready(const DStarTx* tx, unsigned prebuffer) {
    if(dstar_tx_active(tx) || !dstar_tx_pending(tx)) return false;
    uint32_t n = queued(tx), frames = 0;
    for(uint32_t k = 1; k < n; k++) {
        uint8_t t = peek(tx, k)->type;
        if(t != DStarItemFrame) return true; // its end (or the next header) is queued
        if(++frames >= prebuffer) return true;
    }
    return false;
}

void dstar_tx_abort(DStarTx* tx) {
    tx->state = DStarTxIdle;
    tx->tail = tx->head;
    tx->open = false;
    tx->pending = -1;
}

void dstar_tx_drop_stale(DStarTx* tx) {
    if(dstar_tx_active(tx)) return;
    while(queued(tx) > 0 && peek(tx, 0)->type != DStarItemHeader)
        tx->tail++;
}

bool dstar_tx_begin(DStarTx* tx) {
    if(!dstar_tx_pending(tx)) return false;
    dstar_header_encode(peek(tx, 0)->data, tx->header_bits);
    tx->tail++;
    tx->pos = 0;
    tx->slot = 0;
    tx->fill_run = 0;
    tx->fill_debt = 0;
    tx->last = false;
    tx->bit_index = 0;
    tx->pending = -1;
    tx->transmissions++;
    tx->state = DStarTxPreamble;
    return true;
}

// Load the next frame to send. As Icom radios and repeaters do it, a
// transmission ends with a voice frame whose slow data is replaced by the end
// pattern (seen on air: the end pattern starts 72 bits into a frame), so the
// last frame is marked and only its voice part is sent.
static void load_frame(DStarTx* tx) {
    // After an underrun the host's frames are late by the silence sent meanwhile. When
    // they then arrive in a burst (more than one waiting), skip that many: the stream is
    // back in step with the air (the resync stays every 21 frames) and the delay is gone.
    while(tx->fill_debt && queued(tx) > 1 && peek(tx, 0)->type == DStarItemFrame &&
          peek(tx, 1)->type == DStarItemFrame) {
        tx->tail++;
        tx->fill_debt--;
        tx->late_dropped++;
    }
    if(queued(tx) > 0 && peek(tx, 0)->type == DStarItemFrame) {
        memcpy(tx->frame, peek(tx, 0)->data, DSTAR_FRAME_LEN);
        tx->tail++;
        // The host's resync frames set the slot count (and settle any remaining lateness).
        if(memcmp(tx->frame + 9, dstar_resync_bytes, 3) == 0) {
            tx->slot = 0;
            tx->fill_debt = 0;
        }
        tx->fill_run = 0;
        tx->frames_sent++;
        // Last if its end (or a following header) is next.
        tx->last = queued(tx) > 0 && peek(tx, 0)->type != DStarItemFrame;
        if(tx->last && peek(tx, 0)->type == DStarItemEnd) tx->tail++;
        return;
    }
    // No frame queued: silence. If the end is next (or the host went away), a
    // silence voice frame comes before the end pattern.
    bool end_next = queued(tx) > 0; // an End or the next Header
    if(end_next && peek(tx, 0)->type == DStarItemEnd) tx->tail++;
    memcpy(tx->frame, dstar_silence_frame, DSTAR_FRAME_LEN);
    if(tx->slot == 0) memcpy(tx->frame + 9, dstar_resync_bytes, 3);
    tx->last = end_next || ++tx->fill_run >= DSTAR_TX_MAX_FILL;
    if(!tx->last) tx->fill_debt++;
    tx->fill_frames++;
}

bool dstar_tx_next_bit(DStarTx* tx, uint8_t* bit) {
    for(;;) {
        switch(tx->state) {
        case DStarTxIdle:
        case DStarTxDone:
            return false;
        case DStarTxPreamble:
            if(tx->pos < tx->preamble_bits) {
                *bit = (tx->pos++ & 1) ? 0 : 1; // 1010...
                return true;
            }
            tx->state = DStarTxSync;
            tx->pos = 0;
            break;
        case DStarTxSync:
            if(tx->pos < DSTAR_FRAME_SYNC_BITS) {
                *bit = (DSTAR_FRAME_SYNC >> (DSTAR_FRAME_SYNC_BITS - 1 - tx->pos++)) & 1;
                return true;
            }
            tx->state = DStarTxHeader;
            tx->pos = 0;
            break;
        case DStarTxHeader:
            if(tx->pos < DSTAR_HEADER_CODED) {
                *bit = tx->header_bits[tx->pos++];
                return true;
            }
            tx->state = DStarTxFrames;
            tx->pos = DSTAR_FRAME_BITS; // load a frame next
            break;
        case DStarTxFrames:
            if(tx->pos == DSTAR_VOICE_BITS && tx->last) {
                tx->state = DStarTxEnd;
                tx->pos = 0;
                break;
            }
            if(tx->pos < DSTAR_FRAME_BITS) {
                *bit = (tx->frame[tx->pos >> 3] >> (tx->pos & 7)) & 1;
                tx->pos++;
                if(tx->pos == DSTAR_FRAME_BITS) tx->slot = (tx->slot + 1) % DSTAR_SUPERFRAME;
                return true;
            }
            load_frame(tx);
            tx->pos = 0;
            break;
        case DStarTxEnd:
            if(tx->pos < DSTAR_END_BITS) {
                *bit = (DSTAR_END >> (DSTAR_END_BITS - 1 - tx->pos++)) & 1;
                return true;
            }
            tx->state = DStarTxTail;
            tx->pos = 0;
            break;
        case DStarTxTail:
            if(tx->pos < TAIL_BITS) {
                *bit = (tx->pos++ & 1) ? 0 : 1; // 1010... after the end pattern's final 0
                return true;
            }
            tx->state = DStarTxDone;
            return false;
        }
    }
}

bool dstar_tx_next_run(DStarTx* tx, bool* level, uint32_t* duration_us) {
    uint8_t b;
    if(tx->pending >= 0) {
        b = (uint8_t)tx->pending;
        tx->pending = -1;
    } else if(!dstar_tx_next_bit(tx, &b)) {
        return false;
    }
    uint64_t start = tx->bit_index;
    uint64_t end = start + 1;
    uint8_t nb;
    while(dstar_tx_next_bit(tx, &nb)) {
        if(nb != b) {
            tx->pending = nb;
            break;
        }
        end++;
    }
    tx->bit_index = end;
    // Edge times rounded from the exact 1/4800 s grid.
    uint64_t t0 = (start * 1000000u + DSTAR_BIT_RATE / 2) / DSTAR_BIT_RATE;
    uint64_t t1 = (end * 1000000u + DSTAR_BIT_RATE / 2) / DSTAR_BIT_RATE;
    *level = (b ^ tx->invert) != 0;
    *duration_us = (uint32_t)(t1 - t0);
    return true;
}

void dstar_build_message_frame(uint8_t f[DSTAR_FRAME_LEN], unsigned index, const char* msg) {
    memcpy(f, dstar_silence_frame, 9);
    unsigned slot = index % DSTAR_SUPERFRAME;
    if(slot == 0) {
        memcpy(f + 9, dstar_resync_bytes, 3);
        return;
    }
    // Slow-data pairs: slots 1+2 carry block 0x40 + 5 characters, ... four
    // blocks in slots 1-8 make the 20-character message; the rest is filler.
    unsigned pair = (slot - 1) / 2, half = (slot - 1) % 2;
    uint8_t blk[6] = {0x66, 0x66, 0x66, 0x66, 0x66, 0x66};
    if(msg && pair < 4) {
        size_t len = 0;
        while(len < 20 && msg[len])
            len++;
        blk[0] = (uint8_t)(0x40 + pair);
        for(unsigned k = 0; k < 5; k++) {
            size_t i = pair * 5 + k;
            blk[1 + k] = (uint8_t)(i < len ? msg[i] : ' ');
        }
    }
    for(unsigned k = 0; k < 3; k++)
        f[9 + k] = blk[half * 3 + k] ^ dstar_slow_scrambler[k];
}
