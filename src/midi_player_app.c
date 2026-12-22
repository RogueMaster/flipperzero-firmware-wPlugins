#include "midi_player.h"
#include "midi_player_view.h"

#include "midi_player_icons.h"

#include <furi.h>
#include <dialogs/dialogs.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <gui/view_dispatcher.h>
#include <storage/storage.h>
#include <toolbox/path.h>
#include <toolbox/saved_struct.h>

#include <stdlib.h>
#include <string.h>

#define SONGS_PATH    APP_DATA_PATH("songs")
#define SETTINGS_PATH APP_DATA_PATH("settings.bin")
#define DEMO_PATH     APP_ASSETS_PATH("songs/ode_to_joy.mid")

#define SETTINGS_MAGIC   (0x4DU)
#define SETTINGS_VERSION (1U)

#define VOLUME_STEP_PERCENT (10)
#define SEEK_STEP_MS        (5000)
#define TICK_PERIOD_MS      (100U)

typedef enum {
    AppViewMenu,
    AppViewPlayer,
    AppViewHelp,
} AppView;

typedef enum {
    AppMenuItemBrowse,
    AppMenuItemDemo,
    AppMenuItemHelp,
} AppMenuItem;

typedef struct {
    uint8_t volume_percent;
    uint8_t mode;
} AppSettings;

typedef struct {
    Gui* gui;
    Storage* storage;
    DialogsApp* dialogs;
    ViewDispatcher* view_dispatcher;
    Submenu* menu;
    Widget* help;
    MidiPlayerView* player_view;
    MidiPlayer* player;
    AppView current_view;
    FuriString* song_path;
    FuriString* browser_path; // Last picked song, so the browser reopens at it
    bool opened_from_browser;
} App;

static const char* const help_text = "\e#Player\n"
                                     "OK: pause, play, replay\n"
                                     "Hold OK: sound mode\n"
                                     "Left/Right: skip 5 seconds\n"
                                     "Up/Down: volume\n"
                                     "Back: song list\n"
                                     "\e#Sound modes\n"
                                     "Melody plays the lead part.\n"
                                     "Arpeggio cycles through all\n"
                                     "notes for fuller chords.\n"
                                     "\e#Adding songs\n"
                                     "Copy .mid files to this SD\n"
                                     "card folder:\n"
                                     "apps_data/midi_player/songs\n";

static void app_switch_to_view(App* app, AppView view) {
    app->current_view = view;
    view_dispatcher_switch_to_view(app->view_dispatcher, view);
}

static void app_play(App* app) {
    FuriString* title = furi_string_alloc();
    path_extract_filename(app->song_path, title, true);
    midi_player_view_set_title(app->player_view, furi_string_get_cstr(title));
    furi_string_free(title);

    midi_player_start(app->player, furi_string_get_cstr(app->song_path));
    const MidiPlayerState state = midi_player_get_state(app->player);
    midi_player_view_update(app->player_view, &state);
    app_switch_to_view(app, AppViewPlayer);
}

/** Pick a song and play it, or go to the menu if nothing was picked. */
static void app_browse(App* app) {
    // The browser runs in another thread, where app path aliases do not work
    FuriString* songs_path = furi_string_alloc_set_str(SONGS_PATH);
    storage_common_resolve_path_and_ensure_app_directory(app->storage, songs_path);
    storage_simply_mkdir(app->storage, furi_string_get_cstr(songs_path));
    if(furi_string_empty(app->browser_path)) {
        furi_string_set(app->browser_path, songs_path);
    }

    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, ".mid", &I_midi_player_10px);
    options.base_path = furi_string_get_cstr(songs_path);
    options.hide_ext = false;

    if(dialog_file_browser_show(app->dialogs, app->song_path, app->browser_path, &options)) {
        furi_string_set(app->browser_path, app->song_path);
        app->opened_from_browser = true;
        app_play(app);
    } else {
        app_switch_to_view(app, AppViewMenu);
    }
    furi_string_free(songs_path);
}

