#include "../uulm_card_zero_i.h"

#include "card/card_format.h"

static void uulm_card_zero_scene_result_button_callback(
    GuiButtonType button,
    InputType type,
    void* context) {
    UUlmCardZeroApp* app = context;
    if(type != InputTypeShort) return;

    if(button == GuiButtonTypeLeft) {
        view_dispatcher_send_custom_event(app->view_dispatcher, UUlmCardZeroCustomEventRetry);
    } else if(button == GuiButtonTypeRight) {
        view_dispatcher_send_custom_event(app->view_dispatcher, UUlmCardZeroCustomEventDetails);
    }
}

void uulm_card_zero_scene_result_on_enter(void* context) {
    UUlmCardZeroApp* app = context;
    const CampusCard* card = &app->card;
    Widget* widget = app->widget;
    char text[CARD_FORMAT_BUFFER_SIZE];

    widget_add_string_element(widget, 64, 3, AlignCenter, AlignTop, FontSecondary, "Balance");
    card_format_amount(text, sizeof(text), card->balance, card->decimals, card->currency);
    widget_add_string_element(widget, 64, 15, AlignCenter, AlignTop, FontPrimary, text);

    if(card->has_last_transaction) {
        card_format_amount(
            text, sizeof(text), card->last_transaction, card->decimals, card->currency);
        widget_add_string_element(
            widget, 2, 35, AlignLeft, AlignTop, FontSecondary, "Last transaction");
        widget_add_string_element(widget, 126, 35, AlignRight, AlignTop, FontSecondary, text);
    }

    widget_add_button_element(
        widget, GuiButtonTypeLeft, "Retry", uulm_card_zero_scene_result_button_callback, app);
    widget_add_button_element(
        widget, GuiButtonTypeRight, "More", uulm_card_zero_scene_result_button_callback, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, UUlmCardZeroViewWidget);
}

bool uulm_card_zero_scene_result_on_event(void* context, SceneManagerEvent event) {
    UUlmCardZeroApp* app = context;

    if(event.type == SceneManagerEventTypeBack) {
        return scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, UUlmCardZeroSceneStart);
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case UUlmCardZeroCustomEventRetry:
        return scene_manager_previous_scene(app->scene_manager);
    case UUlmCardZeroCustomEventDetails:
        scene_manager_next_scene(app->scene_manager, UUlmCardZeroSceneDetails);
        return true;
    default:
        return false;
    }
}

void uulm_card_zero_scene_result_on_exit(void* context) {
    UUlmCardZeroApp* app = context;
    widget_reset(app->widget);
}
