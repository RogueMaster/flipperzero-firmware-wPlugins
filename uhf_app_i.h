#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <notification/notification_messages.h>

#include <gui/modules/submenu.h>
#include <gui/modules/popup.h>
#include <gui/modules/loading.h>
#include <gui/modules/text_input.h>
#include <gui/modules/widget.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/byte_input.h>
#include <gui/modules/number_input.h>

#include <input/input.h>

#include "uhf_app.h"
#include "uhf_worker.h"
#include "uhf_device.h"
#include "uhf_tag_chip.h"
#include "uhf_tag_list_view.h"
#include "uhf_editor.h"
#include "scenes/uhf_scene.h"

#include <storage/storage.h>
#include <lib/toolbox/path.h>
#include <toolbox/path.h>
#include <flipper_format/flipper_format.h>

#include <uhf_rfid_icons.h>

#define UHF_TEXT_STORE_SIZE 128
// #define UHF_APPS_DATA_FOLDER EXT_PATH("apps_data")
// #define UHF_APPS_STORAGE_FOLDER
//     UHF_APPS_DATA_FOLDER "/"
//                          "uhf_rfid"
// #define UHF_FILE_EXTENSION ".uhf"

enum UHFCustomEvent {
    // Reserve first 100 events for button types and indexes, starting from 0
    UHFCustomEventReserved = 100,

    UHFCustomEventVerifyDone,
    UHFCustomEventViewExit,
    UHFCustomEventWorkerExit,
    UHFCustomEventWorkerFail,
    UHFCustomEventWorkerManyTags,
    UHFCustomEventWorkerLocked,
    UHFCustomEventWorkerNoAnswer,
    UHFCustomEventTextInputDone,
    UHFCustomEventTagListChanged,
    UHFCustomEventTagListSave,
    UHFCustomEventByteInputDone,
    UHFCustomEventNumberInputDone,
    UHFCustomEventEditRowsChanged,
};

// Scene state of UHFSceneReadTag: what the read scene reads
typedef enum {
    UHFReadModeSingle, // poll for any tag
    UHFReadModeSelected, // the tag picked from a multi-read (worker target)
    UHFReadModeUnlock, // the worker target once more, with the password just entered
} UHFReadMode;

// Scene state of UHFSceneReadMultiple: whether entering starts a new list
typedef enum {
    UHFReadMultipleFresh,
    UHFReadMultipleResume,
} UHFReadMultipleState;

// Scene state of UHFSceneSaveName: what gets saved under the entered name
typedef enum {
    UHFSaveModeTag, // the current tag
    UHFSaveModeTagList, // every tag found by a multi-read
} UHFSaveMode;

// Scene state of UHFSceneEditChip: which list it shows
typedef enum {
    UHFChipListVendors,
    UHFChipListModels,
} UHFChipList;

// Scene state of UHFSceneWriteTag
typedef enum {
    UHFWriteStepWrite,
    UHFWriteStepPasswordAsked, // and left without entering one, if it stays at this
} UHFWriteStep;

// Scene state of UHFSceneKillTag
typedef enum {
    UHFKillStepAskPassword,
    UHFKillStepPasswordAsked, // and left without entering one, if it stays at this
    UHFKillStepConfirm,
} UHFKillStep;

// Scene state of UHFSceneSpecial: which extra function of the chip it uses
typedef enum {
    UHFSpecialLed,
    UHFSpecialTemperature,
} UHFSpecial;

typedef enum {
    EventTypeTick,
    EventTypeKey,
} EventType;

