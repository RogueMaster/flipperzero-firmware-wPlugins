#pragma once

#include "nfc_magic_app.h"
#include "helpers/nfc_magic_custom_events.h"
#include "helpers/nfc_magic_plugin.h"
#include "helpers/nfc_magic_text.h"

#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <notification/notification_messages.h>

#include <gui/modules/loading.h>
#include <gui/modules/text_input.h>
#include <gui/modules/byte_input.h>
#include <gui/modules/widget.h>
#include <views/magic_view.h>

#include <input/input.h>

#include "scenes/nfc_magic_scene.h"

#include <storage/storage.h>
#include <dialogs/dialogs.h>
#include <lib/toolbox/path.h>
#include <dolphin/dolphin.h>

#include <nfc/nfc.h>
#include <nfc/nfc_device.h>
#include <nfc/nfc_poller.h>
#include <toolbox/keys_dict.h>

#include "magic/mfc_key_cache.h"
#include "magic/nfc_magic_scanner.h"
#include "magic/nfc_magic_uid.h"
#include "magic/protocols/nfc_magic_protocols.h"
#include "magic/protocols/gen1a/gen1a_poller.h"
#include "magic/protocols/gen2/gen2_poller.h"
#include "magic/protocols/gen4/gen4_poller.h"
#include "magic/protocols/uscuid_ul/uscuid_ul_poller.h"
#include "magic/protocols/iso15693/iso15693_poller.h"

#include "lib/nfc/protocols/mf_classic/mf_classic_poller.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NFC_APP_FOLDER           ANY_PATH("nfc")
#define NFC_APP_EXTENSION        ".nfc"
#define NFC_APP_SHADOW_EXTENSION ".shd"

#define NFC_APP_MF_CLASSIC_DICT_USER_PATH   (NFC_APP_FOLDER "/assets/mf_classic_dict_user.nfc")
#define NFC_APP_MF_CLASSIC_DICT_SYSTEM_PATH (NFC_APP_FOLDER "/assets/mf_classic_dict.nfc")

#define NFC_MAGIC_APP_NAME_SIZE             22
#define NFC_MAGIC_APP_TEXT_STORE_SIZE       128
#define NFC_MAGIC_APP_FILENAME_PREFIX       "NFC"
#define NFC_MAGIC_APP_BYTE_INPUT_STORE_SIZE (4)

enum NfcMagicAppCustomEvent {
    // Reserve the first 100 events for button types, MagicViewEvent and indexes, and the next 100 for
    // NfcMagicCustomEvent: a scene can still get events the previous one queued, and a shared
    // value would read as another event (a dict attack CardLost as a write's WorkerPartial).
    NfcMagicAppCustomEventReserved = 200,

    NfcMagicAppCustomEventByteInputDone,
    NfcMagicAppCustomEventCardDetected,
    NfcMagicAppCustomEventCardLost,
    NfcMagicAppCustomEventDictAttackDataUpdate,
    NfcMagicAppCustomEventDictAttackComplete,
    NfcMagicCustomEventTextInputDone,
    NfcMagicCustomEventIso15693CardDetected,
    NfcMagicCustomEventIso15693CardDetectFailed,
};

typedef struct {
    KeysDict* dict; // dictionary phases; NULL while the key cache phase runs
    MfcKeyCache* key_cache; // key cache phase only; NULL selects the dictionary above. Mirrors the
        // scene state -- prepare_view is the only place both are set
    uint8_t cache_key_index; // cache cursor within current_sector: 0 = key A, 1 = key B
    uint8_t sectors_total;
    uint8_t sectors_read;
    uint8_t current_sector;
    uint8_t keys_found;
    size_t dict_keys_total;
    size_t dict_keys_current;
    bool is_key_attack;
    uint8_t key_attack_current_sector;
    bool is_card_lost; // it was there and left, or it isn't back for the phase that began
    uint8_t ticks_to_card; // left for the card to answer a new phase, 0 when nothing waits for it
    bool is_phase_running; // its poller took over the keys found so far, so its data can be used
} NfcMagicAppMfClassicDictAttackContext;

// What the Success scene reports, passed in its scene state.
typedef enum {
    NfcMagicSuccessWrite,
    NfcMagicSuccessWriteUid,
    NfcMagicSuccessWipe,
    NfcMagicSuccessDump,
    NfcMagicSuccessGen4, // gen4_action says which
} NfcMagicSuccess;

