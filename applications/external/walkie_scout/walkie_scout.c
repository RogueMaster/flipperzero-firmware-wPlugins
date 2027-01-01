/* Walkie Scout: menus, screens and settings. Radio work is in radio.c. */

#include <furi.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/widget.h>
#include <gui/view_dispatcher.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <toolbox/saved_struct.h>
#include <toolbox/stream/file_stream.h>

#include "channels.h"
#include "radio.h"
#include "tones.h"

#define TAG "WalkieScout"

#define TICK_MS            50
#define RECORD_MAX_MS      20000
#define SEND_MAX_MS        50000 /* keep every transmission under 1 minute */
#define SCAN_HOLD_MS       2000
#define SCAN_MEASURE_MS    15
#define SQUELCH_HOLD_MS    250
#define SQUELCH_HYSTERESIS 4
#define MESSAGE_MS         2500
#define MORSE_TEXT_SIZE    25

#define SQUELCH_MIN    (-100) /* shown as "Open" */
#define SQUELCH_MAX    (-50)
#define SQUELCH_STEP   5
#define SQUELCH_FOLLOW (-85) /* weaker signals do not steer the tuning */

#define CHANNELS_PATH    APP_DATA_PATH("channels.txt")
#define SETTINGS_PATH    APP_DATA_PATH("settings.bin")
#define SETTINGS_MAGIC   0x57
#define SETTINGS_VERSION 3

typedef enum {
    ViewMenu,
    ViewSendMenu,
    ViewSettings,
    ViewHelp,
    ViewText,
    ViewRadio,
} ViewId;

typedef enum {
    MenuListen,
    MenuScan,
    MenuRecord,
    MenuSend,
    MenuSettings,
    MenuHelp,
    MenuReplay,
    MenuBeep,
    MenuMorse,
} MenuItem;

typedef enum {
    ModeListen,
    ModeScan,
    ModeRecord,
    ModeReplay,
    ModeBeep,
    ModeMorse,
} Mode;

typedef struct {
    int8_t squelch;
    uint8_t filter; /* RadioFilter */
    bool raw_sound;
    uint8_t morse_wpm;
    int16_t offset_hz; /* found by radio_follow() */
} Settings;

/* What the radio screen draws. */
typedef struct {
    Mode mode;
    char name[CHANNEL_NAME_SIZE];
    uint32_t hz;
    int rssi;
    int squelch;
    bool receiving;
    bool sending;
    bool recording;
    bool muted;
    uint32_t elapsed_ms;
    uint32_t total_ms;
    char message[32];
} RadioModel;

typedef struct {
    Gui* gui;
    NotificationApp* notifications;
    ViewDispatcher* dispatcher;
    FuriEventLoopTimer* timer;
    Submenu* menu;
    Submenu* send_menu;
    VariableItemList* settings_list;
    Widget* help;
    TextInput* text_input;
    View* radio_view;

    Radio* radio;
    Settings settings;
    Channel channels[CHANNELS_MAX];
    size_t channel_count;
    size_t channel; /* selected for listening */
    size_t send_channel;
    ToneSequence tones;
    char morse_text[MORSE_TEXT_SIZE];

    bool active; /* radio screen is open */
    Mode mode;
    bool muted;
    bool gate_open;
    bool sending;
    bool recording;
    bool scan_step;
    bool scan_settled;
    uint32_t last_signal;
    uint32_t started;
    uint32_t recorded_ms;
    uint32_t message_until;
    char message[32];
    int led;
} App;

/* ---------- helpers ---------- */

static bool is_send_mode(Mode mode) {
    return mode == ModeReplay || mode == ModeBeep || mode == ModeMorse;
}

static size_t* selected_channel(App* app) {
    return is_send_mode(app->mode) ? &app->send_channel : &app->channel;
}

static void show_message(App* app, const char* text) {
    strlcpy(app->message, text, sizeof(app->message));
    app->message_until = furi_get_tick() + furi_ms_to_ticks(MESSAGE_MS);
}

static void set_led(App* app, int color) {
    if(app->led == color) return;
    app->led = color;
    switch(color) {
    case 1:
        notification_message(app->notifications, &sequence_set_only_red_255);
        break;
    case 2:
        notification_message(app->notifications, &sequence_set_only_green_255);
        break;
    default:
        notification_message(app->notifications, &sequence_reset_rgb);
        break;
    }
}

