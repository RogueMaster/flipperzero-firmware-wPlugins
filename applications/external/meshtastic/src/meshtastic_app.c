// Meshtastic for Flipper Zero
// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_list.h"
#include "mt_view_keyboard.h"
#include "mt_prof.h"
#include <dolphin/dolphin.h>
#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <datetime/datetime.h>
#include <flipper_application/plugins/composite_resolver.h>
#include <flipper_application/plugins/plugin_manager.h>
#include <dialogs/dialogs.h>
#include <furi_hal_power.h>
#include <furi_hal_rtc.h>
#include <loader/firmware_api/firmware_api.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include "mt_cli.h"
#include "mt_capture.h"
#include "mt_emoji.h"
#include "mt_model.h"
#include "mt_icons.h"
#include "mt_proto.h"
#include "mt_morse.h"
#include "mt_rtttl.h"
#include "mt_text.h"
#include "mt_settings.h"
#include "mt_wx_radio.h"
#include "mt_view_alarm.h"
#include "mt_plugin.h"
#include "mt_view_canned.h"
#include "mt_view_chirpy.h"
#include "mt_view_connect.h"
#include "mt_view_message.h"
#include "mt_view_messages.h"
#include "mt_view_node.h"
#include "mt_view_nodes.h"
#include "mt_view_sensors.h"
#include "mt_mem.h"

#define TAG "Meshtastic"

typedef enum {
    // The top-level screens, in the order Left and Right page through them.
    MtViewIdConnect,
    MtViewIdMessages,
    MtViewIdNodes,
    MtViewIdChannels,
    MtViewIdSensors,
    MtViewIdPages,
    // Reached with OK from a list.
    MtViewIdMessage = MtViewIdPages,
    MtViewIdNode,
    // Reached with OK from a message or a node, and with a held OK from Messages.
    MtViewIdCanned,
    // The keyboard, from the first row of the canned messages.
    MtViewIdText,
    // Add a contact from an NFC tag: a held OK on Nodes.
    // This radio's contact, for a phone to read by NFC: OK on our own node's page.
    // A traceroute to a node: a held OK on its page.
    MtViewIdTrace,
    // What to do with a node: OK on its page.
    MtViewIdNodeMenu,
    // OK on the home screen.
    MtViewIdSettings,
    // Channels from an NFC tag: the first row of Channels.
    // The band's noise, with the Flipper's own radio: the third row of Channels.
    // A screen loaded as a plugin (mt_plugin.h): one at a time.
    MtViewIdPlugin,
    // An alarm has the screen.
    MtViewIdAlarm,
    // The Morse keyer: the second row of the canned messages.
    // A location tag: read it to set the radio's position, or write one.
    // Nothing: on the screen while one plugin gives way to another. (The firmware stops
    // the app when the view on the screen is taken out.)
    MtViewIdBlank,
} MtViewId;

// A message read out in Morse on the vibration motor: this many of its characters at
// most, and room for its elements (each an on or an off).
#define MT_APP_MORSE_CHARS    32
#define MT_APP_MORSE_ELEMENTS 320

// An element lasts 1, 3 or 7 dots: three delays serve them all.
typedef struct {
    MtMorseElement elements[MT_APP_MORSE_ELEMENTS];
    NotificationMessage delays[3];
    const NotificationMessage* sequence[MT_APP_MORSE_ELEMENTS * 2 + 3];
} MtAppMorse;

// Custom events, from the worker thread to the GUI thread.
#define MT_APP_EVENT_ALARM         1
#define MT_APP_EVENT_PLUGIN_UNLOAD 2 // the plugin's screen was left
#define MT_APP_EVENT_DOCKED        3 // USB power came: the desk clock
#define MT_APP_EVENT_UNDOCKED      4 // and went
#define MT_APP_EVENT_OPEN_CHANNELS 5 // its page was turned to: load the plugin
#define MT_APP_EVENT_OPEN_TRACE    6 // the same for a traceroute's screen
#define MT_APP_EVENT_OPEN_PENDING  7 // a plugin asked for another (MtApp.pending_appid)
#define MT_APP_EVENT_DEFERRED      8 // the plugin changes put off (MtApp.deferred) are due
#define MT_APP_EVENT_SETTINGS_LEFT 9 // the settings screen was left: its list is freed
// A key let go is given to the view it was pressed on, even when another is on the screen
// by then: a plugin's view (and code) must not be freed before. So what unloads one waits
// this long when a plugin is loaded, then all is done in one go, in this order.
#define MT_APP_DEFER_MS            100
// One round of the siren lasts this long (mt_app_sequence_alarm). The next is sent only once
// it is over: sent faster, they pile up in the notification service's queue, and a send to a
// full queue waits, holding up the screen and the keys with it.
#define MT_APP_SIREN_MS            1000

#define MT_APP_TUNE_NOTES 48 // of a tune, at most

typedef struct {
    NotificationMessage messages[MT_APP_TUNE_NOTES * 4 + 1];
    const NotificationMessage* sequence[MT_APP_TUNE_NOTES * 4 + 2];
} MtAppTune;

typedef enum {
    MtNodeMenuMessage,
    MtNodeMenuTrace,
    // on our own radio's page
    MtNodeMenuShare,
    MtNodeMenuPlace,
    MtNodeMenuFriend, // mark or unmark as a friend
    MtNodeMenuMap, // the map, on the node
    // the home menu (OK on the home screen)
    MtHomeMenuBadge,
    MtHomeMenuPolls,
    MtHomeMenuClock,
    MtHomeMenuPhrases,
    MtHomeMenuHuddle,
    MtHomeMenuCrowd,
    MtHomeMenuSettings,
    MtHomeMenuMap,
} MtNodeMenuItem;

static void mt_app_node_menu_picked(void* ctx, uint32_t index);

// Every text message, received and sent, a line each, kept on the SD card.
#define MT_LOG_PATH APP_DATA_PATH("messages.txt")

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    MtModel* model;
    MtProto* proto;
    MtViewConnect* connect;
    MtViewMessages* messages;
    MtViewMessage* message;
    MtViewNodes* nodes;
    MtViewNode* node;
    MtViewCanned* canned;
    // The channels page and a traceroute's screen are plugins. These stand in for them at
    // their view ids, so that whatever goes to one (a page turned, a Back) loads it.
    View* channels_stub;
    View* trace_stub;
    View* blank; // MtViewIdBlank
    char pending_appid[24]; // what a plugin asked to open (it is unloaded by the time)
    uint16_t channels_cursor; // the channels page's, kept while it is unloaded
    // The plugin on the screen, if any.
    PluginManager* plugin_manager;
    CompositeApiResolver* plugin_resolver; // the firmware's API, then the app's
    const MtPluginApi* plugin;
    void* plugin_context;
    uint32_t plugin_back_view;
    MtPluginHost host;
    MtViewAlarm* alarm;
    MtViewSensors* sensors;
    MtListItem* morse_wpm_item;
    // A message on its way to the vibration motor: the notification service reads it from
    // here while it plays, so it is kept until the next one (worker thread only).
    MtAppMorse* morse;
    uint32_t morse_until; // tick
    uint32_t friend_notified_tick; // worker thread: the friend_near_tick last announced
    bool docked; // timer thread: on USB power at the last look
    // The views are redrawn from the model's changes at most every MT_APP_VIEWS_MS: during a
    // sync frames come by the hundred a second. One skipped is left for the frame clock.
    uint32_t views_tick; // worker thread: when they last were
    volatile bool views_pending;
    bool clock_shown; // GUI thread: the desk clock is the plugin on the screen
    const char* plugin_appid; // GUI thread: which plugin is loaded
    MtWxRadio* wx;
    uint32_t wx_sent_tick; // listener thread: when the bridged sensor last went out
    volatile bool alarm_active; // the screen is the alarm's, and the siren is going
    uint16_t alarm_count; // worker thread: alarms since the last acknowledgement
    uint32_t siren_until; // GUI thread: when the siren's round now playing is over (a tick)
    Storage* storage;
    MtCapture* capture;
    FuriString* log_lines; // worker thread only
    MtList* settings_list;
    MtListItem* clock_offset_item;
    MtSettings settings; // written on the GUI thread, read by the worker: plain flags
    MtList* node_menu;
    uint32_t node_menu_num; // the node the menu is for
    char node_menu_title[MT_LONG_NAME_LEN];
    MtKeyboard* text_input;
    char text[MT_MESSAGE_LEN]; // what the keyboard is writing
    uint32_t text_to; // and who it is for
    uint8_t text_channel;
    NotificationApp* notifications;
    // A tune on its way to the speaker, kept the same way.
    MtAppTune* tune;
    uint32_t tune_until; // tick
    uint32_t notified_seq; // worker thread only: the newest message already announced
    // Timers of the GUI thread's own event loop, not the firmware's timer service: what
    // they do may wait on the notification service (the alarm's siren), which itself waits
    // on the timer service; a FuriTimer doing it there can lock both up for good.
    FuriEventLoopTimer* frame_timer; // keeps Chirpy moving
    FuriEventLoopTimer* defer_timer; // fires MT_APP_EVENT_DEFERRED
    uint32_t deferred; // GUI thread: 1 << each event put off
} MtApp;

// The alarm: about a second of two-tone siren with a red strobe and the vibration motor,
// at full volume and brightness whatever the Flipper's settings are (silent mode too:
// this is a pager for a tripwire). It is sent again and again until OK.
static const NotificationMessage mt_app_siren_high = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound = {.frequency = 2800.0f, .volume = 1.0f},
};
static const NotificationMessage mt_app_siren_low = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound = {.frequency = 2100.0f, .volume = 1.0f},
};
static const NotificationSequence mt_app_sequence_alarm = {
    &message_force_speaker_volume_setting_1f,
    &message_force_vibro_setting_on,
    &message_force_display_brightness_setting_1f,
    &message_display_backlight_on,
    &message_vibro_on,
    &message_red_255,
    &mt_app_siren_high,
    &message_delay_250,
    &message_red_0,
    &mt_app_siren_low,
    &message_delay_250,
    &message_red_255,
    &mt_app_siren_high,
    &message_delay_250,
    &message_red_0,
    &mt_app_siren_low,
    &message_delay_250,
    &message_sound_off,
    &message_vibro_off,
    NULL,
};
static const NotificationSequence mt_app_sequence_alarm_off = {
    &message_sound_off,
    &message_vibro_off,
    &message_red_0,
    NULL,
};

