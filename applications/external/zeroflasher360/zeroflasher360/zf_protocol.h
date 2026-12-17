/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    ZfCheckNandRange = 0x100,
    ZfCheckEmmcRange,
    /* 0x102 is the legacy line-coding SMC workaround. Internal, never wire commands. */
    ZfReadNandBegin = 0x103,
    ZfReadEmmcBegin,
    ZfReadNext,
    ZfReadEnd,
    ZfProtocolError = 0x8000,
};

typedef struct {
    void* context;
    bool (*read)(void* context, void* data, size_t size);
    bool (*write)(void* context, const void* data, size_t size);
    /* Payload and reply sizes are bounded by the protocol dispatcher (528 maximum). */
    uint32_t (*command)(void* context, unsigned command, uint32_t argument, uint8_t data[528]);
    /* Optional owner of one complete single-write/erase reply. Streams bypass it. */
    bool (*write_command)(void* context, unsigned command, uint32_t argument, uint8_t data[528]);
    /* Optional owner of a complete validated read stream, including error framing. */
    bool (*read_stream)(void* context, unsigned command, uint32_t count);
} ZfProtocolIo;

/* One packed five-byte PicoFlasher v5 request. False requires draining to idle. */
bool zf_protocol_step(const ZfProtocolIo* io);
