#include "../flipperlog.h"

#include "../config.h"

#define HEADING "\e#"

// * the widget breaks a long line in the middle of a word, so every line here is kept short by hand
static const char* const flipperlog_scene_help_lines[] = {
    HEADING "Wiring",
    "Device TX to pin 14,",
    "or to pin 16 if UART",
    "pins is set to 15, 16.",
    "GND to any GND pin.",
    "A 5 V board needs a",
    "voltage divider on TX.",
    "",
    HEADING "Buttons",
    "Up, Down: scroll",
    "Right: newest line",
    "OK: menu",
    "Back: exit",
    "",
    HEADING "Top row",
    "Baud rate, app name",
    "and the OK button hint.",
    "LIVE: the newest line",
    "is on screen.",
    "+5 below: 5 newer",
    "lines are further down.",
    "",
    HEADING "Side panel",
    "It appears with the",
    "first line received.",
    "Online: lines are",
    "arriving.",
    "Offline: the device",
    "stopped sending.",
    "No UART: the pins are",
    "used by something else.",
    "Counts shows how many",
    "lines of each kind came:",
    "Err error, Wrn warning,",
    "Inf info, Dbg debug.",
    "Device shows instead:",
    "Boot: how many times",
    "the device started.",
    "RAM: free memory the",
    "device last reported.",
    "Up: time since the",
    "device started.",
    "",
    HEADING "Log lines",
    "Each line shows the",
    "time, its type and",
    "the message.",
    "Errors are inverted.",
    "A line the app does",
    "not recognise is shown",
    "as received.",
    "",
    HEADING "Menu",
    "Save log: write the",
    "lines in memory to the",
    "SD card, in apps_data/",
    "flipperlog.",
    "Clear log: empty the",
    "list and the counters.",
    "",
    HEADING "Settings",
    "UART pins: where the",
    "device is wired.",
    "Baud rate: has to match",
    "the device.",
    "Scrollback: how many",
    "lines are kept.",
    "Min level: hides lines",
    "below this level.",
    "Other lines: hides all",
    "but the four levels.",
    "Heartbeat lines: shows",
    "the device heartbeats.",
    "Level label: a word, a",
    "letter or nothing.",
    "Time: Clock is when",
    "the line arrived.",
    "Uptime is the time",
    "since the device",
    "started. Millis is the",
    "same as the number the",
    "device sent.",
    "Side panel: Counts,",
    "Device, or Hide for a",
    "wider log.",
    "Offline after: when a",
    "device with no",
    "heartbeat counts as",
    "offline.",
    "Alert on: which lines",
    "vibrate and blink.",
    "Alert vibration, Alert",
    "LED: switch each off.",
    "",
    HEADING "Line format",
    "INFO 1500 Boot ok",
    "That is the level, the",
    "milliseconds since the",
    "device started, and",
    "the message.",
    "Levels: DEBUG, INFO,",
    "WARN, ERROR. The first",
    "letter alone works too:",
    "I 1500 Boot ok",
    "",
    HEADING "More",
    "github.com/KostaD02/",
    "FlipperLog",
};

void flipperlog_scene_help_on_enter(void* context) {
    FlipperLogApp* app = context;
    FuriString* text = furi_string_alloc();

    for(size_t i = 0; i < COUNT_OF(flipperlog_scene_help_lines); i++) {
        furi_string_cat_str(text, flipperlog_scene_help_lines[i]);
        furi_string_push_back(text, '\n');
    }

    widget_add_text_scroll_element(
        app->widget,
        0,
        0,
        FLIPPERLOG_DISPLAY_WIDTH,
        FLIPPERLOG_DISPLAY_HEIGHT,
        furi_string_get_cstr(text));
    furi_string_free(text);

    view_dispatcher_switch_to_view(app->view_dispatcher, FlipperLogViewIdWidget);
}

bool flipperlog_scene_help_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);

    return false;
}

void flipperlog_scene_help_on_exit(void* context) {
    FlipperLogApp* app = context;

    widget_reset(app->widget);
}
