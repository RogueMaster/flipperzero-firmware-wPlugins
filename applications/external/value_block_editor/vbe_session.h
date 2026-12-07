#pragma once

#include <furi.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

#include "vbe_num.h"

#define VBE_BLOCKS           64
#define VBE_SECTORS          16
#define VBE_VALUE_BLOCKS_MAX (VBE_SECTORS * 3)

typedef enum {
    VbeModeCard,
    VbeModeDump,
} VbeMode;

typedef struct {
    MfClassicData* orig; // card/dump as read
    MfClassicBlock pend[VBE_BLOCKS]; // working copy
    uint64_t pend_mask; // bit i = block i differs from orig
    uint64_t uncertain_mask; // bit i = a write to block i was attempted and not confirmed
    VbeMode mode;
    FuriString* file_path; // dump mode
} VbeSession;

typedef struct {
    bool write;
    bool inc;
    bool dec;
} VbePermissions;

VbeSession* vbe_session_alloc(void);
void vbe_session_free(VbeSession* ses);

/** Takes a copy of `data` as the new orig and resets the working copy. */
void vbe_session_set_data(VbeSession* ses, const MfClassicData* data, VbeMode mode);

/** True if the sector's data blocks were read (card: key found; dump: present in file). */
bool vbe_session_sector_available(const VbeSession* ses, uint8_t sector);

/** Re-derives pend_mask bit for `block` by comparing pend with orig. */
void vbe_session_update_mask(VbeSession* ses, uint8_t block);

/** Blocks (never trailers) of available sectors that are value blocks in orig or pend. */
uint8_t vbe_session_list_value_blocks(const VbeSession* ses, uint8_t out[VBE_VALUE_BLOCKS_MAX]);

/** Access bits of `block` in `out[0..2]` as C1, C2, C3 (each 0/1). */
void vbe_session_access_bits(const VbeSession* ses, uint8_t block, uint8_t out[3]);

/** What the access bits allow, with Key A or Key B (either one). */
VbePermissions vbe_session_permissions(const VbeSession* ses, uint8_t block);

#define VBE_VALUE_MIN 0
#define VBE_VALUE_MAX INT32_MAX

/** Number of blocks that differ from orig. */
uint8_t vbe_session_change_count(const VbeSession* ses);

/** Value of `block` in the working copy; false if it is not a value block now. */
bool vbe_session_value_get(const VbeSession* ses, uint8_t block, int32_t* value, uint8_t* addr);

/** Same, for the block as it was read. */
bool vbe_session_value_get_orig(const VbeSession* ses, uint8_t block, int32_t* value);

/** Writes `value` (kept inside 0..2147483647) keeping the address byte. Never touches trailers. */
bool vbe_session_value_set(VbeSession* ses, uint8_t block, int32_t value);

/** Adds `delta` to the value, clamped to 0..2147483647. */
VbeStepResult vbe_session_value_step(VbeSession* ses, uint8_t block, int64_t delta);

void vbe_session_revert_block(VbeSession* ses, uint8_t block);
void vbe_session_revert_all(VbeSession* ses);

/** Fills `out` with orig plus the working copy of every changed block. */
void vbe_session_build_data(const VbeSession* ses, MfClassicData* out);

/** After a successful save: the working copy becomes the new baseline. */
void vbe_session_commit(VbeSession* ses);

/** Like commit, but only for the blocks in `mask` (blocks the card now holds). */
void vbe_session_commit_mask(VbeSession* ses, uint64_t mask);

/** The card was seen holding `block` (not the target): make that the base, keep the edit. */
void vbe_session_set_card_block(VbeSession* ses, uint8_t block, const MfClassicBlock* seen);

/** Advanced fields. All of them act on the working copy and never on a trailer. */
VbeNum vbe_session_field_get(const VbeSession* ses, const VbeField* f);
bool vbe_session_field_set(VbeSession* ses, const VbeField* f, VbeNum v);
VbeStepResult vbe_session_field_step(VbeSession* ses, const VbeField* f, bool up, uint32_t step);
bool vbe_session_field_dirty(const VbeSession* ses, const VbeField* f);
/** Restores only the field's bytes to what was read. */
void vbe_session_field_revert(VbeSession* ses, const VbeField* f);