static void app_menu_callback(void* context, uint32_t index) {
    App* app = context;
    // Handled as a custom event, because the browser blocks until it is closed
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

static bool app_custom_event_callback(void* context, uint32_t event) {
    App* app = context;
    switch(event) {
    case AppMenuItemBrowse:
        app_browse(app);
        return true;
    case AppMenuItemDemo:
        furi_string_set_str(app->song_path, DEMO_PATH);
        app->opened_from_browser = false;
        app_play(app);
        return true;
    case AppMenuItemHelp:
        app_switch_to_view(app, AppViewHelp);
        return true;
    default:
        return false;
    }
}

static bool app_navigation_event_callback(void* context) {
    App* app = context;
    if(app->current_view == AppViewMenu) {
        return false; // Exit the app
    }

    if(app->current_view == AppViewPlayer) {
        midi_player_stop(app->player);
        if(app->opened_from_browser) {
            view_dispatcher_send_custom_event(app->view_dispatcher, AppMenuItemBrowse);
            return true;
        }
    }
    app_switch_to_view(app, AppViewMenu);
    return true;
}

static void app_tick_event_callback(void* context) {
    App* app = context;
    if(app->current_view == AppViewPlayer) {
        const MidiPlayerState state = midi_player_get_state(app->player);
        midi_player_view_update(app->player_view, &state);
    }
}

static void app_adjust_volume(App* app, int32_t change) {
    const MidiPlayerState state = midi_player_get_state(app->player);
    const int32_t volume = (int32_t)state.volume_percent + change;
    midi_player_set_volume(app->player, (uint8_t)CLAMP(volume, 100, 0));
}

static void app_player_input_callback(InputKey key, InputType type, void* context) {
    App* app = context;
    const MidiPlayerState state = midi_player_get_state(app->player);
    const bool can_replay = state.status == MidiPlayerStatusDone ||
                            state.status == MidiPlayerStatusError;

    if(key == InputKeyOk) {
        if(type == InputTypeShort) {
            if(can_replay) {
                app_play(app);
            } else {
                midi_player_toggle_pause(app->player);
            }
        } else if(type == InputTypeLong) {
            midi_player_set_mode(
                app->player,
                state.mode == MidiPlayerModeMelody ? MidiPlayerModeArpeggio :
                                                     MidiPlayerModeMelody);
        }
        return;
    }

    if(type != InputTypeShort && type != InputTypeRepeat) {
        return;
    }
    if(key == InputKeyUp) {
        app_adjust_volume(app, VOLUME_STEP_PERCENT);
    } else if(key == InputKeyDown) {
        app_adjust_volume(app, -VOLUME_STEP_PERCENT);
    } else if(key == InputKeyLeft) {
        midi_player_seek(app->player, -SEEK_STEP_MS);
    } else if(key == InputKeyRight) {
        midi_player_seek(app->player, SEEK_STEP_MS);
    }
}

static void app_load_settings(App* app) {
    AppSettings settings;
    if(saved_struct_load(
           SETTINGS_PATH, &settings, sizeof(settings), SETTINGS_MAGIC, SETTINGS_VERSION)) {
        midi_player_set_volume(app->player, settings.volume_percent);
        midi_player_set_mode(
            app->player,
            settings.mode == MidiPlayerModeArpeggio ? MidiPlayerModeArpeggio :
                                                      MidiPlayerModeMelody);
    }
}

static void app_save_settings(App* app) {
    const MidiPlayerState state = midi_player_get_state(app->player);
    const AppSettings settings = {
        .volume_percent = state.volume_percent,
        .mode = (uint8_t)state.mode,
    };
    saved_struct_save(
        SETTINGS_PATH, &settings, sizeof(settings), SETTINGS_MAGIC, SETTINGS_VERSION);
}

static App* app_alloc(void) {
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(*app));
    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->song_path = furi_string_alloc();
    app->browser_path = furi_string_alloc();
    app->player = midi_player_alloc(app->storage);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, app_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, app_navigation_event_callback);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, app_tick_event_callback, furi_ms_to_ticks(TICK_PERIOD_MS));

    app->menu = submenu_alloc();
    submenu_set_header(app->menu, "MIDI Player");
    submenu_add_item(app->menu, "Browse Songs", AppMenuItemBrowse, app_menu_callback, app);
    submenu_add_item(app->menu, "Play Demo Song", AppMenuItemDemo, app_menu_callback, app);
    submenu_add_item(app->menu, "Help", AppMenuItemHelp, app_menu_callback, app);
    view_dispatcher_add_view(app->view_dispatcher, AppViewMenu, submenu_get_view(app->menu));

    app->player_view = midi_player_view_alloc();
    midi_player_view_set_input_callback(app->player_view, app_player_input_callback, app);
    view_dispatcher_add_view(
        app->view_dispatcher, AppViewPlayer, midi_player_view_get_view(app->player_view));

    app->help = widget_alloc();
    widget_add_text_scroll_element(app->help, 0, 0, 128, 64, help_text);
    view_dispatcher_add_view(app->view_dispatcher, AppViewHelp, widget_get_view(app->help));

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    return app;
}

static void app_free(App* app) {
    view_dispatcher_remove_view(app->view_dispatcher, AppViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, AppViewPlayer);
    view_dispatcher_remove_view(app->view_dispatcher, AppViewHelp);
    submenu_free(app->menu);
    midi_player_view_free(app->player_view);
    widget_free(app->help);
    view_dispatcher_free(app->view_dispatcher);

    midi_player_free(app->player);
    furi_string_free(app->browser_path);
    furi_string_free(app->song_path);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t midi_player_app(void* context) {
    UNUSED(context);

    App* app = app_alloc();
    app_load_settings(app);
    app_switch_to_view(app, AppViewMenu);
    view_dispatcher_run(app->view_dispatcher);

    midi_player_stop(app->player);
    app_save_settings(app);
    app_free(app);
    return 0;
}