static void load_channels(App* app) {
    app->channel_count = channels_load_defaults(app->channels, CHANNELS_MAX);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = file_stream_alloc(storage);
    if(file_stream_open(stream, CHANNELS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        FuriString* line = furi_string_alloc();
        while(app->channel_count < CHANNELS_MAX && stream_read_line(stream, line)) {
            Channel* slot = &app->channels[app->channel_count];
            if(channel_parse_line(furi_string_get_cstr(line), slot) &&
               radio_can_receive(app->radio, slot->hz)) {
                app->channel_count++;
            }
        }
        furi_string_free(line);
    } else {
        file_stream_close(stream);
        if(file_stream_open(stream, CHANNELS_PATH, FSAM_WRITE, FSOM_CREATE_NEW)) {
            stream_write_cstring(
                stream,
                "# Extra channels, one per line: NAME,MHZ (name up to 8 characters)\n"
                "# Example, remove the # to use it:\n"
                "# MYCH,462.5625\n");
        }
    }
    file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
}

static void load_settings(App* app) {
    const Settings defaults = {.squelch = -80, .filter = RadioFilterNarrow, .morse_wpm = 13};
    if(!saved_struct_load(
           SETTINGS_PATH, &app->settings, sizeof(Settings), SETTINGS_MAGIC, SETTINGS_VERSION)) {
        app->settings = defaults;
    }
    if(app->settings.squelch < SQUELCH_MIN || app->settings.squelch > SQUELCH_MAX ||
       app->settings.squelch % SQUELCH_STEP) {
        app->settings.squelch = defaults.squelch;
    }
    if(app->settings.morse_wpm < 10 || app->settings.morse_wpm > 20) {
        app->settings.morse_wpm = defaults.morse_wpm;
    }
    if(app->settings.filter >= RadioFilterCount) app->settings.filter = defaults.filter;
    radio_set_offset(app->radio, app->settings.offset_hz);
}

static void save_settings(App* app) {
    app->settings.offset_hz = radio_get_offset(app->radio);
    saved_struct_save(
        SETTINGS_PATH, &app->settings, sizeof(Settings), SETTINGS_MAGIC, SETTINGS_VERSION);
}

/* ---------- radio screen ---------- */

static void radio_draw(Canvas* canvas, void* context) {
    const RadioModel* model = context;
    char text[40];

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, model->name);
    snprintf(text, sizeof(text), "%lu.%04lu", model->hz / 1000000, (model->hz % 1000000) / 100);
    canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, text);
    canvas_draw_line(canvas, 0, 13, 127, 13);

    canvas_draw_frame(canvas, 2, 17, 124, 7);
    uint32_t fill;
    if(model->sending || model->recording) {
        fill = model->total_ms ? model->elapsed_ms * 120 / model->total_ms : 0;
    } else {
        fill = model->rssi > -110 ? (uint32_t)(model->rssi + 110) * 120 / 70 : 0;
        const int mark = 4 + (model->squelch + 110) * 120 / 70;
        if(model->squelch > SQUELCH_MIN) canvas_draw_line(canvas, mark, 15, mark, 25);
    }
    canvas_draw_box(canvas, 4, 19, MIN(fill, 120UL), 3);

    canvas_set_font(canvas, FontSecondary);
    const char* status;
    if(model->message[0]) {
        status = model->message;
    } else if(model->sending) {
        snprintf(text, sizeof(text), "Sending  %lu s", model->elapsed_ms / 1000);
        status = text;
    } else if(model->recording) {
        snprintf(text, sizeof(text), "Recording  %lu / 20 s", model->elapsed_ms / 1000);
        status = text;
    } else if(model->receiving) {
        status = "Receiving";
    } else if(model->mode == ModeScan) {
        status = "Scanning...";
    } else if(is_send_mode(model->mode)) {
        snprintf(
            text,
            sizeof(text),
            "Set walkie to %lu.%04lu",
            model->hz / 1000000,
            (model->hz % 1000000) / 100);
        status = text;
    } else {
        status = "Listening";
    }
    canvas_draw_str(canvas, 2, 36, status);

    if(!model->sending) {
        char squelch[12];
        if(model->squelch <= SQUELCH_MIN) {
            strlcpy(squelch, "open", sizeof(squelch));
        } else {
            snprintf(squelch, sizeof(squelch), "%d", model->squelch);
        }
        char detail[48];
        snprintf(
            detail,
            sizeof(detail),
            "%d dBm  Squelch %s%s",
            model->rssi,
            squelch,
            model->muted ? "  Mute" : "");
        canvas_draw_str(canvas, 2, 47, detail);
    }

    canvas_draw_line(canvas, 0, 51, 127, 51);
    const char* hint;
    if(model->sending) {
        hint = "Back: stop";
    } else if(model->recording) {
        hint = "OK: save    Back: save";
    } else if(is_send_mode(model->mode)) {
        hint = "OK: send    <>: channel";
    } else if(model->mode == ModeRecord) {
        hint = "OK: record    <>: channel";
    } else if(model->mode == ModeScan) {
        hint = "OK: skip    Up/Dn: squelch";
    } else {
        hint = "OK: mute    <>: channel";
    }
    canvas_draw_str(canvas, 2, 61, hint);
}

