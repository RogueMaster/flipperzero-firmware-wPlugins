/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "sniff_ui.h"
#include "sniff_names.h"
#include "sniff_ring.h"
#include "nfc_sniff_icons.h"
#include <furi.h>
#include <gui/elements.h>
#include <gui/gui.h>
#include <gui/modules/text_input.h>
#include <gui/modules/widget.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>

/* Keep it small so the capture ring can be larger. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

typedef enum {
    SniffSceneStart,
    SniffSceneProtocol, /* the main menu opens this and the next two, in this order */
    SniffSceneSaved,
    SniffSceneAbout,
    SniffSceneCapture,
    SniffSceneCount
} SniffScene;
typedef enum {
    SniffViewMenu,
    SniffViewCapture,
    SniffViewAbout,
    SniffViewName
} SniffViewId;

typedef struct {
    SniffState state;
    uint8_t ring_kib; /* best ring found, 0 if none */
    char title[24];
    char note[32];
    char summary[SNIFF_SUMMARY_BYTES];
    const SniffLog* log; /* trace on show, NULL if none */
    uint16_t at; /* selected message */
    const char (*files)[SNIFF_NAME_BYTES]; /* saved traces, NULL after a capture */
    uint16_t file_count;
    uint16_t file; /* selected one */
    uint16_t row; /* first visible line of that message */
} SniffModel;

typedef struct {
    bool protocol; /* which of the two menus */
    uint8_t at;
    uint8_t ring_kib;
} SniffMenuModel;

struct SniffUi {
    const SniffUiActions* actions;
    void* context;
    Gui* gui;
    ViewDispatcher* views;
    SceneManager* scenes;
    View* menu; /* shared by both menu scenes */
    View* capture;
    Widget* about;
    TextInput* input; /* only while the user types a name */
    ValidatorIsFile* validator;
    char name[23]; /* 22 letters, like the NFC app: they fit in the list */
    SniffProtocol protocol; /* chosen last */
    bool low_memory;
};

#define SNIFF_LIST_ROWS 4U
#define SNIFF_HEX_ROWS  4U
#define SNIFF_HEX_BYTES 8U

static size_t sniff_message_rows(size_t size) {
    return (size + SNIFF_HEX_BYTES - 1U) / SNIFF_HEX_BYTES + 1U; /* the time first */
}

/* Saved traces, or the messages of one. Draws from the originals: a stock submenu
 * would copy every title. */
static void sniff_draw_list(Canvas* canvas, const SniffModel* model) {
    const bool files = model->state == SniffFiles;
    const size_t count = files ? model->file_count : model->log->count;
    const size_t at = files ? model->file : model->at;
    if(!count) canvas_draw_str(canvas, 5, 12, "No saved traces");
    size_t top = at ? at - 1U : 0;
    if(top + SNIFF_LIST_ROWS > count) top = count > SNIFF_LIST_ROWS ? count - SNIFF_LIST_ROWS : 0;
    for(size_t i = top; i < count && i < top + SNIFF_LIST_ROWS; i++) {
        const int32_t y = (i - top) * 16U;
        canvas_set_color(canvas, ColorBlack);
        if(i == at) {
            elements_slightly_rounded_box(canvas, 0, y + 1, 123, 14);
            canvas_set_color(canvas, ColorWhite);
        }
        if(files) {
            canvas_draw_str(canvas, 5, y + 12, model->files[i]);
            continue;
        }
        SniffLogView f;
        char title[SNIFF_TITLE_BYTES];
        if(!sniff_log_get(model->log, i, &f)) break;
        sniff_log_title(model->log, i, &f, title);
        canvas_draw_str(
            canvas,
            5,
            y + 12,
            f.direction == 'R' ? "R" :
            f.direction == 'C' ? "T" :
                                 "!");
        canvas_draw_str(canvas, 18, y + 12, title);
    }
    if(count) elements_scrollbar(canvas, at, count);
}

