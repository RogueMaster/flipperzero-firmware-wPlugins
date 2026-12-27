// SPDX-License-Identifier: GPL-3.0-only
#include "mt_wx.h"

typedef struct {
    const char* name;
    uint8_t bits;
    uint16_t sync; // the gap before a packet
    uint16_t sync_tolerance;
    uint16_t gap0; // the gap after a pulse that says 0
    uint16_t gap0_tolerance;
    uint16_t gap1;
    uint16_t gap1_tolerance;
    // A packet also ends at a gap as short as a pulse, or one longer than this.
    uint16_t end_longer_than; // 0: only the sync gap ends one
    bool (*check)(uint64_t data);
    void (*decode)(uint64_t data, MtWxReading* reading);
} MtWxProtocol;

#define MT_WX_PULSE           500
#define MT_WX_PULSE_TOLERANCE 150

enum {
    MtWxStepReset,
    MtWxStepPulse, // a pulse is due
    MtWxStepGap, // the gap after it
};

// Twelve bits, sign in the top one, in tenths of a degree (the three sensors alike).
static int16_t mt_wx_temperature(uint32_t twelve) {
    if(!(twelve & 0x800)) return (int16_t)(twelve & 0x7FF);
    return (int16_t) - (int32_t)(((~twelve) & 0x7FF) + 1);
}

// ---- Nexus-TH: 36 bits, nibbles [id0] [id1] [flags] [temp0] [temp1] [temp2] [1111] [hum0] [hum1]

static bool mt_wx_nexus_check(uint64_t data) {
    return ((data >> 8) & 0x0F) == 0x0F && (data >> 4) != 0xFFFFFFFF;
}

static void mt_wx_nexus_decode(uint64_t data, MtWxReading* r) {
    r->id = (uint8_t)(data >> 28);
    r->battery_low = !((data >> 27) & 1);
    r->channel = (uint8_t)(((data >> 24) & 0x03) + 1);
    r->temperature_c10 = mt_wx_temperature((uint32_t)(data >> 12) & 0xFFF);
    uint8_t humidity = (uint8_t)data;
    r->humidity = humidity > 95 ? 95 : humidity < 20 ? 20 : humidity; // the sensor's range
}

// ---- Acurite 606TX: 32 bits, iiiiiiii buuutttt tttttttt cccccccc

// rtl_433's lfsr_digest8, as the Flipper's subghz_protocol_blocks_lfsr_digest8.
static uint8_t mt_wx_lfsr_digest8(const uint8_t* message, size_t size, uint8_t gen, uint8_t key) {
    uint8_t sum = 0;
    for(size_t k = 0; k < size; k++) {
        uint8_t byte = message[k];
        for(int i = 7; i >= 0; i--) {
            if((byte >> i) & 1) sum ^= key;
            key = (key & 1) ? (uint8_t)((key >> 1) ^ gen) : (uint8_t)(key >> 1);
        }
    }
    return sum;
}

static bool mt_wx_acurite_check(uint64_t data) {
    if(!data) return false;
    const uint8_t message[3] = {
        (uint8_t)(data >> 24), (uint8_t)(data >> 16), (uint8_t)(data >> 8)};
    return mt_wx_lfsr_digest8(message, 3, 0x98, 0xF1) == (uint8_t)data;
}

static void mt_wx_acurite_decode(uint64_t data, MtWxReading* r) {
    r->id = (uint8_t)(data >> 24);
    r->battery_low = (data >> 23) & 1;
    r->channel = MT_WX_NO_CHANNEL;
    r->temperature_c10 = mt_wx_temperature((uint32_t)(data >> 8) & 0xFFF);
    r->humidity = MT_WX_NO_HUMIDITY;
}

// ---- GT-WT-02: 37 bits, iiiiiiii bmcctttt tttttttt hhhhhhhx xxxxx

static bool mt_wx_gt_check(uint64_t data) {
    if(!data) return false;
    uint8_t sum = (uint8_t)((data >> 5) & 0xE);
    uint64_t nibbles = data >> 9;
    for(uint8_t i = 0; i < 7; i++) {
        sum = (uint8_t)(sum + ((nibbles >> (i * 4)) & 0xF));
    }
    return (uint8_t)(data & 0x3F) == (sum & 0x3F);
}

