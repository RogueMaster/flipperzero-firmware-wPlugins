#include "view_log.h"

#include <gui/elements.h>

#include "../config.h"

#define APP_TITLE "FlipperLog"
#define MENU_HINT "Menu"

#define HEADER_BASELINE 7
#define HEADER_HEIGHT   9
#define STATUS_HEIGHT   10
#define ROW_HEIGHT      9
#define ROW_BASELINE    8
#define SCROLLBAR_WIDTH 5
#define WRAP_INDENT     4

#define PANEL_WIDTH   40
#define PANEL_PADDING 3

#define OK_BUTTON_RADIUS 3
#define OK_BUTTON_GAP    2

#define MESSAGE_LINES        3
#define MESSAGE_TITLE_HEIGHT 12
#define MESSAGE_LINE_HEIGHT  10
#define MESSAGE_LENGTH_MAX   32
#define UPTIME_HOURS_SHORT   10
#define ROWS_PER_LINE_MAX    16
#define ROW_LENGTH_MAX       63
#define LABEL_LENGTH_MAX     16
#define PREFIX_LENGTH_MAX    24
#define COUNT_SHORT_MAX      999
#define FREE_RAM_BYTES_MAX   9999
#define SECONDS_PER_MINUTE   60
#define SECONDS_PER_HOUR     3600
#define MILLISECONDS_PER_SEC 1000

typedef enum {
    FlipperLogViewLogDeviceStateNoUart,
    FlipperLogViewLogDeviceStateOnline,
    FlipperLogViewLogDeviceStateOffline,
} FlipperLogViewLogDeviceState;

static const char* const flipperlog_view_log_device_state_labels[] = {
    [FlipperLogViewLogDeviceStateNoUart] = "No UART",
    [FlipperLogViewLogDeviceStateOnline] = "Online",
    [FlipperLogViewLogDeviceStateOffline] = "Offline",
};

struct FlipperLogViewLog {
    View* view;
    FlipperLogViewLogMenuCallback menu_callback;
    void* menu_context;
};

typedef struct {
    FlipperLogStore* store;
    FlipperLogStats* stats;
    FlipperLogViewLogOptions options;
    FlipperLogUartStatus status;
    uint8_t rx_pin;
    uint32_t baud_rate;
    bool follow;
    uint32_t anchor;
    bool top_visible;
    char text[PREFIX_LENGTH_MAX + FLIPPERLOG_LINE_LENGTH_MAX + 1];
} FlipperLogViewLogModel;

static const char* flipperlog_view_log_type_name(FlipperLogRecordType type) {
    switch(type) {
    case FlipperLogRecordTypeDebug:
        return "Debug";
    case FlipperLogRecordTypeInfo:
        return "Info";
    case FlipperLogRecordTypeWarn:
        return "Warn";
    case FlipperLogRecordTypeError:
        return "Error";
    case FlipperLogRecordTypeValue:
        return "Value";
    case FlipperLogRecordTypeBoot:
        return "Boot";
    case FlipperLogRecordTypeHeartbeat:
        return "Heartbeat";
    default:
        return "";
    }
}

static bool flipperlog_view_log_is_visible(const FlipperLogViewLogModel* model, size_t index) {
    const FlipperLogRecordType type = flipperlog_store_get(model->store, index)->type;

    if(flipperlog_record_is_level(type)) {
        return type >= model->options.min_level;
    }

    if(type == FlipperLogRecordTypeHeartbeat) {
        return model->options.show_heartbeat;
    }

    return model->options.show_other;
}

static bool
    flipperlog_view_log_only_heartbeats(const FlipperLogViewLogModel* model, size_t count) {
    for(size_t i = 0; i < count; i++) {
        if(flipperlog_store_get(model->store, i)->type != FlipperLogRecordTypeHeartbeat) {
            return false;
        }
    }

    return true;
}

static bool flipperlog_view_log_older(const FlipperLogViewLogModel* model, size_t* index) {
    for(size_t i = *index; i > 0; i--) {
        if(flipperlog_view_log_is_visible(model, i - 1)) {
            *index = i - 1;
            return true;
        }
    }

    return false;
}

