// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_keyboard.h"
#include "mt_view_header.h"

#define MT_KB_DELETE '\b'
#define MT_KB_SAVE   '\r'
#define MT_KB_ROWS   3
#define MT_KB_KEY_W  9 // a key; delete and save are wider
#define MT_KB_DEL_W  15
#define MT_KB_SAVE_W 23
#define MT_KB_TOP    27 // the first row of keys
#define MT_KB_ROW_H  12
#define MT_KB_BOX_Y  14 // the text's box
#define MT_KB_BOX_H  12

// The firmware keyboard's rows.
static const char* const mt_kb_rows[MT_KB_ROWS] = {
    "qwertyuiop0123",
    "asdfghjkl\b456",
    "zxcvbnm\r789_",
};

struct MtKeyboard {
    View* view;
    MtKeyboardCallback callback;
    void* context;
};

typedef struct {
    char title[32];
    char* buffer;
    size_t size;
    bool clear_default;
    uint8_t row;
    uint8_t col;
} MtKeyboardModel;

static uint8_t mt_kb_key_width(char c) {
    return c == MT_KB_DELETE ? MT_KB_DEL_W : c == MT_KB_SAVE ? MT_KB_SAVE_W : MT_KB_KEY_W;
}

// A key's left edge in its row.
static int32_t mt_kb_key_x(uint8_t row, uint8_t col) {
    int32_t x = 1;
    for(uint8_t i = 0; i < col; i++)
        x += mt_kb_key_width(mt_kb_rows[row][i]);
    return x;
}

static void mt_kb_draw_key(Canvas* canvas, uint8_t row, uint8_t col, bool selected) {
    char c = mt_kb_rows[row][col];
    int32_t x = mt_kb_key_x(row, col);
    int32_t y = MT_KB_TOP + row * MT_KB_ROW_H;
    int32_t w = mt_kb_key_width(c);
    if(selected) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rbox(canvas, x, y, w, MT_KB_ROW_H - 1, 1);
        canvas_set_color(canvas, ColorWhite);
    }
    if(c == MT_KB_DELETE) {
        // A left arrow.
        int32_t cy = y + 5;
        canvas_draw_line(canvas, x + 3, cy, x + w - 3, cy);
        canvas_draw_line(canvas, x + 3, cy, x + 6, cy - 3);
        canvas_draw_line(canvas, x + 3, cy, x + 6, cy + 3);
    } else if(c == MT_KB_SAVE) {
        canvas_draw_str_aligned(canvas, x + w / 2, y + 9, AlignCenter, AlignBottom, "save");
    } else {
        char s[2] = {c, '\0'};
        canvas_draw_str_aligned(canvas, x + w / 2, y + 9, AlignCenter, AlignBottom, s);
    }
    canvas_set_color(canvas, ColorBlack);
}

static void mt_keyboard_draw(Canvas* canvas, void* _model) {
    MtKeyboardModel* vm = _model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    mt_view_header_draw(canvas, vm->title, NULL);

    // The text: its end, as much as fits, and the cursor after it.
    canvas_draw_frame(canvas, 0, MT_KB_BOX_Y, 128, MT_KB_BOX_H);
    canvas_set_font(canvas, FontSecondary);
    const char* text = vm->buffer ? vm->buffer : "";
    while(*text && canvas_string_width(canvas, text) > 120)
        text++;
    canvas_draw_str(canvas, 2, MT_KB_BOX_Y + 9, text);
    int32_t cx = 3 + (int32_t)canvas_string_width(canvas, text);
    canvas_draw_line(canvas, cx, MT_KB_BOX_Y + 2, cx, MT_KB_BOX_Y + MT_KB_BOX_H - 3);

    canvas_set_font(canvas, FontKeyboard);
    for(uint8_t row = 0; row < MT_KB_ROWS; row++) {
        for(uint8_t col = 0; mt_kb_rows[row][col]; col++) {
            mt_kb_draw_key(canvas, row, col, row == vm->row && col == vm->col);
        }
    }
}