// What the speaker plays for a channel message, and for a direct one or a bell when the
// radio has no ringtone to give.
#define MT_APP_CHIRP       "chirp:d=16,o=6,b=200:e,g"
#define MT_APP_RING        "ring:d=8,o=6,b=180:c,e,g,c7"
#define MT_APP_TUNE_MAX_MS 6000

// Worker thread. Plays an RTTTL tune through the notification service (which keeps to
// the Flipper's volume and its silent mode), its first MT_APP_TUNE_MAX_MS at most.
// Nothing new starts while one is still playing.
static void mt_app_play(MtApp* app, const char* rtttl) {
    MtRtttl tune;
    uint32_t now = furi_get_tick();
    if(now < app->tune_until || !mt_rtttl_begin(&tune, rtttl)) return;

    if(!app->tune) app->tune = malloc(sizeof(MtAppTune)); // the last one is over
    NotificationMessage* messages = app->tune->messages;
    const NotificationMessage** sequence = app->tune->sequence;
    size_t n = 0;
    uint32_t total = 0;
    uint16_t frequency, ms;
    for(uint8_t notes = 0; notes < MT_APP_TUNE_NOTES && total < MT_APP_TUNE_MAX_MS &&
                           mt_rtttl_next(&tune, &frequency, &ms);
        notes++) {
        if(ms == 0) continue;
        NotificationMessage* m = &messages[n];
        uint16_t gap = frequency ? ms / 8 : 0; // a breath, so that a note twice is two notes
        if(frequency) {
            m[0].type = NotificationMessageTypeSoundOn;
            m[0].data.sound.frequency = (float)frequency;
            m[0].data.sound.volume = 1.0f;
        } else {
            m[0].type = NotificationMessageTypeSoundOff;
        }
        m[1].type = NotificationMessageTypeDelay;
        m[1].data.delay.length = ms - gap;
        m[2].type = NotificationMessageTypeSoundOff;
        m[3].type = NotificationMessageTypeDelay;
        m[3].data.delay.length = gap;
        size_t used = gap ? 4 : 3;
        for(size_t i = 0; i < used; i++)
            sequence[n + i] = &m[i];
        n += used;
        total += ms;
    }
    if(!n) return;
    messages[n].type = NotificationMessageTypeSoundOff;
    sequence[n] = &messages[n];
    sequence[n + 1] = NULL;
    app->tune_until = now + furi_ms_to_ticks(total + 200);
    notification_message(app->notifications, (const NotificationSequence*)sequence);
}

// A friend near: three short buzzes and a green blink.
static const NotificationSequence mt_app_sequence_friend = {
    &message_display_backlight_on,
    &message_green_255,
    &message_vibro_on,
    &message_delay_50,
    &message_vibro_off,
    &message_delay_100,
    &message_vibro_on,
    &message_delay_50,
    &message_vibro_off,
    &message_delay_100,
    &message_vibro_on,
    &message_delay_50,
    &message_vibro_off,
    &message_green_0,
    NULL,
};

// Worker thread. A friend (or a favorite, if that is wanted) heard straight after being away.
static void mt_app_friend_check(MtApp* app) {
    mt_model_lock(app->model);
    uint32_t tick = app->model->friend_near_tick;
    uint32_t num = app->model->friend_near;
    bool friend = mt_model_is_friend(app->model, num);
    mt_model_unlock(app->model);
    if(tick == app->friend_notified_tick) return;
    app->friend_notified_tick = tick;
    if(app->settings.friend_alert == MtFriendAlertOff) return;
    if(!friend && app->settings.friend_alert != MtFriendAlertFavorites) return;
    notification_message(app->notifications, &mt_app_sequence_friend);
}

// Worker thread. Reads a message out in Morse on the vibration motor (its first
// MT_APP_MORSE_CHARS characters; emoji and what Morse has no code for are left out).
// Nothing new starts while one is still being read out.
// Worker thread. The playback buffers of a tune or a Morse message that is over go back.
static void mt_app_playback_done(MtApp* app) {
    uint32_t now = furi_get_tick();
    if(app->tune && now >= app->tune_until) {
        free(app->tune);
        app->tune = NULL;
    }
    if(app->morse && now >= app->morse_until) {
        free(app->morse);
        app->morse = NULL;
    }
}

static void mt_app_vibrate_morse(MtApp* app, const char* text) {
    char head[MT_APP_MORSE_CHARS + 1];
    uint32_t now = furi_get_tick();
    if(now < app->morse_until) return;
    strlcpy(head, text, sizeof(head));
    // A motor takes a moment to spin up: a dot shorter than 80 ms is hard to feel.
    uint16_t dot = mt_morse_dot_ms(app->settings.morse_wpm);
    if(dot < 80) dot = 80;
    if(!app->morse) app->morse = malloc(sizeof(MtAppMorse)); // the last one is over
    MtAppMorse* m = app->morse;
    size_t count = mt_morse_encode(head, dot, m->elements, MT_APP_MORSE_ELEMENTS);
    if(!count) return;

    // vibro on, delay, vibro off, delay...
    static const uint8_t units[3] = {1, 3, 7};
    for(uint8_t i = 0; i < 3; i++) {
        m->delays[i].type = NotificationMessageTypeDelay;
        m->delays[i].data.delay.length = units[i] * dot;
    }
    size_t n = 0;
    uint32_t total = 0;
    m->sequence[n++] = &message_force_vibro_setting_on;
    for(size_t i = 0; i < count; i++) {
        uint16_t ms = m->elements[i].ms;
        m->sequence[n++] = m->elements[i].on ? &message_vibro_on : &message_vibro_off;
        m->sequence[n++] = &m->delays[ms >= 7 * dot ? 2 : ms >= 3 * dot ? 1 : 0];
        total += ms;
    }
    m->sequence[n++] = &message_vibro_off;
    m->sequence[n] = NULL;
    app->morse_until = now + furi_ms_to_ticks(total + 300);
    notification_message(app->notifications, (const NotificationSequence*)&m->sequence);
}

// A message for this radio alone: the Flipper buzzes and blinks. One for a channel only blinks.
static const NotificationSequence mt_app_sequence_direct = {
    &message_display_backlight_on,
    &message_vibro_on,
    &message_blue_255,
    &message_delay_100,
    &message_vibro_off,
    &message_delay_50,
    &message_vibro_on,
    &message_delay_100,
    &message_vibro_off,
    &message_blue_0,
    NULL,
};

static const NotificationSequence mt_app_sequence_channel = {
    &message_blue_255,
    &message_delay_50,
    &message_blue_0,
    NULL,
};

// Call with the model lock held. "!a1b2c3d4 Name" for a node.
static void mt_app_log_node(MtApp* app, uint32_t num) {
    const MtNode* node = mt_model_node_find(app->model, num);
    furi_string_cat_printf(app->log_lines, "!%08lx", num);
    if(node) furi_string_cat_printf(app->log_lines, " %s", node->long_name);
}

// Call with the model lock held. A message as a line of the log:
// 2026-12-17 22:04:11 !a1b2c3d4 Base Camp > #LongFast: text
static void mt_app_log_line(MtApp* app, const MtMessage* message) {
    DateTime t;
    char channel[MT_CHANNEL_NAME_LEN + 4];
    datetime_timestamp_to_datetime(message->rx_time, &t);
    furi_string_cat_printf(
        app->log_lines,
        "%04u-%02u-%02u %02u:%02u:%02u ",
        t.year,
        t.month,
        t.day,
        t.hour,
        t.minute,
        t.second);
    mt_app_log_node(app, message->from);
    furi_string_cat_str(app->log_lines, " > ");
    if(message->to == MT_BROADCAST) {
        mt_model_channel_name(app->model, message->channel, channel, sizeof(channel));
        furi_string_cat_printf(app->log_lines, "#%s", channel);
    } else {
        mt_app_log_node(app, message->to);
    }
    char* text = malloc(MT_MESSAGE_LEN * 3); // an emoji is up to 7 bytes for its 2 here
    mt_emoji_expand(text, MT_MESSAGE_LEN * 3, message->text);
    furi_string_cat_printf(app->log_lines, ": %s\n", text);
    free(text);
}