// Why a file can't go onto the card, passed in the state of the WrongCard scene.
typedef enum {
    NfcMagicWrongFileType,
    NfcMagicWrongFileUidLength,
    NfcMagicWrongFileEmpty,
} NfcMagicWrongFile;

// What the Fail scene reports, passed in its scene state. The text for each is in that scene.
typedef enum {
    NfcMagicFailReasonWrite, // stopped partway
    NfcMagicFailReasonWriteCardLost, // the card was removed before a block was written
    NfcMagicFailReasonWriteNoKeys, // no sector keys found, so the write never started
    NfcMagicFailReasonWriteNoBlocks, // not one block can be written, so it never started either
    NfcMagicFailReasonWriteUid, // stopped partway
    NfcMagicFailReasonWriteUidMaybeNotMagic, // or an ordinary card refused it
    // The next three come from the MIFARE Classic UID write (Gen2 and plain Classic), after the key
    // search.
    NfcMagicFailReasonUidNotRead, // sector 0's trailer wasn't read with the keys found
    // Sector 0's access bits let no found key write block 0: the one that may, often key B, wasn't
    // found, or none may.
    NfcMagicFailReasonUidLocked,
    NfcMagicFailReasonUidWrongCard, // the card's UID length isn't the scanned card's
    NfcMagicFailReasonWipe, // stopped partway
    NfcMagicFailReasonWipeCardLost, // the card was removed before a block was wiped
    NfcMagicFailReasonWipeNoKeys, // no sector keys found, so the wipe never started
    NfcMagicFailReasonWipeNoBlocks,
    NfcMagicFailReasonDump,
    NfcMagicFailReasonSave, // the dump could not be saved to the SD card
    NfcMagicFailReasonGen4, // no answer to a Gen 4 command
    NfcMagicFailReasonGen4Password, // the password could not be changed
    NfcMagicFailReasonUnlock, // USCUID-UL: wrong password or the card moved, so nothing was written
    NfcMagicFailReasonNoNfcV, // no ISO15693 card answered
    NfcMagicFailReasonNoMemory, // for the plugin that comes next
    NfcMagicFailReasonNoPlugin, // it is missing, or not of this version of the app

    NfcMagicFailReasonNum,
} NfcMagicFailReason;

// Which of the short Gen 4 commands the Gen4Run scene sends.
typedef enum {
    NfcMagicGen4ActionGetInfo,
    NfcMagicGen4ActionReset, // default config, the password included
    NfcMagicGen4ActionSetPassword, // to gen4_password_new
    NfcMagicGen4ActionSetShadowMode, // to gen4_shadow_mode
    NfcMagicGen4ActionSetDirectWrite, // to gen4_direct_write
} NfcMagicGen4Action;

