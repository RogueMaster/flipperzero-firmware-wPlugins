#pragma once

#include <furi.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

/** How a changed block gets written to the card, from the access bits and the keys we know. */

typedef enum {
    VbeMethodWr, // write the whole block
    VbeMethodInc, // increment by `diff`
    VbeMethodDec, // decrement by -`diff`
    VbeMethodNo, // the access bits do not allow it with any key we have
} VbeMethod;

typedef struct {
    VbeMethod method;
    MfClassicKeyType key_type; // key for the write / INC / DEC (INC/DEC also read with it)
    int32_t diff; // INC: > 0, DEC: < 0
} VbePlan;

/** Key (A tried before B) that is known for the sector and allows Read on `block`. */
bool vbe_plan_read_key(const MfClassicData* orig, uint8_t block, MfClassicKeyType* key_type);

/**
 * Value block going up  : INC if some key allows Inc and Read, else WR, else NO.
 * Value block going down: DEC if some key allows Dec and Read, else WR, else NO.
 * Anything else         : WR (any key that allows Write; the read-back uses its own key), else NO.
 * INC/DEC keep the address bytes the card has, so they are only chosen when `same_address`
 * (address bytes 12..15 of the card block equal those of the target); otherwise WR.
 * Trailers and block 0 are always NO. `orig` supplies the keys and access bits.
 * INC/DEC use the same key for the operation and the read that the library does after it.
 */
VbePlan vbe_plan_block(
    const MfClassicData* orig,
    uint8_t block,
    bool old_is_value,
    int32_t old_value,
    bool new_is_value,
    int32_t new_value,
    bool same_address);

const char* vbe_method_name(VbeMethod method);
