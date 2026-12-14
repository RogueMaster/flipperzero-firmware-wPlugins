#include <furi.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <stdio.h>
#include <storage/storage.h>

#include "boar_air.h"
#include "boar_book.h"
#include "boar_calc.h"
#include "boar_gpio.h"
#include "boar_fm.h"
#include "boar_tabs.h"

typedef enum {
    LabFormulaList,
    LabEdit,
    LabResult,
    LabAir,
    LabBook,
    LabGpio,
    LabFm,
} LabScreen;

enum {
    InputQueueLength = 16,
    InputQueueReserve = 4,
    BackgroundFrameIntervalMs = 180,
    VisibleFormulas = 3,
    DigitCount = 9,
    IntegerDigits = 6,
    UnitsDigit = IntegerDigits - 1,
};

typedef struct {
    LabScreen screen;
    LabTab tab;
    bool tabs_focused;
    bool air_ready;
    size_t book_page;
    BoarAir air;
    BoarGpio gpio;
    BoarFm fm;
    size_t selected;
    size_t first_visible;
    size_t field;
    size_t digit;
    bool editing;
    unsigned original_value;
    unsigned drafts[BoarCalcFormulaCount][2];
} Lab;

typedef struct {
    Lab state;
    FuriMutex* mutex;
} LabFrame;

static size_t load_selection(bool* writable) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    uint8_t id;
    size_t selected = 0;
    *writable = false;
    if(storage_file_open(file, APP_DATA_PATH("calc_selection.v1"), FSAM_READ, FSOM_OPEN_EXISTING)) {
        if(storage_file_size(file) == sizeof(id) &&
           storage_file_read(file, &id, sizeof(id)) == sizeof(id)) {
            for(size_t i = 0; i < boar_calc_count; ++i) {
                if(boar_calc_formulas[i].storage_id == id) {
                    selected = i;
                    *writable = true;
                    break;
                }
            }
        }
    } else {
        *writable = storage_file_get_error(file) == FSE_NOT_EXIST;
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return selected;
}

static void save_selection(size_t selected) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    const uint8_t id = boar_calc_formulas[selected].storage_id;
    if(storage_file_open(
           file, APP_DATA_PATH("calc_selection.v1"), FSAM_READ_WRITE, FSOM_OPEN_ALWAYS) &&
       storage_file_size(file) <= sizeof(id)) {
        storage_file_write(file, &id, sizeof(id));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static const unsigned digit_places[] = {
    100000000,
    10000000,
    1000000,
    100000,
    10000,
    1000,
    100,
    10,
    1,
};
_Static_assert(
    sizeof(digit_places) / sizeof(digit_places[0]) == DigitCount,
    "Digit count mismatch");

static void draw_header(Canvas* canvas, const char* title) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 10, title);
    canvas_draw_line(canvas, 0, 13, 127, 13);
    canvas_set_font(canvas, FontSecondary);
}

static bool lab_root_screen(const Lab* lab) {
    return lab->screen == LabFormulaList || lab->screen == LabBook || lab->screen == LabGpio ||
           (lab->screen == LabAir && !lab->air.rf_has_parent && !lab->air.rf_gate_menu);
}

static void draw_tabs(Canvas* canvas, const Lab* lab) {
    static const char* const labels[TabCount] = {
        "Calc", "Radio", "Scan", "Log", "Saved", "Guide", "GPIO"};
    const bool radio_detail = lab->screen == LabAir && lab->air.rf_has_parent;
    const LabTab shown_tab = radio_detail ? TabRf : lab->tab;
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_line(canvas, 0, 51, 127, 51);
    if(!radio_detail) {
        canvas_draw_str(canvas, 2, 61, "<");
        canvas_draw_str(canvas, 121, 61, ">");
    }
    canvas_draw_str_aligned(
        canvas, 22, 61, AlignCenter, AlignBottom, labels[boar_tabs_step(shown_tab, false)]);
    canvas_draw_str_aligned(
        canvas, 105, 61, AlignCenter, AlignBottom, labels[boar_tabs_step(shown_tab, true)]);

    if(lab->tabs_focused) {
        canvas_draw_rbox(canvas, 40, 53, 48, 11, 2);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, 40, 53, 48, 11, 2);
    }
    canvas_draw_str_aligned(canvas, 64, 61, AlignCenter, AlignBottom, labels[shown_tab]);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str_aligned(
        canvas,
        125,
        10,
        AlignRight,
        AlignBottom,
        radio_detail || (!lab->tabs_focused && (lab->tab == TabRf || lab->tab == TabScan)) ?
            "Back" :
            (lab->tabs_focused ?
                 (lab->screen == LabAir && !lab->air_ready ? "OK Start" : "OK Use") :
                 "Hold LR"));
}

