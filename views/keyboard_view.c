#include "keyboard_view.h"

#include <furi.h>
#include <gui/elements.h>

#include <ctype.h>
#include <string.h>

/*
 * Layout (128x64):
 *   Message to all:                    header
 *   +--------------------------------+
 *   |hello there|                    |  text (scrolls to show the end)
 *   +--------------------------------+
 *    q  w  e  r  t  y  u  i  o  p      3 rows of characters
 *     a  s  d  f  g  h  j  k  l
 *    z  x  c  v  b  n  m  ,  .  ?
 *   [Aa][#1][  space  ][Del][Send]     function row
 *
 * The #1 key swaps the character rows for digits and symbols.
 */

#define HEADER_BASELINE (8)
#define BOX_TOP         (10)
#define BOX_HEIGHT      (13)
#define TEXT_BASELINE   (20)
#define TEXT_LEFT       (3)
#define TEXT_MAX_WIDTH  (120)
#define KEYS_TOP        (24)
#define KEY_HEIGHT      (10)
#define KEY_WIDTH       (12)
#define CHAR_ROWS       (3)
#define ROWS            (CHAR_ROWS + 1)
#define FN_ROW          (CHAR_ROWS)

typedef enum {
    PageLetters,
    PageSymbols,
} Page;

typedef enum {
    ShiftOff,
    ShiftOnce, /* the next letter only */
    ShiftLock,
} Shift;

typedef enum {
    FnShift,
    FnPage,
    FnSpace,
    FnDelete,
    FnSend,
    FnCount,
} FnKey;

static const char* const rows[2][CHAR_ROWS] = {
    [PageLetters] = {"qwertyuiop", "asdfghjkl", "zxcvbnm,.?"},
    [PageSymbols] = {"1234567890", "!@#$%&*()_", "-+=/:;'\"<>"},
};

static const struct {
    uint8_t x;
    uint8_t width;
} fn_keys[FnCount] = {
    [FnShift] = {0, 20},
    [FnPage] = {20, 18},
    [FnSpace] = {38, 46},
    [FnDelete] = {84, 20},
    [FnSend] = {104, 24},
};

struct KeyboardView {
    View* view;
    KeyboardViewCallback callback;
    void* context;
};

typedef struct {
    char header[32];
    char* buffer;
    size_t buffer_size;
    uint8_t row;
    uint8_t col;
    Page page;
    Shift shift;
} KeyboardModel;

static uint8_t row_length(const KeyboardModel* model, uint8_t row) {
    if(row == FN_ROW) return FnCount;
    return strlen(rows[model->page][row]);
}

static void
    key_geometry(const KeyboardModel* model, uint8_t row, uint8_t col, uint8_t* x, uint8_t* w) {
    if(row == FN_ROW) {
        *x = fn_keys[col].x;
        *w = fn_keys[col].width;
    } else {
        uint8_t count = row_length(model, row);
        *x = (128 - count * KEY_WIDTH) / 2 + col * KEY_WIDTH;
        *w = KEY_WIDTH;
    }
}

static char key_char(const KeyboardModel* model, uint8_t row, uint8_t col) {
    char c = rows[model->page][row][col];
    if(model->shift != ShiftOff && islower((unsigned char)c)) c = toupper((unsigned char)c);
    return c;
}

static void draw_key_label(Canvas* canvas, uint8_t x, uint8_t w, uint8_t top, const char* label) {
    canvas_draw_str_aligned(
        canvas, x + w / 2, top + KEY_HEIGHT / 2, AlignCenter, AlignCenter, label);
}

static void draw_text_box(Canvas* canvas, const KeyboardModel* model) {
    canvas_draw_rframe(canvas, 0, BOX_TOP, 128, BOX_HEIGHT, 2);
    canvas_set_font(canvas, FontSecondary);

    // Show as much of the end of the text as fits, leaving room for the cursor
    const char* text = model->buffer;
    size_t len = strlen(text);
    size_t start = len;
    uint16_t width = 0;
    while(start > 0) {
        uint16_t glyph = canvas_glyph_width(canvas, (uint8_t)text[start - 1]);
        if(width + glyph > TEXT_MAX_WIDTH - 3) break;
        width += glyph;
        start--;
    }
    canvas_draw_str(canvas, TEXT_LEFT, TEXT_BASELINE, text + start);
    canvas_draw_line(
        canvas, TEXT_LEFT + width, BOX_TOP + 2, TEXT_LEFT + width, BOX_TOP + BOX_HEIGHT - 3);
}

