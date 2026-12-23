#include "../trident_i.h"
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>

#define TRIDENT_LOG_DIR "/ext/apps_data/trident/logs"

static void trident_scene_console_ok_cb(void* context) {
    TridentApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, TridentCustomEventConsoleSend);
}

static void trident_scene_console_save_cb(void* context) {
    TridentApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, TridentCustomEventConsoleSave);
}

static void trident_scene_console_key_cb(void* context, InputKey key) {
    TridentApp* app = context;
    if(key == InputKeyLeft) {
        view_dispatcher_send_custom_event(app->view_dispatcher, TridentCustomEventConsoleStop);
    } else if(key == InputKeyRight) {
        view_dispatcher_send_custom_event(app->view_dispatcher, TridentCustomEventConsoleRerun);
    }
}

static void console_update_footer(TridentApp* app) {
    if(app->stop_follow_up[0]) {
        console_view_set_footer_left(app->console_view, "<List OK >Re");
    } else {
        console_view_set_footer_left(app->console_view, "<Stp OK >Re");
    }
}

void trident_scene_console_on_enter(void* context) {
    TridentApp* app = context;
    ConsoleView* cv = app->console_view;

    trident_link_ensure(app);
    console_view_set_ok_callback(cv, trident_scene_console_ok_cb, app);
    console_view_set_long_ok_callback(cv, trident_scene_console_save_cb, app);
    console_view_set_key_callback(cv, trident_scene_console_key_cb, app);
    console_view_set_footer_right(cv, "");
    console_view_set_autoscroll(cv, app->settings.autoscroll);
    console_view_set_channel(
        cv, app->settings.uart_channel == TridentUartLpuart ? "15/16" : "13/14");
    app->console_keep_running = false;

    if(app->stop_follow_up[0]) {
        console_view_set_empty(
            cv, "Scanning... press < when done", "<List results  >Rerun", "OK:Send  Hold OK:Save");
    } else {
        console_view_set_empty(
            cv, "Waiting for board data...", "OK:Send <Stop >Rerun", "Hold OK: Save to SD");
    }

    console_update_footer(app);

    if(app->pending_cmd[0]) {
        console_view_clear(cv);
        console_view_set_header(cv, app->pending_title);

        strncpy(app->last_console_cmd, app->pending_cmd, sizeof(app->last_console_cmd) - 1);
        app->last_console_cmd[sizeof(app->last_console_cmd) - 1] = '\0';

        char line[TRIDENT_CMD_MAX];
        snprintf(line, sizeof(line), "%.62s\n", app->pending_cmd);
        trident_link_send(app, line);
        app->pending_cmd[0] = '\0';
    } else {
        console_view_set_header(cv, app->pending_title[0] ? app->pending_title : "Console");
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, TridentViewConsole);
}

static void trident_scene_console_do_save(TridentApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, "/ext/apps_data/trident");
    storage_common_mkdir(storage, TRIDENT_LOG_DIR);

    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    char path[80];
    snprintf(
        path,
        sizeof(path),
        TRIDENT_LOG_DIR "/%04u%02u%02u_%02u%02u%02u.log",
        dt.year,
        dt.month,
        dt.day,
        dt.hour,
        dt.minute,
        dt.second);

    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        uint16_t n = console_view_save_to_file(app->console_view, file);
        char msg[48];
        snprintf(msg, sizeof(msg), "Saved %u lines", n);
        console_view_push_line(app->console_view, msg);
        console_view_push_line(app->console_view, path);
    } else {
        console_view_push_line(app->console_view, "Save failed!");
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);

    if(app->settings.vibro) {
        notification_message(app->notifications, &sequence_single_vibro);
    }
}

bool trident_scene_console_on_event(void* context, SceneManagerEvent event) {
    TridentApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeTick) {
        console_view_set_live(app->console_view, trident_link_is_live(app));
        console_view_tick(app->console_view);

        uint16_t count = console_view_get_count(app->console_view);
        if(count > 0) {
            char right[16];
            snprintf(right, sizeof(right), "%u ln", count);
            console_view_set_footer_right(app->console_view, right);
        }
        consumed = true;
    } else if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case TridentCustomEventConsoleSend:
            app->console_keep_running = true;
            scene_manager_next_scene(app->scene_manager, TridentSceneSend);
            consumed = true;
            break;
        case TridentCustomEventConsoleStop:
            trident_link_send(app, MARAUDER_CMD_STOP "\n");
            console_view_push_line(app->console_view, "> stop");
            if(app->stop_follow_up[0]) {
                char line[TRIDENT_CMD_MAX];
                snprintf(line, sizeof(line), "%.62s\n", app->stop_follow_up);
                char echo[TRIDENT_CMD_MAX + 2];
                snprintf(echo, sizeof(echo), "> %s", app->stop_follow_up);
                console_view_push_line(app->console_view, echo);
                trident_link_send(app, line);
                app->stop_follow_up[0] = '\0';
                console_update_footer(app);
            }
            trident_click(app);
            consumed = true;
            break;
        case TridentCustomEventConsoleRerun:
            if(app->last_console_cmd[0]) {
                trident_link_send(app, MARAUDER_CMD_STOP "\n");
                console_view_clear(app->console_view);
                char echo2[TRIDENT_CMD_MAX + 2];
                snprintf(echo2, sizeof(echo2), "> %s", app->last_console_cmd);
                console_view_push_line(app->console_view, echo2);
                trident_click(app);
                char line2[TRIDENT_CMD_MAX];
                snprintf(line2, sizeof(line2), "%.62s\n", app->last_console_cmd);
                trident_link_send(app, line2);
            }
            consumed = true;
            break;
        case TridentCustomEventConsoleSave:
            trident_scene_console_do_save(app);
            consumed = true;
            break;
        default:
            break;
        }
    }
    return consumed;
}

void trident_scene_console_on_exit(void* context) {
    TridentApp* app = context;
    console_view_set_long_ok_callback(app->console_view, NULL, NULL);
    console_view_set_key_callback(app->console_view, NULL, NULL);
    app->stop_follow_up[0] = '\0';
    if(app->console_keep_running) {
        app->console_keep_running = false;
    } else {
        trident_link_send(app, MARAUDER_CMD_STOP "\n");
    }
}
