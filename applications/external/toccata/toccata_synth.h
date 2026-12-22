#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TOCCATA_SYNTH_VOICES 6

bool toccata_synth_start(void);
void toccata_synth_stop(void);
void toccata_synth_silence(void);
void toccata_synth_set_master(uint8_t master);
void toccata_synth_set_tremulant(bool enabled);
void toccata_synth_play(const uint16_t* hz, const uint8_t* amp, uint8_t count);
