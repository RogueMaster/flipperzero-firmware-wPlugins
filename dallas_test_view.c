#include "dallas_test_view.h"
#include "dallas_test_draw.h"

#include <furi.h>
#include <gui/canvas.h>
#include <dallas_tester_icons.h>
#include <string.h>

struct DallasTestView {
    View* view;
};

typedef struct {
    DallasTestResult result;
} DallasTestViewModel;

// Waiting screen, mirroring the stock iButton "Reading" screen: the waiting dolphin on the left,
// a prompt on the right.
static void dallas_test_view_draw_waiting(Canvas* canvas) {
    canvas_draw_icon(canvas, 0, 10, &I_DolphinWait_59x54);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 93, 28, AlignCenter, AlignCenter, "Apply key");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 93, 44, AlignCenter, AlignCenter, "to contacts");
}

static void dallas_test_view_draw_callback(Canvas* canvas, void* model) {
    DallasTestViewModel* m = model;

    canvas_clear(canvas);
    if(m->result.samples_ok) {
        dallas_test_draw_result(canvas, &m->result);
    } else if(m->result.bus_fault) {
        dallas_test_draw_bus_fault(canvas);
    } else {
        dallas_test_view_draw_waiting(canvas);
    }
}

DallasTestView* dallas_test_view_alloc(void) {
    DallasTestView* dtv = malloc(sizeof(DallasTestView));
    dtv->view = view_alloc();
    view_set_context(dtv->view, dtv);
    view_allocate_model(dtv->view, ViewModelTypeLocking, sizeof(DallasTestViewModel));
    view_set_draw_callback(dtv->view, dallas_test_view_draw_callback);
    return dtv;
}

void dallas_test_view_free(DallasTestView* dtv) {
    furi_assert(dtv);
    view_free(dtv->view);
    free(dtv);
}

View* dallas_test_view_get_view(DallasTestView* dtv) {
    furi_assert(dtv);
    return dtv->view;
}

void dallas_test_view_set_result(DallasTestView* dtv, const DallasTestResult* result) {
    furi_assert(dtv);
    with_view_model(dtv->view, DallasTestViewModel * model, { model->result = *result; }, true);
}

void dallas_test_view_reset(DallasTestView* dtv) {
    furi_assert(dtv);
    with_view_model(
        dtv->view,
        DallasTestViewModel * model,
        { memset(&model->result, 0, sizeof(model->result)); },
        true);
}