static void mt_wx_gt_decode(uint64_t data, MtWxReading* r) {
    r->id = (uint8_t)(data >> 29);
    r->battery_low = (data >> 28) & 1;
    r->channel = (uint8_t)(((data >> 25) & 0x3) + 1);
    r->temperature_c10 = mt_wx_temperature((uint32_t)(data >> 13) & 0xFFF);
    uint8_t humidity = (uint8_t)((data >> 6) & 0x7F);
    // It sends 10 below its range of 20 to 90 %, and 110 above it.
    r->humidity = humidity <= 10 ? 0 : humidity > 90 ? 100 : humidity;
}

static const MtWxProtocol mt_wx_protocols[MT_WX_PROTOCOLS] = {
    {"Nexus-TH", 36, 4000, 600, 1000, 300, 2000, 600, 0, mt_wx_nexus_check, mt_wx_nexus_decode},
    {"Acurite 606TX",
     32,
     8500,
     1200,
     2000,
     300,
     4000,
     600,
     6000,
     mt_wx_acurite_check,
     mt_wx_acurite_decode},
    {"GT-WT-02", 37, 9000, 1200, 2000, 300, 4000, 600, 0, mt_wx_gt_check, mt_wx_gt_decode},
};

static bool mt_wx_near(uint32_t duration, uint32_t want, uint32_t tolerance) {
    return (duration > want ? duration - want : want - duration) < tolerance;
}

void mt_wx_reset(MtWxDecoder* decoder) {
    for(uint8_t i = 0; i < MT_WX_PROTOCOLS; i++) {
        decoder->state[i].step = MtWxStepReset;
        decoder->state[i].count = 0;
        decoder->state[i].data = 0;
    }
}

static bool mt_wx_feed_one(
    const MtWxProtocol* p,
    MtWxDecoderState* s,
    bool level,
    uint32_t duration,
    uint64_t* done) {
    bool sync = !level && mt_wx_near(duration, p->sync, p->sync_tolerance);
    switch(s->step) {
    case MtWxStepReset:
        if(sync) {
            s->step = MtWxStepPulse;
            s->data = 0;
            s->count = 0;
        }
        return false;
    case MtWxStepPulse:
        if(level) {
            s->last_pulse = duration;
            s->step = MtWxStepGap;
        } else {
            s->step = MtWxStepReset;
        }
        return false;
    default:
        break;
    }
    // The gap after a pulse.
    if(level || !mt_wx_near(s->last_pulse, MT_WX_PULSE, MT_WX_PULSE_TOLERANCE)) {
        s->step = MtWxStepReset;
        return false;
    }
    bool end = sync ||
               (p->end_longer_than && (mt_wx_near(duration, MT_WX_PULSE, MT_WX_PULSE_TOLERANCE) ||
                                       duration > p->end_longer_than));
    if(end) {
        bool good = s->count == p->bits && p->check(s->data);
        if(good) *done = s->data;
        // The gap between a sensor's repeats ends one packet and starts the next.
        s->step = sync ? MtWxStepPulse : MtWxStepReset;
        s->data = 0;
        s->count = 0;
        return good;
    }
    if(mt_wx_near(duration, p->gap0, p->gap0_tolerance)) {
        s->data <<= 1;
    } else if(mt_wx_near(duration, p->gap1, p->gap1_tolerance)) {
        s->data = (s->data << 1) | 1;
    } else {
        s->step = MtWxStepReset;
        return false;
    }
    if(s->count < 64) s->count++;
    s->step = MtWxStepPulse;
    return false;
}

bool mt_wx_feed(MtWxDecoder* decoder, bool level, uint32_t duration_us, MtWxReading* reading) {
    bool found = false;
    for(uint8_t i = 0; i < MT_WX_PROTOCOLS; i++) {
        uint64_t data = 0;
        if(mt_wx_feed_one(&mt_wx_protocols[i], &decoder->state[i], level, duration_us, &data) &&
           !found) {
            reading->protocol = i;
            mt_wx_protocols[i].decode(data, reading);
            found = true;
        }
    }
    return found;
}

const char* mt_wx_protocol_name(uint8_t protocol) {
    return protocol < MT_WX_PROTOCOLS ? mt_wx_protocols[protocol].name : "?";
}
