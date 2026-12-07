#include "../value_block_editor_i.h"

#include <stdio.h>

static void vbe_scene_field_refresh(VbeApp* app) {
    VbeSession* ses = app->session;
    const VbeField* f = &app->edit_field;
    const bool named = app->edit_layout >= 0 && app->edit_layout < app->layout_count;

    char header[24];
    char tag[16];
    if(named) {
        snprintf(header, sizeof(header), "%s", app->layouts[app->edit_layout].name);
    } else {
        snprintf(header, sizeof(header), "S%d B%d @%d", f->sector, f->block, f->offset);
    }
    const char* dirty = vbe_session_field_dirty(ses, f) ? "*" : "";
    if(named) {
        snprintf(tag, sizeof(tag), "%sS%dB%d", dirty, f->sector, f->block);
    } else {
        snprintf(
            tag,
            sizeof(tag),
            "%s%dB %s %s",
            dirty,
            f->length,
            f->little_endian ? "LE" : "BE",
            f->is_signed ? "S" : "U");
    }

    char number[24];
    vbe_num_to_str(vbe_session_field_get(ses, f), number, sizeof(number));

    vbe_value_view_set_grid(
        app->value_view,
        ses->pend[f->sector * 4 + f->block].data,
        f->offset,
        f->length);
    vbe_value_view_set(
        app->value_view, header, tag, number, NULL, vbe_settings_get_step(&app->settings));
}

static void vbe_scene_field_key(void* context, VbeValueKey key) {
    VbeApp* app = context;

    switch(key) {
    case VbeValueKeyLeft:
    case VbeValueKeyRight: {
        const VbeStepResult r = vbe_session_field_step(
            app->session,
            &app->edit_field,
            key == VbeValueKeyRight,
            vbe_settings_get_step(&app->settings));
        if(r == VbeStepAtMin) {
            vbe_value_view_show_toast(app->value_view, "At minimum");
        } else if(r == VbeStepAtMax) {
            vbe_value_view_show_toast(app->value_view, "At maximum");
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
    vbe_scene_field_refresh(app);
}

void vbe_scene_field_on_enter(void* context) {
    VbeApp* app = context;

    vbe_value_view_set_callback(app->value_view, vbe_scene_field_key, app);
    vbe_scene_field_refresh(app);
    vbe_switch_view(app, VbeViewValue);

    if(app->pending_toast) {
        vbe_value_view_show_toast(app->value_view, app->pending_toast);
        app->pending_toast = NULL;
    }
}

bool vbe_scene_field_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventValueMenu) {
        scene_manager_next_scene(app->scene_manager, VbeSceneFieldMenu);
        consumed = true;
    }
    return consumed;
}

void vbe_scene_field_on_exit(void* context) {
    VbeApp* app = context;
    vbe_value_view_set_callback(app->value_view, NULL, NULL);
    vbe_value_view_set_grid(app->value_view, NULL, 0, 0);
}
