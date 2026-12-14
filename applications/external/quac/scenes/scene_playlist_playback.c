#include "scene_playlist_playback.h"
#include "scenes.h"
#include "../actions/playlist_limits.h"
#include "../actions/playlist_playback.h"
#include "../actions/action.h"

typedef enum {
    PlaylistRepeatMenu,
    PlaylistRepeatCount,
    PlaylistRepeatPlaying,
    PlaylistRepeatStartOnce,
} PlaylistRepeatMode;

enum {
    PlaylistRepeatOnce,
    PlaylistRepeatSetCount,
    PlaylistRepeatInfinite,
    PlaylistRepeatCountDone,
};

struct PlaylistPlayback {
    App* app;
    FuriString* path;
    FuriString* name;
    FuriString* error;
    FuriThread* thread;
    atomic_bool cancel;
    bool is_link;
    uint32_t count;
    PlaylistRepeatMode mode;
    char count_text[11];
};

static void playlist_repeat_callback(void* context, uint32_t event) {
    App* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

static void playlist_repeat_count_callback(void* context) {
    playlist_repeat_callback(context, PlaylistRepeatCountDone);
}

static bool playlist_repeat_validator(const char* text, FuriString* error, void* context) {
    UNUSED(context);
    if(!playlist_positive_number(text)) {
        furi_string_set_str(error, "Enter a play count\nfrom 1 to 4294967295");
        return false;
    }
    return true;
}

static int32_t playlist_repeat_worker(void* context) {
    struct PlaylistPlayback* playback = context;
    FuriString* path = playback->path;
    if(playback->is_link) {
        path = furi_string_alloc();
        action_ql_resolve(playback->app, playback->path, path, playback->error);
    }
    if(furi_string_empty(playback->error)) {
        action_qpl_repeat_tx(
            playback->app,
            path,
            playback->error,
            playback->count,
            &playback->cancel,
            playlist_progress_report,
            playback->app->playlist_progress);
    }
    if(playback->is_link) furi_string_free(path);
    return 0;
}

static void playlist_repeat_join(struct PlaylistPlayback* playback) {
    App* app = playback->app;
    furi_event_loop_tick_set(view_dispatcher_get_event_loop(app->view_dispatcher), 0, NULL, NULL);
    furi_thread_join(playback->thread);
    furi_thread_free(playback->thread);
    playback->thread = NULL;
    notification_message(app->notifications, &sequence_blink_stop);
}

static void playlist_repeat_tick(void* context) {
    App* app = context;
    struct PlaylistPlayback* playback = app->playlist_playback;
    if(furi_thread_get_state(playback->thread) != FuriThreadStateStopped) {
        playlist_progress_tick(app->playlist_progress);
        return;
    }

    playlist_repeat_join(playback);
    if(!furi_string_empty(playback->error)) {
        notification_message(app->notifications, &sequence_error);
        dialog_message_show_storage_error(app->dialog, furi_string_get_cstr(playback->error));
    }
    scene_manager_previous_scene(app->scene_manager);
}

static void playlist_repeat_start(App* app, uint32_t count) {
    struct PlaylistPlayback* playback = app->playlist_playback;
    playback->count = count;
    playback->mode = PlaylistRepeatPlaying;
    text_input_reset(app->text_input);
    submenu_reset(app->sub_menu);
    playlist_progress_reset(app->playlist_progress, furi_string_get_cstr(playback->name));
    view_dispatcher_switch_to_view(app->view_dispatcher, QView_PlaylistProgress);
    playback->thread =
        furi_thread_alloc_ex("QuacPlaylist", 4096, playlist_repeat_worker, playback);
    notification_message(app->notifications, &sequence_blink_start_blue);
    furi_thread_start(playback->thread);
    // Poll on the GUI thread only while playback is active.
    furi_event_loop_tick_set(
        view_dispatcher_get_event_loop(app->view_dispatcher), 100, playlist_repeat_tick, app);
}

void scene_playlist_playback_open(App* app, const Item* item, bool play_once) {
    struct PlaylistPlayback* playback = malloc(sizeof(struct PlaylistPlayback));
    playback->app = app;
    playback->path = furi_string_alloc_set(item->path);
    playback->name = furi_string_alloc_set(item->name);
    playback->error = furi_string_alloc();
    playback->is_link = item->is_link;
    playback->thread = NULL;
    playback->mode = play_once ? PlaylistRepeatStartOnce : PlaylistRepeatMenu;
    atomic_init(&playback->cancel, false);
    strlcpy(playback->count_text, "2", sizeof(playback->count_text));
    app->playlist_playback = playback;
    scene_manager_next_scene(app->scene_manager, QScene_PlaylistPlayback);
}

void scene_playlist_playback_on_enter(void* context) {
    App* app = context;
    if(app->playlist_playback->mode == PlaylistRepeatStartOnce) {
        playlist_repeat_start(app, 1);
        return;
    }
    app->playlist_playback->mode = PlaylistRepeatMenu;
    text_input_reset(app->text_input);
    submenu_reset(app->sub_menu);
    submenu_set_header(app->sub_menu, "Repeat playlist");
    submenu_add_item(app->sub_menu, "Once", PlaylistRepeatOnce, playlist_repeat_callback, app);
    submenu_add_item(
        app->sub_menu, "Set Count", PlaylistRepeatSetCount, playlist_repeat_callback, app);
    submenu_add_item(
        app->sub_menu, "Infinite", PlaylistRepeatInfinite, playlist_repeat_callback, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, QView_SubMenu);
}

bool scene_playlist_playback_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    struct PlaylistPlayback* playback = app->playlist_playback;
    if(playback->mode == PlaylistRepeatPlaying) {
        if(event.type == SceneManagerEventTypeBack) {
            atomic_store(&playback->cancel, true);
            playlist_progress_stop(app->playlist_progress);
        }
        return true;
    }
    if(event.type == SceneManagerEventTypeBack) {
        if(playback->mode == PlaylistRepeatCount) {
            scene_playlist_playback_on_enter(app);
            return true;
        }
        return false;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(playback->mode == PlaylistRepeatCount) {
        if(event.event == PlaylistRepeatCountDone) {
            uint32_t count = playlist_positive_number(playback->count_text);
            if(count) playlist_repeat_start(app, count);
        }
        return true;
    }
    switch(event.event) {
    case PlaylistRepeatOnce:
        playlist_repeat_start(app, 1);
        break;
    case PlaylistRepeatInfinite:
        playlist_repeat_start(app, 0);
        break;
    case PlaylistRepeatSetCount:
        playback->mode = PlaylistRepeatCount;
        text_input_set_header_text(app->text_input, "Total play count:");
        text_input_set_result_callback(
            app->text_input,
            playlist_repeat_count_callback,
            app,
            playback->count_text,
            sizeof(playback->count_text),
            true);
        text_input_set_validator(app->text_input, playlist_repeat_validator, app);
        view_dispatcher_switch_to_view(app->view_dispatcher, QView_TextInput);
        break;
    default:
        break;
    }
    return true;
}

void scene_playlist_playback_on_exit(void* context) {
    App* app = context;
    struct PlaylistPlayback* playback = app->playlist_playback;
    if(!playback) return;
    if(playback->thread) {
        atomic_store(&playback->cancel, true);
        playlist_repeat_join(playback);
    }
    submenu_reset(app->sub_menu);
    text_input_reset(app->text_input);
    furi_string_free(playback->path);
    furi_string_free(playback->name);
    furi_string_free(playback->error);
    free(playback);
    app->playlist_playback = NULL;
}