// The key in another row nearest below or above the one at (row, col).
static uint8_t mt_kb_nearest(uint8_t from_row, uint8_t from_col, uint8_t to_row) {
    int32_t center =
        mt_kb_key_x(from_row, from_col) + mt_kb_key_width(mt_kb_rows[from_row][from_col]) / 2;
    uint8_t best = 0;
    int32_t best_d = INT32_MAX;
    for(uint8_t col = 0; mt_kb_rows[to_row][col]; col++) {
        int32_t c = mt_kb_key_x(to_row, col) + mt_kb_key_width(mt_kb_rows[to_row][col]) / 2;
        int32_t d = c > center ? c - center : center - c;
        if(d < best_d) {
            best_d = d;
            best = col;
        }
    }
    return best;
}

static bool mt_keyboard_input(InputEvent* event, void* context) {
    MtKeyboard* keyboard = context;
    if(event->key == InputKeyBack) return false;
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;
    bool save = false;
    with_view_model(
        keyboard->view,
        MtKeyboardModel * vm,
        {
            uint8_t len = (uint8_t)strlen(mt_kb_rows[vm->row]);
            if(step && event->key == InputKeyLeft) {
                vm->col = (uint8_t)((vm->col + len - 1) % len);
            } else if(step && event->key == InputKeyRight) {
                vm->col = (uint8_t)((vm->col + 1) % len);
            } else if(step && event->key == InputKeyUp && vm->row > 0) {
                vm->col = mt_kb_nearest(vm->row, vm->col, vm->row - 1);
                vm->row--;
            } else if(step && event->key == InputKeyDown && vm->row + 1 < MT_KB_ROWS) {
                vm->col = mt_kb_nearest(vm->row, vm->col, vm->row + 1);
                vm->row++;
            } else if(
                event->key == InputKeyOk &&
                (event->type == InputTypeShort || event->type == InputTypeLong) && vm->buffer) {
                char c = mt_kb_rows[vm->row][vm->col];
                if(c == MT_KB_SAVE) {
                    save = true;
                } else {
                    if(vm->clear_default) {
                        vm->buffer[0] = '\0';
                        vm->clear_default = false;
                    }
                    size_t n = strlen(vm->buffer);
                    if(c == MT_KB_DELETE) {
                        // A held delete clears it all.
                        if(event->type == InputTypeLong) {
                            vm->buffer[0] = '\0';
                        } else if(n) {
                            vm->buffer[n - 1] = '\0';
                        }
                    } else if(n + 1 < vm->size) {
                        if(event->type == InputTypeLong && c >= 'a' && c <= 'z') c -= 'a' - 'A';
                        vm->buffer[n] = c;
                        vm->buffer[n + 1] = '\0';
                    }
                }
            }
        },
        true);
    if(save && keyboard->callback) keyboard->callback(keyboard->context);
    return true;
}

MtKeyboard* mt_keyboard_alloc(void) {
    MtKeyboard* keyboard = malloc(sizeof(MtKeyboard));
    memset(keyboard, 0, sizeof(MtKeyboard));
    keyboard->view = view_alloc();
    view_set_context(keyboard->view, keyboard);
    view_allocate_model(keyboard->view, ViewModelTypeLocking, sizeof(MtKeyboardModel));
    with_view_model(keyboard->view, MtKeyboardModel * vm, { memset(vm, 0, sizeof(*vm)); }, false);
    view_set_draw_callback(keyboard->view, mt_keyboard_draw);
    view_set_input_callback(keyboard->view, mt_keyboard_input);
    return keyboard;
}

void mt_keyboard_free(MtKeyboard* keyboard) {
    furi_check(keyboard);
    view_free(keyboard->view);
    free(keyboard);
}

View* mt_keyboard_get_view(MtKeyboard* keyboard) {
    return keyboard->view;
}

void mt_keyboard_set_header(MtKeyboard* keyboard, const char* title) {
    with_view_model(
        keyboard->view,
        MtKeyboardModel * vm,
        {
            strlcpy(vm->title, title, sizeof(vm->title));
            vm->row = 0;
            vm->col = 0;
        },
        true);
}

void mt_keyboard_set_result_callback(
    MtKeyboard* keyboard,
    MtKeyboardCallback callback,
    void* context,
    char* buffer,
    size_t size,
    bool clear_default) {
    keyboard->callback = callback;
    keyboard->context = context;
    with_view_model(
        keyboard->view,
        MtKeyboardModel * vm,
        {
            vm->buffer = buffer;
            vm->size = size;
            vm->clear_default = clear_default && buffer && buffer[0];
        },
        true);
}