// Worker thread. Announces what arrived since the last call, once however many there were,
// and writes the new messages to the log, oldest first.
static void mt_app_notify(MtApp* app) {
    mt_app_playback_done(app);
    mt_app_friend_check(app);
    bool any = false;
    bool direct = false;
    bool bell = false;
    uint32_t alarm_seq = 0; // the newest message that is an alarm
    char* morse = NULL; // the newest message to read out in Morse
    char* ringtone = NULL;
    mt_model_lock(app->model);
    uint32_t newest = app->model->message_seq;
    for(uint32_t i = newest - app->notified_seq; i > 0; i--) {
        const MtMessage* message = mt_model_message_at(app->model, (uint16_t)(i - 1));
        if(message && app->settings.log) mt_app_log_line(app, message);
    }
    for(uint16_t i = 0; i < newest - app->notified_seq; i++) {
        const MtMessage* message = mt_model_message_at(app->model, i);
        if(!message) break;
        if(message->status != MtMessageReceived) continue;
        any = true;
        if(message->to == app->model->my_node_num) direct = true;
        if(message->bell) bell = true;
        bool to_me = message->to == app->model->my_node_num;
        if(!morse && (app->settings.morse_vibro == MtMorseVibroAll ||
                      (app->settings.morse_vibro == MtMorseVibroDirect && to_me))) {
            morse = malloc(MT_MESSAGE_LEN);
            strlcpy(morse, message->text, MT_MESSAGE_LEN);
        }
        bool alarming = (message->sensor && app->settings.alarm != MtAlarmOff) ||
                        (message->bell && app->settings.alarm == MtAlarmSensorsAndBell);
        if(alarming) {
            app->alarm_count++;
            if(!alarm_seq) alarm_seq = message->seq;
        }
    }
    if(any) dolphin_deed(DolphinDeedGpioUartBridge);
    app->notified_seq = newest;
    if((direct || bell) && app->settings.speaker) {
        ringtone = malloc(MT_RINGTONE_LEN);
        strlcpy(ringtone, app->model->ringtone, MT_RINGTONE_LEN);
    }
    mt_model_unlock(app->model);
    if(alarm_seq) {
        // The screen is taken on the GUI thread; the alarm's own noise is all there is.
        mt_view_alarm_set(app->alarm, alarm_seq, app->alarm_count);
        view_dispatcher_send_custom_event(app->view_dispatcher, MT_APP_EVENT_ALARM);
        free(ringtone);
        free(morse);
        return;
    }
    // While the alarm sounds, it is all the noise there is: more would only queue up
    // behind its siren. (The messages still go to the log, below.)
    if(app->alarm_active) {
        free(ringtone);
        ringtone = NULL;
        free(morse);
        morse = NULL;
        any = false;
        direct = false;
    }
    // The radio's ringtone for a direct message or a bell, a chirp for the rest.
    if(ringtone) {
        mt_app_play(app, ringtone[0] ? ringtone : MT_APP_RING);
        free(ringtone);
    } else if(any && app->settings.speaker) {
        mt_app_play(app, MT_APP_CHIRP);
    }
    if(!furi_string_empty(app->log_lines)) {
        // No card, or a full one: the messages are still on the screen.
        File* file = storage_file_alloc(app->storage);
        if(storage_file_open(file, MT_LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
            storage_file_write(
                file, furi_string_get_cstr(app->log_lines), furi_string_size(app->log_lines));
        }
        storage_file_close(file);
        storage_file_free(file);
        furi_string_reset(app->log_lines);
    }
    if(morse) {
        // The message itself, in place of the buzz; the LED still blinks.
        if(app->settings.blink) notification_message(app->notifications, &mt_app_sequence_channel);
        mt_app_vibrate_morse(app, morse);
        free(morse);
    } else if(direct && app->settings.buzz) {
        notification_message(app->notifications, &mt_app_sequence_direct);
    } else if(any && app->settings.blink) {
        notification_message(app->notifications, &mt_app_sequence_channel);
    }
}

// A sensor's reading goes to the mesh this often at most, however often it speaks: the
// mesh's airtime is everyone's.
#define MT_APP_SENSOR_EVERY_MS (5 * 60 * 1000)

// Listener thread: a weather sensor was heard.
static void mt_app_sensor_heard(void* ctx, const MtWxReading* reading) {
    MtApp* app = ctx;
    dolphin_deed(DolphinDeedSubGhzReceiverInfo);
    mt_view_sensors_heard(app->sensors, reading);
    if(mt_view_sensors_key(reading) != app->settings.sensor_bridged) return;
    uint32_t now = furi_get_tick();
    if(app->wx_sent_tick && now - app->wx_sent_tick < furi_ms_to_ticks(MT_APP_SENSOR_EVERY_MS)) {
        return;
    }
    app->wx_sent_tick = now ? now : 1;
    mt_proto_send_environment(app->proto, reading->temperature_c10, reading->humidity);
}

// Listening for sensors as the setting says.
static void mt_app_apply_sensors(MtApp* app) {
    if(app->settings.sensors) {
        mt_wx_radio_start(app->wx);
    } else {
        mt_wx_radio_stop(app->wx);
    }
    mt_view_sensors_set_state(app->sensors, app->settings.sensors, app->settings.sensor_bridged);
}

// GUI thread: OK on a sensor.
static void mt_app_sensor_bridge(void* ctx, uint32_t key) {
    MtApp* app = ctx;
    app->settings.sensor_bridged = key;
    app->wx_sent_tick = 0; // the newly chosen one goes out when it is next heard
    mt_settings_save(app->storage, &app->settings);
}

// The band scan and the sensors share one radio: the scan has it while its screen is up.
static void mt_app_band_radio(void* ctx, bool scanning) {
    MtApp* app = ctx;
    if(scanning) {
        mt_wx_radio_stop(app->wx);
    } else if(app->settings.sensors) {
        mt_wx_radio_start(app->wx);
    }
}

// Capturing as the setting says: a new file each time it is switched on (and each time
// the app starts with it on). A sync then puts the radio's node list and channels in it.
static void mt_app_apply_capture(MtApp* app) {
    if(app->settings.capture == mt_capture_running(app->capture)) return;
    if(!app->settings.capture) {
        mt_capture_stop(app->capture);
        return;
    }
    uint32_t local = furi_hal_rtc_get_timestamp();
    bool known = app->settings.clock_source != MtClockOffsetUnknown;
    mt_capture_start(
        app->capture,
        known ? (uint32_t)((int64_t)local - app->settings.clock_offset_min * 60) : 0);
    mt_proto_request_sync(app->proto);
}

static void mt_app_frame_from_radio(void* ctx, const uint8_t* frame, size_t len) {
    MtApp* app = ctx;
    mt_capture_frame(app->capture, frame, len);
}

static void mt_app_apply_clock(MtApp* app) {
    mt_proto_set_clock(
        app->proto,
        app->settings.set_clock,
        app->settings.clock_source != MtClockOffsetUnknown,
        app->settings.clock_offset_min * 60);
}

// Worker thread. A radio that has the time has shown how far the Flipper's clock is from
// UTC: kept for the day a radio has no time, unless the user chose the offset.
static void mt_app_learn_clock(MtApp* app) {
    if(app->settings.clock_source == MtClockOffsetChosen) return;
    mt_model_lock(app->model);
    bool learned = app->model->clock_offset_learned;
    int32_t minutes = app->model->clock_offset_s / 60;
    mt_model_unlock(app->model);
    if(!learned) return;
    if(app->settings.clock_source == MtClockOffsetLearned &&
       app->settings.clock_offset_min == minutes) {
        return;
    }
    app->settings.clock_source = MtClockOffsetLearned;
    app->settings.clock_offset_min = minutes;
    mt_settings_save(app->storage, &app->settings);
    mt_app_apply_clock(app);
}

#define MT_APP_VIEWS_MS 250 // what the worker changes, on the screen four times a second at most

static void mt_app_update_views(MtApp* app) {
    mt_view_connect_update(app->connect);
    mt_view_messages_update(app->messages);
    mt_view_message_update(app->message);
    mt_view_nodes_update(app->nodes);
    mt_view_node_update(app->node);
    mt_view_canned_update(app->canned);
}

static void mt_app_model_changed_body(void* ctx);
static void mt_app_model_changed(void* ctx) {
    uint32_t t0 = mt_prof_start();
    mt_app_model_changed_body(ctx);
    mt_prof_end(MtProfChanged, t0);
}

static void mt_app_model_changed_body(void* ctx) {
    MtApp* app = ctx;
    mt_app_notify(app);
    mt_app_learn_clock(app);
    uint32_t now = furi_get_tick();
    if(app->views_tick && now - app->views_tick < furi_ms_to_ticks(MT_APP_VIEWS_MS)) {
        app->views_pending = true;
        return;
    }
    app->views_tick = now;
    app->views_pending = false;
    mt_app_update_views(app);
}

// Chirpy's frames: the screens he can be on are redrawn on a clock. (A commit of a view
// that is not the one on the screen draws nothing.)
// Chirpy's mood, from the mesh: sulking with no radio, excited for a minute after a
// direct message or a friend coming near, asleep after ten quiet minutes, else content.
static void mt_app_mood(MtApp* app) {
    uint32_t now = furi_get_tick();
    mt_model_lock(app->model);
    MtLinkState link = app->model->link;
    uint32_t last_packet = app->model->last_packet_tick;
    uint32_t excited = app->model->last_direct_message_tick;
    if(app->model->friend_near_tick > excited) excited = app->model->friend_near_tick;
    mt_model_unlock(app->model);
    MtChirpyMood mood = MtChirpyContent;
    if(link == MtLinkNoRadio) {
        mood = MtChirpySulking;
    } else if(excited && now - excited < furi_ms_to_ticks(60 * 1000)) {
        mood = MtChirpyExcited;
    } else if(
        link == MtLinkReady &&
        (!last_packet || now - last_packet > furi_ms_to_ticks(10 * 60 * 1000))) {
        mood = MtChirpyAsleep;
    }
    mt_chirpy_mood = mood;
}

static bool mt_app_custom_event(void* ctx, uint32_t event);

// GUI thread (an event loop timer): Chirpy's next frame, and what goes with it.
static void mt_app_frame(void* ctx) {
    MtApp* app = ctx;
    mt_app_mood(app);
    // Docked: USB power (5 V on the USB pins) came; undocked: it went.
    bool docked = furi_hal_power_get_usb_voltage() > 4.0f;
    if(docked != app->docked) {
        app->docked = docked;
        mt_app_custom_event(app, docked ? MT_APP_EVENT_DOCKED : MT_APP_EVENT_UNDOCKED);
    }
    if(app->views_pending) {
        app->views_pending = false;
        mt_app_update_views(app); // a change the worker left for this clock
    } else {
        mt_view_connect_update(app->connect);
        mt_view_messages_update(app->messages);
    }
    mt_view_sensors_update(app->sensors);
    if(app->plugin && app->plugin->tick) app->plugin->tick(app->plugin_context);
    if(app->alarm_active) {
        mt_view_alarm_update(app->alarm);
        uint32_t now = furi_get_tick();
        if((int32_t)(now - app->siren_until) >= 0) {
            app->siren_until = now + furi_ms_to_ticks(MT_APP_SIREN_MS + 50);
            notification_message(app->notifications, &mt_app_sequence_alarm);
        }
    }
}

static void mt_app_plugin_unload(MtApp* app);
static uint32_t mt_app_back_to_node(void* ctx);
static uint32_t mt_app_back_to_connect(void* ctx);
static void mt_app_open_settings(void* ctx);
static void mt_app_settings_free(MtApp* app);
static void mt_app_plugin_open(MtApp* app, const char* appid, uint32_t back_view);

// GUI thread (an event loop timer): the deferred plugin changes are due.
static void mt_app_defer_fire(void* ctx) {
    mt_app_custom_event(ctx, MT_APP_EVENT_DEFERRED);
}

// The plugin changes, done now.
static void mt_app_plugin_event(MtApp* app, uint32_t event) {
    if(event == MT_APP_EVENT_PLUGIN_UNLOAD) {
        mt_app_plugin_unload(app);
    } else if(event == MT_APP_EVENT_OPEN_CHANNELS) {
        mt_app_plugin_open(app, "meshtastic_channels", MtViewIdConnect);
    } else if(event == MT_APP_EVENT_OPEN_TRACE) {
        mt_app_plugin_open(app, "meshtastic_trace", MtViewIdNode);
    } else if(event == MT_APP_EVENT_OPEN_PENDING) {
        app->host.channels = true; // only the channels page asks: share shares them
        mt_app_plugin_open(app, app->pending_appid, MtViewIdChannels);
    }
}

static bool mt_app_custom_event(void* ctx, uint32_t event) {
    MtApp* app = ctx;
    bool unloads = event == MT_APP_EVENT_PLUGIN_UNLOAD || event == MT_APP_EVENT_OPEN_CHANNELS ||
                   event == MT_APP_EVENT_OPEN_TRACE || event == MT_APP_EVENT_OPEN_PENDING;
    if(unloads && app->plugin) {
        app->deferred |= 1UL << event;
        furi_event_loop_timer_start(app->defer_timer, furi_ms_to_ticks(MT_APP_DEFER_MS));
        return true;
    }
    if(event == MT_APP_EVENT_SETTINGS_LEFT) {
        mt_app_settings_free(app); // off the screen by now
        return true;
    }
    if(event == MT_APP_EVENT_DEFERRED) {
        // The unload first: an open after it must not be undone by it.
        static const uint32_t order[] = {
            MT_APP_EVENT_PLUGIN_UNLOAD,
            MT_APP_EVENT_OPEN_PENDING,
            MT_APP_EVENT_OPEN_CHANNELS,
            MT_APP_EVENT_OPEN_TRACE,
        };
        uint32_t deferred = app->deferred;
        app->deferred = 0;
        for(size_t i = 0; i < COUNT_OF(order); i++) {
            if(deferred & (1UL << order[i])) mt_app_plugin_event(app, order[i]);
        }
        return true;
    }
    if(unloads) {
        mt_app_plugin_event(app, event); // no plugin loaded: nothing to wait for
        return true;
    }
    if(event == MT_APP_EVENT_DOCKED) {
        // Not over another plugin's screen, nor the alarm's.
        if(!app->plugin && !app->alarm_active && app->settings.desk_clock) {
            mt_app_plugin_open(app, "meshtastic_clock", MtViewIdConnect);
            app->clock_shown = app->plugin != NULL;
        }
        return true;
    }
    if(event == MT_APP_EVENT_UNDOCKED) {
        if(app->clock_shown) {
            view_dispatcher_switch_to_view(app->view_dispatcher, app->plugin_back_view);
            mt_app_plugin_unload(app);
        }
        return true;
    }
    if(event != MT_APP_EVENT_ALARM) return false;
    if(!app->alarm_active) {
        app->siren_until = furi_get_tick(); // a round at once
        app->alarm_active = true;
        view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdAlarm);
    }
    return true;
}

