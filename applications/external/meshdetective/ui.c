#include "ui.h"
#include "radio.h"
#include "splash.h"

#include <gui/elements.h>

#define ROW_Y(i) (20 + 10 * (i))

/* ---- drawing ---- */

static void draw_text_row(Canvas* canvas, int row, const char* left, const char* right) {
    FuriString* s = furi_string_alloc_set_str(left);
    size_t used = right ? canvas_string_width(canvas, right) + 4 : 0;
    elements_string_fit_width(canvas, s, 122 - used);
    canvas_draw_str(canvas, 1, ROW_Y(row), furi_string_get_cstr(s));
    if(right) canvas_draw_str_aligned(canvas, 123, ROW_Y(row), AlignRight, AlignBottom, right);
    furi_string_free(s);
}

/* Signal, with the hop count in front unless it came straight from the sender. */
static void format_signal(char* out, size_t size, uint8_t hops, int8_t rssi) {
    if(hops) {
        snprintf(out, size, "%uh %d", hops, rssi);
    } else {
        snprintf(out, size, "%d", rssi);
    }
}

static void draw_scrollbar(Canvas* canvas, size_t first, size_t count) {
    if(count > UI_ROWS) elements_scrollbar_pos(canvas, 128, 12, 52, first, count - UI_ROWS + 1);
}

static void draw_packets(Canvas* canvas, App* app) {
    char left[40], right[16];
    if(!app->packet_count) draw_text_row(canvas, 2, "Listening for packets...", NULL);
    for(size_t i = 0; i < UI_ROWS && app->scroll[PagePackets] + i < app->packet_count; i++) {
        const PacketRow* p = &app->packets[app->scroll[PagePackets] + i];
        snprintf(left, sizeof(left), "%02u:%02u %s", p->hour, p->minute, p->label);
        format_signal(right, sizeof(right), p->hops, p->rssi);
        draw_text_row(canvas, i, left, right);
    }
    draw_scrollbar(canvas, app->scroll[PagePackets], app->packet_count);
}

static void draw_nodes(Canvas* canvas, App* app) {
    static const char kinds[] = "?CRSs"; /* companion, repeater, room server, sensor */
    char left[80], right[32], signal[16];
    if(!app->node_count) draw_text_row(canvas, 2, "No adverts heard yet", NULL);
    for(size_t i = 0; i < UI_ROWS && app->scroll[PageNodes] + i < app->node_count; i++) {
        const Node* n = &app->nodes[app->scroll[PageNodes] + i];
        uint32_t age = (furi_get_tick() - n->tick) / furi_kernel_get_tick_frequency();
        snprintf(left, sizeof(left), "%c %s", n->type < 5 ? kinds[n->type] : '?', n->name);
        format_signal(signal, sizeof(signal), n->hops, n->rssi);
        const char* unit = "s";
        if(age >= 60) {
            age /= 60;
            unit = "m";
        }
        snprintf(right, sizeof(right), "%s %lu%s", signal, age, unit);
        draw_text_row(canvas, i, left, right);
    }
    draw_scrollbar(canvas, app->scroll[PageNodes], app->node_count);
}

/* Length of the next line of text that fits the screen, breaking at spaces if possible. */
static size_t line_length(Canvas* canvas, const char* text) {
    char buf[48];
    size_t n = 0, space = 0;
    while(text[n] && n + 1 < sizeof(buf)) {
        buf[n] = text[n];
        buf[n + 1] = 0;
        if(canvas_string_width(canvas, buf) > 121) break;
        if(text[n] == ' ') space = n + 1;
        n++;
    }
    if(!text[n]) return n;
    return space ? space : (n ? n : 1);
}