static bool
    flipperlog_view_log_newer(const FlipperLogViewLogModel* model, size_t count, size_t* index) {
    for(size_t i = *index + 1; i < count; i++) {
        if(flipperlog_view_log_is_visible(model, i)) {
            *index = i;
            return true;
        }
    }

    return false;
}

static bool
    flipperlog_view_log_bottom(const FlipperLogViewLogModel* model, size_t count, size_t* bottom) {
    const uint32_t first_sequence = flipperlog_store_first_sequence(model->store);
    size_t index = count - 1;

    if(!model->follow) {
        index = model->anchor < first_sequence ?
                    0 :
                    MIN((size_t)(model->anchor - first_sequence), count - 1);
    }

    if(flipperlog_view_log_is_visible(model, index) || flipperlog_view_log_older(model, &index) ||
       flipperlog_view_log_newer(model, count, &index)) {
        *bottom = index;
        return true;
    }

    return false;
}

static void
    flipperlog_view_log_compose(FlipperLogViewLogModel* model, const FlipperLogLine* line) {
    const FlipperLogViewLogOptions* options = &model->options;
    const size_t size = sizeof(model->text);
    size_t length = 0;
    uint32_t seconds = 0;
    bool has_time = false;

    if(options->time == FlipperLogTimeClock) {
        seconds = line->clock;
        has_time = true;
    } else if(options->time == FlipperLogTimeUptime && line->type != FlipperLogRecordTypeRaw) {
        seconds = line->uptime / MILLISECONDS_PER_SEC;
        has_time = true;
    }

    if(has_time) {
        length += snprintf(
            model->text + length,
            size - length,
            "%02lu:%02lu:%02lu ",
            seconds / SECONDS_PER_HOUR,
            (seconds / SECONDS_PER_MINUTE) % SECONDS_PER_MINUTE,
            seconds % SECONDS_PER_MINUTE);
    } else if(options->time == FlipperLogTimeMillis && line->type != FlipperLogRecordTypeRaw) {
        length += snprintf(model->text + length, size - length, "%lu ", line->uptime);
    }

    if(line->type != FlipperLogRecordTypeRaw) {
        const char* name = flipperlog_view_log_type_name(line->type);

        if(options->level_label == FlipperLogLevelLabelWord) {
            length += snprintf(model->text + length, size - length, "%s ", name);
        } else if(options->level_label == FlipperLogLevelLabelLetter) {
            length += snprintf(model->text + length, size - length, "%c ", name[0]);
        }
    }

    snprintf(model->text + length, size - length, "%s", line->text);
}

// ? bounds[n] is where row n starts and bounds[n + 1] where it ends
static size_t flipperlog_view_log_wrap(
    Canvas* canvas,
    const char* text,
    size_t text_width,
    uint16_t* bounds) {
    size_t available = text_width;
    size_t width = 0;
    size_t rows = 1;
    size_t i = 0;

    bounds[0] = 0;

    for(; text[i] != '\0'; i++) {
        const size_t glyph_width = canvas_glyph_width(canvas, text[i]);

        if(width + glyph_width > available || i - bounds[rows - 1] == ROW_LENGTH_MAX) {
            if(rows == ROWS_PER_LINE_MAX) {
                break;
            }

            bounds[rows++] = i;
            available = text_width - WRAP_INDENT;
            width = 0;
        }

        width += glyph_width;
    }

    bounds[rows] = i;

    return rows;
}

static void flipperlog_view_log_draw_lines(
    Canvas* canvas,
    FlipperLogViewLogModel* model,
    size_t bottom,
    int32_t text_width) {
    const int32_t log_top = HEADER_HEIGHT + STATUS_HEIGHT;
    int32_t row = (canvas_height(canvas) - log_top) / ROW_HEIGHT;
    size_t index = bottom;

    model->top_visible = false;

    while(row > 0) {
        const FlipperLogLine* line = flipperlog_store_get(model->store, index);
        uint16_t bounds[ROWS_PER_LINE_MAX + 1];

        flipperlog_view_log_compose(model, line);
        size_t line_row = flipperlog_view_log_wrap(canvas, model->text, text_width, bounds);

        while(line_row > 0 && row > 0) {
            line_row--;
            row--;

            const int32_t top = log_top + row * ROW_HEIGHT;
            const size_t length = bounds[line_row + 1] - bounds[line_row];
            char text[ROW_LENGTH_MAX + 1];

            memcpy(text, model->text + bounds[line_row], length);
            text[length] = '\0';

            if(line->type == FlipperLogRecordTypeError) {
                canvas_draw_box(canvas, 0, top, text_width, ROW_HEIGHT);
                canvas_set_color(canvas, ColorWhite);
            }

            canvas_draw_str(canvas, line_row == 0 ? 0 : WRAP_INDENT, top + ROW_BASELINE, text);
            canvas_set_color(canvas, ColorBlack);
        }

        if(line_row > 0) {
            return;
        }

        if(!flipperlog_view_log_older(model, &index)) {
            model->top_visible = true;
            return;
        }
    }
}

