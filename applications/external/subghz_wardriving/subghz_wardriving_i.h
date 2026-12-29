#pragma once

#include "helpers/subghz_wardriving_types.h"
#include <lib/subghz/types.h>
#include "subghz_wardriving.h"
#include "views/receiver.h"
#include "views/panel.h"
#include "views/screens.h"

#include <gui/gui.h>
#include <assets_icons.h>
#include <dialogs/dialogs.h>
#include <gui/scene_manager.h>
#include <notification/notification_messages.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/popup.h>
#include <gui/modules/text_input.h>

#include "scenes/subghz_wardriving_scene.h"
#include <lib/subghz/subghz_ignore_list.h>
#include <lib/subghz/subghz_setting.h>
#include <lib/subghz/receiver.h>
#include <lib/subghz/transmitter.h>

#include "subghz_wardriving_history.h"
#include "subghz_wardriving_last_settings.h"

#include <gui/modules/variable_item_list.h>
#include <flipper_application/plugins/composite_resolver.h>
#include <lib/toolbox/path.h>

#include "helpers/subghz_wardriving_txrx.h"
#include "helpers/subghz_wardriving_gps.h"

#define SUBGHZ_MAX_LEN_NAME    64
#define SUBGHZ_MEASURE_LOADING false

#define SUBGHZ_RAW_THRESHOLD_MIN (-90.0f)

#define SUBGHZ_WARDR_APP_FOLDER EXT_PATH("subghz/wardriving")

struct SubGhz {
    Gui* gui;
    NotificationApp* notifications;

    SubGhzWarDrivingTxRx* txrx;

    SceneManager* scene_manager;
    ViewDispatcher* view_dispatcher;

    Popup* popup;
    TextInput* text_input;
    DialogsApp* dialogs;
    FuriString* file_path;
    char file_name_tmp[SUBGHZ_MAX_LEN_NAME];
    SubGhzNotificationState state_notifications;

    SubGhzViewReceiver* subghz_receiver;
    SubGhzPanel* panel;
    VariableItemList* variable_item_list;
    // Only while one of the three screens with settings is open
    PluginManager* settings_plugin;
    CompositeApiResolver* settings_api;

    SubGhzLastSettings* last_settings;
    // The list of the Sub-GHz app, with a switch of our own in last_settings
    SubGhzIgnoreList* ignore_list;

    bool locked;

    SubGhzRxKeyState rx_key_state;

    // A decoded signal arrives on the radio worker thread, while the app's own thread shows,
    // sends, saves and deletes from the same list. Hold it around every use of the history and
    // around replacing gps, or stop RX first. Never while RX is started or stopped: that waits
    // for the worker
    FuriMutex* history_mutex;
    SubGhzHistory* history;
    // The signal that is open or being sent, 0 for none. New ones never push it out
    uint16_t open_id;

    SubGhzGPS* gps;

    // Of the opened file
    SubGhzGeoPoint file_point;

    FuriTimer* timer;
};

/** Send a signal with the preset that is set, until subghz_signal_release(). If that fails, the scene
 * NotSent opens and says why */
bool subghz_tx_start(SubGhz* subghz, FlipperFormat* flipper_format);

/** Is the radio still sending? Blinks for as long as it does. Call it on every tick */
bool subghz_tx_is_running(SubGhz* subghz);

/** Why a signal was not sent, a word or two */
const char* subghz_tx_error_text(SubGhzTxRxStartTxState state);

/** Custom events of the shared view */
void subghz_panel_callback(void* context, uint32_t event);

/** "433.92" */
void subghz_format_frequency(uint32_t frequency, char* out, size_t size);

/** The frequency and the modulation as the info of the screen, "433.92 AM" */
void subghz_panel_set_radio(SubGhzPanelModel* model, const SubGhzRadioPreset* preset);

/** Title and text of a signal, from the decoder it is loaded into */
void subghz_panel_set_signal(SubGhz* subghz, SubGhzPanelModel* model);

void subghz_panel_set_gps(SubGhz* subghz, SubGhzPanelModel* model);

/** Load the open signal into its decoder. Called with history_mutex held or RX stopped
 *
 * @param idx  set to its place in the history
 */
bool subghz_signal_load(SubGhz* subghz, uint16_t* idx);

/** Set the radio to what a signal of the list was received with. Called with RX stopped */
void subghz_signal_tune(SubGhz* subghz, uint16_t idx);

/** Send the open signal until subghz_signal_release(), on its own frequency and modulation.
 * Receives again if that fails */
bool subghz_signal_send(SubGhz* subghz);

/** OK was let go: the signal is sent to its end, subghz_signal_tick() tells when that is */
void subghz_signal_release(SubGhz* subghz);

/** Call on every tick. Receives again once everything is sent
 *
 * @return true for as long as the radio sends
 */
bool subghz_signal_tick(SubGhz* subghz);

/** Stop at once, wherever the signal is, and receive again */
void subghz_signal_stop(SubGhz* subghz);

/** Receive on the frequency and modulation set for Read, not those of the last opened signal */
void subghz_rx_restart(SubGhz* subghz);

/** Neither send nor receive */
void subghz_radio_stop(SubGhz* subghz);

/** Is there no room for the next signal, and no old one that gives way? As the last look at the
 * memory found it: the LED must not say something else than the screen */
bool subghz_list_is_full(SubGhz* subghz);

/** Go on with the radio inside if the module is gone while it receives: that reads back as a steady
 * signal level, so nothing else would tell. Called on every tick */
void subghz_radio_tick(SubGhz* subghz);

/** The LED and the next frequency. Receiving goes on behind the screens that are opened from Read,
 * unless the settings need the memory. Called on every tick, does nothing while the radio is off or
 * sends */
void subghz_rx_tick(SubGhz* subghz);

SubGhzGpsReport subghz_gps_get_report(SubGhz* subghz);

/** Restart GPS if its settings changed */
void subghz_gps_reload(SubGhz* subghz);

/** Set by the user, or needed by the repeater: it repeats what no decoder knows as well */
bool subghz_bin_raw_is_on(SubGhz* subghz);

/** Write the settings, and say so if that fails */
void subghz_settings_save(SubGhz* subghz);

/** The folders of the app, also on a card that was put in later */
void subghz_make_folders(Storage* storage);

/** @param replaces  there is a file of that name already */
bool subghz_save_protocol_to_file(
    FlipperFormat* flipper_format,
    SubGhzGeoPoint point,
    const char* dev_file_name,
    bool replaces);

/** A name for a new file, SUBGHZ_MAX_LEN_NAME long. Called with history_mutex held or RX stopped
 *
 * @param detailed  with the time even if the names of the Flipper are set to random words
 */
void subghz_file_name_make(SubGhz* subghz, uint16_t idx, bool detailed, char* name);

/** The name of the opened file without its extension */
void subghz_file_name_get(SubGhz* subghz, char* name, size_t size);

/** Save a signal of the list under a name made from its time. Called with history_mutex held */
bool subghz_save_history_item(SubGhz* subghz, uint16_t idx, const char* folder);

/** Write the signals that wait for it. Called on every tick */
void subghz_autosave(SubGhz* subghz);
bool subghz_load_protocol_from_file(SubGhz* subghz);
bool subghz_rename_file(SubGhz* subghz, const char* path);
bool subghz_delete_file(SubGhz* subghz);
void subghz_file_name_clear(SubGhz* subghz);

extern const NotificationSequence subghz_sequence_rx;
extern const NotificationSequence subghz_sequence_rx_locked;