// OK on the alarm: quiet, and to the messages, where what set it off is.
static void mt_app_alarm_ack(void* ctx) {
    MtApp* app = ctx;
    app->alarm_active = false;
    app->alarm_count = 0;
    notification_message(app->notifications, &mt_app_sequence_alarm_off);
    mt_view_messages_show_newest(app->messages);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdMessages);
}

// Left and Right page through Connect, Messages and Nodes, round and round. OK on a list
// opens one message or node; Back goes up to the list, from a list to Connect, and from
// Connect out of the app.
static void mt_app_page(MtApp* app, MtViewId from, int8_t direction) {
    uint32_t to = (uint32_t)(from + MtViewIdPages + direction) % MtViewIdPages;
    view_dispatcher_switch_to_view(app->view_dispatcher, to);
}

static void mt_app_page_from_connect(void* ctx, int8_t direction) {
    mt_app_page(ctx, MtViewIdConnect, direction);
}

static void mt_app_page_from_messages(void* ctx, int8_t direction) {
    mt_app_page(ctx, MtViewIdMessages, direction);
}

static void mt_app_page_from_nodes(void* ctx, int8_t direction) {
    mt_app_page(ctx, MtViewIdNodes, direction);
}

// The channels plugin's Left and Right: the next page, and it is unloaded behind.
static void mt_app_page_from_channels(void* ctx, int8_t direction) {
    MtApp* app = ctx;
    mt_app_page(app, MtViewIdChannels, direction);
    view_dispatcher_send_custom_event(app->view_dispatcher, MT_APP_EVENT_PLUGIN_UNLOAD);
}

static void mt_app_page_from_sensors(void* ctx, int8_t direction) {
    mt_app_page(ctx, MtViewIdSensors, direction);
}

static void mt_app_open_message(void* ctx, uint32_t message_seq) {
    MtApp* app = ctx;
    mt_view_message_set_message(app->message, message_seq);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdMessage);
}

// The canned messages, to send one to `to`; Back returns to the screen that asked.
static void mt_app_compose_from(MtApp* app, MtViewId from, uint32_t to, uint8_t channel) {
    mt_view_canned_set_target(app->canned, to, channel, from);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdCanned);
}

static void mt_app_compose_from_messages(void* ctx, uint32_t to, uint8_t channel) {
    mt_app_compose_from(ctx, MtViewIdMessages, to, channel);
}

// Back from the canned messages goes to the channels page's stand-in, which loads it again.
static void mt_app_compose_from_channels(void* ctx, uint32_t to, uint8_t channel) {
    MtApp* app = ctx;
    mt_app_compose_from(app, MtViewIdChannels, to, channel);
    view_dispatcher_send_custom_event(app->view_dispatcher, MT_APP_EVENT_PLUGIN_UNLOAD);
}

// The channels plugin's Join, Share and Band scan, opened once it has returned.
static void mt_app_open_from_channels(void* ctx, const char* appid) {
    MtApp* app = ctx;
    strlcpy(app->pending_appid, appid, sizeof(app->pending_appid));
    view_dispatcher_send_custom_event(app->view_dispatcher, MT_APP_EVENT_OPEN_PENDING);
}

// A stand-in came on the screen: its plugin is loaded over it.
static void mt_app_channels_stub_enter(void* ctx) {
    MtApp* app = ctx;
    view_dispatcher_send_custom_event(app->view_dispatcher, MT_APP_EVENT_OPEN_CHANNELS);
}

static void mt_app_trace_stub_enter(void* ctx) {
    MtApp* app = ctx;
    view_dispatcher_send_custom_event(app->view_dispatcher, MT_APP_EVENT_OPEN_TRACE);
}

static uint32_t mt_app_ignore_back(void* ctx) {
    UNUSED(ctx);
    return VIEW_IGNORE;
}

static View* mt_app_stub_alloc(MtApp* app, ViewCallback enter) {
    View* view = view_alloc();
    view_set_context(view, app);
    view_set_enter_callback(view, enter);
    return view;
}

static void mt_app_compose_from_message(void* ctx, uint32_t to, uint8_t channel) {
    mt_app_compose_from(ctx, MtViewIdMessage, to, channel);
}

// OK on another node's page: what to do with it.
static void mt_app_node_menu(void* ctx, uint32_t to, uint8_t channel) {
    MtApp* app = ctx;
    UNUSED(channel);
    app->node_menu_num = to;
    mt_model_lock(app->model);
    const MtNode* node = mt_model_node_find(app->model, to);
    snprintf(
        app->node_menu_title, sizeof(app->node_menu_title), "%s", node ? node->long_name : "Node");
    mt_model_unlock(app->model);
    mt_list_reset(app->node_menu);
    mt_list_set_header(app->node_menu, app->node_menu_title);
    mt_list_add_item(
        app->node_menu, "Send a message", MtNodeMenuMessage, mt_app_node_menu_picked, app);
    mt_list_add_item(app->node_menu, "Show on map", MtNodeMenuMap, mt_app_node_menu_picked, app);
    mt_list_add_item(
        app->node_menu, "Trace the route", MtNodeMenuTrace, mt_app_node_menu_picked, app);
    mt_model_lock(app->model);
    bool friend = mt_model_is_friend(app->model, to);
    mt_model_unlock(app->model);
    mt_list_add_item(
        app->node_menu,
        friend ? "Unmark as friend" : "Mark as friend",
        MtNodeMenuFriend,
        mt_app_node_menu_picked,
        app);
    mt_list_set_selected_item(app->node_menu, MtNodeMenuMessage);
    view_set_previous_callback(mt_list_get_view(app->node_menu), mt_app_back_to_node);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdNodeMenu);
}

// OK on our own radio's page: what can be done with it.
static void mt_app_own_menu(void* ctx) {
    MtApp* app = ctx;
    mt_list_reset(app->node_menu);
    mt_list_set_header(app->node_menu, "This radio");
    mt_list_add_item(
        app->node_menu, "Share contact", MtNodeMenuShare, mt_app_node_menu_picked, app);
    mt_list_add_item(
        app->node_menu, "Location tag", MtNodeMenuPlace, mt_app_node_menu_picked, app);
    mt_list_set_selected_item(app->node_menu, MtNodeMenuShare);
    view_set_previous_callback(mt_list_get_view(app->node_menu), mt_app_back_to_node);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdNodeMenu);
}

// OK on a place read from a tag.
static void mt_app_set_place(void* ctx, int32_t lat_i, int32_t lon_i, const int32_t* alt_m) {
    MtApp* app = ctx;
    mt_proto_set_position(app->proto, lat_i, lon_i, alt_m);
    notification_message(app->notifications, &sequence_success);
}

