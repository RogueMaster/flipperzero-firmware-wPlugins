#include "../dallas_tester_i.h"
#include "../dallas_guide.h"

void dallas_tester_scene_guide_page_on_enter(void* context) {
    DallasTester* app = context;
    const DallasGuidePage* page =
        &dallas_guide[scene_manager_get_scene_state(app->scene_manager, DallasTesterSceneGuide)];

    widget_add_string_element(app->widget, 64, 2, AlignCenter, AlignTop, FontPrimary, page->name);
    widget_add_text_scroll_element(app->widget, 0, 15, 128, 49, page->text);

    view_dispatcher_switch_to_view(app->view_dispatcher, DallasTesterViewWidget);
}

bool dallas_tester_scene_guide_page_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void dallas_tester_scene_guide_page_on_exit(void* context) {
    DallasTester* app = context;
    widget_reset(app->widget);
}