static void flipperlog_view_log_draw_centered(
    Canvas* canvas,
    int32_t left,
    int32_t right,
    int32_t baseline,
    const char* text) {
    const int32_t text_width = canvas_string_width(canvas, text);

    canvas_draw_str(canvas, left + (right - left - text_width) / 2, baseline, text);
}

static void flipperlog_view_log_draw_message(
    Canvas* canvas,
    int32_t width,
    int32_t top,
    const char* title,
    const char* const lines[MESSAGE_LINES]) {
    const int32_t block_height = MESSAGE_TITLE_HEIGHT + MESSAGE_LINES * MESSAGE_LINE_HEIGHT;
    const int32_t title_bottom =
        top + (canvas_height(canvas) - top - block_height) / 2 + MESSAGE_TITLE_HEIGHT;

    canvas_set_font(canvas, FontPrimary);
    flipperlog_view_log_draw_centered(canvas, 0, width, title_bottom - 2, title);
    canvas_set_font(canvas, FontSecondary);

    for(int32_t i = 0; i < MESSAGE_LINES; i++) {
        flipperlog_view_log_draw_centered(
            canvas, 0, width, title_bottom + (i + 1) * MESSAGE_LINE_HEIGHT - 2, lines[i]);
    }
}

static void flipperlog_view_log_draw_waiting(Canvas* canvas, const FlipperLogViewLogModel* model) {
    const int32_t width = canvas_width(canvas);
    char wiring[MESSAGE_LENGTH_MAX];
    char baud_rate[MESSAGE_LENGTH_MAX];

    snprintf(wiring, sizeof(wiring), "TX to pin %u, GND to GND", model->rx_pin);
    snprintf(baud_rate, sizeof(baud_rate), "Listening at %lu baud", model->baud_rate);

    if(model->status == FlipperLogUartStatusBusy) {
        flipperlog_view_log_draw_message(
            canvas,
            width,
            HEADER_HEIGHT,
            "Pins are in use",
            (const char* const[]){
                "Another app uses the UART", "Pick other UART pins", "in Menu > Settings"});
    } else if(model->status == FlipperLogUartStatusBaudRateUnsupported) {
        flipperlog_view_log_draw_message(
            canvas,
            width,
            HEADER_HEIGHT,
            "Baud not supported",
            (const char* const[]){"Pick another baud rate", "in Menu > Settings", ""});
    } else {
        flipperlog_view_log_draw_message(
            canvas,
            width,
            HEADER_HEIGHT,
            "Waiting for data",
            (const char* const[]){wiring, baud_rate, "Set it in Menu > Settings"});
    }
}

// ? the firmware's own OK button icon is not exported to apps on the official firmware
static void flipperlog_view_log_draw_ok_button(Canvas* canvas, int32_t center_x) {
    canvas_draw_disc(canvas, center_x, OK_BUTTON_RADIUS, OK_BUTTON_RADIUS);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_disc(canvas, center_x, OK_BUTTON_RADIUS, 1);
    canvas_set_color(canvas, ColorBlack);
}

static void flipperlog_view_log_draw_header(Canvas* canvas, const FlipperLogViewLogModel* model) {
    const int32_t width = canvas_width(canvas);
    const int32_t menu_x = width - canvas_string_width(canvas, MENU_HINT);
    char baud_rate[LABEL_LENGTH_MAX];

    snprintf(baud_rate, sizeof(baud_rate), "%lu", model->baud_rate);
    canvas_draw_str(canvas, 0, HEADER_BASELINE, baud_rate);

    flipperlog_view_log_draw_centered(canvas, 0, width, HEADER_BASELINE, APP_TITLE);

    canvas_draw_str(canvas, menu_x, HEADER_BASELINE, MENU_HINT);
    flipperlog_view_log_draw_ok_button(canvas, menu_x - OK_BUTTON_GAP - OK_BUTTON_RADIUS - 1);

    canvas_draw_line(canvas, 0, HEADER_HEIGHT - 1, width - 1, HEADER_HEIGHT - 1);
}

