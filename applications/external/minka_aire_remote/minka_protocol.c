#include "minka_protocol.h"

// Receive tolerances
#define PULSE_MIN_US   150
#define PULSE_SPLIT_US 500
#define PULSE_MAX_US   950
#define GAP_MIN_US     5000

const MinkaRemoteInfo minka_remotes[MinkaRemoteCount] = {
    [MinkaRemoteRed] =
        {
            .name = "Red",
            .frequency = 303875000,
            .press_frames = 6, // real remotes send 5-9
            .release_frames = 4, // real remotes send 2-4
        },
    [MinkaRemoteGreen] =
        {
            .name = "Green",
            .frequency = 304250000,
            .press_frames = 10, // real remotes send 7-21
            .release_frames = 0,
        },
};

// The top 6 bits are the address, which always seems to start with a 0. The rest are active-low
// button lines, so that no button is all ones. The upper light pulls two of them low.
static const uint8_t red_commands[MinkaButtonCount] = {
    [MinkaButtonLowerLight] = 0x3E,
    [MinkaButtonUpperLight] = 0x36,
    [MinkaButtonFanOff] = 0x3D,
    [MinkaButtonFanLow] = 0x37,
    [MinkaButtonFanMedium] = 0x2F,
    [MinkaButtonFanHigh] = 0x1F,
    [MinkaButtonFanReverse] = 0x3B,
};
#define RED_RELEASED 0x3F

// The top 8 bits are the DIP switches, first switch first, with 0 for on. They are inverted
// here to make an address, so that its bits are 1 for on.
static const uint8_t green_commands[MinkaButtonCount] = {
    [MinkaButtonLowerLight] = 0x6,
    [MinkaButtonUpperLight] = 0xA,
    [MinkaButtonFanOff] = 0x5,
    [MinkaButtonFanLow] = 0xD,
    [MinkaButtonFanMedium] = 0xB,
    [MinkaButtonFanHigh] = 0x7,
    [MinkaButtonFanReverse] = 0xE,
};

uint8_t minka_address_step(MinkaRemote remote, uint8_t address, int8_t step) {
    return (address + step) & (remote == MinkaRemoteRed ? 0x1F : 0xFF);
}

uint16_t minka_key(MinkaRemote remote, uint8_t address, MinkaButton button) {
    if(remote == MinkaRemoteGreen) {
        return (uint16_t)((uint8_t)~address << 4) | green_commands[button];
    }
    return (uint16_t)((address & 0x3F) << 6) | red_commands[button];
}

uint16_t minka_release_key(MinkaRemote remote, uint8_t address) {
    (void)remote; // only red remotes have one
    return (uint16_t)((address & 0x3F) << 6) | RED_RELEASED;
}

bool minka_identify_fan_off(uint16_t key, MinkaRemote* remote, uint8_t* address) {
    if((key & 0x3F) == red_commands[MinkaButtonFanOff]) {
        *remote = MinkaRemoteRed;
        *address = key >> 6;
        return true;
    }
    if((key & 0xF) == green_commands[MinkaButtonFanOff]) {
        *remote = MinkaRemoteGreen;
        *address = ~(key >> 4);
        return true;
    }
    return false;
}

void minka_encode(uint16_t key, uint16_t pulses[MINKA_FRAME_PULSES]) {
    *pulses++ = MINKA_SHORT_US;
    for(int bit = MINKA_BITS - 1; bit >= 0; bit--) {
        bool one = (key >> bit) & 1;
        *pulses++ = one ? MINKA_LONG_US : MINKA_SHORT_US;
        *pulses++ = one ? MINKA_SHORT_US : MINKA_LONG_US;
    }
}

bool minka_decoder_feed(MinkaDecoder* decoder, bool level, uint32_t duration, uint16_t* key) {
    if(!level && duration >= GAP_MIN_US) {
        bool complete = decoder->synced && decoder->bits == MINKA_BITS;
        if(complete) *key = decoder->key;
        decoder->synced = false;
        return complete;
    }

    bool valid = duration >= PULSE_MIN_US && duration <= PULSE_MAX_US;
    bool is_long = duration > PULSE_SPLIT_US;

    if(!decoder->synced) {
        // Any short HIGH could be a sync pulse; what follows will prove it or not
        if(level && valid && !is_long) {
            *decoder = (MinkaDecoder){.synced = true};
        }
    } else if(!valid || decoder->bits == MINKA_BITS) {
        decoder->synced = false;
    } else if(!level) {
        decoder->low = duration;
    } else {
        bool low_is_long = decoder->low > PULSE_SPLIT_US;
        if(low_is_long == is_long) {
            decoder->synced = false;
        } else {
            decoder->key = (decoder->key << 1) | low_is_long;
            decoder->bits++;
        }
    }
    return false;
}