static void sniff_draw_message(Canvas* canvas, const SniffModel* model) {
    SniffLogView f, before;
    char text[32];
    if(!sniff_log_get(model->log, model->at, &f)) return;
    sniff_log_title(model->log, model->at, &f, text);
    canvas_draw_str_aligned(
        canvas,
        127,
        9,
        AlignRight,
        AlignBottom,
        f.direction == 'R' ? "Reader" :
        f.direction == 'C' ? "Tag" :
                             "");
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 0, 9, text);

    const size_t rows = sniff_message_rows(f.size);
    for(size_t line = 0; line < SNIFF_HEX_ROWS && model->row + line < rows; line++) {
        const size_t row = model->row + line;
        const int32_t y = 20 + line * 10;
        if(!row) {
            /* 2 MHz samples: 2000000 is 15625 * 128. A 64-bit division costs 700 bytes. */
            const uint32_t part = f.start >> 7;
            const uint32_t us = ((part % 15625U) << 7 | ((uint32_t)f.start & 127U)) / 2U;
            int n = snprintf(
                text, sizeof(text), "%lu.%06lu s", (unsigned long)part / 15625U, (unsigned long)us);
            /* Time since the message before it ended */
            if(model->at && sniff_log_get(model->log, model->at - 1U, &before) &&
               f.start >= before.end)
                snprintf(
                    text + n,
                    sizeof(text) - n,
                    "  +%lu us",
                    (unsigned long)((f.start - before.end) / 2U));
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 0, y, text);
            continue;
        }
        canvas_set_font(canvas, FontKeyboard);
        for(size_t i = (row - 1U) * SNIFF_HEX_BYTES, x = 0; i < f.size && x < 128U;
            i++, x += 16U) {
            snprintf(text, sizeof(text), "%02X", f.data[i]);
            canvas_draw_str(canvas, x, y, text);
            /* Underlined: this byte arrived with a wrong parity bit */
            if(f.parity_bad && f.parity_bad[i / 8U] & (1U << (i % 8U)))
                canvas_draw_line(canvas, x, y + 1, x + 10, y + 1);
        }
    }
    if(rows > SNIFF_HEX_ROWS)
        elements_scrollbar_pos(canvas, 128, 11, 41, model->row, rows - SNIFF_HEX_ROWS + 1U);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_box(canvas, 0, 53, 128, 11);
    canvas_set_color(canvas, ColorWhite);
    const SniffIntegrity check = f.bcc != SniffIntegrityNA ? f.bcc : f.crc;
    const bool readable = check != SniffIntegrityNA &&
                          !sniff_log_login_step(model->log, model->at, &f);
    if(readable)
        snprintf(
            text,
            sizeof(text),
            "%s %s",
            f.bcc != SniffIntegrityNA ? "BCC" : "CRC",
            check == SniffIntegrityMatch ? "OK" : "wrong");
    else /* the bit count matters only when it is not whole bytes */
        snprintf(text, sizeof(text), f.bits % 8U ? "No CRC, %u bits" : "No CRC", f.bits);
    canvas_draw_str(canvas, 2, 62, text);
    snprintf(text, sizeof(text), "%u/%u", model->at + 1U, model->log->count);
    canvas_draw_str_aligned(canvas, 121, 62, AlignRight, AlignBottom, text);
    /* Left and Right turn to another message: a filled triangle on each side. */
    const int32_t left = 121 - canvas_string_width(canvas, text) - 5;
    for(int32_t i = 0; i < 3; i++) {
        canvas_draw_line(canvas, left + i, 58 - i, left + i, 58 + i);
        canvas_draw_line(canvas, 125 - i, 58 - i, 125 - i, 58 + i);
    }
}