static void flipperlog_view_log_draw_status(
    Canvas* canvas,
    const FlipperLogViewLogModel* model,
    int32_t log_width,
    size_t newer_lines) {
    const int32_t bottom = HEADER_HEIGHT + STATUS_HEIGHT - 1;
    char text[LABEL_LENGTH_MAX];

    if(model->follow) {
        snprintf(text, sizeof(text), "LIVE");
    } else {
        snprintf(text, sizeof(text), "+%u below", (unsigned int)newer_lines);
    }

    flipperlog_view_log_draw_centered(canvas, 0, log_width, bottom - 1, text);

    canvas_draw_line(canvas, 0, bottom, log_width - 1, bottom);
}

static FlipperLogViewLogDeviceState flipperlog_view_log_device_state(
    const FlipperLogViewLogModel* model,
    const FlipperLogStatsSnapshot* stats) {
    // ? a device that sends heartbeats says how often, any other one goes by the Offline after setting
    const uint32_t timeout_ms = stats->heartbeat_interval > 0 ? stats->heartbeat_interval * 2 :
                                                                model->options.offline_after_ms;

    if(model->status != FlipperLogUartStatusOpen) {
        return FlipperLogViewLogDeviceStateNoUart;
    }

    if(timeout_ms > 0 && furi_get_tick() - stats->last_line_tick > furi_ms_to_ticks(timeout_ms)) {
        return FlipperLogViewLogDeviceStateOffline;
    }

    return FlipperLogViewLogDeviceStateOnline;
}

static void flipperlog_view_log_draw_panel_row(
    Canvas* canvas,
    int32_t left,
    int32_t row,
    const char* label,
    const char* value) {
    const int32_t baseline = HEADER_HEIGHT + row * ROW_HEIGHT + ROW_BASELINE;

    canvas_draw_str(canvas, left + PANEL_PADDING, baseline, label);
    canvas_draw_str(
        canvas, canvas_width(canvas) - canvas_string_width(canvas, value), baseline, value);
}

static void flipperlog_view_log_format_count(char* text, size_t size, uint32_t count) {
    if(count <= COUNT_SHORT_MAX) {
        snprintf(text, size, "%lu", count);
    } else {
        snprintf(text, size, "%luk", count / 1000);
    }
}

static void flipperlog_view_log_draw_counters(
    Canvas* canvas,
    int32_t left,
    const FlipperLogStatsSnapshot* stats) {
    static const struct {
        const char* label;
        FlipperLogRecordType type;
    } rows[] = {
        {"Err", FlipperLogRecordTypeError},
        {"Wrn", FlipperLogRecordTypeWarn},
        {"Inf", FlipperLogRecordTypeInfo},
        {"Dbg", FlipperLogRecordTypeDebug},
    };
    char value[LABEL_LENGTH_MAX];

    for(size_t i = 0; i < COUNT_OF(rows); i++) {
        flipperlog_view_log_format_count(value, sizeof(value), stats->counts[rows[i].type]);
        flipperlog_view_log_draw_panel_row(canvas, left, i + 1, rows[i].label, value);
    }
}

