#include "irs_tv_view.h"

#include <furi.h>

#include "irs_draw.h"

#define TV_X             1
#define TV_Y             1
#define TV_WIDTH         50
#define TV_HEIGHT        28
#define TV_CORNER        3
#define SCREEN_X         3
#define SCREEN_Y         3
#define SCREEN_WIDTH     46
#define SCREEN_HEIGHT    24
#define CHANNEL_X        (SCREEN_X + SCREEN_WIDTH / 2)
#define CHANNEL_Y        19 /* baseline of the big digits */
#define VOLUME_X         5
#define VOLUME_Y         21
#define VOLUME_HEIGHT    4
#define VOLUME_STEP_PX   2 /* 20 steps fill 40 px */
#define STAND_X          21
#define STAND_Y          (TV_Y + TV_HEIGHT)
#define STAND_WIDTH      10
#define STAND_HEIGHT     2
#define BASE_LEFT        16
#define BASE_RIGHT       35
#define BASE_Y           31
/* "Soundbar remote", the widest side text, is 72 px of FontSecondary ink: from
 * here it ends at column 125, clear of the 128 px edge. */
#define SIDE_X           54
#define TITLE_Y          10
#define REMOTE_Y         21
#define BUTTON_Y         31
#define MESSAGE_Y        42
#define MESSAGE_LINE_H   10
#define CHANNEL_TEXT_MAX 4
#define BUTTON_TEXT_MAX  24

struct IrsTvView {
    View* view;
    IrsTvViewCallback callback;
    void* context;
};

typedef struct {
    IrsTvViewState state;
} IrsTvViewModel;

static void draw_volume(Canvas* canvas, uint8_t volume) {
    const uint8_t inner_width = IRS_TV_VOLUME_MAX * VOLUME_STEP_PX;
    canvas_draw_frame(canvas, VOLUME_X, VOLUME_Y, inner_width + 2, VOLUME_HEIGHT);
    canvas_draw_box(
        canvas, VOLUME_X + 1, VOLUME_Y + 1, volume * VOLUME_STEP_PX, VOLUME_HEIGHT - 2);
}

static void draw_picture(Canvas* canvas, const IrsTvViewState* state) {
    char channel[CHANNEL_TEXT_MAX];
    snprintf(channel, sizeof(channel), "%u", (unsigned)state->channel);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, CHANNEL_X, CHANNEL_Y, AlignCenter, AlignBottom, channel);
    draw_volume(canvas, state->volume);
}

/* A dark screen while off, and while the TV is still pairing or learning. */
static void draw_tv(Canvas* canvas, const IrsTvViewState* state) {
    canvas_draw_rframe(canvas, TV_X, TV_Y, TV_WIDTH, TV_HEIGHT, TV_CORNER);
    canvas_draw_box(canvas, STAND_X, STAND_Y, STAND_WIDTH, STAND_HEIGHT);
    canvas_draw_line(canvas, BASE_LEFT, BASE_Y, BASE_RIGHT, BASE_Y);
    if(state->stage == IrsTvStageWatch && state->is_on) {
        canvas_draw_frame(canvas, SCREEN_X, SCREEN_Y, SCREEN_WIDTH, SCREEN_HEIGHT);
        draw_picture(canvas, state);
    } else {
        canvas_draw_box(canvas, SCREEN_X, SCREEN_Y, SCREEN_WIDTH, SCREEN_HEIGHT);
    }
}

static void draw_demo_remote(Canvas* canvas, const IrsTvViewState* state) {
    char button[BUTTON_TEXT_MAX];
    snprintf(button, sizeof(button), "OK: %s", state->button_name);
    canvas_draw_str(canvas, SIDE_X, REMOTE_Y, state->remote_name);
    canvas_draw_str(canvas, SIDE_X, BUTTON_Y, button);
}

static void tv_view_draw(Canvas* canvas, void* _model) {
    const IrsTvViewModel* model = _model;
    const IrsTvViewState* state = &model->state;
    if(!state->title) return;

    draw_tv(canvas, state);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, SIDE_X, TITLE_Y, state->title);
    canvas_set_font(canvas, FontSecondary);
    draw_demo_remote(canvas, state);
    irs_draw_lines(canvas, 1, MESSAGE_Y, MESSAGE_LINE_H, state->text);
}

static IrsEvent short_press_event(InputKey key) {
    switch(key) {
    case InputKeyLeft:
        return IrsEventTvPreviousRemote;
    case InputKeyRight:
        return IrsEventTvNextRemote;
    case InputKeyUp:
        return IrsEventTvPreviousButton;
    case InputKeyDown:
        return IrsEventTvNextButton;
    default:
        return IrsEventTvPress;
    }
}

static bool tv_view_input(InputEvent* event, void* context) {
    IrsTvView* tv_view = context;
    if(event->key == InputKeyBack) {
        if(event->type != InputTypeLong) return false;
        tv_view->callback(IrsEventTvUnpair, tv_view->context);
        return true;
    }
    if(event->key == InputKeyOk && event->type == InputTypeLong) {
        tv_view->callback(IrsEventTvHold, tv_view->context);
        return true;
    }
    if(event->type != InputTypeShort) return false;
    tv_view->callback(short_press_event(event->key), tv_view->context);
    return true;
}

IrsTvView* irs_tv_view_alloc(IrsTvViewCallback callback, void* context) {
    IrsTvView* tv_view = malloc(sizeof(IrsTvView));
    tv_view->callback = callback;
    tv_view->context = context;
    tv_view->view = view_alloc();
    view_allocate_model(tv_view->view, ViewModelTypeLocking, sizeof(IrsTvViewModel));
    view_set_context(tv_view->view, tv_view);
    view_set_draw_callback(tv_view->view, tv_view_draw);
    view_set_input_callback(tv_view->view, tv_view_input);
    return tv_view;
}

void irs_tv_view_free(IrsTvView* tv_view) {
    view_free(tv_view->view);
    free(tv_view);
}

View* irs_tv_view_get_view(IrsTvView* tv_view) {
    return tv_view->view;
}

void irs_tv_view_set_state(IrsTvView* tv_view, const IrsTvViewState* state) {
    with_view_model(tv_view->view, IrsTvViewModel * model, { model->state = *state; }, true);
}

void irs_tv_view_set_remote(IrsTvView* tv_view, const char* remote_name, const char* button_name) {
    with_view_model(
        tv_view->view,
        IrsTvViewModel * model,
        {
            model->state.remote_name = remote_name;
            model->state.button_name = button_name;
        },
        true);
}
