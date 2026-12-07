#include "../value_block_editor_i.h"

// The file browser blocks, so it runs from on_enter and reports through custom events.

void vbe_scene_file_select_on_enter(void* context) {
    VbeApp* app = context;

    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, ".nfc", &I_app_icon_10px);
    options.base_path = EXT_PATH("nfc");
    options.hide_dot_files = true;

    uint32_t event = VbeCustomEventFileCancelled;

    if(dialog_file_browser_show(app->dialogs, app->dump_path, app->dump_path, &options)) {
        MfClassicData* data = mf_classic_alloc();
        const VbeDumpLoadResult res = vbe_dump_load(furi_string_get_cstr(app->dump_path), data);

        switch(res) {
        case VbeDumpLoadOk:
            vbe_session_set_data(app->session, data, VbeModeDump);
            furi_string_set(app->session->file_path, app->dump_path);
            event = VbeCustomEventFileChosen;
            break;
        case VbeDumpLoadCannotRead:
            app->error_header = "Cannot open";
            app->error_text = "The file could not\nbe read.";
            event = VbeCustomEventFileLoadFailed;
            break;
        case VbeDumpLoadNotMfClassic:
            app->error_header = "Cannot open";
            app->error_text = "Not a MIFARE\nClassic file.";
            event = VbeCustomEventFileLoadFailed;
            break;
        case VbeDumpLoadMini:
            app->error_header = "Cannot open";
            app->error_text = "Mini cards are not\nsupported. 1K only.";
            event = VbeCustomEventFileLoadFailed;
            break;
        case VbeDumpLoad4K:
            app->error_header = "Cannot open";
            app->error_text = "4K cards are not\nsupported. 1K only.";
            event = VbeCustomEventFileLoadFailed;
            break;
        }
        mf_classic_free(data);
    }

    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

bool vbe_scene_file_select_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        consumed = true;
        if(event.event == VbeCustomEventFileChosen) {
            scene_manager_next_scene(app->scene_manager, VbeSceneCard);
        } else if(event.event == VbeCustomEventFileLoadFailed) {
            app->error_back_to = VbeSceneMain;
            scene_manager_next_scene(app->scene_manager, VbeSceneError);
        } else if(event.event == VbeCustomEventFileCancelled) {
            scene_manager_search_and_switch_to_previous_scene(app->scene_manager, VbeSceneMain);
        } else {
            consumed = false;
        }
    }

    return consumed;
}

void vbe_scene_file_select_on_exit(void* context) {
    UNUSED(context);
}