// A canned message was picked: hand it to the worker and show it in the list,
// where its state is followed ("..." until the radio reports it delivered).
// The live values a template's {time}, {battery}, {snr} and {nodes} stand for, now: the
// Flipper's clock; this radio's battery; the signal of the node it goes to (for a channel,
// of whoever was heard last); the nodes heard in the last two hours.
static void
    mt_app_fill_template(MtApp* app, uint32_t to, const char* text, char* out, size_t out_size) {
    char time[8] = "", battery[12] = "", snr[12] = "", nodes[8] = "";
    DateTime t;
    furi_hal_rtc_get_datetime(&t);
    if(t.year >= 2024) snprintf(time, sizeof(time), "%02u:%02u", t.hour, t.minute);

    mt_model_lock(app->model);
    const MtNode* me = mt_model_my_node(app->model);
    if(me && (me->metrics & MT_METRIC_BATTERY)) {
        if(me->battery_level > 100) {
            snprintf(battery, sizeof(battery), "powered");
        } else {
            snprintf(battery, sizeof(battery), "%u%%", me->battery_level);
        }
    }
    const MtNode* them = NULL;
    if(to != MT_BROADCAST) {
        them = mt_model_node_find(app->model, to);
    } else {
        for(uint16_t i = 0; i < app->model->message_count && !them; i++) {
            const MtMessage* m = mt_model_message_at(app->model, i);
            if(m->status == MtMessageReceived) them = mt_model_node_find(app->model, m->from);
        }
    }
    if(them && them->last_heard && them->hops_away == 0) {
        mt_text_fixed(snr, sizeof(snr) - 2, them->snr, 1, false);
        strlcat(snr, "dB", sizeof(snr));
    }
    uint32_t now = mt_model_now(app->model);
    uint16_t online = 0;
    for(uint16_t i = 0; i < app->model->node_count; i++) {
        const MtNode* n = mt_model_node(app->model, i);
        if(n->last_heard && now - n->last_heard < MT_ONLINE_SECONDS) online++;
    }
    mt_model_unlock(app->model);
    snprintf(nodes, sizeof(nodes), "%u", online);

    MtTextTemplateValues values = {time, battery, snr, nodes};
    mt_text_template(out, out_size, text, &values);
}

static void mt_app_send(void* ctx, uint32_t to, uint8_t channel, const char* text) {
    MtApp* app = ctx;
    dolphin_deed(DolphinDeedGpioUartBridge);
    char* filled = malloc(MT_MESSAGE_LEN);
    mt_app_fill_template(app, to, text, filled, MT_MESSAGE_LEN);
    mt_proto_send_text(app->proto, to, channel, filled);
    free(filled);
    mt_view_messages_show_newest(app->messages);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdMessages);
}

// "Type a message..." was picked: the Flipper's keyboard, empty.
static void mt_app_typed(void* ctx);
static uint32_t mt_app_back_to_canned(void* ctx);

static void mt_app_type(void* ctx, uint32_t to, uint8_t channel) {
    MtApp* app = ctx;
    // The keyboard is made the first time it is wanted: it is a lot of memory for
    // something many never open.
    if(!app->text_input) {
        app->text_input = mt_keyboard_alloc();
        mt_keyboard_set_result_callback(
            app->text_input, mt_app_typed, app, app->text, sizeof(app->text), true);
        view_set_previous_callback(mt_keyboard_get_view(app->text_input), mt_app_back_to_canned);
        view_dispatcher_add_view(
            app->view_dispatcher, MtViewIdText, mt_keyboard_get_view(app->text_input));
    }
    app->text[0] = '\0';
    app->text_to = to;
    app->text_channel = channel;
    mt_keyboard_set_header(app->text_input, to == MT_BROADCAST ? "Message" : "Direct message");
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdText);
}

// "Key in Morse..." was picked.
static void mt_app_morse(void* ctx, uint32_t to, uint8_t channel) {
    MtApp* app = ctx;
    app->host.to = to;
    app->host.channel = channel;
    app->host.morse_wpm = app->settings.morse_wpm;
    mt_app_plugin_open(app, "meshtastic_keyer", MtViewIdCanned);
}

static void mt_app_morse_wpm_show(MtApp* app) {
    char text[8];
    snprintf(text, sizeof(text), "%u", app->settings.morse_wpm);
    if(!app->morse_wpm_item) return; // the settings screen is not built
    mt_list_item_set_value_index(app->morse_wpm_item, app->settings.morse_wpm - 5);
    mt_list_item_set_value_text(app->morse_wpm_item, text);
}

// The keyer's Up and Down: the speed is one setting for keying and for the vibro.
static void mt_app_morse_speed(void* ctx, uint8_t wpm) {
    MtApp* app = ctx;
    app->settings.morse_wpm = wpm;
    mt_app_morse_wpm_show(app);
    mt_settings_save(app->storage, &app->settings);
}

static void mt_app_morse_wpm_changed(MtListItem* item) {
    MtApp* app = mt_list_item_get_context(item);
    app->settings.morse_wpm = (uint8_t)(mt_list_item_get_value_index(item) + 5);
    mt_app_morse_wpm_show(app);
    mt_settings_save(app->storage, &app->settings);
}

static void mt_app_friend_alert_show(MtListItem* item, MtFriendAlert value) {
    static const char* const names[] = {"Off", "Friends", "+ favs"};
    mt_list_item_set_value_index(item, (uint8_t)value);
    mt_list_item_set_value_text(item, names[value]);
}

static void mt_app_friend_alert_changed(MtListItem* item) {
    MtApp* app = mt_list_item_get_context(item);
    app->settings.friend_alert = (MtFriendAlert)mt_list_item_get_value_index(item);
    mt_app_friend_alert_show(item, app->settings.friend_alert);
    mt_settings_save(app->storage, &app->settings);
}

static void mt_app_morse_vibro_show(MtListItem* item, MtMorseVibro value) {
    static const char* const names[] = {"Off", "DMs", "All"};
    mt_list_item_set_value_index(item, (uint8_t)value);
    mt_list_item_set_value_text(item, names[value]);
}

static void mt_app_morse_vibro_changed(MtListItem* item) {
    MtApp* app = mt_list_item_get_context(item);
    app->settings.morse_vibro = (MtMorseVibro)mt_list_item_get_value_index(item);
    mt_app_morse_vibro_show(item, app->settings.morse_vibro);
    mt_settings_save(app->storage, &app->settings);
}

// Save on the keyboard: send what was typed.
static void mt_app_typed(void* ctx) {
    MtApp* app = ctx;
    // The Flipper's keyboard has no space; its underscore stands in for one.
    for(char* c = app->text; *c; c++) {
        if(*c == '_') *c = ' ';
    }
    mt_app_send(app, app->text_to, app->text_channel, app->text);
}

static uint32_t mt_app_back_to_canned(void* ctx) {
    UNUSED(ctx);
    return MtViewIdCanned;
}

static void mt_app_trace(void* ctx, uint32_t node_num) {
    MtApp* app = ctx;
    mt_proto_traceroute(app->proto, node_num);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdTrace); // loads its plugin
}

static void mt_app_node_menu_picked(void* ctx, uint32_t index) {
    MtApp* app = ctx;
    if(index == MtNodeMenuMessage) {
        mt_app_compose_from(app, MtViewIdNode, app->node_menu_num, 0);
    } else if(index == MtNodeMenuTrace) {
        mt_app_trace(app, app->node_menu_num);
    } else if(index == MtHomeMenuBadge) {
        mt_app_plugin_open(app, "meshtastic_badge", MtViewIdNodeMenu);
    } else if(index == MtHomeMenuPolls) {
        app->host.channel = 0;
        mt_app_plugin_open(app, "meshtastic_polls", MtViewIdNodeMenu);
    } else if(index == MtHomeMenuClock) {
        mt_app_plugin_open(app, "meshtastic_clock", MtViewIdNodeMenu);
        app->clock_shown = app->plugin != NULL;
    } else if(index == MtHomeMenuPhrases) {
        mt_app_plugin_open(app, "meshtastic_phrases", MtViewIdNodeMenu);
    } else if(index == MtHomeMenuHuddle) {
        mt_app_plugin_open(app, "meshtastic_huddle", MtViewIdNodeMenu);
    } else if(index == MtHomeMenuCrowd) {
        mt_app_plugin_open(app, "meshtastic_crowd", MtViewIdNodeMenu);
    } else if(index == MtHomeMenuSettings) {
        mt_app_open_settings(app);
    } else if(index == MtHomeMenuMap || index == MtNodeMenuMap) {
        app->host.to = index == MtNodeMenuMap ? app->node_menu_num : 0;
        mt_app_plugin_open(app, "meshtastic_map", MtViewIdNodeMenu);
    } else if(index == MtNodeMenuFriend) {
        // Marked or unmarked, kept on the card, and back to the node.
        mt_model_lock(app->model);
        bool friend = !mt_model_is_friend(app->model, app->node_menu_num);
        bool done = mt_model_set_friend(app->model, app->node_menu_num, friend);
        app->settings.friend_count = app->model->friend_count;
        memcpy(app->settings.friends, app->model->friends, sizeof(app->settings.friends));
        mt_model_unlock(app->model);
        mt_settings_save(app->storage, &app->settings);
        notification_message(app->notifications, done ? &sequence_success : &sequence_error);
        mt_view_node_update(app->node);
        view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdNode);
    } else if(index == MtNodeMenuShare) {
        app->host.channels = false;
        mt_app_plugin_open(app, "meshtastic_share", MtViewIdNodeMenu);
    } else {
        mt_app_plugin_open(app, "meshtastic_place", MtViewIdNodeMenu);
    }
}

// ---- settings: each row is a flag, On or Off

