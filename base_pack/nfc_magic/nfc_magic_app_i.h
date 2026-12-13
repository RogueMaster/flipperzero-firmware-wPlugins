#pragma once

#include "nfc_magic_app.h"
#include "helpers/nfc_magic_custom_events.h"
#include "helpers/mfc_key_cache.h"

#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <notification/notification_messages.h>

#include <gui/modules/submenu.h>
#include <gui/modules/popup.h>
#include <gui/modules/loading.h>
#include <gui/modules/text_input.h>
#include <gui/modules/byte_input.h>
#include <gui/modules/widget.h>
#include <views/dict_attack.h>
#include <views/write_problems.h>

#include <input/input.h>

#include "scenes/nfc_magic_scene.h"

#include <storage/storage.h>
#include <dialogs/dialogs.h>
#include <lib/toolbox/path.h>
#include <dolphin/dolphin.h>

#include "nfc_magic_icons.h"

#include <nfc/nfc.h>
#include <nfc/nfc_device.h>
#include <nfc/nfc_poller.h>
#include <toolbox/keys_dict.h>

#include "magic/nfc_magic_scanner.h"
#include "magic/nfc_magic_uid.h"
#include "magic/protocols/nfc_magic_protocols.h"
#include "magic/protocols/gen1a/gen1a_poller.h"
#include "magic/protocols/gen2/gen2_poller.h"
#include "magic/protocols/gen4/gen4_poller.h"

#include "lib/nfc/protocols/mf_classic/mf_classic_poller.h"

#define NFC_APP_FOLDER           ANY_PATH("nfc")
#define NFC_APP_EXTENSION        ".nfc"
#define NFC_APP_SHADOW_EXTENSION ".shd"

#define NFC_APP_MF_CLASSIC_DICT_USER_PATH   (NFC_APP_FOLDER "/assets/mf_classic_dict_user.nfc")
#define NFC_APP_MF_CLASSIC_DICT_SYSTEM_PATH (NFC_APP_FOLDER "/assets/mf_classic_dict.nfc")

#define NFC_MAGIC_APP_NAME_SIZE             22
#define NFC_MAGIC_APP_TEXT_STORE_SIZE       128
#define NFC_MAGIC_APP_FOLDER                ANY_PATH("nfc")
#define NFC_MAGIC_APP_EXTENSION             ".nfc"
#define NFC_MAGIC_APP_FILENAME_PREFIX       "NFC"
#define NFC_MAGIC_APP_BYTE_INPUT_STORE_SIZE (4)

enum NfcMagicAppCustomEvent {
    // Reserve the first 100 events for button types and indexes, and the next 100 for
    // NfcMagicCustomEvent: a scene can still get events the previous one queued, and a shared
    // value would read as another event (a dict attack CardLost as a write's WorkerPartial).
    NfcMagicAppCustomEventReserved = 200,

    NfcMagicAppCustomEventViewExit,
    NfcMagicAppCustomEventWorkerExit,
    NfcMagicAppCustomEventByteInputDone,
    NfcMagicAppCustomEventTextInputDone,
    NfcMagicAppCustomEventCardDetected,
    NfcMagicAppCustomEventCardLost,
    NfcMagicAppCustomEventDictAttackDataUpdate,
    NfcMagicAppCustomEventDictAttackComplete,
    NfcMagicAppCustomEventDictAttackSkip,
    NfcMagicCustomEventTextInputDone,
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
    bool is_card_present;
} NfcMagicAppMfClassicDictAttackContext;

typedef struct {
    uint8_t problem_index;
    uint8_t problem_index_abs;
    uint8_t problems_total;
    Gen2PollerWriteProblems problems;
} NfcMagicAppWriteProblemsContext;

// Reason passed to the WipeFail scene via its scene state so it can explain the failure.
typedef enum {
    NfcMagicWipeFailReasonGeneric, // an error occurred mid-wipe
    NfcMagicWipeFailReasonNoKeys, // no sector keys found, so the wipe never started
} NfcMagicWipeFailReason;

// Reason the WriteFail scene shows, passed in its scene state. Only the MIFARE Classic UID write
// (Gen2 and plain Classic, after the dict attack) sets a specific one; every other failure shows
// Generic.
typedef enum {
    NfcMagicWriteFailReasonGeneric, // an error occurred while writing
    NfcMagicWriteFailReasonUidNotRead, // sector 0's trailer wasn't read with the keys found
    // Sector 0's access bits let no found key write block 0: the one that may, often key B, wasn't
    // found, or none may.
    NfcMagicWriteFailReasonUidLocked,
    NfcMagicWriteFailReasonUidWrongCard, // the card's UID length isn't the scanned card's
} NfcMagicWriteFailReason;