static void sniff_draw_capture(Canvas* canvas, void* model_ptr) {
    const SniffModel* model = model_ptr;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontSecondary);
    switch(model->state) {
    case SniffLowMemory: {
        char text[32];
        snprintf(
            text,
            sizeof(text),
            "Buffer %u KB, need %u KB",
            model->ring_kib,
            SNIFF_LIVE_RING_MIN / 1024U);
        canvas_draw_str(canvas, 0, 10, "Low memory");
        canvas_draw_str(
            canvas, 0, 22, model->ring_kib == SNIFF_UI_NO_DECODER ? "Decoder not loaded" : text);
        canvas_draw_str(canvas, 0, 36, "Restart the Flipper, then");
        canvas_draw_str(canvas, 0, 46, "open this app first.");
        canvas_draw_str(canvas, 0, 64, "Back:exit");
        break;
    }
    case SniffBusy:
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, "Please wait");
        break;
    case SniffRecording:
        /* A still picture: nothing may redraw while a capture owns the SPI bus. */
        canvas_draw_icon(canvas, 0, 3, &I_RFIDDolphinReceive_97x61);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 64, 44, "Press OK");
        canvas_draw_str(canvas, 70, 56, "to stop");
        break;
    case SniffSaved:
        canvas_draw_icon(canvas, 36, 5, &I_DolphinSaved_92x58);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 5, 15, "Saved!");
        break;
    case SniffDone:
        elements_multiline_text_aligned(canvas, 0, 11, AlignLeft, AlignTop, model->summary);
        canvas_draw_str(canvas, 0, 50, model->note);
        if(!model->files) {
            elements_button_left(canvas, "Save");
            elements_button_center(canvas, "Again");
        }
        if(model->log) elements_button_right(canvas, "Detail");
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 0, 8, model->title);
        break;
    case SniffFiles:
    case SniffList:
        sniff_draw_list(canvas, model);
        break;
    case SniffMessage:
        sniff_draw_message(canvas, model);
        break;
    }
}

/* The README text. The scroll element cuts lines anywhere, so these are broken
 * between words to fit its 124 pixels. "\e#" is bold, "\e*" monospace. */
static const char sniff_about_text[] = "\e#NFC Sniff V" FAP_VERSION "\n"
                                       "\e*What it does\n"
                                       "NFC Sniff eavesdrops the\n"
                                       "conversation between a\n"
                                       "reader and a tag without\n"
                                       "participating in it. Start it,\n"
                                       "hold the Flipper Zero near the\n"
                                       "two, and press OK when the\n"
                                       "reader and the tag are done.\n"
                                       "It saves the trace into a\n"
                                       ".sniff file, which you can\n"
                                       "open again under Saved, or\n"
                                       "read as text on a computer.\n"
                                       "It currently supports ISO\n"
                                       "14443A and ISO 14443B at\n"
                                       "the standard 106 kbit/s,\n"
                                       "ISO 15693 including iCLASS\n"
                                       "(PicoPass) cards, and\n"
                                       "FeliCa. Please leave pin 5\n"
                                       "on the Flipper's header\n"
                                       "disconnected while sniffing,\n"
                                       "because the app uses it\n"
                                       "internally.\n"
                                       "\n"
                                       "\e*Credit\n"
                                       "This app is largely inspired by\n"
                                       "the work of @noproto and\n"
                                       "@soeinova in the Fantasi\n"
                                       "firmware. This repo is more of\n"
                                       "a fork of their first\n"
                                       "implementation of NFC\n"
                                       "sniffing on Flipper Zero,\n"
                                       "ported into a FAP with some\n"
                                       "tweaks here and there.";

static SniffState sniff_ui_get_state(SniffUi* ui) {
    SniffState state;
    with_view_model(ui->capture, SniffModel * model, { state = model->state; }, false);
    return state;
}

/* Moves around the saved traces, or in one. Holding a key repeats it. */
static bool sniff_input_trace(SniffUi* ui, const InputEvent* event, SniffState state) {
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return true;
    const bool vertical = event->key == InputKeyUp || event->key == InputKeyDown;
    const bool forward = event->key == InputKeyDown || event->key == InputKeyRight;
    const bool press = event->type == InputTypeShort;
    int open = -1;
    with_view_model(
        ui->capture,
        SniffModel * model,
        {
            uint16_t* const selected = state == SniffFiles ? &model->file : &model->at;
            const int32_t count = state == SniffFiles ? model->file_count : model->log->count;
            if(event->key == InputKeyBack) {
                if(press) model->state = state == SniffList ? SniffDone : SniffList;
            } else if(event->key == InputKeyOk) {
                if(press && state == SniffList) {
                    model->state = SniffMessage;
                    model->row = 0;
                } else if(press && state == SniffFiles && count) {
                    model->state = SniffBusy;
                    open = model->file;
                }
            } else if(vertical && state == SniffMessage) {
                SniffLogView f;
                sniff_log_get(model->log, model->at, &f);
                if(!forward && model->row) model->row--;
                if(forward && model->row + SNIFF_HEX_ROWS < sniff_message_rows(f.size))
                    model->row++;
            } else if(count) {
                /* Left and Right jump through a list, or turn to the next message. */
                const int32_t step = state != SniffMessage && !vertical ? 10 : 1;
                int32_t at = *selected + (forward ? step : -step);
                if(at < 0) at = *selected || !press ? 0 : count - 1;
                if(at >= count) at = *selected + 1 < count || !press ? count - 1 : 0;
                *selected = at;
                model->row = 0;
            }
        },
        true);
    if(open >= 0) ui->actions->open(ui->context, open);
    return true;
}

