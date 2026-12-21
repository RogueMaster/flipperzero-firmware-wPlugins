/**
 * Minka-Aire RF protocol. Pure C, no Flipper dependencies, so it can be unit tested on a PC.
 *
 * All remotes use the same frame, laid out like a Holtek HT12E encoder's: a short HIGH sync
 * pulse, then 12 bits (the key), MSB first, each sent as LOW followed by HIGH:
 *
 *     0 = short LOW, long HIGH
 *     1 = long LOW, short HIGH
 *
 * Frames are separated by about 12 ms of LOW. The two generations of remotes differ in their
 * frequency, in how the key is made up, and in what happens when a button is released.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MINKA_BITS         12
#define MINKA_FRAME_PULSES (1 + 2 * MINKA_BITS)

// Pulse durations, measured from recordings of real remotes
#define MINKA_SHORT_US 336
#define MINKA_LONG_US  672

typedef enum {
    MinkaButtonLowerLight,
    MinkaButtonUpperLight,
    MinkaButtonFanOff,
    MinkaButtonFanLow,
    MinkaButtonFanMedium,
    MinkaButtonFanHigh,
    MinkaButtonFanReverse,
    MinkaButtonCount,
} MinkaButton;

typedef enum {
    MinkaRemoteRed, /**< WC210 and RC210: red LED, "32 bit" */
    MinkaRemoteGreen, /**< WCS212, WCS213, RCS212 and RCS213: green LED, "256 bit" */
    MinkaRemoteCount,
} MinkaRemote;

typedef struct {
    const char* name;
    uint32_t frequency; /**< Hz */
    uint8_t press_frames; /**< Fewest frames sent for a short tap */
    uint8_t release_frames; /**< Frames sent after letting go of a button */
} MinkaRemoteInfo;

extern const MinkaRemoteInfo minka_remotes[MinkaRemoteCount];

/** Step forward (1) or back (-1) through a remote's possible addresses, wrapping around. */
uint8_t minka_address_step(MinkaRemote remote, uint8_t address, int8_t step);

/** The key sent while a button is held. */
uint16_t minka_key(MinkaRemote remote, uint8_t address, MinkaButton button);

/** The key sent after a button is released, by remotes that have release_frames. */
uint16_t minka_release_key(MinkaRemote remote, uint8_t address);

/**
 * Work out which remote sent a key, if it is the one for fan off. Other buttons can't be used
 * for this, because some of their keys are valid for both kinds of remote.
 */
bool minka_identify_fan_off(uint16_t key, MinkaRemote* remote, uint8_t* address);

/** Fill pulses with durations in microseconds. Levels alternate, starting HIGH. */
void minka_encode(uint16_t key, uint16_t pulses[MINKA_FRAME_PULSES]);

/** Zero-initialize before use. */
typedef struct {
    uint16_t key;
    uint16_t low;
    uint8_t bits;
    bool synced;
} MinkaDecoder;

/**
 * Feed one received pulse. Cheap enough to call from an interrupt.
 * Returns true when the pulse completes a frame, and stores its key.
 */
bool minka_decoder_feed(MinkaDecoder* decoder, bool level, uint32_t duration, uint16_t* key);
