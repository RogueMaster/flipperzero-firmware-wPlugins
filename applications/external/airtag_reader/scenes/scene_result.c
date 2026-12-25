#include "../airtag_reader_i.h"

#include "../reader/find_my_url.h"

// The most useful values first. Keys that are not listed follow in the order of the link.
static const char* const result_key_order[] = {"sr", "bt", "b", "fv", "pid", "pt", "pi", "e", "op"};

static void airtag_reader_scene_result_button_callback(
    GuiButtonType button,
    InputType type,
    void* context) {
    AirtagReader* app = context;
    if(type != InputTypeShort) return;

    view_dispatcher_send_custom_event(
        app->view_dispatcher,
        button == GuiButtonTypeLeft ? AirtagReaderEventRetry : AirtagReaderEventShowLink);
}

static void airtag_reader_scene_result_add_param(FuriString* text, const FindMyParam* param) {
    char value[FIND_MY_VALUE_SIZE];
    find_my_param_format_value(param, value, sizeof(value));

    const char* label = find_my_param_get_label(param);
    if(label) {
        furi_string_cat_printf(text, "\n%s: %s", label, value);
    } else {
        furi_string_cat_printf(text, "\n%.*s: %s", (int)param->key_len, param->key, value);
    }
}

static void airtag_reader_scene_result_add_params(FuriString* text, const char* url) {
    const bool is_airtag = find_my_url_get_item(url) == FindMyItemAirTag;
    FindMyParam param;

    for(size_t i = 0; i < COUNT_OF(result_key_order); i++) {
        if(!find_my_url_get_param(url, result_key_order[i], &param)) continue;

        char version[FIND_MY_VALUE_SIZE];
        if(is_airtag && strcmp(result_key_order[i], "fv") == 0 &&
           find_my_airtag_format_firmware(&param, version, sizeof(version))) {
            // The encoding is an educated guess, so mark the version as approximate
            furi_string_cat_printf(text, "\nFirmware: ~%s", version);
        }
        airtag_reader_scene_result_add_param(text, &param);
    }

    const char* cursor = url;
    while(find_my_url_next_param(&cursor, &param)) {
        if(!find_my_param_get_label(&param)) airtag_reader_scene_result_add_param(text, &param);
    }
}

void airtag_reader_scene_result_on_enter(void* context) {
    AirtagReader* app = context;
    const char* url = tag_reader_get_url(app->reader);
    const FindMyItem item = find_my_url_get_item(url);

    // "\e#" makes the line bold
    FuriString* text = furi_string_alloc();
    if(item == FindMyItemNone) {
        furi_string_printf(text, "\e#Not a Find My item\nThis tag has another link:\n%s", url);
    } else {
        furi_string_set(text, item == FindMyItemAirTag ? "\e#AirTag" : "\e#Find My item");

        const FindMyState state = find_my_url_get_state(url);
        if(state == FindMyStatePaired) {
            furi_string_cat(text, "\nPaired with an owner");
        } else if(state == FindMyStateUnpaired) {
            furi_string_cat(text, "\nNot paired");
        }

        airtag_reader_scene_result_add_params(text, url);

        if(state == FindMyStatePaired) {
            furi_string_cat(
                text,
                "\n\nTap it with a phone to see\n"
                "the serial number and any\n"
                "message from the owner.");
        }

        widget_add_button_element(
            app->widget,
            GuiButtonTypeRight,
            "Link",
            airtag_reader_scene_result_button_callback,
            app);
    }

    widget_add_text_scroll_element(
        app->widget, TEXT_AREA_WITH_BUTTONS, furi_string_get_cstr(text));
    widget_add_button_element(
        app->widget, GuiButtonTypeLeft, "Retry", airtag_reader_scene_result_button_callback, app);
    furi_string_free(text);

    view_dispatcher_switch_to_view(app->view_dispatcher, AirtagReaderViewWidget);
}

bool airtag_reader_scene_result_on_event(void* context, SceneManagerEvent event) {
    AirtagReader* app = context;

    if(event.type == SceneManagerEventTypeBack) {
        return scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, AirtagReaderSceneStart);
    } else if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == AirtagReaderEventRetry) {
            return scene_manager_previous_scene(app->scene_manager);
        } else if(event.event == AirtagReaderEventShowLink) {
            scene_manager_next_scene(app->scene_manager, AirtagReaderSceneLink);
            return true;
        }
    }

    return false;
}

void airtag_reader_scene_result_on_exit(void* context) {
    AirtagReader* app = context;
    widget_reset(app->widget);
}