static void sniff_name_done(void* context) {
    SniffUi* ui = context; /* the keyboard is still busy: leave it from the event */
    view_dispatcher_send_custom_event(ui->views, 0);
}

static void sniff_name_open(SniffUi* ui) {
    ui->actions->suggest(ui->context, ui->name, sizeof(ui->name));
    ui->input = text_input_alloc();
    ui->validator = validator_is_file_alloc_init(STORAGE_APP_DATA_PATH_PREFIX, ".sniff", NULL);
    text_input_set_header_text(ui->input, "Name the trace");
    text_input_set_validator(ui->input, validator_is_file_callback, ui->validator);
    text_input_set_result_callback(
        ui->input, sniff_name_done, ui, ui->name, sizeof(ui->name), true);
    view_dispatcher_add_view(ui->views, SniffViewName, text_input_get_view(ui->input));
    view_dispatcher_switch_to_view(ui->views, SniffViewName);
}

static void sniff_name_close(SniffUi* ui) {
    view_dispatcher_remove_view(ui->views, SniffViewName);
    text_input_free(ui->input);
    validator_is_file_free(ui->validator);
    ui->input = NULL;
}

/* A name was entered, or Back pressed. */
static bool sniff_scene_capture_event(void* context, SceneManagerEvent event) {
    SniffUi* ui = context;
    if(!ui->input) return false;
    if(event.type == SceneManagerEventTypeCustom) sniff_ui_state(ui, SniffBusy);
    view_dispatcher_switch_to_view(ui->views, SniffViewCapture);
    sniff_name_close(ui);
    if(event.type == SceneManagerEventTypeCustom) ui->actions->save(ui->context, ui->name);
    return true;
}

static bool sniff_input_capture(InputEvent* event, void* context) {
    SniffUi* ui = context;
    const SniffState state = sniff_ui_get_state(ui);
    if(state == SniffLowMemory) return false;
    const bool back = event->key == InputKeyBack;
    if(state == SniffBusy || state == SniffSaved || state == SniffRecording) {
        /* Leave the picture untouched: no button-driven redraws while the worker
         * owns the capture peripherals. Back also stops, and shows the result. */
        if(event->type == InputTypeShort && (back || event->key == InputKeyOk))
            ui->actions->stop(ui->context);
        return true;
    }
    const bool saved = scene_manager_get_current_scene(ui->scenes) == SniffSceneSaved;
    if(back && (state == SniffFiles || (state == SniffDone && !saved)))
        return false; /* previous scene */
    if(state != SniffDone) return sniff_input_trace(ui, event, state);
    if(event->type != InputTypeShort) return true;
    if(back) {
        sniff_ui_state(ui, SniffFiles);
        return true;
    }
    if(saved && event->key != InputKeyRight) return true;
    if(event->key == InputKeyOk) {
        sniff_ui_state(ui, SniffBusy);
        ui->actions->record(ui->context, ui->protocol);
    } else if(event->key == InputKeyLeft) {
        sniff_name_open(ui);
    } else if(event->key == InputKeyRight) {
        with_view_model(
            ui->capture,
            SniffModel * model,
            {
                if(model->log) model->state = SniffList;
            },
            true);
    }
    return true;
}

static const char* const sniff_menu_start[] = {"Sniff", "Saved", "About"};
static const char* const sniff_menu_protocol[] = {
    [SniffProtocol14443A] = "ISO 14443A",
    [SniffProtocol14443B] = "ISO 14443B",
    [SniffProtocol15693] = "ISO 15693",
    [SniffProtocolFelica] = "FeliCa"};

/* 122 x 8 pixels, plus ticks two pixels above and below. Every 4 pixels are 2 KB: solid
 * blocks up to the smallest ring the app accepts, dither for what is nice to have.
 * The ticks mark the ring this launch got. */