static void radio_refresh(App* app, float rssi) {
    const uint32_t now = furi_get_tick();
    if(app->message[0] && (int32_t)(now - app->message_until) >= 0) app->message[0] = '\0';
    const Channel* channel = &app->channels[*selected_channel(app)];

    with_view_model(
        app->radio_view,
        RadioModel * model,
        {
            model->mode = app->mode;
            strlcpy(model->name, channel->name, sizeof(model->name));
            model->hz = channel->hz;
            model->rssi = (int)rssi;
            model->squelch = app->settings.squelch;
            model->receiving = app->gate_open;
            model->sending = app->sending;
            model->recording = app->recording;
            model->muted = app->muted;
            strlcpy(model->message, app->message, sizeof(model->message));
            if(app->sending) {
                model->elapsed_ms = now - app->started;
                model->total_ms = app->mode == ModeReplay ? SEND_MAX_MS :
                                                            tones_duration_ms(&app->tones);
            } else {
                model->elapsed_ms = app->recorded_ms;
                model->total_ms = RECORD_MAX_MS;
            }
        },
        true);

    set_led(app, app->sending ? 1 : (app->gate_open ? 2 : 0));
}

static void tune(App* app) {
    app->gate_open = false;
    /* The wide filter also hears channels 100 kHz away, so it would make the
     * scan stop on the wrong one. */
    RadioFilter filter = app->settings.filter;
    if(app->mode == ModeScan && filter == RadioFilterWide) filter = RadioFilterNarrow;
    radio_receive(
        app->radio, app->channels[*selected_channel(app)].hz, filter, !app->settings.raw_sound);
}

static void change_channel(App* app, int step) {
    size_t* selected = selected_channel(app);
    const size_t count = app->channel_count;
    app->scan_settled = false;
    for(size_t tries = 0; tries < count; tries++) {
        *selected = (*selected + count + step) % count;
        if(!is_send_mode(app->mode) || channel_can_send(app->channels[*selected].hz)) break;
    }
    tune(app);
}

/* A sender a few metres away opens the squelch on many channels besides its
 * own, so compare them all (about half a second) and move to the strongest. */
static void scan_settle(App* app) {
    size_t best = app->channel;
    float best_rssi = -200.0f;
    for(size_t i = 0; i < app->channel_count; i++) {
        app->channel = i;
        tune(app);
        furi_delay_ms(SCAN_MEASURE_MS);
        const float rssi = radio_rssi(app->radio);
        FURI_LOG_I(TAG, "Scan: %s %d dBm", app->channels[i].name, (int)rssi);
        if(rssi > best_rssi) {
            best_rssi = rssi;
            best = i;
        }
    }
    app->channel = best;
    tune(app);
    furi_delay_ms(SCAN_MEASURE_MS);
    const float rssi = radio_rssi(app->radio);
    FURI_LOG_I(TAG, "Scan: strongest is %s, now %d dBm", app->channels[best].name, (int)rssi);
    if(rssi < (float)app->settings.squelch) return; /* already gone, keep scanning */
    app->gate_open = true;
    app->scan_settled = true;
    app->last_signal = furi_get_tick();
}

static void record_finish(App* app) {
    if(!app->recording) return;
    radio_record_stop(app->radio);
    app->recording = false;
    app->gate_open = false;
    show_message(app, radio_record_samples(app->radio) ? "Saved" : "Nothing was heard");
}

static void send_finish(App* app, const char* message) {
    if(!app->sending) return;
    radio_stop(app->radio);
    app->sending = false;
    show_message(app, message);
    tune(app);
}

static void send_begin(App* app) {
    RadioSendResult result;
    if(app->mode == ModeReplay) {
        result = radio_send_recording(app->radio);
    } else {
        result = radio_send_tones(app->radio, &app->tones);
    }
    switch(result) {
    case RadioSendOk:
        app->sending = true;
        app->gate_open = false;
        app->started = furi_get_tick();
        app->message[0] = '\0';
        break;
    case RadioSendBusy:
        show_message(app, "Channel busy, try again");
        break;
    case RadioSendNoRecording:
        show_message(app, "Record something first");
        break;
    default:
        show_message(app, "Sending not allowed here");
        break;
    }
}