static void flipperlog_view_log_draw_device(
    Canvas* canvas,
    int32_t left,
    const FlipperLogStatsSnapshot* stats) {
    const uint32_t seconds = stats->last_uptime / MILLISECONDS_PER_SEC;
    const uint32_t hours = seconds / SECONDS_PER_HOUR;
    const uint32_t minutes = (seconds / SECONDS_PER_MINUTE) % SECONDS_PER_MINUTE;
    char value[LABEL_LENGTH_MAX];

    flipperlog_view_log_format_count(value, sizeof(value), stats->boots);
    flipperlog_view_log_draw_panel_row(canvas, left, 1, "Boot", value);

    if(!stats->has_free_ram) {
        snprintf(value, sizeof(value), "-");
    } else if(stats->free_ram <= FREE_RAM_BYTES_MAX) {
        snprintf(value, sizeof(value), "%lu B", stats->free_ram);
    } else {
        snprintf(value, sizeof(value), "%lu kB", stats->free_ram / 1024);
    }
    flipperlog_view_log_draw_panel_row(canvas, left, 2, "RAM", "");
    flipperlog_view_log_draw_panel_row(canvas, left, 3, "", value);

    if(!stats->has_uptime) {
        snprintf(value, sizeof(value), "-");
    } else if(hours < UPTIME_HOURS_SHORT) {
        snprintf(
            value, sizeof(value), "%lu:%02lu:%02lu", hours, minutes, seconds % SECONDS_PER_MINUTE);
    } else {
        snprintf(value, sizeof(value), "%luh %02lum", hours, minutes);
    }
    flipperlog_view_log_draw_panel_row(canvas, left, 4, "Up", "");
    flipperlog_view_log_draw_panel_row(canvas, left, 5, "", value);
}

static void flipperlog_view_log_draw_panel(
    Canvas* canvas,
    const FlipperLogViewLogModel* model,
    int32_t left) {
    const int32_t width = canvas_width(canvas);
    FlipperLogStatsSnapshot stats;

    flipperlog_stats_get(model->stats, &stats);

    const FlipperLogViewLogDeviceState state = flipperlog_view_log_device_state(model, &stats);

    canvas_draw_line(canvas, left, HEADER_HEIGHT, left, canvas_height(canvas) - 1);

    if(state != FlipperLogViewLogDeviceStateOnline) {
        canvas_draw_box(canvas, left + 1, HEADER_HEIGHT, width - left - 1, ROW_HEIGHT);
        canvas_set_color(canvas, ColorWhite);
    }
    flipperlog_view_log_draw_centered(
        canvas,
        left + 1,
        width,
        HEADER_HEIGHT + ROW_BASELINE,
        flipperlog_view_log_device_state_labels[state]);
    canvas_set_color(canvas, ColorBlack);

    if(model->options.panel == FlipperLogSidePanelDevice) {
        flipperlog_view_log_draw_device(canvas, left, &stats);
    } else {
        flipperlog_view_log_draw_counters(canvas, left, &stats);
    }
}

static void flipperlog_view_log_draw(Canvas* canvas, void* context) {
    FlipperLogViewLogModel* model = context;
    const int32_t width = canvas_width(canvas);
    size_t newer_lines = 0;
    size_t bottom = 0;

    canvas_set_font(canvas, FontSecondary);
    model->top_visible = true;

    flipperlog_store_lock(model->store);

    // ? until the first line arrives the whole screen is used to say how to get one
    const size_t count = flipperlog_store_count(model->store);
    const bool waiting = count == 0;
    const bool show_panel = !waiting && model->options.panel != FlipperLogSidePanelHidden;
    const int32_t log_width = show_panel ? width - PANEL_WIDTH : width;

    if(waiting) {
        flipperlog_view_log_draw_waiting(canvas, model);
    } else if(!flipperlog_view_log_bottom(model, count, &bottom)) {
        // ? a device that only sent heartbeats is fine, it has just not logged anything yet
        const bool idle = flipperlog_view_log_only_heartbeats(model, count);

        flipperlog_view_log_draw_message(
            canvas,
            log_width,
            HEADER_HEIGHT + STATUS_HEIGHT,
            idle ? "No logs yet" : "Nothing to show",
            idle ? (const char* const[]){"Only heartbeats", "so far", ""} :
                   (const char* const[]){"Check the filters", "in Settings", ""});
    } else {
        size_t index = bottom;
        while(flipperlog_view_log_newer(model, count, &index)) {
            newer_lines++;
        }

        flipperlog_view_log_draw_lines(canvas, model, bottom, log_width - SCROLLBAR_WIDTH);
        elements_scrollbar_pos(
            canvas,
            log_width,
            HEADER_HEIGHT + STATUS_HEIGHT,
            canvas_height(canvas) - HEADER_HEIGHT - STATUS_HEIGHT,
            bottom,
            count);
    }

    flipperlog_store_unlock(model->store);

    flipperlog_view_log_draw_header(canvas, model);

    if(!waiting) {
        flipperlog_view_log_draw_status(canvas, model, log_width, newer_lines);
    }

    if(show_panel) {
        flipperlog_view_log_draw_panel(canvas, model, log_width);
    }
}