static void sniff_draw_gauge(Canvas* canvas, int32_t x, int32_t y, int32_t ring_kib) {
    canvas_draw_line(canvas, x, y, x + 119, y);
    canvas_draw_dot(canvas, x + 120, y + 1);
    canvas_draw_line(canvas, x + 121, y + 2, x + 121, y + 7);
    canvas_draw_line(canvas, x + 2, y + 7, x + 121, y + 7);
    canvas_draw_dot(canvas, x + 1, y + 6);
    canvas_draw_line(canvas, x, y, x, y + 5);
    for(int32_t row = 0; row < 4; row++) {
        for(int32_t column = 2; column < 120; column++) {
            const int32_t at = column - row; /* the blocks lean to the right */
            const bool solid = at < (int32_t)(SNIFF_LIVE_RING_MIN / 512U);
            if(solid ? (at & 3) != 3 : !(at & 1)) canvas_draw_dot(canvas, x + column, y + 2 + row);
        }
    }
    const int32_t tick = x + 2 * ring_kib - 2;
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_line(canvas, tick - 1, y, tick + 1, y);
    canvas_draw_line(canvas, tick - 1, y + 7, tick + 1, y + 7);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, tick - 1, y - 2, tick + 1, y - 2);
    canvas_draw_line(canvas, tick, y - 1, tick, y);
    canvas_draw_line(canvas, tick, y + 7, tick, y + 8);
    canvas_draw_line(canvas, tick - 1, y + 9, tick + 1, y + 9);
}

/* Drawn here instead of a stock submenu, to have room for the buffer gauge: its three
 * rows are lower and closer together than usual. */
static void sniff_draw_menu(Canvas* canvas, void* model_ptr) {
    const SniffMenuModel* model = model_ptr;
    canvas_clear(canvas);
    if(model->protocol) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 4, 11, "Select Protocol");
    } else {
        /* Free memory differs between launches: show the ring before the user sniffs. */
        char text[24];
        const uint32_t max = SNIFF_RING_MAX / 1024U, min = SNIFF_LIVE_RING_MIN / 1024U;
        snprintf(text, sizeof(text), "Buffer: %u/%luKB", model->ring_kib, (unsigned long)max);
        canvas_draw_str(canvas, 4, 8, text);
        snprintf(text, sizeof(text), "Min:%lu", (unsigned long)min);
        canvas_draw_str_aligned(canvas, 124, 8, AlignRight, AlignBottom, text);
        sniff_draw_gauge(canvas, 3, 12, model->ring_kib);
    }
    canvas_set_font(canvas, FontSecondary);
    const char* const* items = model->protocol ? sniff_menu_protocol : sniff_menu_start;
    const size_t count = model->protocol ? COUNT_OF(sniff_menu_protocol) :
                                           COUNT_OF(sniff_menu_start);
    /* Three fit. A longer list moves along, with a scrollbar, like a stock submenu. */
    const size_t top = count > 3U && model->at ? MIN(model->at - 1U, count - 3U) : 0;
    const bool scroll = count > 3U;
    if(scroll) elements_scrollbar(canvas, model->at, count);
    for(size_t i = top; i < top + 3U; i++) {
        const int32_t row = i - top, y = model->protocol ? 17 + 16 * row : 23 + 14 * row;
        canvas_set_color(canvas, ColorBlack);
        if(i == model->at) {
            elements_slightly_rounded_box(
                canvas, 0, y, scroll ? 123 : 128, model->protocol ? 14 : 13);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 6, y + (model->protocol ? 11 : 10), items[i]);
    }
}

static bool sniff_input_menu(InputEvent* event, void* context) {
    SniffUi* ui = context;
    if(event->key == InputKeyBack || event->type != InputTypeShort) return false;
    int scene = -1;
    with_view_model(
        ui->menu,
        SniffMenuModel * model,
        {
            const unsigned count = model->protocol ? COUNT_OF(sniff_menu_protocol) :
                                                     COUNT_OF(sniff_menu_start);
            if(event->key == InputKeyOk) {
                scene = model->protocol ? SniffSceneCapture : SniffSceneProtocol + model->at;
                if(model->protocol) ui->protocol = model->at;
            } else if(event->key == InputKeyDown)
                model->at = (model->at + 1U) % count;
            else if(event->key == InputKeyUp)
                model->at = (model->at + count - 1U) % count;
        },
        true);
    if(scene >= 0) view_dispatcher_send_custom_event(ui->views, scene);
    return true;
}