static void lab_start_tab(Lab* lab) {
    lab->tabs_focused = false;
    if(lab->screen == LabAir && !lab->air_ready) {
        boar_air_open(&lab->air, lab->tab == TabRf ? BoarAirRf : BoarAirScan);
        lab->air_ready = true;
    }
}

static void lab_stop_sampling(Lab* lab) {
    if(lab->screen == LabAir && lab->air_ready && (lab->tab == TabRf || lab->tab == TabScan)) {
        boar_air_back(&lab->air);
        boar_air_save_settings(&lab->air);
        lab->air_ready = false;
    }
    if(lab->screen == LabGpio) boar_gpio_disarm(&lab->gpio);
}

static void lab_move_tab(Lab* lab, bool forward) {
    lab_stop_sampling(lab);
    lab->tab = boar_tabs_step(lab->tab, forward);
    lab->tabs_focused = true;

    switch(lab->tab) {
    case TabCalc:
        lab->screen = LabFormulaList;
        break;
    case TabRf:
    case TabScan:
        lab->air_ready = false;
        lab->screen = LabAir;
        break;
    case TabLog:
    case TabMemory:
        boar_air_open(&lab->air, lab->tab == TabLog ? BoarAirLog : BoarAirMemory);
        lab->air_ready = true;
        lab->screen = LabAir;
        break;
    case TabBook:
        lab->screen = LabBook;
        break;
    case TabGpio:
        lab->screen = LabGpio;
        break;
    case TabCount:
        break;
    }
}

static void draw_list(Canvas* canvas, const Lab* lab) {
    draw_header(canvas, "BoarCalc");
    const size_t rows = VisibleFormulas;
    const size_t first = lab->first_visible;
    for(size_t row = 0; row < rows && first + row < boar_calc_count; ++row) {
        const size_t index = first + row;
        const int y = 15 + 12 * row;
        if(index == lab->selected) {
            canvas_draw_rbox(canvas, 2, y, 121, 11, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 6, y + 9, boar_calc_formulas[index].title);
        canvas_set_color(canvas, ColorBlack);
    }
    const unsigned track_height = 34;
    canvas_draw_line(canvas, 126, 16, 126, 15 + track_height);
    const unsigned thumb_y = 16 + track_height * first / boar_calc_count;
    canvas_draw_box(canvas, 125, thumb_y, 3, track_height * rows / boar_calc_count);
}

static void draw_value(Canvas* canvas, unsigned value, int y, bool editing, size_t cursor) {
    size_t first = UnitsDigit;
    while(first > 0 && (value >= digit_places[first - 1] || (editing && cursor < first))) {
        --first;
    }

    size_t last = DigitCount - 1;
    while(last > UnitsDigit && value % digit_places[last - 1] == 0 &&
          (!editing || cursor < last)) {
        --last;
    }

    canvas_set_font(canvas, FontPrimary);
    const int digit_width = canvas_string_width(canvas, "0");
    const int point_width = canvas_string_width(canvas, ".");
    int x = 121 - (last - first + 1) * digit_width - (last > UnitsDigit ? point_width : 0);
    for(size_t i = first; i <= last; ++i) {
        if(i == IntegerDigits) {
            canvas_draw_str(canvas, x, y, ".");
            x += point_width;
        }
        const char digit[] = {'0' + value / digit_places[i] % 10, '\0'};
        if(editing && i == cursor) {
            canvas_draw_box(canvas, x, y - 9, digit_width, 11);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, x, y, digit);
        canvas_set_color(canvas, ColorBlack);
        x += digit_width;
    }
    canvas_set_font(canvas, FontSecondary);
}

static void draw_edit(Canvas* canvas, const Lab* lab, const BoarCalcFormula* formula) {
    const size_t input_count = boar_calc_input_count(formula);
    for(size_t i = 0; i < input_count; ++i) {
        const int y = 27 + 15 * i;
        if(i == lab->field) canvas_draw_rframe(canvas, 2, y - 10, 124, 14, 2);
        canvas_draw_str(canvas, 6, y, formula->inputs[i]);
        draw_value(
            canvas, lab->drafts[lab->selected][i], y, lab->editing && i == lab->field, lab->digit);
    }

    if(lab->editing) {
        canvas_draw_str(canvas, 4, 60, "OK Done");
        canvas_draw_str_aligned(canvas, 124, 60, AlignRight, AlignBottom, "Back Undo");
        return;
    }

    if(lab->field == input_count) {
        canvas_draw_str(canvas, 4, 59, "Hold OK: 0");
        canvas_draw_rbox(canvas, 63, 48, 63, 15, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, 68, 59, "Calculate");
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_str(canvas, 4, 59, "OK Edit");
        canvas_draw_rframe(canvas, 63, 48, 63, 15, 2);
        canvas_draw_str(canvas, 68, 59, "Calculate");
    }
}

static void draw_result(Canvas* canvas, const Lab* lab, const BoarCalcFormula* formula) {
    double result;
    const BoarCalcResult status = boar_calc_evaluate(
        formula, lab->drafts[lab->selected][0], lab->drafts[lab->selected][1], &result);
    if(status != BoarCalcOk) {
        char warning[30];
        const size_t field = status == BoarCalcSecondMustBePositive ? 1 : 0;
        snprintf(warning, sizeof(warning), "%s must be > 0", formula->inputs[field]);
        canvas_draw_str(canvas, 3, 34, warning);
    } else {
        char value[24];
        snprintf(value, sizeof(value), "%.6g", result);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 3, 36, value);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 3, 49, formula->result_unit);
    }
    canvas_draw_str(canvas, 3, 62, "OK Edit");
    canvas_draw_str_aligned(canvas, 125, 62, AlignRight, AlignBottom, "Back List");
}