static void radio_open(App* app, Mode mode) {
    app->mode = mode;
    app->active = true;
    app->muted = false;
    app->gate_open = false;
    app->sending = false;
    app->recording = false;
    app->scan_step = false;
    app->scan_settled = false;
    app->recorded_ms = 0;
    app->message[0] = '\0';
    app->last_signal = furi_get_tick() - furi_ms_to_ticks(SCAN_HOLD_MS);
    if(is_send_mode(mode) && !channel_can_send(app->channels[app->send_channel].hz)) {
        change_channel(app, 1);
    } else {
        tune(app);
    }
    radio_refresh(app, -127.0f);
    view_dispatcher_switch_to_view(app->dispatcher, ViewRadio);
}

static void radio_close(App* app) {
    radio_stop(app->radio);
    app->active = false;
    app->sending = false;
    app->recording = false;
    set_led(app, 0);
    save_settings(app);
    view_dispatcher_switch_to_view(
        app->dispatcher, is_send_mode(app->mode) ? ViewSendMenu : ViewMenu);
}

/* Runs every TICK_MS on the app's own thread, like the input handlers. */
static void radio_tick(void* context) {
    App* app = context;
    if(!app->active) return;
    const uint32_t now = furi_get_tick();

    if(app->sending) {
        if(radio_send_finished(app->radio)) {
            send_finish(app, "Sent");
        } else if(now - app->started >= SEND_MAX_MS) {
            send_finish(app, "Stopped: time limit");
        }
        radio_refresh(app, -127.0f);
        return;
    }

    const float rssi = radio_rssi(app->radio);
    const int squelch = app->settings.squelch;
    if(squelch <= SQUELCH_MIN && app->mode != ModeScan) {
        app->gate_open = true;
    } else {
        const int threshold = app->gate_open ? squelch - SQUELCH_HYSTERESIS : squelch;
        if(rssi >= (float)threshold) {
            app->gate_open = true;
            app->last_signal = now;
        } else if(now - app->last_signal >= SQUELCH_HOLD_MS) {
            app->gate_open = false;
        }
    }
    if(app->mode == ModeScan && app->gate_open && !app->scan_settled) scan_settle(app);
    radio_sound(app->radio, app->gate_open && !app->muted);
    /* Not while scanning: a strong neighbour would pull the tuning away. */
    if(app->mode == ModeListen || app->mode == ModeRecord) {
        radio_follow(app->radio, rssi >= (float)MAX(squelch, SQUELCH_FOLLOW));
    }

    if(app->recording) {
        radio_record_gate(app->radio, app->gate_open);
        if(app->gate_open) app->recorded_ms += TICK_MS;
        if(app->recorded_ms >= RECORD_MAX_MS) record_finish(app);
    } else if(
        app->mode == ModeScan && !app->gate_open &&
        (app->scan_step || now - app->last_signal >= SCAN_HOLD_MS)) {
        change_channel(app, 1);
    }
    if(app->gate_open) app->scan_step = false;

    radio_refresh(app, rssi);
}

static bool radio_input(InputEvent* event, void* context) {
    App* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return true;
    if(event->type == InputTypeRepeat && (event->key == InputKeyOk || event->key == InputKeyBack))
        return true;

    if(event->key == InputKeyBack) {
        if(app->sending) {
            send_finish(app, "Stopped");
        } else if(app->recording) {
            record_finish(app);
        } else {
            radio_close(app);
        }
        return true;
    }
    if(app->sending) return true;

    switch(event->key) {
    case InputKeyLeft:
        if(!app->recording) change_channel(app, -1);
        break;
    case InputKeyRight:
        if(!app->recording) change_channel(app, 1);
        break;
    case InputKeyUp:
        if(app->settings.squelch < SQUELCH_MAX) app->settings.squelch += SQUELCH_STEP;
        break;
    case InputKeyDown:
        if(app->settings.squelch > SQUELCH_MIN) app->settings.squelch -= SQUELCH_STEP;
        break;
    case InputKeyOk:
        if(app->mode == ModeListen) {
            app->muted = !app->muted;
        } else if(app->mode == ModeScan) {
            app->scan_step = true;
            change_channel(app, 1);
        } else if(app->mode == ModeRecord) {
            if(app->recording) {
                record_finish(app);
            } else {
                app->recorded_ms = 0;
                app->gate_open = false;
                app->recording = radio_record_start(app->radio);
                if(!app->recording) show_message(app, "Check the SD card");
            }
        } else {
            send_begin(app);
        }
        break;
    default:
        break;
    }
    return true;
}