/* Menu items use the scene they open as their index. */
static bool sniff_scene_menu_event(void* context, SceneManagerEvent event) {
    SniffUi* ui = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    scene_manager_set_scene_state(
        ui->scenes, scene_manager_get_current_scene(ui->scenes), event.event);
    scene_manager_next_scene(ui->scenes, event.event);
    return true;
}

static void sniff_show_menu(SniffUi* ui, bool protocol) {
    /* The start menu remembers the scene it opened last, 0 at launch. */
    const uint32_t last = scene_manager_get_scene_state(ui->scenes, SniffSceneStart);
    with_view_model(
        ui->menu,
        SniffMenuModel * model,
        {
            model->protocol = protocol;
            model->at = protocol ? ui->protocol : last ? last - SniffSceneProtocol : 0;
        },
        true);
    view_dispatcher_switch_to_view(ui->views, SniffViewMenu);
}

static void sniff_scene_start_enter(void* context) {
    sniff_show_menu(context, false);
}

static void sniff_scene_protocol_enter(void* context) {
    sniff_show_menu(context, true);
}

static void sniff_scene_capture_enter(void* context) {
    SniffUi* ui = context;
    if(!ui->low_memory) {
        sniff_ui_state(ui, SniffBusy);
        sniff_ui_files(ui, NULL, 0, 0);
    }
    view_dispatcher_switch_to_view(ui->views, SniffViewCapture);
    if(!ui->low_memory) ui->actions->record(ui->context, ui->protocol);
}

static void sniff_scene_saved_enter(void* context) {
    SniffUi* ui = context;
    sniff_ui_state(ui, SniffBusy);
    view_dispatcher_switch_to_view(ui->views, SniffViewCapture);
    ui->actions->list(ui->context);
}

static void sniff_scene_about_enter(void* context) {
    SniffUi* ui = context;
    widget_add_text_scroll_element(ui->about, 0, 0, 128, 64, sniff_about_text);
    view_dispatcher_switch_to_view(ui->views, SniffViewAbout);
}

/* Gives the text's memory back while the user is elsewhere. */
static void sniff_scene_about_exit(void* context) {
    SniffUi* ui = context;
    widget_reset(ui->about);
}

static bool sniff_scene_no_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

static void sniff_scene_no_exit(void* context) {
    UNUSED(context);
}

static const AppSceneOnEnterCallback sniff_on_enter[SniffSceneCount] = {
    [SniffSceneStart] = sniff_scene_start_enter,
    [SniffSceneProtocol] = sniff_scene_protocol_enter,
    [SniffSceneSaved] = sniff_scene_saved_enter,
    [SniffSceneCapture] = sniff_scene_capture_enter,
    [SniffSceneAbout] = sniff_scene_about_enter};
static const AppSceneOnEventCallback sniff_on_event[SniffSceneCount] = {
    [SniffSceneStart] = sniff_scene_menu_event,
    [SniffSceneProtocol] = sniff_scene_menu_event,
    [SniffSceneSaved] = sniff_scene_no_event,
    [SniffSceneCapture] = sniff_scene_capture_event,
    [SniffSceneAbout] = sniff_scene_no_event};
static const AppSceneOnExitCallback sniff_on_exit[SniffSceneCount] = {
    [SniffSceneStart] = sniff_scene_no_exit,
    [SniffSceneProtocol] = sniff_scene_no_exit,
    [SniffSceneSaved] = sniff_scene_no_exit,
    [SniffSceneCapture] = sniff_scene_no_exit,
    [SniffSceneAbout] = sniff_scene_about_exit};
static const SceneManagerHandlers sniff_scenes = {
    .on_enter_handlers = sniff_on_enter,
    .on_event_handlers = sniff_on_event,
    .on_exit_handlers = sniff_on_exit,
    .scene_num = SniffSceneCount};

static bool sniff_ui_custom_event(void* context, uint32_t event) {
    SniffUi* ui = context;
    return scene_manager_handle_custom_event(ui->scenes, event);
}

static bool sniff_ui_back_event(void* context) {
    SniffUi* ui = context;
    /* Without a buffer there is nothing to go back to: leave the app. */
    return !ui->low_memory && scene_manager_handle_back_event(ui->scenes);
}

