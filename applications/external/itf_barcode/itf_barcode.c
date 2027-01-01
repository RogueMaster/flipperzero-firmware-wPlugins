#include "itf_encoder.h"

#include <furi.h>
#include <gui/elements.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <notification/notification_messages.h>

#include <stdio.h>
#include <string.h>

#define SCREEN_WIDTH   128
#define BARCODE_TOP    1
#define BARCODE_HEIGHT 50

#define KEYPAD_COLUMNS      5
#define KEYPAD_ROW_ACTIONS  2
#define KEYPAD_COL_DELETE   0
#define KEYPAD_COL_GENERATE 1

typedef enum {
    ItfViewKeypad,
    ItfViewBarcode,
} ItfView;

typedef enum {
    KeypadDialogNone,
    KeypadDialogEmpty,
    KeypadDialogOdd,
} KeypadDialog;

typedef struct {
    char digits[ITF_MAX_DIGITS + 1];
    uint8_t row;
    uint8_t col;
    KeypadDialog dialog;
} KeypadModel;

typedef struct {
    char digits[ITF_MAX_DIGITS + 1];
    ItfCode code;
} BarcodeModel;

typedef struct {
    Gui* gui;
    NotificationApp* notifications;
    ViewDispatcher* view_dispatcher;
    View* keypad_view;
    View* barcode_view;
} ItfApp;

static const char keypad_digits[KEYPAD_ROW_ACTIONS][KEYPAD_COLUMNS + 1] = {"12345", "67890"};

/* Keypad view */

static void keypad_draw_key(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    size_t width,
    const char* label,
    bool selected) {
    const size_t height = 15;
    if(selected) {
        elements_slightly_rounded_box(canvas, x, y, width, height);
        canvas_set_color(canvas, ColorWhite);
    } else {
        elements_slightly_rounded_frame(canvas, x, y, width, height);
    }
    canvas_draw_str_aligned(
        canvas, x + width / 2, y + height / 2 + 1, AlignCenter, AlignCenter, label);
    canvas_set_color(canvas, ColorBlack);
}

static void keypad_draw_dialog(Canvas* canvas, const KeypadModel* model) {
    char text[40];

    canvas_set_font(canvas, FontPrimary);
    if(model->dialog == KeypadDialogOdd) {
        canvas_draw_str_aligned(canvas, 64, 4, AlignCenter, AlignTop, "Cantidad impar");
        canvas_set_font(canvas, FontSecondary);
        snprintf(text, sizeof(text), "Hay %u; ITF exige pares.", (unsigned)strlen(model->digits));
        canvas_draw_str_aligned(canvas, 64, 20, AlignCenter, AlignTop, text);
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignTop, "Anteponer un 0?");
        elements_button_center(canvas, "Anteponer 0");
    } else {
        canvas_draw_str_aligned(canvas, 64, 4, AlignCenter, AlignTop, "Sin digitos");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, 64, 24, AlignCenter, AlignTop, "Ingresa un numero primero.");
        elements_button_center(canvas, "OK");
    }
}

static void keypad_draw_callback(Canvas* canvas, void* context) {
    const KeypadModel* model = context;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    if(model->dialog != KeypadDialogNone) {
        keypad_draw_dialog(canvas, model);
        return;
    }

    char counter[16];
    snprintf(counter, sizeof(counter), "%u/%u", (unsigned)strlen(model->digits), ITF_MAX_DIGITS);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 1, 10, model->digits);
    canvas_draw_str_aligned(canvas, 127, 10, AlignRight, AlignBottom, counter);
    canvas_draw_line(canvas, 0, 13, 127, 13);

    for(uint8_t row = 0; row < KEYPAD_ROW_ACTIONS; row++) {
        for(uint8_t col = 0; col < KEYPAD_COLUMNS; col++) {
            const char label[2] = {keypad_digits[row][col], '\0'};
            bool selected = model->row == row && model->col == col;
            keypad_draw_key(canvas, 1 + col * 25, 16 + row * 16, 25, label, selected);
        }
    }

    bool actions = model->row == KEYPAD_ROW_ACTIONS;
    keypad_draw_key(canvas, 1, 48, 62, "Borrar", actions && model->col == KEYPAD_COL_DELETE);
    keypad_draw_key(canvas, 64, 48, 62, "Generar", actions && model->col == KEYPAD_COL_GENERATE);
}

static void keypad_move(KeypadModel* model, InputKey key) {
    const uint8_t rows = KEYPAD_ROW_ACTIONS + 1;
    const uint8_t cols = model->row == KEYPAD_ROW_ACTIONS ? 2 : KEYPAD_COLUMNS;

    if(key == InputKeyLeft) {
        model->col = (model->col + cols - 1) % cols;
    } else if(key == InputKeyRight) {
        model->col = (model->col + 1) % cols;
    } else {
        const bool was_actions = model->row == KEYPAD_ROW_ACTIONS;
        model->row = (model->row + (key == InputKeyUp ? rows - 1 : 1)) % rows;
        const bool is_actions = model->row == KEYPAD_ROW_ACTIONS;
        // Keep the cursor over the closest key when the column count changes
        if(is_actions && !was_actions) {
            model->col = model->col <= 2 ? KEYPAD_COL_DELETE : KEYPAD_COL_GENERATE;
        } else if(was_actions && !is_actions) {
            model->col = model->col == KEYPAD_COL_DELETE ? 1 : 3;
        }
    }
}