static void keyboard_view_draw(Canvas* canvas, void* _model) {
    KeyboardModel* model = _model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(!model->buffer) return;

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, HEADER_BASELINE, model->header);

    // Characters left, right aligned in the header
    char count[8];
    snprintf(
        count, sizeof(count), "%u", (unsigned)(model->buffer_size - 1 - strlen(model->buffer)));
    canvas_draw_str_aligned(canvas, 126, HEADER_BASELINE, AlignRight, AlignBottom, count);

    draw_text_box(canvas, model);

    for(uint8_t row = 0; row < ROWS; row++) {
        uint8_t top = KEYS_TOP + row * KEY_HEIGHT;
        canvas_set_font(canvas, row == FN_ROW ? FontSecondary : FontKeyboard);
        for(uint8_t col = 0; col < row_length(model, row); col++) {
            uint8_t x, w;
            key_geometry(model, row, col, &x, &w);
            bool selected = (row == model->row && col == model->col);
            if(selected) {
                canvas_draw_rbox(canvas, x, top, w, KEY_HEIGHT, 2);
                canvas_set_color(canvas, ColorWhite);
            }

            if(row != FN_ROW) {
                char label[2] = {key_char(model, row, col), '\0'};
                draw_key_label(canvas, x, w, top, label);
            } else {
                switch((FnKey)col) {
                case FnShift:
                    draw_key_label(canvas, x, w, top, model->shift == ShiftOff ? "aA" : "Aa");
                    if(model->shift == ShiftLock) {
                        // Caps lock: underline the key
                        canvas_draw_line(
                            canvas, x + 4, top + KEY_HEIGHT - 1, x + w - 5, top + KEY_HEIGHT - 1);
                    }
                    break;
                case FnPage:
                    draw_key_label(canvas, x, w, top, model->page == PageLetters ? "#1" : "ab");
                    break;
                case FnSpace: {
                    // A "space bar" bracket
                    uint8_t y = top + KEY_HEIGHT - 3;
                    canvas_draw_line(canvas, x + 8, y, x + w - 9, y);
                    canvas_draw_line(canvas, x + 8, y - 2, x + 8, y);
                    canvas_draw_line(canvas, x + w - 9, y - 2, x + w - 9, y);
                    break;
                }
                case FnDelete:
                    draw_key_label(canvas, x, w, top, "Del");
                    break;
                case FnSend:
                    draw_key_label(canvas, x, w, top, "Send");
                    break;
                default:
                    break;
                }
            }
            canvas_set_color(canvas, ColorBlack);
        }
    }
}

/* Move to the key in new_row nearest (horizontally) to the current one. */
static void move_vertical(KeyboardModel* model, uint8_t new_row) {
    uint8_t x, w;
    key_geometry(model, model->row, model->col, &x, &w);
    int16_t center = x + w / 2;

    uint8_t best = 0;
    int16_t best_distance = INT16_MAX;
    for(uint8_t col = 0; col < row_length(model, new_row); col++) {
        uint8_t kx, kw;
        key_geometry(model, new_row, col, &kx, &kw);
        int16_t distance;
        if(center < kx) {
            distance = kx - center;
        } else if(center >= kx + kw) {
            distance = center - (kx + kw - 1);
        } else {
            distance = 0;
        }
        if(distance < best_distance) {
            best_distance = distance;
            best = col;
        }
    }
    model->row = new_row;
    model->col = best;
}

static void insert_char(KeyboardModel* model, char c) {
    size_t len = strlen(model->buffer);
    if(len + 1 >= model->buffer_size) return;
    model->buffer[len] = c;
    model->buffer[len + 1] = '\0';
}

static void delete_char(KeyboardModel* model) {
    size_t len = strlen(model->buffer);
    if(len) model->buffer[len - 1] = '\0';
    if(len <= 1 && model->shift == ShiftOff) model->shift = ShiftOnce;
}

/* Type the selected character key. invert: the opposite case (held OK). */
static void type_char(KeyboardModel* model, bool invert) {
    char c = key_char(model, model->row, model->col);
    if(invert && isalpha((unsigned char)c)) {
        c = isupper((unsigned char)c) ? tolower((unsigned char)c) : toupper((unsigned char)c);
    }
    insert_char(model, c);
    if(model->shift == ShiftOnce && isalpha((unsigned char)c)) model->shift = ShiftOff;
}