struct NfcMagicApp {
    ViewDispatcher* view_dispatcher;
    Gui* gui;
    NotificationApp* notifications;
    DialogsApp* dialogs;
    Storage* storage;

    SceneManager* scene_manager;
    NfcDevice* source_dev;
    NfcDevice* target_dev;
    char text_store[NFC_MAGIC_APP_TEXT_STORE_SIZE + 1];
    FuriString* file_name;
    FuriString* file_path;
    MfClassicData* dump_data;

    Nfc* nfc;
    NfcMagicProtocol protocol;
    Gen2Type gen2_type;
    uint8_t gen1_uid_len; // Gen1 UID length class (4/7) derived from card_uid_len; 0 if not Gen1
    uint8_t card_uid[ISO14443_3A_MAX_UID_SIZE]; // scanned card's UID; names its key cache entry
    uint8_t card_uid_len; // 0 when the card never activated (backdoor-only)
    UscuidUlData uscuid_ul_data;
    uint16_t write_progress_current; // USCUID-UL: pages written so far (live progress)
    uint16_t write_progress_total; // USCUID-UL: total pages to write
    uint16_t write_failed_count; // USCUID-UL: pages that didn't take (partial clone)
    uint8_t write_failed_bitmap[USCUID_UL_FAILED_BITMAP_SIZE]; // bit N set = page N failed
    uint8_t uscuid_ul_password[USCUID_UL_PWD_SIZE]; // PWD-AUTH password (direct/ATS tags)
    bool uscuid_ul_password_set; // auth before writes is armed
    bool uscuid_ul_is_wipe_mode; // Wipe = write a synthesized factory-default dump
    // Write UID: replace only the UID (and its BCCs) of the tag in the field. Armed by the menus,
    // which clear it on entry, so every other Write still means writing a dump.
    bool write_uid_mode;
    uint8_t new_uid[NFC_MAGIC_UID_MAX_LEN]; // edited in place by the UID input
    uint8_t new_uid_len; // always the tag's own UID length
    bool source_uid_mismatch;
    NfcMagicScanner* scanner;
    NfcPoller* poller;
    Gen1aPoller* gen1a_poller;

    Gen2Poller* gen2_poller;
    bool gen2_poller_is_wipe_mode;
    uint16_t gen2_partial_blocks_total; // Gen2 wipe/clone partial: blocks on the card/dump
    uint16_t gen2_partial_failed_count; // blocks that couldn't be written (no key / read-only)
    uint8_t gen2_partial_failed_bitmap[GEN2_POLLER_BLOCK_BITMAP_SIZE]; // bit N = block N not written

    Gen4Poller* gen4_poller;
    UscuidUlPoller* uscuid_ul_poller;

    Gen4* gen4_data;

    Gen4Password gen4_password;
    Gen4Password gen4_password_new;

    NfcMagicAppMfClassicDictAttackContext nfc_dict_context;
    DictAttack* dict_attack;
    NfcMagicAppWriteProblemsContext write_problems_context;
    WriteProblems* write_problems;

    FuriString* text_box_store;
    uint8_t byte_input_store[NFC_MAGIC_APP_BYTE_INPUT_STORE_SIZE];

    // Common Views
    Submenu* submenu;
    Popup* popup;
    Loading* loading;
    TextInput* text_input;
    ByteInput* byte_input;
    Widget* widget;
};

typedef enum {
    NfcMagicAppViewMenu,
    NfcMagicAppViewPopup,
    NfcMagicAppViewLoading,
    NfcMagicAppViewTextInput,
    NfcMagicAppViewByteInput,
    NfcMagicAppViewWidget,
    NfcMagicAppViewDictAttack,
    NfcMagicAppViewWriteProblems,
} NfcMagicAppView;

void nfc_magic_app_free_dict_attack_keys(NfcMagicApp* instance);

void nfc_magic_app_blink_start(NfcMagicApp* nfc_magic);

void nfc_magic_app_blink_stop(NfcMagicApp* nfc_magic);

void nfc_magic_app_show_loading_popup(void* context, bool show);

bool nfc_magic_load_from_file_select(NfcMagicApp* instance);

// The UID length Write UID would keep on the scanned tag: 4 or 7. 0 when the feature is not
// offered for it: a Gen1 whose length is unknown, a Gen4 configured for a 10-byte UID, and any
// UID length other than 4 or 7.
uint8_t nfc_magic_app_get_write_uid_len(const NfcMagicApp* instance);

// Arms Write UID, from a menu or when the user picks Enter Manually. Call only when
// nfc_magic_app_get_write_uid_len is nonzero; it crashes otherwise. The input starts from the
// tag's current UID, so changing one byte means editing one byte, or from zeros when the scan gave
// no UID of that length.
void nfc_magic_app_start_write_uid(NfcMagicApp* instance);
