#include "irs_live_view.h"

#include <furi.h>
#include <gui/elements.h>

#include "../core/irs_format.h"
#include "../core/irs_tv.h"
#include "irs_draw.h"

#define SCREEN_CENTER_X 64
#define LINE_LEFT       1
#define LINE_WIDTH_MAX  126
#define PROMPT_Y        12
#define PROMPT_HINT_Y   24
#define LAST_FIRST_Y    38
#define LAST_SECOND_Y   48
#define NOTHING_YET_Y   42
#define TEXT_MAX        48
#define HEX_MAX         12

struct IrsLiveView {
    View* view;
    IrsLiveViewCallback callback;
    void* context;
};

typedef struct {
    bool has_last;
    IrsCode last;
    uint16_t repeat_count;
    uint16_t bit_count; /* for unrecognized signals: what the guess read */
} IrsLiveViewModel;

static void
    draw_fitting(Canvas* canvas, int32_t y, const char* long_text, const char* short_text) {
    irs_draw_fitting(canvas, LINE_LEFT, y, LINE_WIDTH_MAX, long_text, short_text);
}

static void draw_protocol_line(Canvas* canvas, const IrsLiveViewModel* model) {
    char with_repeats[TEXT_MAX];
    char plain[TEXT_MAX];
    snprintf(plain, sizeof(plain), "Last: %s", model->last.protocol);
    if(model->repeat_count == 0) {
        canvas_draw_str(canvas, LINE_LEFT, LAST_FIRST_Y, plain);
        return;
    }
    snprintf(
        with_repeats,
        sizeof(with_repeats),
        "Last: %s, %u repeats",
        model->last.protocol,
        (unsigned)model->repeat_count);
    draw_fitting(canvas, LAST_FIRST_Y, with_repeats, plain);
}

static void draw_fields_line(Canvas* canvas, const IrsLiveViewModel* model) {
    const IrsCode* last = &model->last;
    char text[TEXT_MAX];
    char compact[TEXT_MAX];
    if(!last->is_decoded) {
        if(model->bit_count == 0) {
            canvas_draw_str(canvas, LINE_LEFT, LAST_SECOND_Y, "Its bits could not be read.");
            return;
        }
        snprintf(text, sizeof(text), "%u bits, no protocol matched", (unsigned)model->bit_count);
        snprintf(compact, sizeof(compact), "%u bits, unknown", (unsigned)model->bit_count);
        draw_fitting(canvas, LAST_SECOND_Y, text, compact);
        return;
    }
    char address[HEX_MAX];
    char command[HEX_MAX];
    irs_format_hex(last->address, last->address_bits, address, sizeof(address));
    irs_format_hex(last->command, last->command_bits, command, sizeof(command));
    snprintf(text, sizeof(text), "Address 0x%s, command 0x%s", address, command);
    snprintf(compact, sizeof(compact), "A 0x%s  C 0x%s", address, command);
    draw_fitting(canvas, LAST_SECOND_Y, text, compact);
}

static void live_view_draw(Canvas* canvas, void* _model) {
    const IrsLiveViewModel* model = _model;

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, SCREEN_CENTER_X, PROMPT_Y, AlignCenter, AlignBottom, "Point a remote at me");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, SCREEN_CENTER_X, PROMPT_HINT_Y, AlignCenter, AlignBottom, "and press a button.");

    if(!model->has_last) {
        canvas_draw_str_aligned(
            canvas, SCREEN_CENTER_X, NOTHING_YET_Y, AlignCenter, AlignBottom, "Nothing heard yet.");
        return;
    }
    draw_protocol_line(canvas, model);
    draw_fields_line(canvas, model);
    elements_button_center(canvas, "Card");
}

static bool live_view_input(InputEvent* event, void* context) {
    IrsLiveView* live_view = context;
    if(event->type != InputTypeShort || event->key != InputKeyOk) return false;

    bool has_last = false;
    with_view_model(
        live_view->view, IrsLiveViewModel * model, { has_last = model->has_last; }, false);
    if(has_last) live_view->callback(IrsEventOpenCard, live_view->context);
    return true;
}

IrsLiveView* irs_live_view_alloc(IrsLiveViewCallback callback, void* context) {
    IrsLiveView* live_view = malloc(sizeof(IrsLiveView));
    live_view->callback = callback;
    live_view->context = context;
    live_view->view = view_alloc();
    view_allocate_model(live_view->view, ViewModelTypeLocking, sizeof(IrsLiveViewModel));
    view_set_context(live_view->view, live_view);
    view_set_draw_callback(live_view->view, live_view_draw);
    view_set_input_callback(live_view->view, live_view_input);
    return live_view;
}

void irs_live_view_free(IrsLiveView* live_view) {
    view_free(live_view->view);
    free(live_view);
}

View* irs_live_view_get_view(IrsLiveView* live_view) {
    return live_view->view;
}

void irs_live_view_set_last(IrsLiveView* live_view, const IrsCapture* capture) {
    with_view_model(
        live_view->view,
        IrsLiveViewModel * model,
        {
            model->has_last = capture != NULL;
            if(capture) {
                model->last = irs_code_from_capture(capture);
                model->repeat_count = capture->repeat_count;
                model->bit_count = capture->wire.bit_count;
            }
        },
        true);
}