/* Returns true if Send was pressed with something to send. */
static bool press_key(KeyboardModel* model) {
    if(model->row != FN_ROW) {
        type_char(model, false);
        return false;
    }
    switch((FnKey)model->col) {
    case FnShift:
        model->shift = (model->shift + 1) % 3;
        break;
    case FnPage:
        model->page = model->page == PageLetters ? PageSymbols : PageLetters;
        break;
    case FnSpace:
        insert_char(model, ' ');
        break;
    case FnDelete:
        delete_char(model);
        break;
    case FnSend:
        return model->buffer[0] != '\0';
    default:
        break;
    }
    return false;
}

static bool keyboard_view_input(InputEvent* event, void* context) {
    KeyboardView* keyboard = context;
    if(event->key == InputKeyBack) return false; // leave the editor

    bool send = false;
    bool consumed = false;
    with_view_model(
        keyboard->view,
        KeyboardModel * model,
        {
            bool is_press = event->type == InputTypeShort || event->type == InputTypeRepeat;
            if(model->buffer) switch(event->key) {
                case InputKeyUp:
                    if(is_press) move_vertical(model, model->row == 0 ? ROWS - 1 : model->row - 1);
                    consumed = true;
                    break;
                case InputKeyDown:
                    if(is_press) move_vertical(model, (model->row + 1) % ROWS);
                    consumed = true;
                    break;
                case InputKeyLeft:
                    if(is_press) {
                        uint8_t count = row_length(model, model->row);
                        model->col = model->col == 0 ? count - 1 : model->col - 1;
                    }
                    consumed = true;
                    break;
                case InputKeyRight:
                    if(is_press) model->col = (model->col + 1) % row_length(model, model->row);
                    consumed = true;
                    break;
                case InputKeyOk: {
                    bool on_delete = model->row == FN_ROW && model->col == FnDelete;
                    if(event->type == InputTypeShort) {
                        send = press_key(model);
                    } else if(event->type == InputTypeLong) {
                        // Hold on a letter: opposite case. Hold on Del: keep deleting.
                        if(model->row != FN_ROW) {
                            type_char(model, true);
                        } else if(on_delete) {
                            delete_char(model);
                        }
                    } else if(event->type == InputTypeRepeat && on_delete) {
                        delete_char(model);
                    }
                    consumed = true;
                    break;
                }
                default:
                    break;
                }
        },
        consumed);

    if(send && keyboard->callback) keyboard->callback(keyboard->context);
    return consumed;
}

KeyboardView* keyboard_view_alloc(void) {
    KeyboardView* keyboard = malloc(sizeof(KeyboardView));
    keyboard->callback = NULL;
    keyboard->context = NULL;
    keyboard->view = view_alloc();
    view_set_context(keyboard->view, keyboard);
    view_allocate_model(keyboard->view, ViewModelTypeLocking, sizeof(KeyboardModel));
    view_set_draw_callback(keyboard->view, keyboard_view_draw);
    view_set_input_callback(keyboard->view, keyboard_view_input);
    with_view_model(
        keyboard->view, KeyboardModel * model, { memset(model, 0, sizeof(*model)); }, false);
    return keyboard;
}

void keyboard_view_free(KeyboardView* keyboard) {
    furi_assert(keyboard);
    view_free(keyboard->view);
    free(keyboard);
}

View* keyboard_view_get_view(KeyboardView* keyboard) {
    furi_assert(keyboard);
    return keyboard->view;
}

void keyboard_view_setup(
    KeyboardView* keyboard,
    const char* header,
    char* buffer,
    size_t buffer_size,
    KeyboardViewCallback callback,
    void* context) {
    furi_assert(keyboard);
    furi_assert(buffer);
    furi_assert(buffer_size > 1);
    keyboard->callback = callback;
    keyboard->context = context;
    with_view_model(
        keyboard->view,
        KeyboardModel * model,
        {
            strlcpy(model->header, header, sizeof(model->header));
            model->buffer = buffer;
            model->buffer_size = buffer_size;
            model->row = 0;
            model->col = 0;
            model->page = PageLetters;
            model->shift = buffer[0] ? ShiftOff : ShiftOnce; // capitalise the first letter
        },
        true);
}
