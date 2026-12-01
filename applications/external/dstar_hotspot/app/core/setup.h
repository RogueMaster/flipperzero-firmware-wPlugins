// First-run setup logic, kept free of Flipper APIs so the host tests cover it:
// frequency calibration from FREQEST, the default hotspot frequency for the
// firmware's TX bands, and callsign validation.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SETUP_SYNTH_STEP_HZ   397 // CC1101 synthesizer step: 26 MHz / 2^16 (396.7 Hz)
#define SETUP_OFFSET_MAX      40 // correction range: +-40 steps = +-15.9 kHz (~36 ppm at 441 MHz)
#define SETUP_TX_MIN_HZ       420000000UL // the 70 cm amateur band (US: 420-450 MHz)
#define SETUP_TX_MAX_HZ       450000000UL
#define SETUP_CHANNEL_HZ      12500UL // frequency steps
#define SETUP_FREQ_US_HOTSPOT 441000000UL // common US simplex hotspot frequency
#define SETUP_FREQ_434        434000000UL // UK low-power hotspots, IARU R1 digital centre

typedef struct {
    uint32_t start;
    uint32_t end;
} SetupBand;

// New correction (in synthesizer steps) after measuring a received radio.
// `samples` are FREQEST readings in Hz taken while that radio was transmitting,
// with the current correction already applied, so they measure what is left over.
// Uses the median (robust to a reading taken as the carrier came or went).
// Returns the clamped new correction; *residual_hz gets the median used.
int8_t
    setup_calibrate(int8_t current_steps, const int32_t* samples, size_t n, int32_t* residual_hz);

// Can this frequency transmit, given the firmware's allowed bands?
// (Always also inside 420-450 MHz.) n == 0 means "the firmware allows everything".
bool setup_tx_allowed(const SetupBand* bands, size_t n, uint32_t hz);

// The frequency a new user should start on: 441.000 where the firmware allows it,
// else 434.000, else the first allowed 12.5 kHz channel in 420-450 MHz that avoids
// the calling channels (433.450 DV, 433.500 FM) and the 433.92 ISM gadgets.
// Returns 0 if nothing in 420-450 MHz may transmit (receive-only firmware).
uint32_t setup_default_freq(const SetupBand* bands, size_t n);

// Fine-tuning by test transmissions. The calibration (FREQEST) is only good to about a
// kilohertz, and a D-STAR radio decodes our 1.587 kHz-deviation signal in a window not
// much wider than that, so the wizard finds the window with the user's own radio: test
// bursts at offsets around the calibration, the user saying after each whether it showed.
// Offsets are in synthesizer steps relative to the calibrated correction.
#define SETUP_TUNE_STEP 2 // steps between probes: 794 Hz
typedef struct {
    uint8_t stage; // where in the search we are
    uint8_t idx; // search position
    int8_t probe; // offset to test now
    int8_t first_ok; // first offset the radio showed
    int8_t result; // the offset to keep (valid when finished and !failed)
    bool failed; // nothing in range decoded
    uint8_t tries; // bursts sent so far
} SetupTune;

void setup_tune_start(SetupTune* t);
// Record whether the radio showed the burst at t->probe. Returns true when finished
// (then t->result, or t->failed); otherwise t->probe is the next offset to test.
bool setup_tune_answer(SetupTune* t, bool shown);

// Overload: a radio keyed too close, or on too much power, saturates the CC1101's front
// end (it reads about -15 dBm) and nothing decodes. Strong *and* undecoded is the sign;
// a strong signal that decodes is fine. Feed every RSSI reading taken while receiving.
// Returns true once per episode, when the warning should sound: strong and undecoded for
// SETUP_OVERLOAD_MS, unless the last episode ended under SETUP_OVERLOAD_QUIET_MS before.
// o->last is the time of the latest overloaded reading (0 = never), for the display.
#define SETUP_OVERLOAD_DBM \
    (-30) // TH-D75 tests: decodes up to -19 dBm; 30 cm on EL reads -15/-14, nothing decodes
#define SETUP_OVERLOAD_MS       600
#define SETUP_OVERLOAD_QUIET_MS 3000
typedef struct {
    uint32_t since; // strong and undecoded since (0 = not now)
    uint32_t last; // latest reading counted as overload (0 = never)
    bool warned; // already warned this episode
} SetupOverload;

bool setup_overload_step(SetupOverload* o, int rssi_dbm, bool decoding, uint32_t now_ms);

// Uppercase, trim and check a callsign typed by the user (3-8 characters, letters and
// digits only, at least one of each). Writes the normalized form to out (9 bytes).
bool setup_callsign(const char* in, char out[9]);
