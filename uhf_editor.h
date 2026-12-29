#pragma once

#include "uhf_tag.h"
#include "uhf_tid.h"

// What the hex keyboard edits
typedef enum {
    UHFEditPc,
    UHFEditEpc,
    UHFEditTid,
    UHFEditUser,
    UHFEditRfu,
    UHFEditKillPwd,
    UHFEditAccessPwd,
    // parts of the TID being built
    UHFEditTidSerial,
    UHFEditTidNumber, // number_field
    // access password to use for all tags
    UHFEditUsedPwd,
    // password to kill the current tag with
    UHFEditUsedKillPwd,
} UHFEditTarget;

// Edits a copy, so that leaving without saving changes nothing
typedef struct {
    UHFTag tag;
    UHFTidSpec tid; // TID being built
    UHFTidSpec tid_before; // what it started from
    UHFEditTarget target;
    UHFTidField number_field; // field of the TID that a keyboard edits
    uint8_t bytes[UHF_BANK_MAX_BYTES]; // hex keyboard buffer
    uint8_t used_pwd[UHF_PASSWORD_BYTES]; // kept until the app is closed
    uint8_t used_kill_pwd[UHF_PASSWORD_BYTES];
    uint8_t rows[UHFTidFieldCount + 2]; // what each row on the screen is for
    uint8_t row_count;
    bool filled; // the bank of target was empty until the keyboard was opened for it
} UHFEditor;

/** Turn the tag into a blank one to fill in: a 96-bit EPC of zeros and nothing else. */
void uhf_editor_make_blank(UHFTag* tag);

/** Start editing a copy of the tag. */
void uhf_editor_begin(UHFEditor* editor, const UHFTag* tag);

/** WriteMask of the banks that differ from the tag; 0 if nothing was changed. */
uint8_t uhf_editor_get_changes(const UHFEditor* editor, const UHFTag* original);

/** Shortest and longest length of a bank in words. A TID can also be empty. */
uint8_t uhf_editor_min_words(BankType bank);
uint8_t uhf_editor_max_words(BankType bank);

uint8_t uhf_editor_get_words(UHFEditor* editor, BankType bank);

/** Change a bank's length. The PC and CRC follow the EPC; cut off data comes back when
 *  the bank is made longer again. RFU skips the lengths that would cut a password in half,
 *  since those are not written. */
void uhf_editor_set_words(UHFEditor* editor, BankType bank, uint8_t words);

/** Give an empty bank a usual length, so that there is something to type into. Taken back
 *  by uhf_editor_undo_fill, unless the bytes were stored in the meantime. */
void uhf_editor_fill_empty(UHFEditor* editor, UHFEditTarget target);
void uhf_editor_undo_fill(UHFEditor* editor);

/** Fill the keyboard buffer for the target. Returns its fixed length in bytes. */
uint8_t uhf_editor_load_bytes(UHFEditor* editor, UHFEditTarget target);

/** EPC length in words that the PC in the keyboard buffer stands for. */
uint8_t uhf_editor_get_pc_words(const UHFEditor* editor);

/** That PC with the length of the EPC as it is, and putting it into the buffer. */
uint16_t uhf_editor_get_fixed_pc(const UHFEditor* editor);
void uhf_editor_fix_pc(UHFEditor* editor);

/** Store the keyboard buffer. Returns false if the value isn't allowed. A PC also sets the
 *  length of the EPC. */
bool uhf_editor_store_bytes(UHFEditor* editor);

/** Start building a TID from the one the tag has. */
void uhf_editor_begin_tid(UHFEditor* editor);

/** Whether a field of the TID differs from what the building started with. */
bool uhf_editor_tid_changed(const UHFEditor* editor);

/** Use the built TID. Returns false if nothing was changed or no maker chosen yet. */
bool uhf_editor_store_tid(UHFEditor* editor);
