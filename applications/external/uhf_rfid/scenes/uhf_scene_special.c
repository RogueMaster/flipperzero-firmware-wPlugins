#include "../uhf_app_i.h"

// Extra functions of some chips (scene state): the LED of Kiloway tags, and the
// temperature sensor of the NMV2D.

static void uhf_scene_special_worker_callback(UHFWorkerEvent event, void* ctx) {
    UHFApp* uhf_app = ctx;
    if(event != UHFWorkerEventAborted) {
        view_dispatcher_send_custom_event(
            uhf_app->view_dispatcher,
            event == UHFWorkerEventSuccess  ? UHFCustomEventWorkerExit :
            event == UHFWorkerEventManyTags ? UHFCustomEventWorkerManyTags :
                                              UHFCustomEventWorkerFail);
    }
}

static void uhf_scene_special_button_callback(GuiButtonType result, InputType type, void* ctx) {
    UHFApp* uhf_app = ctx;
    if(type == InputTypeShort) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, result);
    }
}

// Dolphins that look to the right go on the left, the others on the right
static void uhf_scene_special_show(UHFApp* uhf_app, const Icon* icon, const char* text) {
    bool on_right = icon == &I_DolphinCry_49x54 || icon == &I_WarningDolphinFlip_45x42;
    widget_reset(uhf_app->widget);
    widget_add_icon_element(
        uhf_app->widget,
        on_right ? 128 - icon_get_width(icon) : 0,
        on_right ? 0 : 64 - icon_get_height(icon),
        icon);
    widget_add_string_multiline_element(
        uhf_app->widget, on_right ? 6 : 66, 28, AlignLeft, AlignCenter, FontPrimary, text);
}

static bool uhf_scene_special_is_led(UHFApp* uhf_app) {
    return scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneSpecial) == UHFSpecialLed;
}

static void uhf_scene_special_start(UHFApp* uhf_app) {
    bool led = uhf_scene_special_is_led(uhf_app);
    uhf_scene_special_show(
        uhf_app, &I_DolphinWait_59x54, led ? "Looking for\nTag" : "Reading\nSensor");
    uhf_worker_start(
        uhf_app->worker,
        led ? UHFWorkerStateFlashLed : UHFWorkerStateReadTemperature,
        uhf_scene_special_worker_callback,
        uhf_app);
    uhf_blink_start(uhf_app);
}

void uhf_scene_special_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    uhf_scene_special_start(uhf_app);
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewWidget);
}

bool uhf_scene_special_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == GuiButtonTypeRight) {
        uhf_worker_stop(uhf_app->worker);
        uhf_scene_special_start(uhf_app);
    } else if(uhf_scene_special_is_led(uhf_app)) {
        // sent whenever the tag starts or stops answering
        bool flashing = event.event == UHFCustomEventWorkerExit;
        uhf_scene_special_show(
            uhf_app,
            flashing ? &I_DolphinReadingSuccess_59x63 : &I_DolphinWait_59x54,
            flashing ? "LED is\nFlashing" : "Looking for\nTag");
    } else {
        uhf_blink_stop(uhf_app);
        if(event.event == UHFCustomEventWorkerExit) {
            int temperature = uhf_app->worker->temperature;
            snprintf(
                uhf_app->text_store,
                sizeof(uhf_app->text_store),
                "Tag Temp\n%s%d.%d C",
                temperature < 0 ? "-" : "",
                abs(temperature) / 10,
                abs(temperature) % 10);
            uhf_scene_special_show(uhf_app, &I_DolphinReadingSuccess_59x63, uhf_app->text_store);
            notification_message(uhf_app->notifications, &sequence_success);
        } else {
            bool many = event.event == UHFCustomEventWorkerManyTags;
            uhf_scene_special_show(
                uhf_app,
                many ? &I_WarningDolphinFlip_45x42 : &I_DolphinCry_49x54,
                many ? "Several Tags" : "No Reading");
            notification_message(uhf_app->notifications, &sequence_error);
        }
        widget_add_button_element(
            uhf_app->widget,
            GuiButtonTypeRight,
            "Again",
            uhf_scene_special_button_callback,
            uhf_app);
    }
    return true;
}

void uhf_scene_special_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    uhf_worker_stop(uhf_app->worker);
    uhf_blink_stop(uhf_app);
    widget_reset(uhf_app->widget);
}
