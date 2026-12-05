#include "../uulm_card_zero_i.h"

typedef struct {
    const char* title;
    const char* hint;
} UUlmCardZeroErrorMessage;

static const UUlmCardZeroErrorMessage uulm_card_zero_error_messages[] = {
    [CampusCardReadErrorCommunication] =
        {
            .title = "Card lost",
            .hint = "Hold the card still\nuntil reading is done.",
        },
    [CampusCardReadErrorUnsupportedCard] =
        {
            .title = "Unsupported card",
            .hint = "No campus card purse\nfound on this card.",
        },
    [CampusCardReadErrorAccessDenied] =
        {
            .title = "Access denied",
            .hint = "The purse on this card\ncannot be read freely.",
        },
};

static const UUlmCardZeroErrorMessage uulm_card_zero_error_unknown = {
    .title = "Read failed",
    .hint = "Please try again.",
};

static const UUlmCardZeroErrorMessage* uulm_card_zero_error_message(CampusCardReadResult result) {
    size_t count = COUNT_OF(uulm_card_zero_error_messages);
    if((size_t)result < count && uulm_card_zero_error_messages[result].title) {
        return &uulm_card_zero_error_messages[result];
    }
    return &uulm_card_zero_error_unknown;
}

static void uulm_card_zero_scene_error_button_callback(
    GuiButtonType button,
    InputType type,
    void* context) {
    UUlmCardZeroApp* app = context;
    if(type == InputTypeShort && button == GuiButtonTypeLeft) {
        view_dispatcher_send_custom_event(app->view_dispatcher, UUlmCardZeroCustomEventRetry);
    }
}

void uulm_card_zero_scene_error_on_enter(void* context) {
    UUlmCardZeroApp* app = context;
    const UUlmCardZeroErrorMessage* message = uulm_card_zero_error_message(app->read_result);
    Widget* widget = app->widget;

    widget_add_string_element(widget, 64, 6, AlignCenter, AlignTop, FontPrimary, message->title);
    widget_add_string_multiline_element(
        widget, 64, 22, AlignCenter, AlignTop, FontSecondary, message->hint);
    widget_add_button_element(
        widget, GuiButtonTypeLeft, "Retry", uulm_card_zero_scene_error_button_callback, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, UUlmCardZeroViewWidget);
}

bool uulm_card_zero_scene_error_on_event(void* context, SceneManagerEvent event) {
    UUlmCardZeroApp* app = context;

    if(event.type == SceneManagerEventTypeBack) {
        return scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, UUlmCardZeroSceneStart);
    }
    if(event.type == SceneManagerEventTypeCustom && event.event == UUlmCardZeroCustomEventRetry) {
        return scene_manager_previous_scene(app->scene_manager);
    }
    return false;
}

void uulm_card_zero_scene_error_on_exit(void* context) {
    UUlmCardZeroApp* app = context;
    widget_reset(app->widget);
}