static void mt_app_setting_changed(MtListItem* item) {
    MtApp* app = mt_list_item_get_context(item);
    bool on = mt_list_item_get_value_index(item) == 1;
    mt_list_item_set_value_text(item, on ? "On" : "Off");
    // Which flag: the rows are in the struct's order.
    uint8_t row = mt_list_get_selected_item_index(app->settings_list);
    bool* flags[] = {
        &app->settings.buzz,
        &app->settings.blink,
        &app->settings.speaker,
        &app->settings.log,
        &app->settings.capture,
        &app->settings.sensors,
        &app->settings.set_clock,
        &app->settings.morse_keyer,
        &app->settings.desk_clock};
    if(row < COUNT_OF(flags)) *flags[row] = on;
    mt_settings_save(app->storage, &app->settings);
    mt_app_apply_clock(app);
    mt_proto_set_speaker(app->proto, app->settings.speaker);
    mt_app_apply_capture(app);
    mt_app_apply_sensors(app);
    mt_view_canned_set_morse_enabled(app->canned, app->settings.morse_keyer);
}

static void mt_app_baud_show(MtListItem* item, uint32_t baud) {
    char text[8];
    for(uint8_t i = 0; i < MT_BAUD_COUNT; i++) {
        if(mt_bauds[i] == baud) mt_list_item_set_value_index(item, i);
    }
    snprintf(text, sizeof(text), "%lu", baud);
    mt_list_item_set_value_text(item, text);
}

static void mt_app_baud_changed(MtListItem* item) {
    MtApp* app = mt_list_item_get_context(item);
    app->settings.baud = mt_bauds[mt_list_item_get_value_index(item)];
    mt_app_baud_show(item, app->settings.baud);
    mt_settings_save(app->storage, &app->settings);
    mt_proto_set_baud(app->proto, app->settings.baud);
}

static void mt_app_alarm_show(MtListItem* item, MtAlarmSetting alarm) {
    static const char* const names[] = {"Off", "Sensors", "+ bell"};
    mt_list_item_set_value_index(item, (uint8_t)alarm);
    mt_list_item_set_value_text(item, names[alarm]);
}

static void mt_app_alarm_changed(MtListItem* item) {
    MtApp* app = mt_list_item_get_context(item);
    app->settings.alarm = (MtAlarmSetting)mt_list_item_get_value_index(item);
    mt_app_alarm_show(item, app->settings.alarm);
    mt_settings_save(app->storage, &app->settings);
}

// The Flipper's clock against UTC: a quarter hour a step, from -12:00 to +14:00.
#define MT_APP_CLOCK_STEP_MIN  15
#define MT_APP_CLOCK_FIRST_MIN (-12 * 60)
#define MT_APP_CLOCK_STEPS     ((26 * 60) / MT_APP_CLOCK_STEP_MIN + 1)

static void mt_app_clock_offset_show(MtApp* app) {
    if(!app->clock_offset_item) return; // the settings screen is not built
    char text[20];
    int32_t minutes = app->settings.clock_offset_min;
    if(app->settings.clock_source == MtClockOffsetUnknown) {
        snprintf(text, sizeof(text), "UTC ?");
    } else {
        int32_t a = minutes < 0 ? -minutes : minutes;
        snprintf(text, sizeof(text), "%c%ld:%02ld", minutes < 0 ? '-' : '+', a / 60, a % 60);
    }
    mt_list_item_set_value_index(
        app->clock_offset_item,
        (uint8_t)((minutes - MT_APP_CLOCK_FIRST_MIN) / MT_APP_CLOCK_STEP_MIN));
    mt_list_item_set_value_text(app->clock_offset_item, text);
}

static void mt_app_clock_offset_changed(MtListItem* item) {
    MtApp* app = mt_list_item_get_context(item);
    app->settings.clock_offset_min =
        MT_APP_CLOCK_FIRST_MIN + mt_list_item_get_value_index(item) * MT_APP_CLOCK_STEP_MIN;
    app->settings.clock_source = MtClockOffsetChosen;
    mt_app_clock_offset_show(app);
    mt_settings_save(app->storage, &app->settings);
    mt_app_apply_clock(app);
}

static void mt_app_settings_add(MtApp* app, const char* label, bool on) {
    MtListItem* item = mt_list_add(app->settings_list, label, 2, mt_app_setting_changed, app);
    mt_list_item_set_value_index(item, on ? 1 : 0);
    mt_list_item_set_value_text(item, on ? "On" : "Off");
}

static MtApp* mt_app_instance; // for Back callbacks, whose context is a view's

// Back from the settings: home, and the list is freed once it is off the screen.
static uint32_t mt_app_back_from_settings(void* ctx) {
    UNUSED(ctx); // (the list's)
    view_dispatcher_send_custom_event(
        mt_app_instance->view_dispatcher, MT_APP_EVENT_SETTINGS_LEFT);
    return MtViewIdConnect;
}

// The settings screen is built as it opens and freed as it is left: its rows hold some
// 5 KB of the heap, and it is seldom open.
static void mt_app_settings_build(MtApp* app) {
    app->settings_list = mt_list_alloc();
    mt_list_set_header(app->settings_list, "Settings");
    mt_app_settings_add(app, "Buzz on DM", app->settings.buzz);
    mt_app_settings_add(app, "Blink LED", app->settings.blink);
    mt_app_settings_add(app, "Speaker", app->settings.speaker);
    mt_app_settings_add(app, "Log to SD", app->settings.log);
    mt_app_settings_add(app, "Capture", app->settings.capture);
    mt_app_settings_add(app, "433 sensors", app->settings.sensors);
    mt_app_settings_add(app, "Set radio time", app->settings.set_clock);
    mt_app_settings_add(app, "Morse keyer", app->settings.morse_keyer);
    mt_app_settings_add(app, "Desk clock", app->settings.desk_clock);
    mt_app_alarm_show(
        mt_list_add(app->settings_list, "Alarm", 3, mt_app_alarm_changed, app),
        app->settings.alarm);
    mt_app_friend_alert_show(
        mt_list_add(app->settings_list, "Friend near", 3, mt_app_friend_alert_changed, app),
        app->settings.friend_alert);
    mt_app_morse_vibro_show(
        mt_list_add(app->settings_list, "Morse vibro", 3, mt_app_morse_vibro_changed, app),
        app->settings.morse_vibro);
    app->morse_wpm_item =
        mt_list_add(app->settings_list, "Morse wpm", 26, mt_app_morse_wpm_changed, app);
    mt_app_morse_wpm_show(app);
    mt_app_baud_show(
        mt_list_add(app->settings_list, "Baud", MT_BAUD_COUNT, mt_app_baud_changed, app),
        app->settings.baud);
    app->clock_offset_item = mt_list_add(
        app->settings_list, "Flipper UTC", MT_APP_CLOCK_STEPS, mt_app_clock_offset_changed, app);
    view_set_previous_callback(mt_list_get_view(app->settings_list), mt_app_back_from_settings);
    view_dispatcher_add_view(
        app->view_dispatcher, MtViewIdSettings, mt_list_get_view(app->settings_list));
}

static void mt_app_settings_free(MtApp* app) {
    if(!app->settings_list) return;
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdSettings);
    mt_list_free(app->settings_list);
    app->settings_list = NULL;
    app->morse_wpm_item = NULL;
    app->clock_offset_item = NULL;
}

static void mt_app_open_settings(void* ctx) {
    MtApp* app = ctx;
    if(!app->settings_list) mt_app_settings_build(app);
    mt_app_clock_offset_show(app); // it may have been learned since
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdSettings);
}

// OK on the home screen with new messages: to them, the newest first.
static void mt_app_read_new(void* ctx) {
    MtApp* app = ctx;
    mt_view_messages_show_newest(app->messages);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdMessages);
}

// OK on the home screen (or held): the map first, then settings, badge, polls, the clock...
static void mt_app_home_menu(void* ctx) {
    MtApp* app = ctx;
    mt_list_reset(app->node_menu);
    mt_list_set_header(app->node_menu, "Meshtastic");
    mt_list_add_item(app->node_menu, "Map", MtHomeMenuMap, mt_app_node_menu_picked, app);
    mt_list_add_item(app->node_menu, "Settings", MtHomeMenuSettings, mt_app_node_menu_picked, app);
    mt_list_add_item(app->node_menu, "Badge", MtHomeMenuBadge, mt_app_node_menu_picked, app);
    mt_list_add_item(app->node_menu, "Poll", MtHomeMenuPolls, mt_app_node_menu_picked, app);
    mt_list_add_item(app->node_menu, "Desk clock", MtHomeMenuClock, mt_app_node_menu_picked, app);
    mt_list_add_item(
        app->node_menu, "Phrase sets", MtHomeMenuPhrases, mt_app_node_menu_picked, app);
    mt_list_add_item(app->node_menu, "Huddle", MtHomeMenuHuddle, mt_app_node_menu_picked, app);
    mt_list_add_item(app->node_menu, "Crowd gauge", MtHomeMenuCrowd, mt_app_node_menu_picked, app);
    mt_list_set_selected_item(app->node_menu, MtHomeMenuMap);
    view_set_previous_callback(mt_list_get_view(app->node_menu), mt_app_back_to_connect);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdNodeMenu);
}

// ---- plugins

static void mt_app_plugin_unload(MtApp* app) {
    if(!app->plugin) return;
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdPlugin);
    app->plugin->free(app->plugin_context);
    app->plugin = NULL;
    app->plugin_context = NULL;
    app->plugin_appid = NULL;
    app->clock_shown = false;
    plugin_manager_free(app->plugin_manager);
    app->plugin_manager = NULL;
    composite_api_resolver_free(app->plugin_resolver);
    app->plugin_resolver = NULL;
    FURI_LOG_I(TAG, "plugin unloaded: %u bytes of heap free", memmgr_get_free_heap());
}

static uint32_t mt_app_plugin_back(void* ctx) {
    UNUSED(ctx);
    MtApp* app = mt_app_instance;
    // Unloaded once the screen it goes back to is up.
    view_dispatcher_send_custom_event(app->view_dispatcher, MT_APP_EVENT_PLUGIN_UNLOAD);
    return app->plugin_back_view;
}

// The heap a plugin takes at its peak, its code included, measured on a Flipper (`free`'s
// minimum, before and while it is open), with a kilobyte or two to spare for the rest of the
// Flipper. NFC is the most: the firmware's NFC stack, with an 8 KB worker thread.
#define MT_PLUGIN_NEED_NFC      (27 * 1024) // badge: 25.5 KB
#define MT_PLUGIN_NEED_SHARE    (30 * 1024) // NFC, and the QR code's encoder
#define MT_PLUGIN_NEED_MAP      (18 * 1024) // 16.5 KB
#define MT_PLUGIN_NEED          (7 * 1024)
// The most it takes in one piece: its code, or the NFC worker's stack.
#define MT_PLUGIN_BIGGEST_PIECE (10 * 1024)