static void lab_draw(Canvas* canvas, void* context) {
    LabFrame* frame = context;
    furi_mutex_acquire(frame->mutex, FuriWaitForever);
    const Lab* lab = &frame->state;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    const BoarCalcFormula* formula = &boar_calc_formulas[lab->selected];
    switch(lab->screen) {
    case LabFormulaList:
        draw_list(canvas, lab);
        break;
    case LabEdit:
        draw_header(canvas, formula->title);
        draw_edit(canvas, lab, formula);
        break;
    case LabResult:
        draw_header(canvas, formula->title);
        draw_result(canvas, lab, formula);
        break;
    case LabAir:
        if(lab->air_ready) {
            boar_air_draw(canvas, &lab->air);
        } else if(lab->tab == TabRf) {
            draw_header(canvas, "BoarRF");
            canvas_draw_str(canvas, 3, 28, "Tune and measure RSSI");
            canvas_draw_str(canvas, 3, 39, "Receiver stopped");
            canvas_draw_str(canvas, 3, 49, "Hold OK: external FM");
        } else {
            draw_header(canvas, "BoarScan");
            canvas_draw_str(canvas, 3, 28, "Scan channels or bands");
            canvas_draw_str(canvas, 3, 42, "Scanner stopped");
        }
        break;
    case LabBook:
        boar_book_draw(canvas, lab->book_page);
        break;
    case LabGpio:
        boar_gpio_draw(canvas, &lab->gpio);
        break;
    case LabFm:
        boar_fm_draw(canvas, &lab->fm);
        break;
    }
    if(lab_root_screen(lab) || lab->screen == LabAir) draw_tabs(canvas, lab);
    furi_mutex_release(frame->mutex);
}

static void lab_input(InputEvent* event, void* context) {
    FuriMessageQueue* input = context;
    const bool direction = event->key == InputKeyLeft || event->key == InputKeyRight ||
                           event->key == InputKeyUp || event->key == InputKeyDown;
    const bool shortcut = event->type == InputTypeLong && (event->key == InputKeyOk || direction);
    const bool repeat = direction && event->type == InputTypeRepeat &&
                        furi_message_queue_get_space(input) > InputQueueReserve;
    if(event->type == InputTypeShort || repeat || shortcut) {
        furi_message_queue_put(input, event, 0);
    }
}