// Reason passed to the Iso15693WriteFail scene via its scene state so it can explain the outcome.
typedef enum {
    NfcMagicIso15693WriteFailReasonUnset, // 0, the scene manager's starting state, so a screen
        // entered without a reason cannot pass for NotMagic. Never set on purpose: the reason
        // switches crash on it.
    NfcMagicIso15693WriteFailReasonNotMagic, // the card kept its UID, so nothing was written
    NfcMagicIso15693WriteFailReasonGen3, // see Iso15693PollerResult: refused before anything was written
    NfcMagicIso15693WriteFailReasonCardLost, // the card was removed before the end. When none was found
        // at all it is NfcMagicFailReasonNoNfcV
    NfcMagicIso15693WriteFailReasonPartial, // clone: UID written but some data blocks failed, the
        // file held data at a gen1 card's registers, or the AFI or DSFID did not take. wipe: some
        // blocks would not clear
    // clone OK and nothing lost, but the card carries something the plain Success screen cannot hold.
    // Any of three findings -- readable blocks above the source still holding data from
    // before the clone, a card answering reads past the count it now reports, or a block count or IC
    // reference it goes on reporting that is not the source's -- or a gen1 clone whose file reached
    // 56/57/62/63 with nothing there, where the card has registers in place of the file's blocks.
    // None is a failure and none is Partial. Why the first two are kept apart is at
    // iso15693_poller_survey_above_source.
    NfcMagicIso15693WriteFailReasonCloneComplete,
    NfcMagicIso15693WriteFailReasonOverCapacity, // clone OK, but the file is larger than the card
        // and the blocks past its end were empty, so nothing was lost -- a success with a note
    NfcMagicIso15693WriteFailReasonNothingWiped, // wipe: not one block accepted the zero-write
    NfcMagicIso15693WriteFailReasonEmptySource, // clone: the source image has no data blocks to write
    NfcMagicIso15693WriteFailReasonNothingCloned, // clone: the UID took but not one data block did, so
        // the card carries the source's UID and none of its data
    NfcMagicIso15693WriteFailReasonUidUnexpected, // the UID moved, but to neither the
        // original nor the target. The card IS magic -- an inert tag cannot change its UID -- so it
        // must not share the NotMagic screen. The UID it answers with is in the result.
    NfcMagicIso15693WriteFailReasonGen1Leftover, // NotMagic, and what the gen1 try wrote to 56/57/62/63
        // could not be taken back
    NfcMagicIso15693WriteFailReasonUidUnverifiable, // Write UID: the requested UID is the card's own,
        // so nothing was written -- a read-back against a UID the card already has proves nothing
    NfcMagicIso15693WriteFailReasonWipeUidChanged, // wipe: the UID read back afterwards is not the one
        // the card presented before, whether or not every block cleared. No card known does that.
    NfcMagicIso15693WriteFailReasonWipeComplete, // wipe: a clean success -- the sweep was not cut and
        // nothing it reached is known to still hold data. NOT "no block refused": a block that refuses
        // every write and then reads back empty is deliberately not counted, because nothing was lost
        // there. Here rather than on the plain Success screen so it can report the
        // range it measured beside the count the card advertises, since the two can differ without
        // either being a fault. A wipe whose UID check never reached an answer still lands here and
        // says so on the third line: the wipe finished, only the identity check did not run.
    NfcMagicIso15693WriteFailReasonWipeStopped, // wipe: the sweep hit its time limit. Nothing ties the
        // cut to the advertised count -- the check is a wall-clock test at the top of every iteration,
        // so a card that accepts some writes and then answers reads at every address CAN be cut with
        // every claimed block already attempted and the cut index above that count. A high claim is
        // cut below it instead -- both sides are live, which is why the details screen branches on
        // them. (NOT the refuses-every-write card: that one clears nothing, so the wipe short-circuits
        // to NothingWiped before the WipeStopped truncation reporting -- it is NothingWiped's screen
        // that states the cut.) A
        // partial outcome, not a qualified success -- the poller reports Partial for it -- so it
        // carries the error tone and offers Retry, since re-running is the correct action when
        // data may sit above the cut.
} NfcMagicIso15693WriteFailReason;

// What the loaded plugin does with the card, see nfc_magic_app_start_job.
typedef enum {
    NfcMagicJobNone, // nothing was started
    NfcMagicJobScan,
    NfcMagicJobWrite, // or a Write UID, see write_uid_mode
    NfcMagicJobWipe,
    NfcMagicJobDump, // Gen 1 only
} NfcMagicJob;

// Which ISO15693 operation its write scene is running: a clone, a wipe or a Write-UID.
typedef enum {
    NfcMagicIso15693ModeClone, // write a saved .nfc image onto the card
    NfcMagicIso15693ModeWipe, // zero every data block on the card
    NfcMagicIso15693ModeWriteUid, // write a hand-entered UID, and nothing else
} NfcMagicIso15693Mode;

struct NfcMagicApp {
    ViewDispatcher* view_dispatcher;
    Gui* gui;
    NotificationApp* notifications;
    DialogsApp* dialogs;
    Storage* storage;

    SceneManager* scene_manager;
    NfcMagicPluginLoader* plugin_loader;
    NfcMagicJob job;
    NfcDevice* source_dev;
    NfcDevice* target_dev;
    char text_store[NFC_MAGIC_APP_TEXT_STORE_SIZE + 1];
    FuriString* file_name;
    FuriString* file_path;
    MfClassicData* dump_data; // while the Dump scene runs

