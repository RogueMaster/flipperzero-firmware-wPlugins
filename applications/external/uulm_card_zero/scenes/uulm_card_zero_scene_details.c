#include "../uulm_card_zero_i.h"

#include "card/card_format.h"

void uulm_card_zero_scene_details_on_enter(void* context) {
    UUlmCardZeroApp* app = context;
    const CampusCard* card = &app->card;
    const DesfireAid* aid = &card->profile->application;
    char uid[CARD_FORMAT_BUFFER_SIZE];
    char chip[CARD_FORMAT_BUFFER_SIZE];
    char production[CARD_FORMAT_BUFFER_SIZE];

    card_format_uid(uid, sizeof(uid), &card->version);
    card_format_chip(chip, sizeof(chip), &card->version);
    card_format_production_date(production, sizeof(production), &card->version);

    FuriString* text = furi_string_alloc_printf(
        "\e#Card Details\n"
        "UID: %s\n"
        "Chip: %s\n"
        "Produced: %s\n"
        "Purse: %s\n"
        "Application: %02X%02X%02X\n"
        "Currency: %s",
        uid,
        chip,
        production,
        card->profile->name,
        aid->bytes[0],
        aid->bytes[1],
        aid->bytes[2],
        card->currency);
    widget_add_text_scroll_element(app->widget, 0, 0, 128, 64, furi_string_get_cstr(text));
    furi_string_free(text);

    view_dispatcher_switch_to_view(app->view_dispatcher, UUlmCardZeroViewWidget);
}

bool uulm_card_zero_scene_details_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void uulm_card_zero_scene_details_on_exit(void* context) {
    UUlmCardZeroApp* app = context;
    widget_reset(app->widget);
}