static void lab_list_input(Lab* lab, InputKey key) {
    if(key == InputKeyOk) {
        lab->field = 0;
        lab->digit = UnitsDigit;
        lab->screen = LabEdit;
    } else if(key == InputKeyUp && lab->selected > 0) {
        --lab->selected;
        if(lab->selected < lab->first_visible) lab->first_visible = lab->selected;
    } else if(key == InputKeyDown && lab->selected + 1 < boar_calc_count) {
        ++lab->selected;
        if(lab->selected >= lab->first_visible + VisibleFormulas) {
            lab->first_visible = lab->selected - VisibleFormulas + 1;
        }
    }
}

static void lab_digit_input(Lab* lab, InputKey key) {
    switch(key) {
    case InputKeyLeft:
        if(lab->digit > 0) --lab->digit;
        break;
    case InputKeyRight:
        if(lab->digit + 1 < DigitCount) ++lab->digit;
        break;
    case InputKeyUp:
    case InputKeyDown: {
        const unsigned place = digit_places[lab->digit];
        const unsigned current = lab->drafts[lab->selected][lab->field] / place % 10;
        const unsigned next = (current + (key == InputKeyUp ? 1 : 9)) % 10;
        lab->drafts[lab->selected][lab->field] =
            lab->drafts[lab->selected][lab->field] - current * place + next * place;
        break;
    }
    case InputKeyOk:
        lab->editing = false;
        ++lab->field;
        break;
    case InputKeyBack:
        lab->drafts[lab->selected][lab->field] = lab->original_value;
        lab->editing = false;
        break;
    default:
        break;
    }
}

static void lab_edit_input(Lab* lab, InputKey key) {
    if(lab->editing) {
        lab_digit_input(lab, key);
        return;
    }

    const size_t input_count = boar_calc_input_count(&boar_calc_formulas[lab->selected]);
    switch(key) {
    case InputKeyUp:
        if(lab->field > 0) --lab->field;
        break;
    case InputKeyDown:
        if(lab->field < input_count) ++lab->field;
        break;
    case InputKeyOk:
        if(lab->field == input_count) {
            lab->screen = LabResult;
        } else {
            lab->original_value = lab->drafts[lab->selected][lab->field];
            lab->digit = UnitsDigit;
            lab->editing = true;
        }
        break;
    case InputKeyBack:
        lab->screen = LabFormulaList;
        break;
    default:
        break;
    }
}