/* ---------- menus ---------- */

static void morse_text_done(void* context) {
    App* app = context;
    if(!tones_build_morse(&app->tones, app->morse_text, app->settings.morse_wpm) ||
       tones_duration_ms(&app->tones) >= SEND_MAX_MS) {
        text_input_set_header_text(app->text_input, "Too long or empty, edit it");
        return;
    }
    radio_open(app, ModeMorse);
}

static void menu_selected(void* context, uint32_t index) {
    App* app = context;
    switch(index) {
    case MenuListen:
        radio_open(app, ModeListen);
        break;
    case MenuScan:
        radio_open(app, ModeScan);
        break;
    case MenuRecord:
        radio_open(app, ModeRecord);
        break;
    case MenuSend:
        view_dispatcher_switch_to_view(app->dispatcher, ViewSendMenu);
        break;
    case MenuSettings:
        view_dispatcher_switch_to_view(app->dispatcher, ViewSettings);
        break;
    case MenuHelp:
        view_dispatcher_switch_to_view(app->dispatcher, ViewHelp);
        break;
    case MenuReplay:
        radio_open(app, ModeReplay);
        break;
    case MenuBeep:
        tones_build_beep(&app->tones);
        radio_open(app, ModeBeep);
        break;
    case MenuMorse:
        text_input_reset(app->text_input);
        text_input_set_header_text(app->text_input, "Text to send as Morse");
        text_input_set_result_callback(
            app->text_input, morse_text_done, app, app->morse_text, MORSE_TEXT_SIZE, false);
        view_dispatcher_switch_to_view(app->dispatcher, ViewText);
        break;
    default:
        break;
    }
}

static uint32_t back_to_exit(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static uint32_t back_to_menu(void* context) {
    UNUSED(context);
    return ViewMenu;
}

static uint32_t back_to_send_menu(void* context) {
    UNUSED(context);
    return ViewSendMenu;
}

static const char* const filter_names[RadioFilterCount] = {"Voice", "Narrow", "Wide"};
static const char* const sound_names[] = {"Clear", "Raw"};

static void filter_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    app->settings.filter = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, filter_names[app->settings.filter]);
    save_settings(app);
}

static void sound_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    app->settings.raw_sound = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, sound_names[app->settings.raw_sound]);
    save_settings(app);
}

static const uint8_t morse_speeds[] = {10, 13, 16, 20};
static const char* const morse_speed_names[] = {"10 wpm", "13 wpm", "16 wpm", "20 wpm"};

static void morse_speed_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    app->settings.morse_wpm = morse_speeds[index];
    variable_item_set_current_value_text(item, morse_speed_names[index]);
    save_settings(app);
}

static void build_settings(App* app) {
    VariableItem* item =
        variable_item_list_add(app->settings_list, "Sound", 2, sound_changed, app);
    variable_item_set_current_value_index(item, app->settings.raw_sound);
    variable_item_set_current_value_text(item, sound_names[app->settings.raw_sound]);

    item = variable_item_list_add(
        app->settings_list, "Filter", RadioFilterCount, filter_changed, app);
    variable_item_set_current_value_index(item, app->settings.filter);
    variable_item_set_current_value_text(item, filter_names[app->settings.filter]);

    uint8_t index = 1;
    for(uint8_t i = 0; i < COUNT_OF(morse_speeds); i++) {
        if(morse_speeds[i] == app->settings.morse_wpm) index = i;
    }
    app->settings.morse_wpm = morse_speeds[index];
    item = variable_item_list_add(
        app->settings_list, "Morse speed", COUNT_OF(morse_speeds), morse_speed_changed, app);
    variable_item_set_current_value_index(item, index);
    variable_item_set_current_value_text(item, morse_speed_names[index]);
}

