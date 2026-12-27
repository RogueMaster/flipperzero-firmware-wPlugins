#include "app.h"

#include <dolphin/dolphin.h>
#include <furi.h>
#include <notification/notification_messages.h>

#include "../core/actions.h"
#include "../core/deed.h"
#include "../core/display.h"
#include "../core/feedback.h"
#include "../core/layout_builtin.h"
#include "../core/layout_choice.h"
#include "../core/layout_notice.h"
#include "../core/option_choice.h"
#include "../core/option_list_builtin.h"
#include "backlight.h"
#include "battery.h"
#include "keymap_input.h"
#include "layout_folder_card.h"
#include "options_file.h"
#include "screen.h"
#include "transport_hid.h"

struct App {
    FuriEventLoop* event_loop;
    FuriMessageQueue* input_queue;
    FuriMessageQueue* link_queue;
    FuriEventLoopTimer* wait_timer;

    LayoutFolder* layout_folder;
    LayoutChoice* layout_choice;
    OptionsFile* options_file;
    LayoutNotice layout_notice;

    OptionChoice* option_choice;
    Keymap* keymap;

    NotificationApp* notification;
    Backlight* backlight;
    Screen* screen;
    Battery* battery;
    Transport* transport;
};

/* Not games: these two draw on the catalog apps' daily cap and weigh the 1 XP and 10 wanted. */
static const DolphinDeed app_dolphin_deeds[DeedMAX] = {
    [DeedDictation] = DolphinDeedPluginGameStart,
    [DeedClear] = DolphinDeedPluginGameWin,
};

static void app_follow_wait(App* app) {
    switch(keymap_wait(app->keymap)) {
    case KeymapWaitStart:
        furi_event_loop_timer_start(
            app->wait_timer, furi_ms_to_ticks(keymap_wait_ms(app->keymap)));
        break;
    case KeymapWaitStop:
        furi_event_loop_timer_stop(app->wait_timer);
        break;
    case KeymapWaitKeep:
        break;
    }
}

static void app_follow_keymap(App* app, ViewState* state) {
    state->layout = keymap_layout(app->keymap);
    state->mode = keymap_mode(app->keymap);
    state->overlay = keymap_overlay(app->keymap);
    state->voice_button = keymap_voice_button(app->keymap);
    state->link = keymap_link(app->keymap);
    state->other_link = keymap_other_link(app->keymap);
    state->legend = keymap_legend(app->keymap);
}

static void app_follow_option_choice(App* app, ViewState* state) {
    state->option_list = option_choice_list(app->option_choice);

    for(Option option = 0; option < OptionMAX; option++) {
        state->options[option] = option_choice_value(app->option_choice, option);
    }

    state->cursor = option_choice_cursor(app->option_choice);
    state->first_shown_row = option_choice_first_shown_row(app->option_choice);
}

static void app_follow_options(App* app) {
    for(Option option = 0; option < OptionMAX; option++) {
        options_file_set_option(
            app->options_file, option, option_choice_value(app->option_choice, option));
    }
}

static void app_show_keymap(App* app) {
    ViewState state = screen_state(app->screen);
    app_follow_keymap(app, &state);
    app_follow_option_choice(app, &state);
    screen_set_state(app->screen, &state);
}

static void app_perform(App* app, Action action) {
    const LayoutCell* cell = keymap_action_cell(app->keymap);
    actions_perform(app->transport, action, &cell->keys);

    Deed deed = deed_earned(action, cell->clears);

    if(deed != DeedNone) {
        dolphin_deed(app_dolphin_deeds[deed]);
    }

    if(feedback_vibrates(action, option_choice_value(app->option_choice, OptionVibration))) {
        notification_message(app->notification, &sequence_single_vibro);
    }

    /* The confirm goes before the hand-over: it ends a `Sent:` and a flash, which name the
     * cells of the layout before. */
    const Layout* layout = layout_choice_next(app->layout_choice, action);
    screen_confirm(
        app->screen,
        cell,
        feedback_flash_ms(action, &cell->keys),
        feedback_sent_ms(action),
        feedback_no_next_layout_ms(action, layout));

    if(layout != NULL) {
        keymap_set_layout(app->keymap, layout);
        options_file_set_layout(app->options_file, layout_choice_in_use(app->layout_choice));
        app_show_keymap(app);
    }

    if(action == ActionExit) {
        furi_event_loop_stop(app->event_loop);
    }
}

static DisplayLight app_display_light(const App* app) {
    return display_light(
        keymap_mode(app->keymap), option_choice_value(app->option_choice, OptionBacklight));
}

