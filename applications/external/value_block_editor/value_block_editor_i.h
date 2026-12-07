#pragma once

#include <furi.h>

#include <gui/gui.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>

#include <gui/modules/dialog_ex.h>
#include <gui/modules/popup.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/widget.h>

#include <dialogs/dialogs.h>
#include <storage/storage.h>
#include <notification/notification_messages.h>

#include "scenes/vbe_scene.h"
#include "views/vbe_digit_input.h"
#include "views/vbe_list.h"
#include "views/vbe_progress_view.h"
#include "views/vbe_value_view.h"
#include "vbe_keys.h"
#include "vbe_nfc.h"
#include "vbe_plan.h"
#include "vbe_writer.h"
#include "vbe_session.h"
#include "value_block_editor_icons.h"
#include "vbe_storage.h"

#define TAG "VBE"

#define VBE_VERSION "1.0"

typedef enum {
    VbeViewSubmenu,
    VbeViewVariableItemList,
    VbeViewWidget,
    VbeViewPopup,
    VbeViewDigitInput,
    VbeViewList,
    VbeViewDialogEx,
    VbeViewValue,
    VbeViewTextInput,
    VbeViewProgress,
} VbeView;

enum VbeCustomEvent {
    // Submenu item indexes (0..99) are sent as they are.
    VbeCustomEventReserved = 100,

    VbeCustomEventPopupDone,
    VbeCustomEventSettingsCustomStep,
    VbeCustomEventDigitDone,
    VbeCustomEventFileChosen,
    VbeCustomEventFileLoadFailed,
    VbeCustomEventFileCancelled,
    VbeCustomEventDialogLeft,
    VbeCustomEventDialogCenter,
    VbeCustomEventDialogRight,
    VbeCustomEventValueMenu,
    VbeCustomEventOpenPending,
    VbeCustomEventFieldSetupOpen,
    VbeCustomEventFieldSetupSave,
    VbeCustomEventFieldSetupDelete,
    VbeCustomEventTextDone,
    VbeCustomEventKeyFileChosen,
    VbeCustomEventKeyFileInvalid,
    VbeCustomEventKeyFileCancelled,
    VbeCustomEventReaderDone,
    VbeCustomEventReaderFailed,
    VbeCustomEventReaderCardLost,
    VbeCustomEventReaderWrongType,
    VbeCustomEventWriterCardFound,
    VbeCustomEventWriterDone,
    VbeCustomEventWriterWrongCard,
    VbeCustomEventWriterCardLost,
    VbeCustomEventWriterFailed,
    VbeCustomEventWriterStopped, // Back pressed while writing

    // Must stay last: list item ids are sent as VbeCustomEventListItem + id.
    VbeCustomEventListItem = 1000,
};

typedef struct {
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;

    Gui* gui;
    Storage* storage;
    NotificationApp* notifications;
    DialogsApp* dialogs;

    Submenu* submenu;
    VariableItemList* variable_item_list;
    Widget* widget;
    Popup* popup;
    VbeDigitInput* digit_input;
    VbeList* list;
    DialogEx* dialog_ex;
    VbeValueView* value_view;
    TextInput* text_input;
    VbeProgressView* progress_view;

    uint32_t view_switch_tick;
    VbeSettings settings;
    VbeSession* session;
    uint8_t edit_block; // block open in Value / ValueMenu / BlockInfo
    uint32_t open_target; // scene to open once the warning is accepted (Value or Field)
    bool open_pending; // Card should open edit_block once the sector 0 warning is accepted
    const char* pending_toast; // shown by the next Card / Value screen (string literal)
    uint32_t error_back_to; // scene the Error popup returns to
    FuriString* dialog_text; // DialogEx does not copy its text
    FuriString* out_path; // where the dump will be saved

    // Card reading
    VbeKeyList key_list;
    VbeReader* reader;
    char dump_uid_str[21]; // UID of the key dump, for the "other card" warning
    bool keys_from_other_card;

    // Card writing
    VbeWriter* writer;
    uint8_t write_done_count; // blocks the card holds with their target, over all attempts
    VbeWriteStatus write_status; // last terminal status from the worker
    char write_header[24];
    char write_text[96];
    uint32_t write_result_event; // which VbeCustomEventWriter* ended the write
    char uncertain_text[48]; // toast: "SxBy may be written"
    char blocked_text[80]; // why the review refuses to write

    // Advanced mode
    VbeLayout layouts[VBE_LAYOUTS_MAX];
    uint8_t layout_count;
    VbeField edit_field; // field open in Field / FieldMenu
    int8_t edit_layout; // index into layouts, -1 if the field is not a saved layout
    bool standalone; // Advanced opened from the main menu: no dump or card loaded
    int8_t setup_layout; // layout being edited in FieldSetup, -1 for a new one
    bool name_from_setup; // LayoutName / DeleteLayout were started from FieldSetup
    VbeField setup_field; // last values in FieldSetup (kept during the session)
    char name_buf[VBE_LAYOUT_NAME_MAX + 1];

    // Folder/file last picked in the dump browser.
    FuriString* dump_path;

    // Text for the Error scene (string literals only).
    const char* error_header;
    const char* error_text;
    char error_buf[40]; // for error_text built at run time

    // Result of the last digit editor, handed over through a custom event.
    bool digit_negative;
    uint64_t digit_magnitude;
} VbeApp;

/** Fills the shared DialogEx. Text is copied into app->dialog_text. Results arrive as
 *  VbeCustomEventDialogLeft/Center/Right. NULL buttons are left out. */
void vbe_show_dialog(
    VbeApp* app,
    const char* header,
    const char* text,
    const char* left,
    const char* center,
    const char* right);

/** Saves the working copy to app->out_path. On success the session is committed. */
bool vbe_save_dump(VbeApp* app);

/** Opens an advanced field: refuses locked sectors (Error popup that returns to `back_scene`),
 *  asks about sector 0, then shows the Field screen. `layout` is -1 for an unsaved field. */
/** Switches the view and remembers when, so a second click meant for the previous screen can be
 *  dropped (see vbe_custom_event_callback). */
void vbe_switch_view(VbeApp* app, uint32_t view);

/** Sounds. They do nothing when Sound is off in the settings, and the Flipper's own sound
 *  setting (volume, stealth mode) applies on top. Safe to call from any thread. */
typedef enum {
    VbeSoundTick, // short beep: card found, block written
    VbeSoundSuccess,
    VbeSoundError,
} VbeSound;
void vbe_sound(VbeApp* app, VbeSound sound);

void vbe_open_field(VbeApp* app, const VbeField* field, int8_t layout, uint32_t back_scene);