static const char help_text[] = "\e#Walkie Scout\n"
                                "Left/Right: channel\n"
                                "Up/Down: squelch\n"
                                "OK: mute, record or send\n"
                                "Back: stop or leave\n"
                                "\n"
                                "\e#Sending\n"
                                "Only S1-S4 can send\n"
                                "(434.1 - 434.7 MHz).\n"
                                "CH1-CH15 are listen-only.\n"
                                "Set your walkie-talkie to\n"
                                "the same frequency, with\n"
                                "no CTCSS or DCS tone.\n"
                                "\n"
                                "\e#Sound\n"
                                "The first second tunes in\n"
                                "to your radio. To compare,\n"
                                "change Sound and Filter in\n"
                                "Settings.\n"
                                "\n"
                                "\e#More channels\n"
                                "Edit on the SD card:\n"
                                "apps_data/walkie_scout/\n"
                                "channels.txt\n";

/* ---------- start and exit ---------- */

static App* app_alloc(void) {
    App* app = malloc(sizeof(App));
    app->radio = radio_alloc();
    load_settings(app);
    load_channels(app);

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->menu = submenu_alloc();
    submenu_set_header(app->menu, "Walkie Scout");
    submenu_add_item(app->menu, "Listen", MenuListen, menu_selected, app);
    submenu_add_item(app->menu, "Auto-scan", MenuScan, menu_selected, app);
    submenu_add_item(app->menu, "Record", MenuRecord, menu_selected, app);
    submenu_add_item(app->menu, "Send", MenuSend, menu_selected, app);
    submenu_add_item(app->menu, "Settings", MenuSettings, menu_selected, app);
    submenu_add_item(app->menu, "Help", MenuHelp, menu_selected, app);
    view_set_previous_callback(submenu_get_view(app->menu), back_to_exit);
    view_dispatcher_add_view(app->dispatcher, ViewMenu, submenu_get_view(app->menu));

    app->send_menu = submenu_alloc();
    submenu_set_header(app->send_menu, "Send on 434 MHz");
    submenu_add_item(app->send_menu, "Replay recording", MenuReplay, menu_selected, app);
    submenu_add_item(app->send_menu, "Call beep", MenuBeep, menu_selected, app);
    submenu_add_item(app->send_menu, "Text as Morse", MenuMorse, menu_selected, app);
    view_set_previous_callback(submenu_get_view(app->send_menu), back_to_menu);
    view_dispatcher_add_view(app->dispatcher, ViewSendMenu, submenu_get_view(app->send_menu));

    app->settings_list = variable_item_list_alloc();
    build_settings(app);
    view_set_previous_callback(variable_item_list_get_view(app->settings_list), back_to_menu);
    view_dispatcher_add_view(
        app->dispatcher, ViewSettings, variable_item_list_get_view(app->settings_list));

    app->help = widget_alloc();
    widget_add_text_scroll_element(app->help, 0, 0, 128, 64, help_text);
    view_set_previous_callback(widget_get_view(app->help), back_to_menu);
    view_dispatcher_add_view(app->dispatcher, ViewHelp, widget_get_view(app->help));

    app->text_input = text_input_alloc();
    view_set_previous_callback(text_input_get_view(app->text_input), back_to_send_menu);
    view_dispatcher_add_view(app->dispatcher, ViewText, text_input_get_view(app->text_input));

    app->radio_view = view_alloc();
    view_allocate_model(app->radio_view, ViewModelTypeLocking, sizeof(RadioModel));
    view_set_context(app->radio_view, app);
    view_set_draw_callback(app->radio_view, radio_draw);
    view_set_input_callback(app->radio_view, radio_input);
    view_dispatcher_add_view(app->dispatcher, ViewRadio, app->radio_view);

    app->timer = furi_event_loop_timer_alloc(
        view_dispatcher_get_event_loop(app->dispatcher),
        radio_tick,
        FuriEventLoopTimerTypePeriodic,
        app);
    furi_event_loop_timer_start(app->timer, furi_ms_to_ticks(TICK_MS));
    return app;
}

static void app_free(App* app) {
    furi_event_loop_timer_stop(app->timer);
    furi_event_loop_timer_free(app->timer);
    set_led(app, 0);

    for(uint32_t id = ViewMenu; id <= ViewRadio; id++)
        view_dispatcher_remove_view(app->dispatcher, id);
    view_free(app->radio_view);
    text_input_free(app->text_input);
    widget_free(app->help);
    variable_item_list_free(app->settings_list);
    submenu_free(app->send_menu);
    submenu_free(app->menu);
    view_dispatcher_free(app->dispatcher);

    radio_free(app->radio);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t walkie_scout_app(void* p) {
    UNUSED(p);
    App* app = app_alloc();
    view_dispatcher_switch_to_view(app->dispatcher, ViewMenu);
    view_dispatcher_run(app->dispatcher);
    app_free(app);
    return 0;
}