struct UHFApp {
    UHFWorker* worker;
    ViewDispatcher* view_dispatcher;
    Gui* gui;
    NotificationApp* notifications;
    SceneManager* scene_manager;
    VariableItemList* variable_item_list;
    // Storage* storage;
    UHFDevice* uhf_device;
    char text_store[UHF_TEXT_STORE_SIZE + 1];
    FuriString* text_box_store;
    // Common Views
    Submenu* submenu;
    Popup* popup;
    Loading* loading;
    TextInput* text_input;
    Widget* widget;
    UHFTagListView* tag_list_view;
    uint32_t new_tags; // the listed tags to save, see uhf_device_check_list
    ByteInput* byte_input;
    NumberInput* number_input;
    UHFEditor editor;
    bool new_tag_unsaved; // a tag that was made here is neither saved nor written yet
    // view setting
    bool device_verified;
    bool view_device_info;
};

typedef enum {
    UHFViewMenu,
    UHFViewPopup,
    UHFViewLoading,
    UHFViewTextInput,
    UHFViewWidget,
    UHFViewVariableItemList,
    UHFViewTagList,
    UHFViewByteInput,
    UHFViewNumberInput,
} UHFView;

UHFApp* uhf_app_alloc();

void uhf_text_store_set(UHFApp* uhf, const char* text, ...);

void uhf_text_store_clear(UHFApp* uhf);

void uhf_blink_start(UHFApp* uhf);

void uhf_blink_stop(UHFApp* uhf);

// Menu items that read and saved tags have in common; the menus' own ones start at 0
enum {
    UHFTagMenuEdit = 50,
    UHFTagMenuLed,
    UHFTagMenuTemperature,
};

/** Add Edit, and the extra functions of the current tag's chip. */
void uhf_add_tag_menu_items(UHFApp* uhf, SubmenuItemCallback callback);

/** Open one of these items. Returns false for any other. */
bool uhf_open_tag_menu_item(UHFApp* uhf, uint32_t item);

/** Empty the list shared by the settings and the editor, including its OK callback. */
void uhf_reset_variable_item_list(UHFApp* uhf);

/** Ask a question of one or two short lines. Returns DialogMessageButtonBack for Back. */
DialogMessageButton
    uhf_ask(UHFApp* uhf_app, const char* question, const char* left, const char* right);

/** Show a message with a dolphin on the right, and wait for a button. Next to it is room for
 *  about 12 characters a line. Without a text (NULL), the header can have two lines.
 *  Returns whether action was chosen (NULL for only a Back button). */
bool uhf_show_message(
    UHFApp* uhf,
    const Icon* icon,
    const char* header,
    const char* text,
    const char* action);

void uhf_show_loading_popup(void* context, bool show);

/** Check if memory is set to pattern
 *
 * @warning    zero size will return false
 *
 * @param[in]  data     Pointer to the byte array
 * @param[in]  pattern  The pattern
 * @param[in]  size     The byte array size
 *
 * @return     True if memory is set to pattern, false otherwise
 */
bool uhf_is_memset(const uint8_t* data, const uint8_t pattern, size_t size);

char* convertToHexString(uint8_t* array, size_t length);

// Layout of hex dumps in text scroll elements: 8 bytes as 4 words per line,
// "E280 1160 6000 0209" is 19 monospace glyphs (114px).
#define UHF_HEX_BYTES_PER_LINE 8
#define UHF_HEX_SCROLL_X       2
#define UHF_HEX_SCROLL_WIDTH   118

/** Append the banks in a WriteMask, like "EPC + User", with a line break after per_line. */
void uhf_format_banks(FuriString* out, uint8_t banks, size_t per_line);

/** Append data as monospace hex lines grouped by 16-bit word, for a text scroll element. */
void uhf_format_hex_words(FuriString* out, const uint8_t* data, size_t size);

/** Add a bold label at x and its value, in monospace, at value_x. */
void uhf_widget_add_field(
    Widget* widget,
    uint8_t x,
    uint8_t value_x,
    uint8_t y,
    const char* label,
    const char* value);

/** Add a row with the PC and CRC of the tag's EPC bank. */
void uhf_widget_add_pc_crc(Widget* widget, uint8_t y, UHFTag* uhf_tag);

// bool uhf_save_read_data(UHFResponseData* uhf_response_data, Storage* storage, const char* filename);
