#include "eapol.h"
#include <stdio.h>
#include <string.h>

static uint32_t le32(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static bool address(const char* text, uint8_t mac[6]) {
    if(!fw_mac(text))
        return false;
    for(unsigned i = 0; i < 6; ++i) {
        unsigned byte;
        if(sscanf(text + i * 3, "%2x", &byte) != 1)
            return false;
        mac[i] = (uint8_t)byte;
    }
    return true;
}
bool fw_eapol_init(FwEapol* e, const char* bssid, const char* client) {
    memset(e, 0, sizeof(*e));
    e->filtered = client && *client;
    return address(bssid, e->bssid) &&
           (!e->filtered || (address(client, e->client) && memcmp(e->client, e->bssid, 6)));
}
static unsigned bits(unsigned mask) {
    unsigned n = 0;
    for(; mask; mask >>= 1)
        n += mask & 1;
    return n;
}
static void packet(FwEapol* e) {
    if(e->length < 15 + 24)
        return;
    const uint8_t* p = e->packet + 15;
    size_t n = e->length - 15;
    unsigned fc = p[0] | (unsigned)p[1] << 8;
    unsigned subtype = (fc >> 4) & 15, direction = (fc >> 8) & 3;
    if((fc & 3) || ((fc >> 2) & 3) != 2 || (subtype & 4) || (fc & 0x4400) || (p[22] & 15) ||
       (direction != 1 && direction != 2))
        return;
    const uint8_t* ap = p + (direction == 1 ? 4 : 10);
    const uint8_t* station = p + (direction == 1 ? 10 : 4);
    if(memcmp(ap, e->bssid, 6) || !memcmp(station, ap, 6) || (station[0] & 1) ||
       !(station[0] | station[1] | station[2] | station[3] | station[4] | station[5]) ||
       (e->filtered && memcmp(station, e->client, 6)))
        return;
    size_t header = 24;
    if(subtype & 8) {
        if(n < 26 || (p[24] & 0x80))
            return; /* A-MSDU has a different layout. */
        header += 2 + ((fc & 0x8000) ? 4 : 0);
    }
    static const uint8_t llc[] = {0xaa, 0xaa, 3, 0, 0, 0, 0x88, 0x8e};
    if(n < header + 8 + 99 || memcmp(p + header, llc, sizeof(llc)))
        return;
    p += header + 8;
    n -= header + 8;
    unsigned body = (unsigned)p[2] << 8 | p[3];
    if(p[0] < 1 || p[0] > 3 || p[1] != 3 || (p[4] != 2 && p[4] != 254) || body < 95 ||
       body > n - 4 || ((unsigned)p[97] << 8 | p[98]) != body - 95)
        return;
    unsigned flags = (unsigned)p[5] << 8 | p[6];
    if(!(flags & 8) || (flags & 0xc00) || !(flags & 7) || (flags & 7) > 3)
        return;
    bool ack = (flags & 0x80) != 0, mic = (flags & 0x100) != 0, secure = (flags & 0x200) != 0;
    unsigned bit = ack && !mic && !secure   ? 1
                   : !ack && mic && !secure ? 2
                   : ack && mic && secure   ? 4
                   : !ack && mic && secure  ? 8
                                            : 0;
    if(!bit || (ack != (direction == 2)))
        return;
    unsigned index;
    for(index = 0; index < e->count; ++index)
        if(!memcmp(station, e->stations[index].mac, 6))
            break;
    if(index == e->count) {
        if(e->count == FW_EAPOL_CLIENTS) {
            if(e->overflow != UINT32_MAX)
                ++e->overflow;
            return;
        }
        memcpy(e->stations[index].mac, station, 6);
        ++e->count;
    }
    FwEapolStation* s = &e->stations[index];
    uint8_t* mask = &s->masks[p[4] == 254 ? 1 : 0][(flags & 7) - 1];
    *mask |= (uint8_t)bit;
    if(bits(*mask) > bits(s->mask)) {
        s->mask = *mask;
        s->descriptor_type = p[4];
        s->descriptor_version = (uint8_t)(flags & 7);
    }
    if(bits(e->stations[index].mask) > bits(e->stations[e->best].mask))
        e->best = index;
}
bool fw_eapol_feed(FwEapol* e, const uint8_t* bytes, size_t size) {
    for(size_t i = 0; i < size; ++i) {
        if(e->phase == 2) {
            if(e->used >= sizeof(e->packet) || e->used >= e->length)
                return false;
            e->packet[e->used++] = bytes[i];
            if(e->used == e->length) {
                packet(e);
                ++e->records;
                if(e->observe)
                    e->observe(e->context, e->packet + 15, e->length - 15,
                               (uint64_t)le32(e->header) * 1000000 + le32(e->header + 4),
                               e->records);
                e->used = 0;
                e->phase = 1;
            }
        } else {
            e->header[e->used++] = bytes[i];
            if(!e->phase && e->used == 24) {
                e->used = 0;
                e->phase = 1;
            } else if(e->phase == 1 && e->used == 16) {
                e->length = le32(e->header + 8);
                if(e->length < 15 || e->length > sizeof(e->packet) ||
                   e->length != le32(e->header + 12))
                    return false;
                e->used = 0;
                e->phase = 2;
            }
        }
    }
    return true;
}
unsigned fw_eapol_mask(const FwEapol* e) { return e->count ? e->stations[e->best].mask : 0; }
void fw_eapol_client(const FwEapol* e, char mac[18]) {
    mac[0] = 0;
    if(!e->count)
        return;
    const uint8_t* p = e->stations[e->best].mac;
    snprintf(mac, 18, "%02X:%02X:%02X:%02X:%02X:%02X", p[0], p[1], p[2], p[3], p[4], p[5]);
}
