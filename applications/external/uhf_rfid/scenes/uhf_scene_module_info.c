#include "../uhf_app_i.h"

void uhf_scene_module_info_callback_event(UHFWorkerEvent event, void* ctx) {
    UHFApp* uhf_app = ctx;
    if(event == UHFWorkerEventSuccess) uhf_app->device_verified = true;

    view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventVerifyDone);
}

void uhf_scene_module_info_widget_callback(GuiButtonType result, InputType type, void* ctx) {
    furi_assert(ctx);
    UHFApp* uhf_app = ctx;

    if(type == InputTypeShort) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, result);
    }
}

static void uhf_scene_module_info_show_detecting(UHFApp* uhf_app) {
    Widget* widget = uhf_app->widget;
    widget_reset(widget);
    widget_add_string_element(
        widget, 64, 24, AlignCenter, AlignCenter, FontPrimary, "Detecting module...");
    widget_add_string_element(
        widget, 64, 38, AlignCenter, AlignCenter, FontSecondary, "Back to exit");
}

static void uhf_scene_module_info_start_verify(UHFApp* uhf_app) {
    uhf_app->device_verified = false;
    uhf_scene_module_info_show_detecting(uhf_app);
    uhf_worker_start(
        uhf_app->worker, UHFWorkerStateVerify, uhf_scene_module_info_callback_event, uhf_app);
}

static void uhf_scene_module_info_show_found(UHFApp* uhf_app) {
    Widget* widget = uhf_app->widget;
    M100ModuleInfo* info = uhf_app->worker->module->info;
    FuriString* text = furi_string_alloc();

    widget_reset(widget);
    widget_add_string_element(widget, 64, 1, AlignCenter, AlignTop, FontPrimary, "UHF Module");
    widget_add_line_element(widget, 0, 12, 127, 12);
    furi_string_printf(
        text, "HW: %s\nSW: %s\nMfr: %s", info->hw_version, info->sw_version, info->manufacturer);
    widget_add_text_scroll_element(widget, 2, 15, 118, 34, furi_string_get_cstr(text));
    widget_add_button_element(
        widget, GuiButtonTypeRight, "Continue", uhf_scene_module_info_widget_callback, uhf_app);

    furi_string_free(text);
}

static void uhf_scene_module_info_show_missing(UHFApp* uhf_app) {
    Widget* widget = uhf_app->widget;

    widget_reset(widget);
    widget_add_string_element(
        widget, 64, 1, AlignCenter, AlignTop, FontPrimary, "No UHF Module Found");
    widget_add_text_box_element(
        widget,
        0,
        13,
        128,
        38,
        AlignCenter,
        AlignCenter,
        "Check wiring and 5V.\nHelp: github.com/frux-c/uhf_rfid",
        false);
    widget_add_button_element(
        widget, GuiButtonTypeLeft, "Retry", uhf_scene_module_info_widget_callback, uhf_app);
    widget_add_button_element(
        widget, GuiButtonTypeRight, "Skip", uhf_scene_module_info_widget_callback, uhf_app);
}

void uhf_scene_module_info_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    uhf_scene_module_info_start_verify(uhf_app);
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewWidget);
}

bool uhf_scene_module_info_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    bool consumed = false;
    if(event.type == SceneManagerEventTypeBack) {
        // not consumed: this is the first scene, so the app exits
        uhf_worker_change_state(uhf_app->worker, UHFWorkerStateStop);
    } else if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GuiButtonTypeRight) {
            scene_manager_search_and_switch_to_another_scene(
                uhf_app->scene_manager, UHFSceneStart);
            consumed = true;
        } else if(event.event == GuiButtonTypeLeft) {
            if(!uhf_app->device_verified) {
                uhf_worker_stop(uhf_app->worker);
                uhf_scene_module_info_start_verify(uhf_app);
            }
            consumed = true;
        } else if(event.event == UHFCustomEventVerifyDone) {
            if(uhf_app->device_verified) {
                uhf_scene_module_info_show_found(uhf_app);
            } else {
                uhf_scene_module_info_show_missing(uhf_app);
            }
            consumed = true;
        }
    }
    return consumed;
}

void uhf_scene_module_info_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    // Stop worker
    uhf_worker_stop(uhf_app->worker);
    // clear widget
    widget_reset(uhf_app->widget);
}