    Nfc* nfc;
    NfcMagicProtocol protocol;
    Gen2Type gen2_type;
    uint8_t gen1_uid_len; // Gen1 UID length class (4/7) derived from card_uid_len; 0 if not Gen1
    uint8_t card_uid[ISO14443_3A_MAX_UID_SIZE]; // scanned card's UID; names its key cache entry
    uint8_t card_uid_len; // 0 when the card never activated (backdoor-only)
    UscuidUlData uscuid_ul_data;
    Iso15693CardInfo iso15693_card; // a label: every action looks at the card again
    bool card_lost; // Gen2, Classic & USCUID-UL: the last write or wipe ended with the card removed
    // Of the write, wipe or dump that runs. In blocks, or pages for an Ultralight.
    uint16_t write_progress_current;
    uint16_t write_progress_total; // 0 while unknown, and for a UID write
    // Not for ISO15693, which has iso15693_result
    uint16_t write_failed_count; // should have been written, and were not. Without the dump's gaps
    uint8_t write_failed_bitmap[GEN2_POLLER_BLOCK_BITMAP_SIZE]; // bit N = block or page N failed
    uint8_t uscuid_ul_password[USCUID_UL_PWD_SIZE]; // PWD-AUTH password (direct/ATS tags)
    bool uscuid_ul_password_set; // auth before writes is armed
    // Write UID: replace only the UID (and its BCCs) of the tag in the field. Armed from the card's
    // menu, which clears it when it opens, so every other Write still means writing a dump.
    bool write_uid_mode;
    uint8_t new_uid[NFC_MAGIC_UID_MAX_LEN]; // edited in place by the UID input
    uint8_t new_uid_len; // always the tag's own UID length
    NfcMagicScanner* scanner;
    NfcPoller* poller;
    Gen1aPoller* gen1a_poller;

    Gen2Poller* gen2_poller;
    bool gen2_poller_is_wipe_mode;
    bool gen2_card_changed; // the last failed run wrote something, or may have: search the keys again on
        // a retry

    Gen4Poller* gen4_poller;
    UscuidUlPoller* uscuid_ul_poller;
    // Allocated per-scene (in the ISO15693 get-info / write scenes), NOT at app startup:
    // iso15693_poller_alloc -> nfc_poller_alloc(Iso15693_3) calls nfc_config() on the shared Nfc,
    // and holding that config would make the scanner's first nfc_config() furi_check-fail.
    Iso15693Poller* iso15693_poller;
    // What Info has read, from its search for the card until it is left
    Iso15693_3Data* iso15693_data;
    // MSB-first UID to write to a magic ISO15693 card
    uint8_t iso15693_target_uid[ISO15693_3_UID_SIZE];
    NfcMagicIso15693Mode iso15693_mode; // which ISO15693 operation its write scene is running
    // Outcome of the last ISO15693 clone, wipe or Write UID, refreshed on every poller event, so
    // mid-run it carries the live progress figures, see blocks_total. See Iso15693PollerResult in
    // iso15693_poller.h for the per-field meaning and its mode dependence. After Info it is that read's
    // result: failed_bitmap marks the blocks that could not be read.
    Iso15693PollerResult iso15693_result;

    Gen4* gen4_data;

    Gen4Password gen4_password;
    Gen4Password gen4_password_new;
    NfcMagicGen4Action gen4_action;
    Gen4ShadowMode gen4_shadow_mode; // to set
    Gen4DirectWriteBlock0Mode gen4_direct_write; // to set

    NfcMagicAppMfClassicDictAttackContext nfc_dict_context;

    uint8_t byte_input_store[NFC_MAGIC_APP_BYTE_INPUT_STORE_SIZE];

    // Common Views
    MagicView* magic_view;
    Loading* loading;
    TextInput* text_input;
    ByteInput* byte_input;
    Widget* widget;
};

typedef enum {
    NfcMagicAppViewMagic,
    NfcMagicAppViewLoading,
    NfcMagicAppViewTextInput,
    NfcMagicAppViewByteInput,
    NfcMagicAppViewWidget,
} NfcMagicAppView;

_Static_assert(
    sizeof(((NfcMagicApp*)0)->write_failed_bitmap) >= USCUID_UL_FAILED_BITMAP_SIZE,
    "write_failed_bitmap must hold every page of a USCUID-UL");

void nfc_magic_app_blink_start(NfcMagicApp* nfc_magic);

void nfc_magic_app_blink_stop(NfcMagicApp* nfc_magic);

void nfc_magic_app_show_loading_popup(void* context, bool show);

bool nfc_magic_load_from_file_select(NfcMagicApp* instance);

// What the loaded dump holds is counted in blocks, or in pages for an Ultralight.
bool nfc_magic_app_is_source_in_pages(const NfcMagicApp* instance);

// The size of the card in the loaded dump, a MIFARE Classic or an Ultralight. 0 for any other.
uint16_t nfc_magic_app_get_source_size(const NfcMagicApp* instance);

// The NFC app also saves a card that it could not read in full. What the dump lacks is left alone by a
// write, on every card.
bool nfc_magic_app_is_in_source(const NfcMagicApp* instance, uint16_t index);

uint16_t nfc_magic_app_get_source_gaps(const NfcMagicApp* instance);

