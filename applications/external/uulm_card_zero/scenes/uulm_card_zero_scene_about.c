#include "../uulm_card_zero_i.h"

static const char* const uulm_card_zero_about_text = "\e#UUlm Card Zero\n"
                                                     "Version " FAP_VERSION "\n"
                                                     "\n"
                                                     "Shows balance, last\n"
                                                     "transaction and details\n"
                                                     "of the Ulm University\n"
                                                     "student card.\n"
                                                     "\n"
                                                     "The card is only read,\n"
                                                     "never written.\n"
                                                     "\n"
                                                     "\e#Usage\n"
                                                     "Select Read Card and\n"
                                                     "hold the card to the\n"
                                                     "back of the Flipper.\n"
                                                     "\n"
                                                     "\e#Author\n"
                                                     "mowi12\n"
                                                     "github.com/mowi12/\n"
                                                     "uulm-card-zero";

void uulm_card_zero_scene_about_on_enter(void* context) {
    UUlmCardZeroApp* app = context;
    widget_add_text_scroll_element(app->widget, 0, 0, 128, 64, uulm_card_zero_about_text);
    view_dispatcher_switch_to_view(app->view_dispatcher, UUlmCardZeroViewWidget);
}

bool uulm_card_zero_scene_about_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void uulm_card_zero_scene_about_on_exit(void* context) {
    UUlmCardZeroApp* app = context;
    widget_reset(app->widget);
}
