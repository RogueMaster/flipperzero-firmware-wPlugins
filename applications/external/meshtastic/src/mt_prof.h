// SPDX-License-Identifier: GPL-3.0-only
// Where the time goes, on the device: cycles from the Cortex-M4's DWT counter (which the
// firmware keeps running for its own delays), summed per section. Each section has one
// writer (the UART interrupt, the worker or the GUI thread); `mesh prof` reads them.
#pragma once

#include <furi.h>
#include <stm32wbxx.h>

// The profiler and `mesh prof` / `mesh mem` are for development: built only with MT_DEV=1
// (application.fam). Without it the hooks below compile to nothing.
#ifndef MT_DEV
#define MT_DEV 0
#endif

typedef enum {
    MtProfIsr, // UART interrupt: bytes into the stream buffer
    MtProfDrain, // worker: the stream buffer through the framer, frames included
    MtProfFrame, // worker: decoding one frame into the model
    MtProfCapture, // worker: the frame callback (capture to SD)
    MtProfStore, // worker: the node store
    MtProfChanged, // worker: the app's model-changed callback (alerts, views)
    MtProfDrawConnect,
    MtProfDrawMessages,
    MtProfDrawMessage,
    MtProfDrawNodes,
    MtProfDrawNode,
    MtProfDrawCanned,
    MtProfDrawAlarm,
    MtProfDrawSensors,
    MtProfDrawLockWait, // inside draw connect: waiting for the model
    MtProfPbDecode, // inside decode: nanopb on the FromRadio alone
    MtProfHandle, // inside decode: what is done with it, under the lock
    MtProfConnectCommit, // the home screen redrawn for a change (calls only)
    MtProfFrameReuse, // a draw that got the kept frame back (calls; the draw row has the cost)
    MtProfHTelemetry, // handle, by what came: a telemetry packet
    MtProfHPosition,
    MtProfHNodeInfoPkt, // a NODEINFO_APP packet
    MtProfHText, // a text (or detection sensor) message
    MtProfHOtherPkt, // any other packet
    MtProfHNodeInfo, // a node_info frame (the sync)
    MtProfHOther, // any other frame
    MtProfCount,
} MtProfId;

#if MT_DEV
typedef struct {
    uint32_t calls;
    uint32_t max;
    uint64_t cycles;
} MtProfSlot;

typedef struct {
    MtProfSlot slot[MtProfCount];
    uint32_t since; // tick of the last reset
    uint32_t wakes; // worker wake-ups
    uint32_t rx_dropped; // bytes the interrupt found no room for
    uint32_t rx_errors; // overrun, framing, noise or parity, as the UART reported them
    uint32_t rx_base; // the model's rx_bytes at the reset
} MtProf;

extern MtProf mt_prof;

static inline uint32_t mt_prof_start(void) {
    return DWT->CYCCNT;
}

static inline void mt_prof_end(MtProfId id, uint32_t start) {
    uint32_t c = DWT->CYCCNT - start;
    MtProfSlot* s = &mt_prof.slot[id];
    s->calls++;
    s->cycles += c;
    if(c > s->max) s->max = c;
}

void mt_prof_reset(void);
const char* mt_prof_name(MtProfId id);

// A counter of MtProf's, counted.
#define MT_PROF_COUNT(field, n) (mt_prof.field += (n))

#else

static inline uint32_t mt_prof_start(void) {
    return 0;
}

static inline void mt_prof_end(MtProfId id, uint32_t start) {
    UNUSED(id);
    UNUSED(start);
}

static inline void mt_prof_reset(void) {
}

#define MT_PROF_COUNT(field, n) \
    do {                        \
    } while(0)

#endif
