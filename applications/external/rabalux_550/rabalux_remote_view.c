#include "rabalux_remote_view.h"
#include "rabalux_proto.h"

#include <furi.h>
#include <gui/canvas.h>

// Neighbouring cells share a border: 3 * 21 + 1 = 64 wide, 15 + 7 * 16 + 1 = 128 high
#define CELL_W  22
#define CELL_H  17
#define PITCH_X (CELL_W - 1)
#define PITCH_Y (CELL_H - 1)
#define GRID_Y  15

struct RabaluxRemoteView {
    View* view;
    RabaluxRemoteViewCallback callback;
    void* context;
};

typedef struct {
    uint8_t selected;
    bool sending;
    RabaluxState state;
} RemoteModel;

// NULL = drawn as a symbol
static const char* const labels[RABALUX_BUTTON_COUNT] = {
    "ON",  NULL,  "OFF", //
    NULL,  "M+",  NULL, //
    "S+",  "AUT", "S-", //
    "PNK", "M-",  "PUR", //
    "RED", "GRN", "DBL", //
    "ORG", "LGR", "BLU", //
    "WHT", "YEL", "LBL",
};

static void draw_note(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_box(canvas, x + 2, y, 7, 2);
    canvas_draw_line(canvas, x + 2, y, x + 2, y + 7);
    canvas_draw_line(canvas, x + 8, y, x + 8, y + 7);
    canvas_draw_box(canvas, x, y + 6, 3, 3);
    canvas_draw_box(canvas, x + 6, y + 6, 3, 3);
}

static void draw_dim(Canvas* canvas, int32_t x, int32_t y, bool plus) {
    // Sun
    canvas_draw_box(canvas, x + 3, y + 3, 3, 3);
    canvas_draw_dot(canvas, x + 4, y);
    canvas_draw_dot(canvas, x + 4, y + 8);
    canvas_draw_dot(canvas, x, y + 4);
    canvas_draw_dot(canvas, x + 8, y + 4);
    canvas_draw_dot(canvas, x + 1, y + 1);
    canvas_draw_dot(canvas, x + 7, y + 1);
    canvas_draw_dot(canvas, x + 1, y + 7);
    canvas_draw_dot(canvas, x + 7, y + 7);
    // Plus or minus
    canvas_draw_line(canvas, x + 11, y + 4, x + 15, y + 4);
    if(plus) canvas_draw_line(canvas, x + 13, y + 2, x + 13, y + 6);
}

static void remote_draw(Canvas* canvas, void* model_ptr) {
    const RemoteModel* model = model_ptr;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    // Full name of the selected button and the estimate, inverted while sending
    if(model->sending) {
        canvas_draw_box(canvas, 0, 0, 64, 13);
        canvas_set_color(canvas, ColorWhite);
    }
    char title[20];
    rabalux_state_title(&model->state, model->selected, title, sizeof(title));
    canvas_draw_str_aligned(canvas, 32, 7, AlignCenter, AlignCenter, title);
    canvas_set_color(canvas, ColorBlack);

    for(uint8_t i = 0; i < RABALUX_BUTTON_COUNT; i++) {
        const int32_t x = (i % RABALUX_COLS) * PITCH_X;
        const int32_t y = GRID_Y + (i / RABALUX_COLS) * PITCH_Y;
        if(i == model->selected) {
            canvas_draw_box(canvas, x, y, CELL_W, CELL_H);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_draw_frame(canvas, x, y, CELL_W, CELL_H);
        }
        if(labels[i]) {
            canvas_draw_str_aligned(
                canvas, x + CELL_W / 2, y + CELL_H / 2, AlignCenter, AlignCenter, labels[i]);
        } else if(i == 1) {
            draw_note(canvas, x + 6, y + 4);
        } else {
            draw_dim(canvas, x + 3, y + 4, i == 5);
        }
        canvas_set_color(canvas, ColorBlack);
    }
}

static void remote_move(RabaluxRemoteView* remote, InputKey key) {
    with_view_model(
        remote->view,
        RemoteModel * model,
        {
            uint8_t col = model->selected % RABALUX_COLS;
            uint8_t row = model->selected / RABALUX_COLS;
            if(key == InputKeyUp) row = (row + RABALUX_ROWS - 1) % RABALUX_ROWS;
            if(key == InputKeyDown) row = (row + 1) % RABALUX_ROWS;
            if(key == InputKeyLeft) col = (col + RABALUX_COLS - 1) % RABALUX_COLS;
            if(key == InputKeyRight) col = (col + 1) % RABALUX_COLS;
            model->selected = row * RABALUX_COLS + col;
        },
        true);
}

static bool remote_input(InputEvent* event, void* context) {
    RabaluxRemoteView* remote = context;
    if(event->key == InputKeyBack) return false;

    if(event->key == InputKeyOk) {
        // React to the press itself, so that taps and holds both work
        if(event->type == InputTypePress && remote->callback) {
            remote->callback(remote->context, rabalux_remote_view_get_selected(remote));
        }
    } else if(event->type == InputTypePress || event->type == InputTypeRepeat) {
        remote_move(remote, event->key);
    }
    return true;
}

RabaluxRemoteView* rabalux_remote_view_alloc(void) {
    RabaluxRemoteView* remote = malloc(sizeof(RabaluxRemoteView));
    remote->view = view_alloc();
    view_set_context(remote->view, remote);
    view_allocate_model(remote->view, ViewModelTypeLocking, sizeof(RemoteModel));
    view_set_orientation(remote->view, ViewOrientationVertical);
    view_set_draw_callback(remote->view, remote_draw);
    view_set_input_callback(remote->view, remote_input);
    return remote;
}

void rabalux_remote_view_free(RabaluxRemoteView* remote) {
    view_free(remote->view);
    free(remote);
}

View* rabalux_remote_view_get_view(RabaluxRemoteView* remote) {
    return remote->view;
}

void rabalux_remote_view_set_callback(
    RabaluxRemoteView* remote,
    RabaluxRemoteViewCallback callback,
    void* context) {
    remote->callback = callback;
    remote->context = context;
}

void rabalux_remote_view_set_selected(RabaluxRemoteView* remote, uint8_t index) {
    with_view_model(
        remote->view,
        RemoteModel * model,
        { model->selected = index < RABALUX_BUTTON_COUNT ? index : 0; },
        true);
}

uint8_t rabalux_remote_view_get_selected(RabaluxRemoteView* remote) {
    uint8_t selected = 0;
    with_view_model(remote->view, RemoteModel * model, { selected = model->selected; }, false);
    return selected;
}

void rabalux_remote_view_set_state(RabaluxRemoteView* remote, const RabaluxState* state) {
    with_view_model(remote->view, RemoteModel * model, { model->state = *state; }, true);
}

void rabalux_remote_view_set_sending(RabaluxRemoteView* remote, bool sending) {
    with_view_model(remote->view, RemoteModel * model, { model->sending = sending; }, true);
}
