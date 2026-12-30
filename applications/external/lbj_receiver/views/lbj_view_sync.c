#include "lbj_view_sync.h"

#include <furi.h>

struct LbjViewSync {
    View* view;
};

static void lbj_view_sync_draw(Canvas* canvas, void* model) {
    lbj_draw_sync(canvas, model);
}

LbjViewSync* lbj_view_sync_alloc(void) {
    LbjViewSync* instance = malloc(sizeof(LbjViewSync));

    instance->view = view_alloc();
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(LbjTimetableInfo));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, lbj_view_sync_draw);

    with_view_model(
        instance->view, LbjTimetableInfo * model, { memset(model, 0, sizeof(*model)); }, false);

    return instance;
}

void lbj_view_sync_free(LbjViewSync* instance) {
    furi_check(instance);
    view_free(instance->view);
    free(instance);
}

View* lbj_view_sync_get_view(LbjViewSync* instance) {
    furi_check(instance);
    return instance->view;
}

void lbj_view_sync_update(LbjViewSync* instance, const LbjTimetableInfo* info) {
    furi_check(instance);
    with_view_model(instance->view, LbjTimetableInfo * model, { *model = *info; }, true);
}