/** Encode `digits` and show it, or open the matching dialog. */
static void itf_app_generate(ItfApp* app, const char* digits) {
    ItfStatus status = ItfStatusEmpty;

    with_view_model(
        app->barcode_view,
        BarcodeModel * model,
        {
            status = itf_encode(digits, &model->code);
            strlcpy(model->digits, digits, sizeof(model->digits));
        },
        false);

    if(status == ItfStatusOk) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ItfViewBarcode);
    } else {
        with_view_model(
            app->keypad_view,
            KeypadModel * model,
            {
                model->dialog = status == ItfStatusOddLength ? KeypadDialogOdd : KeypadDialogEmpty;
            },
            true);
    }
}

/** OK on the keypad or on a dialog. Returns true if `digits` must be generated. */
static bool keypad_press_ok(KeypadModel* model) {
    size_t length = strlen(model->digits);

    if(model->dialog != KeypadDialogNone) {
        bool prepend = model->dialog == KeypadDialogOdd && length < ITF_MAX_DIGITS;
        if(prepend) {
            memmove(model->digits + 1, model->digits, length + 1);
            model->digits[0] = '0';
        }
        model->dialog = KeypadDialogNone;
        return prepend;
    }

    if(model->row == KEYPAD_ROW_ACTIONS) {
        if(model->col == KEYPAD_COL_GENERATE) return true;
        if(length > 0) model->digits[length - 1] = '\0';
        return false;
    }

    if(length >= ITF_MAX_DIGITS) return false;
    model->digits[length] = keypad_digits[model->row][model->col];
    model->digits[length + 1] = '\0';
    return length + 1 == ITF_MAX_DIGITS;
}

static bool keypad_input_callback(InputEvent* event, void* context) {
    ItfApp* app = context;
    const bool is_short = event->type == InputTypeShort;
    const bool is_long = event->type == InputTypeLong;
    const bool is_repeat = event->type == InputTypeRepeat;

    if(!is_short && !is_long && !is_repeat) return false;

    bool generate = false;
    bool exit = false;
    char digits[ITF_MAX_DIGITS + 1] = {0};

    with_view_model(
        app->keypad_view,
        KeypadModel * model,
        {
            const bool in_dialog = model->dialog != KeypadDialogNone;
            if(event->key == InputKeyBack) {
                if(is_short && in_dialog) {
                    model->dialog = KeypadDialogNone;
                } else if(is_short) {
                    exit = true;
                } else if(is_long && !in_dialog) {
                    model->digits[0] = '\0';
                }
            } else if(event->key == InputKeyOk) {
                if(is_short) generate = keypad_press_ok(model);
            } else if(!in_dialog && (is_short || is_repeat)) {
                keypad_move(model, event->key);
            }
            strlcpy(digits, model->digits, sizeof(digits));
        },
        true);

    // The model must be unlocked before switching views
    if(generate) itf_app_generate(app, digits);
    if(exit) view_dispatcher_stop(app->view_dispatcher);
    return true;
}

/* Barcode view */

static void barcode_draw_callback(Canvas* canvas, void* context) {
    const BarcodeModel* model = context;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    const size_t narrow = itf_narrow_px(&model->code, SCREEN_WIDTH);
    int32_t x = (SCREEN_WIDTH - model->code.width * narrow) / 2;
    for(size_t i = 0; i < model->code.count; i++) {
        const size_t width = model->code.elements[i] * narrow;
        if(i % 2 == 0) canvas_draw_box(canvas, x, BARCODE_TOP, width, BARCODE_HEIGHT);
        x += width;
    }

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, SCREEN_WIDTH / 2, 63, AlignCenter, AlignBottom, model->digits);
}

static bool barcode_input_callback(InputEvent* event, void* context) {
    ItfApp* app = context;
    if(event->key != InputKeyBack) return false;
    if(event->type == InputTypeShort) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ItfViewKeypad);
    }
    return true;
}

static void barcode_enter_callback(void* context) {
    ItfApp* app = context;
    notification_message(app->notifications, &sequence_display_backlight_enforce_on);
}

static void barcode_exit_callback(void* context) {
    ItfApp* app = context;
    notification_message(app->notifications, &sequence_display_backlight_enforce_auto);
}

/* App */

static ItfApp* itf_app_alloc(void) {
    ItfApp* app = malloc(sizeof(ItfApp));
    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    // malloc zeroes memory on Flipper, so both models start empty
    app->keypad_view = view_alloc();
    view_allocate_model(app->keypad_view, ViewModelTypeLocking, sizeof(KeypadModel));
    view_set_context(app->keypad_view, app);
    view_set_draw_callback(app->keypad_view, keypad_draw_callback);
    view_set_input_callback(app->keypad_view, keypad_input_callback);

    app->barcode_view = view_alloc();
    view_allocate_model(app->barcode_view, ViewModelTypeLocking, sizeof(BarcodeModel));
    view_set_context(app->barcode_view, app);
    view_set_draw_callback(app->barcode_view, barcode_draw_callback);
    view_set_input_callback(app->barcode_view, barcode_input_callback);
    view_set_enter_callback(app->barcode_view, barcode_enter_callback);
    view_set_exit_callback(app->barcode_view, barcode_exit_callback);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_add_view(app->view_dispatcher, ItfViewKeypad, app->keypad_view);
    view_dispatcher_add_view(app->view_dispatcher, ItfViewBarcode, app->barcode_view);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    return app;
}

static void itf_app_free(ItfApp* app) {
    view_dispatcher_remove_view(app->view_dispatcher, ItfViewKeypad);
    view_dispatcher_remove_view(app->view_dispatcher, ItfViewBarcode);
    view_dispatcher_free(app->view_dispatcher);
    view_free(app->keypad_view);
    view_free(app->barcode_view);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t itf_barcode_app(void* p) {
    UNUSED(p);
    ItfApp* app = itf_app_alloc();
    view_dispatcher_switch_to_view(app->view_dispatcher, ItfViewKeypad);
    view_dispatcher_run(app->view_dispatcher);
    itf_app_free(app);
    return 0;
}
