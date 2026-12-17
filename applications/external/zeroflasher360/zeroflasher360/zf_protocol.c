/* SPDX-License-Identifier: GPL-2.0-only */
/* Wire behavior: PicoFlasher v5 src/flasher.c and xbox_{nand,emmc}.c. */
#include "zf_protocol.h"
#include <string.h>

static bool reply_word(const ZfProtocolIo* io, uint32_t value) {
    uint8_t bytes[] = {value, value >> 8, value >> 16, value >> 24};
    return io->write(io->context, bytes, sizeof(bytes));
}

static bool
    reply_page(const ZfProtocolIo* io, uint32_t status, const uint8_t* frame, size_t size) {
    return status ? reply_word(io, status) : io->write(io->context, frame, size + 4);
}

bool zf_protocol_step(const ZfProtocolIo* io) {
    uint8_t request[5];
    uint8_t frame[4 + 528] = {0};
    uint8_t* data = frame + 4;
    if(!io->read(io->context, request, sizeof(request))) return false;
    unsigned command = request[0];
    uint32_t argument = (uint32_t)request[1] | (uint32_t)request[2] << 8 |
                        (uint32_t)request[3] << 16 | (uint32_t)request[4] << 24;
    uint32_t status;
    switch(command) {
    case 0x00:
        return reply_word(io, 5);
    case 0x01:
    case 0x27:
        return reply_word(io, io->command(io->context, command, argument, data));
    case 0x02:
    case 0x55:
        status = io->command(io->context, command, argument, data);
        return reply_page(io, status, frame, command == 0x02 ? 528 : 512);
    case 0x03:
    case 0x57:
        if(!io->read(io->context, data, command == 0x03 ? 528 : 512)) return false;
        if(io->write_command) return io->write_command(io->context, command, argument, data);
        return reply_word(io, io->command(io->context, command, argument, data));
    case 0x05:
        if(io->write_command) return io->write_command(io->context, command, argument, data);
        return reply_word(io, io->command(io->context, command, argument, data));
    case 0x51:
        return reply_word(io, io->command(io->context, command, argument, data));
    case 0x04:
    case 0x56:
    case 0x06:
    case 0x58: {
        bool emmc = command == 0x56 || command == 0x58;
        bool writing = command == 0x06 || command == 0x58;
        size_t size = emmc ? 512 : 528;
        status =
            io->command(io->context, emmc ? ZfCheckEmmcRange : ZfCheckNandRange, argument, data);
        if(!writing && !status && io->read_stream)
            return io->read_stream(io->context, command, argument);
        for(uint32_t page = 0; !status && page < argument; ++page) {
            if(writing && !io->read(io->context, data, size)) return false;
            status = io->command(
                io->context, writing ? (emmc ? 0x57 : 0x03) : (emmc ? 0x55 : 0x02), page, data);
            if(!writing && !reply_page(io, status, frame, size)) return false;
            if(!writing && status) return true;
        }
        if(writing) {
            /* v5 writes have one final status, after a one-byte host trailer. */
            uint8_t trailer;
            if(!status && !io->read(io->context, &trailer, 1)) return false;
            if(!reply_word(io, status)) return false;
            return status == 0; /* On error discard blocks already in flight. */
        }
        return !status || reply_word(io, status);
    }
    case 0x20:
    case 0x21:
    case 0x22:
    case 0x23:
        io->command(io->context, command, argument, data);
        return true;
    case 0x24:
        status = io->command(io->context, command, argument, data);
        return status ? reply_word(io, 0) : io->write(io->context, data, 4);
    case 0x25:
        if(!io->read(io->context, data, 4)) return false;
        io->command(io->context, command, argument, data);
        return true;
    case 0x26: {
        unsigned wlen = (argument >> 8) & 0xff;
        unsigned rlen = argument >> 16;
        if(wlen > 64 || rlen > 64 || (argument & 0xff) > 0x7f) return false;
        if(wlen && !io->read(io->context, data, wlen)) return false;
        status = io->command(io->context, command, argument, data);
        unsigned received = status & 0x80000000u ? 0 : status >> 16;
        if(received > rlen) return false;
        return reply_word(io, status) && (!received || io->write(io->context, data, received));
    }
    case 0x50:
        data[0] = io->command(io->context, command, argument, data) ? 1 : 0;
        return io->write(io->context, data, 1);
    case 0x52:
    case 0x53:
    case 0x54: {
        size_t size = command == 0x54 ? 512 : 16;
        if(io->command(io->context, command, argument, data)) memset(data, 0, size);
        return io->write(io->context, data, size);
    }
    case 0xfe:
        /* Pico UF2 cannot run on a Flipper. Leave programmer mode for normal FAP updates. */
        io->command(io->context, command, argument, data);
        return false;
    default:
        return false;
    }
}
