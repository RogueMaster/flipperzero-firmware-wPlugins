#include "../paxton_app.h"

void paxton_scene_memory_on_enter(void* context) {
    PaxtonApp* app = context;
    app->screen = (PaxtonScreen){
        .kind = PaxtonScreenMemory,
        .fob = app->fob,
        .info = app->info,
    };
    paxton_app_show(app);
}

bool paxton_scene_memory_on_event(void* context, SceneManagerEvent event) {
    PaxtonApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event != PaxtonEventUp && event.event != PaxtonEventDown) return false;

    ink_list_move(
        &app->screen.list, event.event == PaxtonEventDown ? 1 : -1, PAXTON_PAGES, INK_ROWS);
    paxton_view_set(app->view, &app->screen);
    return true;
}

void paxton_scene_memory_on_exit(void* context) {
    UNUSED(context);
}