SniffUi* sniff_ui_alloc(const SniffUiActions* actions, void* context) {
    SniffUi* ui = malloc(sizeof(SniffUi));
    memset(ui, 0, sizeof(*ui));
    ui->actions = actions;
    ui->context = context;
    ui->scenes = scene_manager_alloc(&sniff_scenes, ui);
    ui->views = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(ui->views, ui);
    view_dispatcher_set_custom_event_callback(ui->views, sniff_ui_custom_event);
    view_dispatcher_set_navigation_event_callback(ui->views, sniff_ui_back_event);

    ui->menu = view_alloc();
    view_allocate_model(ui->menu, ViewModelTypeLocking, sizeof(SniffMenuModel));
    view_set_context(ui->menu, ui);
    view_set_draw_callback(ui->menu, sniff_draw_menu);
    view_set_input_callback(ui->menu, sniff_input_menu);
    view_dispatcher_add_view(ui->views, SniffViewMenu, ui->menu);
    ui->capture = view_alloc();
    view_allocate_model(ui->capture, ViewModelTypeLocking, sizeof(SniffModel));
    with_view_model(ui->capture, SniffModel * model, { memset(model, 0, sizeof(*model)); }, false);
    view_set_context(ui->capture, ui);
    view_set_draw_callback(ui->capture, sniff_draw_capture);
    view_set_input_callback(ui->capture, sniff_input_capture);
    view_dispatcher_add_view(ui->views, SniffViewCapture, ui->capture);
    ui->about = widget_alloc();
    view_dispatcher_add_view(ui->views, SniffViewAbout, widget_get_view(ui->about));

    ui->gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(ui->views, ui->gui, ViewDispatcherTypeFullscreen);
    return ui;
}

void sniff_ui_run(SniffUi* ui) {
    scene_manager_next_scene(ui->scenes, ui->low_memory ? SniffSceneCapture : SniffSceneStart);
    view_dispatcher_run(ui->views);
}

void sniff_ui_free(SniffUi* ui) {
    if(ui->input) sniff_name_close(ui); /* closed from a computer meanwhile */
    view_dispatcher_remove_view(ui->views, SniffViewMenu);
    view_dispatcher_remove_view(ui->views, SniffViewCapture);
    view_dispatcher_remove_view(ui->views, SniffViewAbout);
    view_free(ui->menu);
    view_free(ui->capture);
    widget_free(ui->about);
    view_dispatcher_free(ui->views);
    scene_manager_free(ui->scenes);
    furi_record_close(RECORD_GUI);
    free(ui);
}

void sniff_ui_state(SniffUi* ui, SniffState state) {
    with_view_model(ui->capture, SniffModel * model, { model->state = state; }, true);
}

void sniff_ui_message(SniffUi* ui, const char* title, const char* note) {
    with_view_model(
        ui->capture,
        SniffModel * model,
        {
            if(title) strlcpy(model->title, title, sizeof(model->title));
            if(note) strlcpy(model->note, note, sizeof(model->note));
        },
        false);
}

void sniff_ui_trace(SniffUi* ui, const SniffLog* log, const char* summary) {
    with_view_model(
        ui->capture,
        SniffModel * model,
        {
            strlcpy(model->summary, summary, sizeof(model->summary));
            model->log = log;
            model->at = 0;
        },
        false);
}

void sniff_ui_files(
    SniffUi* ui,
    const char (*names)[SNIFF_NAME_BYTES],
    size_t count,
    size_t selected) {
    with_view_model(
        ui->capture,
        SniffModel * model,
        {
            model->files = names;
            model->file_count = count;
            model->file = selected < count ? selected : 0;
        },
        false);
}

void sniff_ui_buffer(SniffUi* ui, uint32_t ring_kib) {
    with_view_model(ui->menu, SniffMenuModel * model, { model->ring_kib = ring_kib; }, false);
    ui->low_memory = ring_kib < SNIFF_LIVE_RING_MIN / 1024U || ring_kib == SNIFF_UI_NO_DECODER;
    if(!ui->low_memory) return;
    with_view_model(
        ui->capture,
        SniffModel * model,
        {
            model->state = SniffLowMemory;
            model->ring_kib = ring_kib;
        },
        false);
}