int32_t wildboar_lab_app(void* context) {
    UNUSED(context);
    Lab lab = {
        .screen = LabFormulaList,
        .tab = TabCalc,
        .tabs_focused = true,
    };
    boar_gpio_open(&lab.gpio);
    boar_air_init(&lab.air);
    bool selection_writable;
    const size_t initial_selection = load_selection(&selection_writable);
    lab.selected = initial_selection;
    if(lab.selected >= VisibleFormulas) lab.first_visible = lab.selected - VisibleFormulas + 1;
    LabFrame frame = {.state = lab, .mutex = furi_mutex_alloc(FuriMutexTypeNormal)};
    FuriMessageQueue* input = furi_message_queue_alloc(InputQueueLength, sizeof(InputEvent));
    ViewPort* view = view_port_alloc();
    view_port_draw_callback_set(view, lab_draw, &frame);
    view_port_input_callback_set(view, lab_input, input);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view, GuiLayerFullscreen);

    InputEvent event;
    int32_t result = 0;
    uint32_t last_frame_tick = furi_get_tick();
    const uint32_t frame_interval = furi_ms_to_ticks(BackgroundFrameIntervalMs);
    bool pending_frame = false;
    while(true) {
        uint32_t timeout = FuriWaitForever;
        if(lab.screen == LabAir) timeout = boar_air_wait(&lab.air);
        if(lab.screen == LabGpio) timeout = boar_gpio_wait(&lab.gpio);
        if(lab.screen == LabFm) timeout = boar_fm_wait(&lab.fm);
        const FuriStatus status = furi_message_queue_get(input, &event, timeout);
        const bool received = status == FuriStatusOk;
        if(!received && status != FuriStatusErrorTimeout &&
           !(status == FuriStatusErrorResource && timeout == 0)) {
            result = -1;
            break;
        }

        bool redraw = received;
        bool dispatch = received;
        bool exit = false;
        if(received && lab.tab == TabRf && lab.tabs_focused && lab.screen == LabAir &&
           event.key == InputKeyOk && event.type == InputTypeLong) {
            lab.screen = LabFm;
            dispatch = false;
        } else if(received && lab_root_screen(&lab)) {
            dispatch = false;
            switch(boar_tabs_action(lab.tab, lab.tabs_focused, &event)) {
            case TabPassToModule:
                lab_start_tab(&lab);
                dispatch = true;
                break;
            case TabIgnore:
                redraw = false;
                break;
            case TabActivate:
                lab_start_tab(&lab);
                break;
            case TabFocusBar:
                lab_stop_sampling(&lab);
                lab.tabs_focused = true;
                break;
            case TabPrevious:
                lab_move_tab(&lab, false);
                break;
            case TabNext:
                lab_move_tab(&lab, true);
                break;
            case TabExit:
                exit = true;
                break;
            }
        }

        if(exit) break;

        const bool reset_draft = received && lab.screen == LabEdit && !lab.editing &&
                                 event.key == InputKeyOk && event.type == InputTypeLong;
        if(reset_draft) {
            lab.drafts[lab.selected][0] = 0;
            lab.drafts[lab.selected][1] = 0;
            lab.field = 0;
        }
        if(dispatch &&
           (event.type != InputTypeLong || lab.screen == LabAir || lab.screen == LabFm)) {
            switch(lab.screen) {
            case LabFormulaList:
                lab_list_input(&lab, event.key);
                break;
            case LabEdit:
                lab_edit_input(&lab, event.key);
                break;
            case LabResult:
                if(event.key == InputKeyBack) lab.screen = LabFormulaList;
                if(event.key == InputKeyOk) {
                    double result;
                    const BoarCalcResult status = boar_calc_evaluate(
                        &boar_calc_formulas[lab.selected],
                        lab.drafts[lab.selected][0],
                        lab.drafts[lab.selected][1],
                        &result);
                    lab.field = status == BoarCalcSecondMustBePositive ? 1 : 0;
                    lab.screen = LabEdit;
                }
                break;
            case LabAir:
                if(event.key == InputKeyBack) {
                    boar_air_back(&lab.air);
                } else {
                    boar_air_input(&lab.air, &event);
                }
                break;
            case LabBook:
                if(event.key == InputKeyLeft || event.key == InputKeyRight) {
                    lab.book_page = boar_book_move(lab.book_page, event.key == InputKeyRight);
                }
                break;
            case LabFm:
                if(event.key == InputKeyBack) {
                    boar_fm_stop(&lab.fm);
                    lab.screen = LabAir;
                } else {
                    boar_fm_input(&lab.fm, &event);
                }
                break;
            case LabGpio:
                if(event.key == InputKeyOk) {
                    boar_gpio_toggle(&lab.gpio);
                } else if(event.key == InputKeyLeft || event.key == InputKeyRight) {
                    boar_gpio_move(&lab.gpio, event.key == InputKeyRight);
                }
                break;
            }
        }
        const bool sampled = (lab.screen == LabAir && boar_air_poll(&lab.air)) ||
                             (lab.screen == LabGpio && boar_gpio_poll(&lab.gpio)) ||
                             (lab.screen == LabFm && boar_fm_poll(&lab.fm));
        pending_frame |= sampled;
        const uint32_t now = furi_get_tick();
        if(redraw || (pending_frame && now - last_frame_tick >= frame_interval)) {
            // Only the published frame is shared with the GUI task. Radio and SD work stay outside the lock.
            furi_mutex_acquire(frame.mutex, FuriWaitForever);
            frame.state = lab;
            furi_mutex_release(frame.mutex);
            view_port_update(view);
            last_frame_tick = now;
            pending_frame = false;
        }
    }

    boar_fm_stop(&lab.fm);
    boar_air_stop(&lab.air);
    boar_air_save_settings(&lab.air);
    view_port_enabled_set(view, false);
    gui_remove_view_port(gui, view);
    view_port_free(view);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(input);
    furi_mutex_free(frame.mutex);
    if(selection_writable && lab.selected != initial_selection) save_selection(lab.selected);
    return result;
}
