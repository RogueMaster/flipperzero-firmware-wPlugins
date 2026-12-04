#include "../signal_school_i.h"

#define EXAMPLE_FREQUENCY_HZ 433920000

static void on_item_selected(void* context, uint32_t index) {
    SignalSchoolApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void ss_scene_examples_on_enter(void* context) {
    SignalSchoolApp* app = context;
    submenu_set_header(app->submenu, "Examples");
    for(size_t i = 0; i < ss_sample_count(); i++)
        submenu_add_item(app->submenu, ss_sample_get(i)->title, i, on_item_selected, app);
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, SsScene_examples));
    view_dispatcher_switch_to_view(app->view_dispatcher, SsViewIdSubmenu);
}

/* The menu scene stopped the radio, so nothing else feeds the decoder. */
static void play_example(SignalSchoolApp* app, uint32_t index) {
    scene_manager_set_scene_state(app->scene_manager, SsScene_examples, index);
    app->latest_is_heard = false;
    ss_decoder_reset(app->decoder);
    ss_decoder_set_frequency(app->decoder, EXAMPLE_FREQUENCY_HZ);
    ss_decoder_feed_sample(app->decoder, ss_sample_get(index));
}

bool ss_scene_examples_on_event(void* context, SceneManagerEvent event) {
    SignalSchoolApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == SsEventCaptured) {
        ss_card_view_show_summary(app->card_view);
        scene_manager_next_scene(app->scene_manager, SsScene_card);
        return true;
    }
    if(event.event < ss_sample_count()) {
        play_example(app, event.event);
        return true;
    }
    return false;
}

void ss_scene_examples_on_exit(void* context) {
    SignalSchoolApp* app = context;
    submenu_reset(app->submenu);
}