/* The screen goes first: a switch then holds this loop at least 700 ms. */
static void app_settle(App* app, Action action) {
    app_show_keymap(app);
    app_follow_options(app);
    transport_hid_set_link(app->transport, keymap_link(app->keymap));

    if(action != ActionNone) {
        app_perform(app, action);
    }

    backlight_set(app->backlight, app_display_light(app));
    app_follow_wait(app);
}

static void app_input_callback(FuriEventLoopObject* object, void* context) {
    App* app = context;
    InputEvent event;
    furi_check(furi_message_queue_get(object, &event, 0) == FuriStatusOk);

    app_settle(app, keymap_input_handle(app->keymap, &event));
}

static void app_link_callback(FuriEventLoopObject* object, void* context) {
    App* app = context;
    bool connected;
    furi_check(furi_message_queue_get(object, &connected, 0) == FuriStatusOk);

    app_settle(app, keymap_set_connected(app->keymap, connected));
}

static void app_battery_callback(uint8_t charge, bool charging, void* context) {
    App* app = context;
    ViewState state = screen_state(app->screen);
    state.charge = charge;
    state.charging = charging;

    screen_set_state(app->screen, &state);
}

static void app_wait_callback(void* context) {
    App* app = context;
    app_settle(app, keymap_time_out(app->keymap));
}

/* After the loop ends an unconsumed signal answers `has to be closed manually`, and
 * ufbt launch repeats its close every 200 ms while the radio takes longer to come down. */
static bool app_closing_signal_callback(uint32_t signal, void* arg, void* context) {
    UNUSED(arg);
    UNUSED(context);

    return signal == FuriSignalExit;
}

App* app_alloc(void) {
    App* app = malloc(sizeof(App));
    app->event_loop = furi_event_loop_alloc();
    app->input_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    furi_event_loop_subscribe_message_queue(
        app->event_loop, app->input_queue, FuriEventLoopEventIn, app_input_callback, app);
    app->link_queue = furi_message_queue_alloc(8, sizeof(bool));
    furi_event_loop_subscribe_message_queue(
        app->event_loop, app->link_queue, FuriEventLoopEventIn, app_link_callback, app);
    app->wait_timer = furi_event_loop_timer_alloc(
        app->event_loop, app_wait_callback, FuriEventLoopTimerTypeOnce, app);
    app->layout_folder = layout_folder_card_alloc();
    app->layout_choice = layout_choice_alloc(app->layout_folder);
    app->options_file = options_file_alloc();

    const Layout* layout = layout_choice_first(
        app->layout_choice,
        options_file_read_layout(app->options_file),
        &layout_builtin,
        &app->layout_notice);

    app->option_choice =
        option_choice_alloc(option_list_builtin_for(layout_choice_in_use(app->layout_choice)));

    for(Option option = 0; option < OptionMAX; option++) {
        size_t fallback = option_choice_value(app->option_choice, option);
        option_choice_set_value(
            app->option_choice,
            option,
            options_file_read_option(app->options_file, option, fallback));
    }

    app->keymap =
        keymap_alloc(layout, layout_notice_names_file(&app->layout_notice), app->option_choice);
    app->notification = furi_record_open(RECORD_NOTIFICATION);
    app->backlight = backlight_alloc(app_display_light(app));

    ViewState state = {
        .notice = &app->layout_notice, .flash = NULL, .sent = NULL, .no_next_layout = false};
    app_follow_keymap(app, &state);
    app_follow_option_choice(app, &state);
    app->screen = screen_alloc(app->event_loop, app->input_queue, &state);
    app->battery = battery_alloc(app->event_loop, app_battery_callback, app);
    app->transport = transport_hid_alloc(app->link_queue, keymap_link(app->keymap));
    app_follow_wait(app);

    return app;
}

void app_free(App* app) {
    screen_free(app->screen);
    transport_hid_free(app->transport);
    battery_free(app->battery);
    keymap_free(app->keymap);
    option_choice_free(app->option_choice);
    options_file_free(app->options_file);
    layout_choice_free(app->layout_choice);
    layout_folder_card_free(app->layout_folder);
    backlight_free(app->backlight);
    furi_record_close(RECORD_NOTIFICATION);
    furi_event_loop_timer_free(app->wait_timer);
    furi_event_loop_unsubscribe(app->event_loop, app->link_queue);
    furi_message_queue_free(app->link_queue);
    furi_event_loop_unsubscribe(app->event_loop, app->input_queue);
    furi_message_queue_free(app->input_queue);
    furi_event_loop_free(app->event_loop);
    furi_thread_set_signal_callback(furi_thread_get_current(), NULL, NULL);
    free(app);
}

void app_run(App* app) {
    furi_event_loop_run(app->event_loop);
    furi_thread_set_signal_callback(furi_thread_get_current(), app_closing_signal_callback, NULL);
}