// The app's own functions, for its plugins (app_api_table.cpp).
extern const ElfApiInterface* const mt_app_api_interface;

static size_t mt_app_plugin_need(const char* appid) {
    static const char* const nfc[] = {
        "meshtastic_badge",
        "meshtastic_join",
        "meshtastic_place",
        "meshtastic_huddle",
        "meshtastic_scan",
    };
    for(size_t i = 0; i < COUNT_OF(nfc); i++) {
        if(strcmp(appid, nfc[i]) == 0) return MT_PLUGIN_NEED_NFC;
    }
    if(strcmp(appid, "meshtastic_share") == 0) return MT_PLUGIN_NEED_SHARE;
    if(strcmp(appid, "meshtastic_map") == 0) return MT_PLUGIN_NEED_MAP;
    return MT_PLUGIN_NEED;
}

// Whether there is room for a plugin. The Flipper's malloc does not fail, it stops the
// Flipper: a plugin that would not fit is not opened, and the screen says why.
static bool mt_app_plugin_fits(MtApp* app, const char* appid) {
    size_t need = mt_app_plugin_need(appid);
    size_t piece = MT_PLUGIN_BIGGEST_PIECE;
    size_t free_now = memmgr_get_free_heap();
    size_t block = memmgr_heap_get_max_free_block();
    if(free_now >= need && block >= piece) return true;
    FURI_LOG_W(
        TAG,
        "plugin %s: needs %u bytes (%u in one piece); %u free, %u in one piece",
        appid,
        need,
        piece,
        free_now,
        block);
    notification_message(app->notifications, &sequence_error);
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "Not enough memory", 64, 2, AlignCenter, AlignTop);
    dialog_message_set_text(
        message,
        "The Flipper has too little\nfree memory for this\nscreen right now.",
        64,
        34,
        AlignCenter,
        AlignCenter);
    dialog_message_set_buttons(message, NULL, "OK", NULL);
    dialog_message_show(dialogs, message);
    dialog_message_free(message);
    furi_record_close(RECORD_DIALOGS);
    return false;
}

// Opens a plugin's screen (appid as in application.fam); Back returns to back_view.
static void mt_app_plugin_open(MtApp* app, const char* appid, uint32_t back_view) {
    // One plugin's screen for another's: the old one is on the screen, and must not be when
    // it is taken out.
    if(app->plugin) view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdBlank);
    mt_app_plugin_unload(app);
    FuriString* path = furi_string_alloc_printf(APP_ASSETS_PATH("plugins/%s.fal"), appid);
    if(!mt_app_plugin_fits(app, appid)) {
        furi_string_free(path);
        return;
    }
    app->plugin_resolver = composite_api_resolver_alloc();
    composite_api_resolver_add(app->plugin_resolver, firmware_api_interface);
    composite_api_resolver_add(app->plugin_resolver, mt_app_api_interface);
    app->plugin_manager = plugin_manager_alloc(
        MT_PLUGIN_APP_ID, MT_PLUGIN_API_VERSION, composite_api_resolver_get(app->plugin_resolver));
    PluginManagerError error =
        plugin_manager_load_single(app->plugin_manager, furi_string_get_cstr(path));
    furi_string_free(path);
    if(error != PluginManagerErrorNone) {
        FURI_LOG_E(TAG, "plugin %s: error %d", appid, error);
        plugin_manager_free(app->plugin_manager);
        app->plugin_manager = NULL;
        composite_api_resolver_free(app->plugin_resolver);
        app->plugin_resolver = NULL;
        notification_message(app->notifications, &sequence_error);
        return;
    }
    app->plugin = plugin_manager_get_ep(app->plugin_manager, 0);
    app->plugin_appid = appid;
    app->plugin_back_view = back_view;
    app->plugin_context = app->plugin->alloc(&app->host);
    View* view = app->plugin->get_view(app->plugin_context);
    view_set_previous_callback(view, mt_app_plugin_back);
    view_dispatcher_add_view(app->view_dispatcher, MtViewIdPlugin, view);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdPlugin);
    FURI_LOG_I(TAG, "plugin %s: %u bytes of heap free", appid, memmgr_get_free_heap());
}

static bool mt_app_apply_channels(void* ctx, const MtChannelPlan* plan) {
    MtApp* app = ctx;
    bool sent = mt_proto_apply_channels(app->proto, plan);
    notification_message(app->notifications, sent ? &sequence_success : &sequence_error);
    return sent;
}

static uint32_t mt_app_back_to_node(void* ctx) {
    UNUSED(ctx);
    return MtViewIdNode;
}

static void mt_app_scan(void* ctx) {
    MtApp* app = ctx;
    mt_app_plugin_open(app, "meshtastic_scan", MtViewIdNodes);
}

// OK on a contact read from a tag: the radio gets it, and its node page is shown
// (Back from there is the node list, with the cursor on it).
static void mt_app_add_contact(void* ctx, const MtContact* contact) {
    MtApp* app = ctx;
    if(!mt_proto_add_contact(app->proto, contact)) {
        notification_message(app->notifications, &sequence_error);
        return;
    }
    notification_message(app->notifications, &sequence_success);
    mt_view_nodes_select(app->nodes, contact->num);
    mt_view_node_set_node(app->node, contact->num);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdNode);
    view_dispatcher_send_custom_event(app->view_dispatcher, MT_APP_EVENT_PLUGIN_UNLOAD);
}

// A plugin's message that leaves the screen as it is (a poll, a hunt's check-in). Any thread.
static void mt_app_post(void* ctx, uint32_t to, uint8_t channel, const char* text) {
    MtApp* app = ctx;
    char* filled = malloc(MT_MESSAGE_LEN);
    mt_app_fill_template(app, to, text, filled, MT_MESSAGE_LEN);
    mt_proto_send_text(app->proto, to, channel, filled);
    free(filled);
    dolphin_deed(DolphinDeedGpioUartBridge);
}

// Another badge's contact. Any thread.
static void mt_app_collect(void* ctx, const MtContact* contact) {
    MtApp* app = ctx;
    bool added = mt_proto_add_contact(app->proto, contact);
    notification_message(app->notifications, added ? &sequence_success : &sequence_error);
}

static void mt_app_store_scan(
    void* ctx,
    void (*callback)(void* context, const MtStoreRecord* record),
    void* context) {
    MtApp* app = ctx;
    mt_proto_store_scan(app->proto, callback, context);
}

static void mt_app_set_canned(void* ctx, const char* list) {
    MtApp* app = ctx;
    mt_proto_set_canned(app->proto, list);
    notification_message(app->notifications, &sequence_success);
}

// A plugin is done with its screen.
static void mt_app_plugin_close(void* ctx) {
    MtApp* app = ctx;
    view_dispatcher_switch_to_view(app->view_dispatcher, app->plugin_back_view);
    view_dispatcher_send_custom_event(app->view_dispatcher, MT_APP_EVENT_PLUGIN_UNLOAD);
}

// The keyer's Right: sent, and on to the messages, which unloads it behind.
static void mt_app_plugin_send(void* ctx, uint32_t to, uint8_t channel, const char* text) {
    MtApp* app = ctx;
    mt_app_send(app, to, channel, text);
    view_dispatcher_send_custom_event(app->view_dispatcher, MT_APP_EVENT_PLUGIN_UNLOAD);
}

static void mt_app_node_moved(void* ctx, uint32_t node_num) {
    MtApp* app = ctx;
    mt_view_nodes_select(app->nodes, node_num);
}

static uint32_t mt_app_back_from_canned(void* ctx) {
    return mt_view_canned_get_back_view(ctx); // the view's context is the MtViewCanned
}

static uint32_t mt_app_back_to_messages(void* ctx) {
    UNUSED(ctx);
    return MtViewIdMessages;
}

static void mt_app_open_node(void* ctx, uint32_t node_num) {
    MtApp* app = ctx;
    mt_view_node_set_node(app->node, node_num);
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdNode);
}

static uint32_t mt_app_back_to_connect(void* ctx) {
    UNUSED(ctx);
    return MtViewIdConnect;
}

static uint32_t mt_app_back_to_nodes(void* ctx) {
    UNUSED(ctx);
    return MtViewIdNodes;
}

static bool mt_app_navigation(void* ctx) {
    UNUSED(ctx);
    return false; // Back from the top screen exits the app
}