static void draw_chat(Canvas* canvas, App* app) {
    Chat* chat = &app->chat;
    const Message* m = chat_shown(chat);
    if(!m) {
        draw_text_row(canvas, 2, "No messages yet", NULL);
        draw_text_row(canvas, 4, "OK: next channel", NULL);
        return;
    }
    char line[48], right[32], signal[16];
    snprintf(
        line,
        sizeof(line),
        "%u/%u  %02u:%02u",
        (unsigned)chat->shown + 1,
        (unsigned)chat_count(chat, chat->view),
        m->hour,
        m->minute);
    format_signal(signal, sizeof(signal), m->hops, m->rssi);
    snprintf(right, sizeof(right), "x%u %s", m->heard, signal);
    draw_text_row(canvas, 0, line, right);

    size_t lines = 0;
    for(const char* t = m->text; *t;) {
        size_t n = line_length(canvas, t);
        if(lines >= chat->line && lines - chat->line < UI_ROWS - 1) {
            memcpy(line, t, n);
            line[n] = 0;
            canvas_draw_str(canvas, 1, ROW_Y(1 + lines - chat->line), line);
        }
        t += n;
        lines++;
    }
    chat->lines = lines;
    if(lines > UI_ROWS - 1) {
        elements_scrollbar_pos(canvas, 128, 22, 42, chat->line, lines - (UI_ROWS - 1) + 1);
    }
}

static void draw_channels(Canvas* canvas, App* app) {
    size_t rows = app->channel_count + 1; /* "add" comes first */
    size_t selected = app->channel_row;
    size_t first = selected < UI_ROWS ? 0 : selected - UI_ROWS + 1;
    for(size_t i = first; i < rows && i < first + UI_ROWS; i++) {
        char name[MESH_CHANNEL_MAX + 8];
        char count[24];
        const char* hint = NULL;
        if(i == 0) {
            snprintf(name, sizeof(name), "+ Add # channel");
            if(!app->channels_ok) {
                hint = "not saved!";
            } else if(app->channel_count >= CHANNELS_MAX) {
                hint = "list full";
            } else if(selected == 0) {
                hint = "OK";
            }
        } else {
            mesh_ascii(app->channels[i - 1].name, name, sizeof(name));
            snprintf(
                count,
                sizeof(count),
                "%s%u",
                i > 1 && i == selected ? "hold: del  " : "",
                (unsigned)chat_count(&app->chat, app->channels[i - 1].name));
            hint = count;
        }
        if(i == selected) {
            canvas_draw_box(canvas, 0, ROW_Y(i - first) - 8, 125, 10);
            canvas_set_color(canvas, ColorWhite);
        }
        draw_text_row(canvas, i - first, name, hint);
        canvas_set_color(canvas, ColorBlack);
    }
    draw_scrollbar(canvas, first, rows);
}

static void draw_radio(Canvas* canvas, App* app) {
    char s[56];
    draw_text_row(canvas, 0, "869.618 MHz SF8 BW62.5", NULL);
    snprintf(
        s,
        sizeof(s),
        "ok %lu  bad %lu  undecoded %lu",
        app->total_ok,
        app->total_bad,
        app->total_none);
    draw_text_row(canvas, 1, s, NULL);
    snprintf(s, sizeof(s), "Preambles SF8 %lu  SF7 %lu", app->sf8, app->sf7);
    draw_text_row(canvas, 2, s, NULL);
    snprintf(s, sizeof(s), "Now %d dBm  lost %lu", (int)app->rssi, app->overruns);
    draw_text_row(canvas, 3, s, NULL);
    if(app->log_ok) {
        snprintf(s, sizeof(s), "OK: save raw %s (%lu)", app->save_raw ? "ON" : "off", app->saved);
    } else {
        snprintf(s, sizeof(s), "SD card write failed");
    }
    draw_text_row(canvas, 4, s, NULL);
}

static void draw_splash(Canvas* canvas, const App* app) {
    uint32_t ms = (furi_get_tick() - app->splash_start) * 1000 / furi_kernel_get_tick_frequency();
    uint8_t* picture = malloc(SPLASH_BYTES); /* too big for the GUI thread's stack */
    splash_render(picture, ms);
    canvas_draw_xbm(canvas, 0, 0, SPLASH_WIDTH, SPLASH_HEIGHT, picture);
    free(picture);
}

