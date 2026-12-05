#include "../loratalk_app_i.h"
#include "loratalk_icons.h"

static void connect_error_button_callback(GuiButtonType result, InputType type, void* context) {
    LoRaTalkApp* app = context;
    if(result == GuiButtonTypeCenter && type == InputTypeShort) {
        view_dispatcher_send_custom_event(app->view_dispatcher, LoRaTalkEventRetry);
    }
}

void loratalk_scene_connect_error_on_enter(void* context) {
    LoRaTalkApp* app = context;

    widget_reset(app->widget);
    if(app->last_error == LORA_ERR_UART_BUSY) {
        widget_add_string_element(
            app->widget,
            64,
            1,
            AlignCenter,
            AlignTop,
            FontPrimary,
            lora_module_error_str(app->last_error));
        widget_add_string_multiline_element(
            app->widget,
            64,
            15,
            AlignCenter,
            AlignTop,
            FontSecondary,
            "Another app is using\nthe GPIO UART.\nClose it and retry.");
    } else {
        // GPIO header with the four wires to the module (tools/wiring_icon.py)
        widget_add_icon_element(app->widget, 0, 0, &I_wiring_diagram);
        // Error in bold, wrapped into the empty space left of the tags
        // The automatic wrap would split "Module not found" mid-word
        const char* error = app->last_error == LORA_ERR_NO_MODULE ?
                                "Module not\nfound" :
                                lora_module_error_str(app->last_error);
        char title[40];
        snprintf(title, sizeof(title), "\e#%s\e#", error);
        widget_add_text_box_element(app->widget, 1, 2, 66, 36, AlignLeft, AlignTop, title, false);
    }
    widget_add_button_element(
        app->widget, GuiButtonTypeCenter, "Retry", connect_error_button_callback, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, LoRaTalkViewWidget);
}

bool loratalk_scene_connect_error_on_event(void* context, SceneManagerEvent event) {
    LoRaTalkApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == LoRaTalkEventRetry) {
        // Back to the connect scene, which starts a new attempt
        scene_manager_previous_scene(app->scene_manager);
        consumed = true;
    } else if(event.type == SceneManagerEventTypeBack) {
        scene_manager_stop(app->scene_manager);
        view_dispatcher_stop(app->view_dispatcher);
        consumed = true;
    }
    return consumed;
}

void loratalk_scene_connect_error_on_exit(void* context) {
    LoRaTalkApp* app = context;
    widget_reset(app->widget);
}
