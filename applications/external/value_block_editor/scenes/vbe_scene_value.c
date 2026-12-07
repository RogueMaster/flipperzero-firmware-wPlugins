#include "../value_block_editor_i.h"

#include <stdio.h>

static void vbe_scene_value_refresh(VbeApp* app) {
    VbeSession* ses = app->session;
    const uint8_t blk = app->edit_block;

    char header[24];
    snprintf(header, sizeof(header), "S%d B%d value", blk >> 2, blk & 3);

    const bool edited = (ses->pend_mask >> blk) & 1;
    int32_t value;
    char number[16];
    char was[24] = "";
    const bool is_value = vbe_session_value_get(ses, blk, &value, NULL);

    if(is_value) {
        snprintf(number, sizeof(number), "%ld", (long)value);
        int32_t old;
        if(edited && vbe_session_value_get_orig(ses, blk, &old)) {
            snprintf(was, sizeof(was), "was %ld", (long)old);
        }
    }

    vbe_value_view_set(
        app->value_view,
        header,
        edited ? "edited" : "",
        is_value ? number : NULL,
        was[0] ? was : NULL,
        vbe_settings_get_step(&app->settings));
}

static void vbe_scene_value_key(void* context, VbeValueKey key) {
    VbeApp* app = context;
    VbeSession* ses = app->session;

    switch(key) {
    case VbeValueKeyLeft:
    case VbeValueKeyRight: {
        const int64_t step = vbe_settings_get_step(&app->settings);
        const VbeStepResult r = vbe_session_value_step(
            ses, app->edit_block, key == VbeValueKeyLeft ? -step : step);
        if(r == VbeStepAtMin) {
            vbe_value_view_show_toast(app->value_view, "Min is 0");
        } else if(r == VbeStepAtMax) {
            vbe_value_view_show_toast(app->value_view, "At max");
        }
        break;
    }
    case VbeValueKeyUp:
    case VbeValueKeyDown: {
        const int d = key == VbeValueKeyUp ? 1 : VBE_STEP_INDEX_COUNT - 1;
        app->settings.step_index = (app->settings.step_index + d) % VBE_STEP_INDEX_COUNT;
        break;
    }
    case VbeValueKeyOk:
        view_dispatcher_send_custom_event(app->view_dispatcher, VbeCustomEventValueMenu);
        return;
    }
    vbe_scene_value_refresh(app);
}

void vbe_scene_value_on_enter(void* context) {
    VbeApp* app = context;

    vbe_value_view_set_grid(app->value_view, NULL, 0, 0);
    vbe_value_view_set_callback(app->value_view, vbe_scene_value_key, app);
    vbe_scene_value_refresh(app);
    vbe_switch_view(app, VbeViewValue);

    if(app->pending_toast) {
        vbe_value_view_show_toast(app->value_view, app->pending_toast);
        app->pending_toast = NULL;
    }
}

bool vbe_scene_value_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventValueMenu) {
        scene_manager_next_scene(app->scene_manager, VbeSceneValueMenu);
        consumed = true;
    }
    return consumed;
}

void vbe_scene_value_on_exit(void* context) {
    VbeApp* app = context;
    vbe_value_view_set_callback(app->value_view, NULL, NULL);
}
