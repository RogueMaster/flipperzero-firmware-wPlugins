#include "type_b.h"
#include <string.h>

// ISO 14443-3 Type B, one card, 106 kbit/s, CID 0. The four-byte PUPI is
// only echoed in ATTRIB during activation; it is never part of the report.
BStatus b_activate(BLink* link, BFrame frame, void* ctx, bool wake) {
    *link = (BLink){.ctx = ctx, .frame = frame};
    const uint8_t request[] = {0x05, 0x00, wake ? 0x08 : 0x00};
    uint8_t rx[32];
    size_t len = frame(ctx, request, sizeof(request), rx, sizeof(rx), 18000);
    if(!len || rx[0] != 0x50) return BSilent;
    if(len != 12 && len != 13) return BInvalidAtqb;
    if(!(rx[10] & 1)) return BNoIsoDep;
    unsigned fsci = rx[10] >> 4, fwi = rx[11] >> 4;
    if(fsci > 12 || fwi == 15) return BInvalidAtqb;
    static const uint16_t sizes[] = {16, 24, 32, 40, 48, 64, 96, 128, 256};
    link->max_info = sizes[fsci > 8 ? 8 : fsci] - 3; // PCB and CRC
    link->fwt = 4096U << fwi;
    uint8_t select[] = {0x1d, 0, 0, 0, 0, 0, 0x08, 0x01, 0};
    memcpy(select + 1, rx + 1, 4);
    len = frame(ctx, select, sizeof(select), rx, sizeof(rx), link->fwt);
    if(!len || len > sizeof(rx)) return BNoAttrib;
    // Upper four bits are MBLI. Only the low nibble must match the CID.
    link->attrib = rx[0];
    if((link->attrib & 0x0f) != 0) return BWrongCid;
    link->ready = true;
    return BReady;
}

// Limited ISO-DEP for the app's short APDUs. No retries of a failed APDU.
// CID and NAD are omitted. Honor bounded waiting time extensions and
// assemble only valid in-order blocks that fit the caller's output buffer.
static size_t blocks(BLink* l, const uint8_t* command, size_t n, uint8_t* reply, size_t cap) {
    uint8_t tx[65], rx[254];
    if(!n || n > 64 || !l->max_info) return 0;
    size_t used = 0;
    unsigned extensions = 0;
    for(unsigned block = 0; block < 32; block++) {
        size_t send = 1;
        bool more = false;
        if(n) {
            size_t part = n > l->max_info ? l->max_info : n;
            more = n > part;
            tx[0] = (more ? 0x12 : 0x02) | l->number;
            memcpy(tx + 1, command, part);
            send += part;
            command += part;
            n -= part;
        } else {
            tx[0] = 0xa2 | l->number;
        }
        uint32_t wait = l->fwt;
        size_t got;
        for(;;) {
            got = l->frame(l->ctx, tx, send, rx, sizeof(rx), wait);
            if(!got || got > sizeof(rx)) return 0;
            if(rx[0] != 0xf2) break;
            if(got != 2 || ++extensions > 4) return 0;
            unsigned factor = rx[1] & 0x3f;
            if(!factor || factor > 59) return 0;
            const uint32_t max_wait = 4096u << 14;
            wait = l->fwt > max_wait / factor ? max_wait : l->fwt * factor;
            tx[0] = 0xf2;
            tx[1] = factor;
            send = 2;
        }
        if(more) {
            if(got != 1 || rx[0] != (0xa2 | l->number)) return 0;
            l->number ^= 1;
            continue;
        }
        if((rx[0] & 0xef) != (0x02 | l->number) || got < 2 || got - 1 > cap - used) return 0;
        memcpy(reply + used, rx + 1, got - 1);
        used += got - 1;
        l->number ^= 1;
        if(!(rx[0] & 0x10)) return used;
    }
    return 0;
}

size_t b_exchange(BLink* link, const uint8_t* command, size_t n, uint8_t* reply, size_t cap) {
    if(!link->ready) return 0;
    size_t got = blocks(link, command, n, reply, cap);
    if(!got) link->ready = false;
    return got;
}
