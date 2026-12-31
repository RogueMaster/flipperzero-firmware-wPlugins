#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <stdlib.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/modules/validators.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <flipper_application/plugins/composite_resolver.h>
#include <loader/firmware_api/firmware_api.h>
#include <flipper_application/plugins/plugin_manager.h>
#include <loader/firmware_api/firmware_api.h>
#include <flipper_application/flipper_application.h>
#include <gui/modules/submenu.h>
#include <gui/modules/popup.h>
#include <gui/modules/loading.h>
#include <gui/modules/text_input.h>
#include <gui/modules/text_box.h>
#include <gui/modules/widget.h>
#include <gui/modules/byte_input.h>
#include <gui/modules/popup.h>
#include "scenes/metroflip_scene.h"
#include <lib/flipper_format/flipper_format.h>
#include <toolbox/name_generator.h>
#include <lib/nfc/protocols/mf_classic/mf_classic.h>
#include <lib/nfc/protocols/mf_ultralight/mf_ultralight.h>
#include <lib/nfc/helpers/nfc_data_generator.h>
#include <furi_hal_bt.h>
#include <notification/notification_messages.h>

#include "scenes/desfire.h"
#include "scenes/nfc_detected_protocols.h"
#include "scenes/keys.h"
#include <lib/nfc/nfc.h>
#include <nfc/nfc_poller.h>
#include <nfc/nfc_scanner.h>
#include <datetime.h>
#include <dolphin/dolphin.h>
#include <locale/locale.h>
#include <stdio.h>
#include <strings.h>
#include <flipper_application/flipper_application.h>
#include <loader/firmware_api/firmware_api.h>
#include <applications/services/storage/storage.h>
#include <applications/services/dialogs/dialogs.h>

#include "scenes/metroflip_scene.h"

#include "api/calypso/calypso_i.h"
#include "api/suica/suica_structs.h"


#define METROFLIP_FILE_EXTENSION                   ".nfc"
typedef struct ClassicReader ClassicReader;

typedef struct Metroflip {
    Gui* gui;
    SceneManager* scene_manager;
    ViewDispatcher* view_dispatcher;
    NotificationApp* notifications;
    Submenu* submenu;
    TextInput* text_input;
    Popup* popup;
    FuriString* text_box_store;
    Widget* widget;

    Nfc* nfc;
    NfcPoller* poller;
    NfcScanner* scanner;
    NfcDevice* nfc_device;
    NfcDetectedProtocols* detected_protocols;

    // save stuff
    char save_buf[248];

    //plugin manager
    PluginManager* plugin_manager;

    //api
    CompositeApiResolver* resolver;

    // card details:
    const char* card_type;
    bool auto_mode;
    CardType mfc_card_type;
    bool keys_needed; // this MIFARE Classic card could not be read, or not enough of it
    ClassicReader* classic_reader; // while it is read
    uint32_t last_size; // of a DESFire card that could not be read completely
    uint8_t same_sizes; // how many attempts got the same amount of data
    uint8_t records_tries; // to read the DESFire files that the firmware leaves out
    bool is_reading_records;
    NfcProtocol protocol;
    char file_path[256];
    char delete_file_path[256];
    bool is_desfire;
    uint8_t hist_bytes[32];
    uint32_t hist_bytes_count;


    // Calypso specific context
    CalypsoContext* calypso_context;
    FuriString* calypso_file_data; // of any card that a plugin saves as text, empty for the others

    // Suica
    SuicaContext* suica_context;

    DialogsApp* dialogs;

    bool data_loaded;

    // Card view (canvas-based multi-page display, managed by plugins)
    View* card_view;

    // Custom main menu view
    View* main_menu;

    // Scan animation view
    View* scan_anim;

} Metroflip;

enum MetroflipCustomEvent {
    // Reserve first 100 events for button types and indexes, starting from 0
    MetroflipCustomEventReserved = 100,

    MetroflipCustomEventViewExit,
    MetroflipCustomEventByteInputDone,
    MetroflipCustomEventTextInputDone,
    MetroflipCustomEventWorkerExit,

    MetroflipCustomEventPollerDetect,
    MetroflipCustomEventPollerSuccess,
    MetroflipCustomEventPollerFail,
    MetroflipCustomEventPollerSelectFailed,
    MetroflipCustomEventPollerFileNotFound,

    MetroflipCustomEventCardLost,
    MetroflipCustomEventCardDetected,
    MetroflipCustomEventWrongCard,
    MetroflipCustomEventSaveRequest,
    MetroflipCustomEventDeleteRequest,
    MetroflipCustomEventTick,
};

typedef enum {
    MetroflipPollerEventTypeStart,
    MetroflipPollerEventTypeCardDetect,

    MetroflipPollerEventTypeSuccess,
    MetroflipPollerEventTypeFail,
} MetroflipPollerEventType;

typedef enum {
    MetroflipViewSubmenu,
    MetroflipViewTextInput,
    MetroflipViewByteInput,
    MetroflipViewPopup,
    MetroflipViewMenu,
    MetroflipViewLoading,
    MetroflipViewTextBox,
    MetroflipViewWidget,
    MetroflipViewUart,
    MetroflipViewCanvas,   /* Used by plugins (e.g. Suica) for custom views */
    MetroflipViewCardView, /* Persistent card view - never conflicts with plugin views */
} MetroflipView;

CardType determine_card_type(Nfc* nfc, MfClassicData* mfc_data, bool data_loaded);

/* Reads the MIFARE Classic card at the antenna. Its type is known from a few keys that are tried
 * first, or unknown. Many cards have keys that are all different, and can only be recognised by
 * their data. If this one was saved in the NFC app before, that has left the keys on the SD card.
 *
 * The start returns false if the card was moved away. Otherwise the firmware reads the card in the
 * background with app->poller, until MetroflipCustomEventPollerSuccess. Then stop the poller, and
 * finish puts the card into app->nfc_device. Free the reader after the poller in any case */
bool classic_reader_start(Metroflip* app);
void classic_reader_finish(Metroflip* app);
bool classic_reader_is_card_gone(Metroflip* app); // to be called on each tick
void classic_reader_free(Metroflip* app);

/* Ends this app and opens the NFC app, which can find the keys of a card. When the user leaves it,
 * this one starts again and scans */
void metroflip_open_nfc_app(Metroflip* app);

/* Starts to read the files with records of the DESFire card in app->nfc_device with app->poller, or
 * returns false if none are missing. At the end there is a MetroflipCustomEventPollerSuccess, or a
 * MetroflipCustomEventCardLost */
bool desfire_start_reading_records(Metroflip* app);

#ifdef FW_ORIGIN_Official
#define submenu_add_lockable_item(                                             \
    submenu, label, index, callback, callback_context, locked, locked_message) \
    if(!(locked)) submenu_add_item(submenu, label, index, callback, callback_context)
#endif

void metroflip_plugin_manager_alloc(Metroflip* app);

///////////////////////////////// Calypso / EN1545 /////////////////////////////////

#define Metroflip_POLLER_MAX_BUFFER_SIZE 1024

#define epoch 852073200
