#include "ss_live_view.h"

#include <furi.h>
#include <gui/elements.h>

#include "../core/ss_format.h"
#include "ss_draw.h"

#define RSSI_MIN_DBM (-100.0f)
#define RSSI_MAX_DBM (-30.0f)

#define TITLE_Y        10
#define RIGHT_EDGE     127
#define BAR_X          1
#define BAR_Y          15
#define BAR_WIDTH      126
#define BAR_HEIGHT     9
#define BAR_PADDING    2
#define MESSAGE_Y      35
#define MESSAGE_LINE_H 10
#define MESSAGE_MAX    80

struct SsLiveView {
    View* view;
    SsLiveViewCallback callback;
    void* context;
};

typedef struct {
    uint32_t frequency_hz;
    float rssi_dbm;
    char message[MESSAGE_MAX];
} SsLiveViewModel;

static uint8_t rssi_to_width(float rssi_dbm, uint8_t full_width) {
    const float clamped = CLAMP(rssi_dbm, RSSI_MAX_DBM, RSSI_MIN_DBM);
    return (clamped - RSSI_MIN_DBM) / (RSSI_MAX_DBM - RSSI_MIN_DBM) * full_width;
}

static void live_view_draw(Canvas* canvas, void* _model) {
    const SsLiveViewModel* model = _model;
    char text[24];

    canvas_set_font(canvas, FontPrimary);
    ss_format_frequency(model->frequency_hz, text, sizeof(text));
    canvas_draw_str(canvas, 1, TITLE_Y, text);

    canvas_set_font(canvas, FontSecondary);
    snprintf(text, sizeof(text), "%d dBm", (int)model->rssi_dbm);
    canvas_draw_str_aligned(canvas, RIGHT_EDGE, TITLE_Y, AlignRight, AlignBottom, text);

    canvas_draw_rframe(canvas, BAR_X, BAR_Y, BAR_WIDTH, BAR_HEIGHT, 2);
    canvas_draw_box(
        canvas,
        BAR_X + BAR_PADDING,
        BAR_Y + BAR_PADDING,
        rssi_to_width(model->rssi_dbm, BAR_WIDTH - 2 * BAR_PADDING),
        BAR_HEIGHT - 2 * BAR_PADDING);

    ss_draw_lines(canvas, 1, MESSAGE_Y, MESSAGE_LINE_H, model->message);

    elements_button_left(canvas, "Freq");
    elements_button_center(canvas, "Menu");
    elements_button_right(canvas, "Freq");
}

static bool live_view_input(InputEvent* event, void* context) {
    SsLiveView* live_view = context;
    if(event->type != InputTypeShort) return false;

    switch(event->key) {
    case InputKeyLeft:
        live_view->callback(SsEventFrequencyPrevious, live_view->context);
        return true;
    case InputKeyRight:
        live_view->callback(SsEventFrequencyNext, live_view->context);
        return true;
    case InputKeyOk:
        live_view->callback(SsEventOpenMenu, live_view->context);
        return true;
    default:
        return false;
    }
}

SsLiveView* ss_live_view_alloc(SsLiveViewCallback callback, void* context) {
    SsLiveView* live_view = malloc(sizeof(SsLiveView));
    live_view->callback = callback;
    live_view->context = context;
    live_view->view = view_alloc();
    view_allocate_model(live_view->view, ViewModelTypeLocking, sizeof(SsLiveViewModel));
    view_set_context(live_view->view, live_view);
    view_set_draw_callback(live_view->view, live_view_draw);
    view_set_input_callback(live_view->view, live_view_input);
    return live_view;
}

void ss_live_view_free(SsLiveView* live_view) {
    view_free(live_view->view);
    free(live_view);
}

View* ss_live_view_get_view(SsLiveView* live_view) {
    return live_view->view;
}

void ss_live_view_set_frequency(SsLiveView* live_view, uint32_t frequency_hz) {
    with_view_model(
        live_view->view, SsLiveViewModel * model, { model->frequency_hz = frequency_hz; }, true);
}

void ss_live_view_set_rssi(SsLiveView* live_view, float rssi_dbm) {
    with_view_model(
        live_view->view, SsLiveViewModel * model, { model->rssi_dbm = rssi_dbm; }, true);
}

void ss_live_view_set_message(SsLiveView* live_view, const char* message) {
    with_view_model(
        live_view->view,
        SsLiveViewModel * model,
        { strlcpy(model->message, message, sizeof(model->message)); },
        true);
}
