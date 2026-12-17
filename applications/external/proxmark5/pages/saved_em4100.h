#ifndef SAVED_EM4100_H
#define SAVED_EM4100_H

#include <stdint.h>
#include <stdbool.h>

// Browse saved EM4100 keys and return the chosen 5-byte ID; false if cancelled.
bool saved_em4100_pick(uint8_t* id);
void saved_em4100_save(const uint8_t* id);
// Write the key with a caller-supplied base name (no extension), e.g.
// "Paxton 54905510", without showing a dialog. Returns true on success
// (including when an identical key already exists).
bool saved_em4100_store_as(const uint8_t* id, const char* base);

#endif