static void flipperlog_view_log_scroll(FlipperLogViewLogModel* model, bool older) {
    size_t bottom = 0;

    flipperlog_store_lock(model->store);

    const size_t count = flipperlog_store_count(model->store);
    if(count == 0 || !flipperlog_view_log_bottom(model, count, &bottom)) {
        model->follow = true;
    } else {
        if(!older) {
            flipperlog_view_log_newer(model, count, &bottom);
        } else if(!model->top_visible) {
            flipperlog_view_log_older(model, &bottom);
        }

        size_t newer = bottom;
        model->follow = !flipperlog_view_log_newer(model, count, &newer);
        model->anchor = flipperlog_store_first_sequence(model->store) + bottom;
    }

    flipperlog_store_unlock(model->store);
}

static bool flipperlog_view_log_input(InputEvent* event, void* context) {
    FlipperLogViewLog* instance = context;

    if(event->type != InputTypeShort && event->type != InputTypeRepeat) {
        return false;
    }

    if(event->key == InputKeyOk) {
        // ? a held OK repeats, and every repeat would open the menu again
        if(event->type == InputTypeShort && instance->menu_callback) {
            instance->menu_callback(instance->menu_context);
        }
        return true;
    }

    if(event->key != InputKeyUp && event->key != InputKeyDown && event->key != InputKeyRight) {
        return false;
    }

    with_view_model(
        instance->view,
        FlipperLogViewLogModel * model,
        {
            if(event->key == InputKeyRight) {
                model->follow = true;
            } else {
                flipperlog_view_log_scroll(model, event->key == InputKeyUp);
            }
        },
        true);

    return true;
}

FlipperLogViewLog* flipperlog_view_log_alloc(FlipperLogStore* store, FlipperLogStats* stats) {
    furi_assert(store);
    furi_assert(stats);

    FlipperLogViewLog* instance = malloc(sizeof(FlipperLogViewLog));
    instance->view = view_alloc();

    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(FlipperLogViewLogModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, flipperlog_view_log_draw);
    view_set_input_callback(instance->view, flipperlog_view_log_input);

    with_view_model(
        instance->view,
        FlipperLogViewLogModel * model,
        {
            model->store = store;
            model->stats = stats;
            model->status = FlipperLogUartStatusClosed;
            model->follow = true;
            model->top_visible = true;
        },
        false);

    return instance;
}

void flipperlog_view_log_free(FlipperLogViewLog* instance) {
    furi_assert(instance);

    view_free(instance->view);
    free(instance);
}

View* flipperlog_view_log_get_view(FlipperLogViewLog* instance) {
    furi_assert(instance);

    return instance->view;
}

void flipperlog_view_log_set_menu_callback(
    FlipperLogViewLog* instance,
    FlipperLogViewLogMenuCallback callback,
    void* context) {
    furi_assert(instance);

    instance->menu_callback = callback;
    instance->menu_context = context;
}

void flipperlog_view_log_set_connection(
    FlipperLogViewLog* instance,
    FlipperLogUartStatus status,
    uint8_t rx_pin,
    uint32_t baud_rate) {
    furi_assert(instance);

    with_view_model(
        instance->view,
        FlipperLogViewLogModel * model,
        {
            model->status = status;
            model->rx_pin = rx_pin;
            model->baud_rate = baud_rate;
        },
        true);
}

void flipperlog_view_log_set_options(
    FlipperLogViewLog* instance,
    const FlipperLogViewLogOptions* options) {
    furi_assert(instance);
    furi_assert(options);

    with_view_model(
        instance->view, FlipperLogViewLogModel * model, { model->options = *options; }, true);
}

void flipperlog_view_log_refresh(FlipperLogViewLog* instance) {
    furi_assert(instance);

    with_view_model(instance->view, FlipperLogViewLogModel * model, { UNUSED(model); }, true);
}

void flipperlog_view_log_follow(FlipperLogViewLog* instance) {
    furi_assert(instance);

    with_view_model(
        instance->view, FlipperLogViewLogModel * model, { model->follow = true; }, true);
}