void ui_draw(Canvas* canvas, void* context) {
    static const char* const titles[] = {"Packets", "Nodes", "Chat", "Channels", "Radio"};
    App* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);
    if(app->splash) {
        draw_splash(canvas, app);
        furi_mutex_release(app->mutex);
        return;
    }
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_box(canvas, 0, 0, 128, 10);
    canvas_set_color(canvas, ColorWhite);
    FuriString* title = furi_string_alloc_set_str(titles[app->page]);
    if(app->page == PageChat) { /* the channel, or "All:" and the channel of this message */
        const Message* m = chat_shown(&app->chat);
        char name[MESH_CHANNEL_MAX + 8] = "channels";
        if(app->chat.view[0]) {
            mesh_ascii(app->chat.view, name, sizeof(name));
        } else if(m) {
            mesh_ascii(m->channel, name, sizeof(name));
        }
        furi_string_printf(title, "%s%s", app->chat.view[0] ? "" : m ? "All: " : "All ", name);
    }
    elements_string_fit_width(canvas, title, 68);
    furi_string_replace_at(title, 0, 0, "< ");
    furi_string_cat_str(title, " >");
    canvas_draw_str(canvas, 2, 8, furi_string_get_cstr(title));
    furi_string_free(title);
    char right[16];
    snprintf(right, sizeof(right), "%d dBm", (int)app->rssi);
    canvas_draw_str_aligned(
        canvas, 126, 8, AlignRight, AlignBottom, app->receiving ? "receiving" : right);
    canvas_set_color(canvas, ColorBlack);
    if(app->page == PagePackets) draw_packets(canvas, app);
    if(app->page == PageNodes) draw_nodes(canvas, app);
    if(app->page == PageChat) draw_chat(canvas, app);
    if(app->page == PageChannels) draw_channels(canvas, app);
    if(app->page == PageRadio) draw_radio(canvas, app);
    furi_mutex_release(app->mutex);
}

/* ---- keys ---- */

static void scroll_list(size_t* first, size_t count, bool down) {
    size_t last = count > UI_ROWS ? count - UI_ROWS : 0;
    if(down && *first < last) (*first)++;
    if(!down && *first) (*first)--;
}

/* All channels, then each one in the order of the Channels page, then all again. */
static void next_chat(App* app) {
    size_t next = 0;
    if(app->chat.view[0]) {
        while(next < app->channel_count && strcmp(app->channels[next].name, app->chat.view))
            next++;
        next++;
    }
    chat_open(&app->chat, next < app->channel_count ? app->channels[next].name : "");
}

UiAction ui_handle_key(App* app, InputKey key, bool held) {
    if(held) { /* holding OK removes a # channel; Public stays */
        bool removable = app->page == PageChannels && app->channel_row > 1;
        return key == InputKeyOk && removable ? UiRemoveChannel : UiNone;
    }
    if(key == InputKeyRight) app->page = (app->page + 1) % PageCount;
    if(key == InputKeyLeft) app->page = (app->page + PageCount - 1) % PageCount;
    if(key == InputKeyUp || key == InputKeyDown) {
        bool down = key == InputKeyDown;
        if(app->page == PagePackets)
            scroll_list(&app->scroll[PagePackets], app->packet_count, down);
        if(app->page == PageNodes) scroll_list(&app->scroll[PageNodes], app->node_count, down);
        if(app->page == PageChat) chat_scroll(&app->chat, down, UI_ROWS - 1);
        if(app->page == PageChannels) {
            if(down && app->channel_row < app->channel_count) app->channel_row++;
            if(!down && app->channel_row) app->channel_row--;
        }
    }
    if(key == InputKeyOk && app->page == PageRadio) app->save_raw = !app->save_raw;
    if(key == InputKeyOk && app->page == PageChat) next_chat(app);
    if(key == InputKeyOk && app->page == PageChannels) {
        if(app->channel_row) {
            chat_open(&app->chat, app->channels[app->channel_row - 1].name);
            app->page = PageChat;
        } else if(app->channel_count < CHANNELS_MAX) {
            return UiAddChannel;
        }
    }
    return UiNone;
}