// True when the gap is just the pages with the password or the key, which a card never gives away. That
// is how nearly every NTAG is saved, so it is no reason to warn.
bool nfc_magic_app_is_only_password_missing(const NfcMagicApp* instance);

// True for a MIFARE Classic or Ultralight dump with nothing in it but the UID. There is nothing to
// write, and a Gen4 card would still get the dump's type and UID length.
bool nfc_magic_app_is_source_empty(const NfcMagicApp* instance);

// Gen2 and plain MIFARE Classic cards are written with sector keys, so a key search comes first.
bool nfc_magic_app_has_keys(const NfcMagicApp* instance);

// Leaves an operation for the menu it was started from. Its own scenes stay out of the way back:
// entering one of them again starts its work again, a key search or the write itself.
void nfc_magic_app_switch_to_card_menu(NfcMagicApp* instance);

// Leaves a finished operation. The card isn't what was scanned any more, so that is the start menu.
void nfc_magic_app_switch_to_start(NfcMagicApp* instance);

// Runs a failed operation again. When a failed write or wipe already changed a Gen2 or Classic card,
// that starts at the key search, since the keys and access bits read before may be out of date.
bool nfc_magic_app_retry(NfcMagicApp* instance);

void nfc_magic_app_show_success(NfcMagicApp* instance, NfcMagicSuccess success);

void nfc_magic_app_show_fail(NfcMagicApp* instance, NfcMagicFailReason reason);

void nfc_magic_app_show_partial(NfcMagicApp* instance, bool is_wipe);

void nfc_magic_app_show_wrong_file(NfcMagicApp* instance, NfcMagicWrongFile reason);

// Starts the next screen, see magic_view_open. The scene fills the model in and shows it.
MagicModel* nfc_magic_app_open_screen(
    NfcMagicApp* instance,
    MagicScreen screen,
    const char* title,
    const char* info);

void nfc_magic_app_show_screen(NfcMagicApp* instance);

// Asks for the card. same_card when it has to be the one that was scanned.
void nfc_magic_app_show_card_search(NfcMagicApp* instance, bool same_card);

// The work itself, counted in blocks or pages by nfc_magic_app_update_progress. Until then, and for work
// without a count, it is just busy. info may be NULL.
void nfc_magic_app_show_progress(
    NfcMagicApp* instance,
    const char* title,
    const char* info,
    bool is_pages);

// True once the card was found and the work on it began.
bool nfc_magic_app_is_working(NfcMagicApp* instance);

// Brings the count of a write, wipe or dump up to date, if it runs. For the tick: the worker that knows
// the numbers must not send an event for each, since the queue is short and Back waits for the worker.
void nfc_magic_app_update_progress(NfcMagicApp* instance);

// Loads a plugin, see nfc_magic_plugin_loader_load for when this may be done. When it can't, the scene
// that says so is next and the answer is false.
bool nfc_magic_app_load_plugin(NfcMagicApp* instance, NfcMagicPluginId id);

// Has the loaded plugin work on the card until it sends a NfcMagicCustomEventWorker event. The LED blinks.
void nfc_magic_app_start_job(NfcMagicApp* instance, NfcMagicJob job);

// Has to follow in any case: ends the job if it still runs, and frees what it used. Does nothing when no
// job was started.
void nfc_magic_app_stop_job(NfcMagicApp* instance);

// Starts the menu of the scanned card: its name, its UID and no items yet. Ends Write UID.
MagicModel* nfc_magic_app_open_card_menu(NfcMagicApp* instance);

// The scanned card in a word or two, for the headers.
const char* nfc_magic_app_get_card_name(const NfcMagicApp* instance);

// The UID length Write UID would keep on the scanned tag: 4 or 7. 0 when the feature is not
// offered for it: a Gen1 whose length is unknown, a Gen4 configured for a 10-byte UID, and any
// UID length other than 4 or 7.
uint8_t nfc_magic_app_get_write_uid_len(const NfcMagicApp* instance);

// Arms Write UID, from a menu or when the user picks Enter by hand. Call only when
// nfc_magic_app_get_write_uid_len is nonzero; it crashes otherwise. The input starts from the
// tag's current UID, so changing one byte means editing one byte, or from zeros when the scan gave
// no UID of that length.
void nfc_magic_app_start_write_uid(NfcMagicApp* instance);

// Arms Write UID from a card's menu and asks where the new UID comes from.
void nfc_magic_app_enter_write_uid(NfcMagicApp* instance);

#ifdef __cplusplus
}
#endif