static MtApp* mt_app_alloc(void) {
    mt_mem_start();
    MtApp* app = malloc(sizeof(MtApp));
    memset(app, 0, sizeof(MtApp));
    app->model = mt_model_alloc();
    mt_mem_mark("app, model");
    mt_prof_reset();
    app->proto = mt_proto_alloc(app->model, MT_DEFAULT_BAUD);
    mt_mem_mark("proto, rx buffer");

    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->log_lines = furi_string_alloc();
    mt_settings_load(app->storage, &app->settings);
    mt_proto_set_baud(app->proto, app->settings.baud); // (not running yet: just kept)
    app->model->friend_count = app->settings.friend_count;
    memcpy(app->model->friends, app->settings.friends, sizeof(app->model->friends));
    app->capture = mt_capture_alloc(app->storage);
    mt_emoji_init(app->storage); // before the worker: it asks for emoji as text comes in
    mt_mem_mark("settings, capture, emoji");
    app->gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, mt_app_navigation);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, mt_app_custom_event);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    mt_mem_mark("view dispatcher");

    app->connect = mt_view_connect_alloc(app->model);
    mt_view_connect_set_page_callback(app->connect, mt_app_page_from_connect, app);
    mt_view_connect_set_ok_callback(app->connect, mt_app_home_menu, app);
    mt_view_connect_set_read_callback(app->connect, mt_app_read_new);
    view_dispatcher_add_view(
        app->view_dispatcher, MtViewIdConnect, mt_view_connect_get_view(app->connect));

    app->messages = mt_view_messages_alloc(app->model);
    mt_view_messages_set_select_callback(app->messages, mt_app_open_message, app);
    mt_view_messages_set_page_callback(app->messages, mt_app_page_from_messages, app);
    mt_view_messages_set_compose_callback(app->messages, mt_app_compose_from_messages, app);
    view_set_previous_callback(mt_view_messages_get_view(app->messages), mt_app_back_to_connect);
    view_dispatcher_add_view(
        app->view_dispatcher, MtViewIdMessages, mt_view_messages_get_view(app->messages));

    app->message = mt_view_message_alloc(app->model);
    mt_view_message_set_compose_callback(app->message, mt_app_compose_from_message, app);
    view_set_previous_callback(mt_view_message_get_view(app->message), mt_app_back_to_messages);
    view_dispatcher_add_view(
        app->view_dispatcher, MtViewIdMessage, mt_view_message_get_view(app->message));

    app->nodes = mt_view_nodes_alloc(app->model);
    mt_view_nodes_set_select_callback(app->nodes, mt_app_open_node, app);
    mt_view_nodes_set_page_callback(app->nodes, mt_app_page_from_nodes, app);
    mt_view_nodes_set_add_callback(app->nodes, mt_app_scan, app);
    view_set_previous_callback(mt_view_nodes_get_view(app->nodes), mt_app_back_to_connect);
    view_dispatcher_add_view(
        app->view_dispatcher, MtViewIdNodes, mt_view_nodes_get_view(app->nodes));

    app->node = mt_view_node_alloc(app->model);
    mt_view_node_set_compose_callback(app->node, mt_app_node_menu, app);
    mt_view_node_set_moved_callback(app->node, mt_app_node_moved, app);
    mt_view_node_set_share_callback(app->node, mt_app_own_menu, app);
    mt_view_node_set_trace_callback(app->node, mt_app_trace, app);
    view_set_previous_callback(mt_view_node_get_view(app->node), mt_app_back_to_nodes);
    view_dispatcher_add_view(app->view_dispatcher, MtViewIdNode, mt_view_node_get_view(app->node));
    mt_mem_mark("home, messages, nodes views");

    app->canned = mt_view_canned_alloc(app->model);
    mt_view_canned_set_send_callback(app->canned, mt_app_send, app);
    mt_view_canned_set_type_callback(app->canned, mt_app_type, app);
    mt_view_canned_set_morse_callback(app->canned, mt_app_morse, app);
    mt_view_canned_set_morse_enabled(app->canned, app->settings.morse_keyer);

    view_set_previous_callback(mt_view_canned_get_view(app->canned), mt_app_back_from_canned);
    view_dispatcher_add_view(
        app->view_dispatcher, MtViewIdCanned, mt_view_canned_get_view(app->canned));
    mt_mem_mark("canned view");

    app->channels_stub = mt_app_stub_alloc(app, mt_app_channels_stub_enter);
    view_set_previous_callback(app->channels_stub, mt_app_back_to_connect);
    view_dispatcher_add_view(app->view_dispatcher, MtViewIdChannels, app->channels_stub);

    app->alarm = mt_view_alarm_alloc(app->model);
    mt_view_alarm_set_ack_callback(app->alarm, mt_app_alarm_ack, app);
    view_dispatcher_add_view(
        app->view_dispatcher, MtViewIdAlarm, mt_view_alarm_get_view(app->alarm));
    mt_mem_mark("channels stub, alarm view");

    app->sensors = mt_view_sensors_alloc();
    mt_view_sensors_set_page_callback(app->sensors, mt_app_page_from_sensors, app);
    mt_view_sensors_set_bridge_callback(app->sensors, mt_app_sensor_bridge, app);
    view_set_previous_callback(mt_view_sensors_get_view(app->sensors), mt_app_back_to_connect);
    view_dispatcher_add_view(
        app->view_dispatcher, MtViewIdSensors, mt_view_sensors_get_view(app->sensors));
    mt_mem_mark("sensors view");
    app->wx = mt_wx_radio_alloc(mt_app_sensor_heard, app);
    mt_mem_mark("433 MHz receiver");

    // What plugins get of the app.
    mt_app_instance = app;
    app->host.model = app->model;
    app->host.logo = mt_icon_logo;
    app->host.chirpy = mt_icon_chirpy;
    app->host.chirpy_parts = mt_icon_chirpy_parts;
    app->host.chirpy_mood = &mt_chirpy_mood;
    app->host.app = app;
    app->host.subghz = mt_app_band_radio;
    app->host.send_text = mt_app_plugin_send;
    app->host.set_position = mt_app_set_place;
    app->host.apply_channels = mt_app_apply_channels;
    app->host.add_contact = mt_app_add_contact;
    app->host.set_morse_wpm = mt_app_morse_speed;
    app->host.close = mt_app_plugin_close;
    app->host.page = mt_app_page_from_channels;
    app->host.compose = mt_app_compose_from_channels;
    app->host.open = mt_app_open_from_channels;
    app->channels_cursor = UINT16_MAX;
    app->host.channels_cursor = &app->channels_cursor;
    app->host.post_text = mt_app_post;
    app->host.collect_contact = mt_app_collect;
    app->host.set_canned = mt_app_set_canned;
    app->host.store_scan = mt_app_store_scan;
    // On USB power already at start: that is not docking (a bench, a cable left in).
    app->docked = furi_hal_power_get_usb_voltage() > 4.0f;

    app->blank = view_alloc();
    view_set_previous_callback(app->blank, mt_app_ignore_back);
    view_dispatcher_add_view(app->view_dispatcher, MtViewIdBlank, app->blank);

    app->trace_stub = mt_app_stub_alloc(app, mt_app_trace_stub_enter);
    view_set_previous_callback(app->trace_stub, mt_app_back_to_node);
    view_dispatcher_add_view(app->view_dispatcher, MtViewIdTrace, app->trace_stub);

    app->node_menu = mt_list_alloc();
    view_set_previous_callback(mt_list_get_view(app->node_menu), mt_app_back_to_node);
    view_dispatcher_add_view(
        app->view_dispatcher, MtViewIdNodeMenu, mt_list_get_view(app->node_menu));
    mt_mem_mark("blank, trace stub, node menu");

    mt_app_apply_clock(app);
    mt_proto_set_speaker(app->proto, app->settings.speaker);
    mt_proto_set_frame_callback(app->proto, mt_app_frame_from_radio, app);
    mt_mem_mark("clock, speaker");
    mt_app_apply_capture(app);
    mt_mem_mark("capture (when on)");
    mt_app_apply_sensors(app);
    mt_mem_mark("433 MHz sensors (when on)");

    // Only now: the worker's first change must find every view there.
    mt_proto_set_changed_callback(app->proto, mt_app_model_changed, app);

    FuriEventLoop* loop = view_dispatcher_get_event_loop(app->view_dispatcher);
    app->defer_timer =
        furi_event_loop_timer_alloc(loop, mt_app_defer_fire, FuriEventLoopTimerTypeOnce, app);
    app->frame_timer =
        furi_event_loop_timer_alloc(loop, mt_app_frame, FuriEventLoopTimerTypePeriodic, app);
    furi_event_loop_timer_start(app->frame_timer, furi_ms_to_ticks(MT_CHIRPY_FRAME_MS));
    mt_mem_mark("timers");
    FURI_LOG_I(TAG, "started: %u bytes of heap free", memmgr_get_free_heap());
    return app;
}

static void mt_app_free(MtApp* app) {
    // (before the view dispatcher, whose event loop they belong to)
    furi_event_loop_timer_free(app->frame_timer);
    furi_event_loop_timer_free(app->defer_timer);
    mt_app_plugin_unload(app);
    mt_proto_free(app->proto); // stops the worker before the views go away
    // What the notification service may still be playing from: let it finish.
    if(app->tune || app->morse) {
        uint32_t until = app->tune_until > app->morse_until ? app->tune_until : app->morse_until;
        uint32_t now = furi_get_tick();
        if(until > now) furi_delay_tick(until - now);
        notification_message_block(app->notifications, &sequence_empty);
    }
    free(app->tune);
    free(app->morse);

    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdConnect);
    mt_view_connect_free(app->connect);
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdMessages);
    mt_view_messages_free(app->messages);
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdMessage);
    mt_view_message_free(app->message);
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdCanned);
    mt_view_canned_free(app->canned);
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdChannels);
    view_free(app->channels_stub);
    mt_wx_radio_free(app->wx);
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdSensors);
    mt_view_sensors_free(app->sensors);
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdAlarm);
    mt_view_alarm_free(app->alarm);
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdTrace);
    view_free(app->trace_stub);
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdBlank);
    view_free(app->blank);
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdNodeMenu);
    mt_list_free(app->node_menu);
    mt_app_settings_free(app);
    if(app->text_input) {
        view_dispatcher_remove_view(app->view_dispatcher, MtViewIdText);
        mt_keyboard_free(app->text_input);
    }
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdNodes);
    mt_view_nodes_free(app->nodes);
    view_dispatcher_remove_view(app->view_dispatcher, MtViewIdNode);
    mt_view_node_free(app->node);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_string_free(app->log_lines);
    mt_emoji_deinit();
    mt_capture_free(app->capture);
    furi_record_close(RECORD_STORAGE);

    mt_model_free(app->model);
    free(app);
}

int32_t meshtastic_app(void* p) {
    UNUSED(p);
    MtApp* app = mt_app_alloc();

    mt_proto_start(app->proto);
    mt_mem_mark("worker thread");
    // The dolphin is fed for what the Flipper really does here (the firmware caps each kind
    // a day): bridging a UART to a radio, NFC, Sub-GHz.
    dolphin_deed(DolphinDeedPluginStart);
    MtCli* cli = mt_cli_alloc(app->model, app->proto);
    mt_mem_mark("cli");
    view_dispatcher_switch_to_view(app->view_dispatcher, MtViewIdConnect);
    view_dispatcher_run(app->view_dispatcher);
    mt_cli_free(cli);
    mt_proto_stop(app->proto);

    mt_app_free(app);
    return 0;
}
