#include "../ir_school_i.h"

static void on_item_selected(void* context, uint32_t index) {
    IrSchoolApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void irs_scene_examples_on_enter(void* context) {
    IrSchoolApp* app = context;
    submenu_set_header(app->submenu, "Examples");
    for(size_t i = 0; i < irs_sample_count(); i++)
        submenu_add_item(app->submenu, irs_sample_get(i)->title, i, on_item_selected, app);
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, IrsScene_examples));
    view_dispatcher_switch_to_view(app->view_dispatcher, IrsViewIdSubmenu);
}

/* The menu scene stopped the receiver, so nothing else feeds the decoder. */
static void play_example(IrSchoolApp* app, uint32_t index) {
    scene_manager_set_scene_state(app->scene_manager, IrsScene_examples, index);
    app->is_latest_heard = false;
    irs_decoder_feed_sample(app->decoder, irs_sample_get(index));
}

bool irs_scene_examples_on_event(void* context, SceneManagerEvent event) {
    IrSchoolApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == IrsEventCaptured) {
        irs_card_view_show_summary(app->card_view);
        scene_manager_next_scene(app->scene_manager, IrsScene_card);
        return true;
    }
    if(event.event < irs_sample_count()) {
        play_example(app, event.event);
        return true;
    }
    return false;
}

void irs_scene_examples_on_exit(void* context) {
    IrSchoolApp* app = context;
    submenu_reset(app->submenu);
}
