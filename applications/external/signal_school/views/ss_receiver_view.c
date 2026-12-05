#include "ss_receiver_view.h"

#include <furi.h>
#include <gui/elements.h>

#include "../core/ss_format.h"
#include "ss_draw.h"

#define DOOR_X          4
#define DOOR_Y          1
#define DOOR_WIDTH      26
#define DOOR_HEIGHT     38
#define DOOR_SWING      10 /* how far the open door's edge reaches into the room */
#define DOOR_SLANT      5
#define KNOB_RADIUS     1
#define FLOOR_RIGHT     36
#define FREQUENCY_Y     49
#define TEXT_X          42
#define TITLE_Y         9
#define TEXT_Y          21
#define TEXT_LINE_H     10
#define FREQUENCY_CHARS 6 /* "433.92", the unit does not fit under the door */

struct SsReceiverView {
    View* view;
    SsReceiverViewCallback callback;
    void* context;
};

typedef struct {
    uint32_t frequency_hz;
    SsReceiverViewState state;
} SsReceiverViewModel;

static void draw_closed_door(Canvas* canvas) {
    canvas_draw_box(canvas, DOOR_X + 2, DOOR_Y + 2, DOOR_WIDTH - 4, DOOR_HEIGHT - 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_disc(canvas, DOOR_X + DOOR_WIDTH - 7, DOOR_Y + DOOR_HEIGHT / 2 + 1, KNOB_RADIUS);
    canvas_set_color(canvas, ColorBlack);
}

/* Seen from the front, a door swung inward is a narrow slanted panel. */
static void draw_open_door(Canvas* canvas) {
    const int32_t hinge = DOOR_X + 2;
    const int32_t bottom = DOOR_Y + DOOR_HEIGHT - 1;
    for(int32_t i = 0; i < DOOR_SWING; i++) {
        const int32_t slant = i * DOOR_SLANT / DOOR_SWING;
        canvas_draw_line(canvas, hinge + i, DOOR_Y + 2 + slant, hinge + i, bottom - slant);
    }
}

static void draw_door(Canvas* canvas, bool is_open) {
    const int32_t floor_y = DOOR_Y + DOOR_HEIGHT;
    canvas_draw_frame(canvas, DOOR_X, DOOR_Y, DOOR_WIDTH, DOOR_HEIGHT + 1);
    canvas_draw_line(canvas, 0, floor_y, FLOOR_RIGHT, floor_y);
    if(is_open) {
        draw_open_door(canvas);
    } else {
        draw_closed_door(canvas);
    }
}

static void draw_frequency(Canvas* canvas, uint32_t frequency_hz) {
    char text[16];
    if(frequency_hz == 0) {
        strlcpy(text, "no radio", sizeof(text));
    } else {
        ss_format_frequency(frequency_hz, text, sizeof(text));
        text[FREQUENCY_CHARS] = '\0';
    }
    canvas_draw_str(canvas, 1, FREQUENCY_Y, text);
}

static void draw_buttons(Canvas* canvas, const SsReceiverViewState* state) {
    if(!state->is_paired) {
        elements_button_left(canvas, "Light");
        elements_button_right(canvas, "Gate");
        return;
    }
    elements_button_left(canvas, "Unpair");
    elements_button_center(canvas, "Copy");
    if(state->is_demo) elements_button_right(canvas, "Press");
}

static void receiver_view_draw(Canvas* canvas, void* _model) {
    const SsReceiverViewModel* model = _model;
    const SsReceiverViewState* state = &model->state;
    if(!state->title) return;

    draw_door(canvas, state->is_door_open);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, TEXT_X, TITLE_Y, state->title);
    canvas_set_font(canvas, FontSecondary);
    ss_draw_lines(canvas, TEXT_X, TEXT_Y, TEXT_LINE_H, state->text);
    draw_frequency(canvas, model->frequency_hz);
    draw_buttons(canvas, state);
}

static bool receiver_view_input(InputEvent* event, void* context) {
    SsReceiverView* receiver_view = context;
    if(event->type != InputTypeShort) return false;

    switch(event->key) {
    case InputKeyLeft:
        receiver_view->callback(SsEventReceiverLeft, receiver_view->context);
        return true;
    case InputKeyRight:
        receiver_view->callback(SsEventReceiverRight, receiver_view->context);
        return true;
    case InputKeyOk:
        receiver_view->callback(SsEventReceiverCopy, receiver_view->context);
        return true;
    default:
        return false;
    }
}

SsReceiverView* ss_receiver_view_alloc(SsReceiverViewCallback callback, void* context) {
    SsReceiverView* receiver_view = malloc(sizeof(SsReceiverView));
    receiver_view->callback = callback;
    receiver_view->context = context;
    receiver_view->view = view_alloc();
    view_allocate_model(receiver_view->view, ViewModelTypeLocking, sizeof(SsReceiverViewModel));
    view_set_context(receiver_view->view, receiver_view);
    view_set_draw_callback(receiver_view->view, receiver_view_draw);
    view_set_input_callback(receiver_view->view, receiver_view_input);
    return receiver_view;
}

void ss_receiver_view_free(SsReceiverView* receiver_view) {
    view_free(receiver_view->view);
    free(receiver_view);
}

View* ss_receiver_view_get_view(SsReceiverView* receiver_view) {
    return receiver_view->view;
}

void ss_receiver_view_set_frequency(SsReceiverView* receiver_view, uint32_t frequency_hz) {
    with_view_model(
        receiver_view->view,
        SsReceiverViewModel * model,
        { model->frequency_hz = frequency_hz; },
        true);
}

void ss_receiver_view_set_state(SsReceiverView* receiver_view, const SsReceiverViewState* state) {
    with_view_model(
        receiver_view->view, SsReceiverViewModel * model, { model->state = *state; }, true);
}

void ss_receiver_view_close_door(SsReceiverView* receiver_view) {
    with_view_model(
        receiver_view->view,
        SsReceiverViewModel * model,
        { model->state.is_door_open = false; },
        true);
}
