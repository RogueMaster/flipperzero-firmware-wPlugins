#include "../value_block_editor_i.h"

#include <stdio.h>

void vbe_scene_read_done_on_enter(void* context) {
    VbeApp* app = context;
    VbeSession* ses = app->session;

    char uid[21];
    vbe_uid_to_str(ses->orig, uid, sizeof(uid));
    char header[28];
    snprintf(header, sizeof(header), "UID %s", uid);

    uint8_t sectors_read = 0;
    uint8_t keys = 0;
    mf_classic_get_read_sectors_and_keys(ses->orig, &sectors_read, &keys);

    uint8_t blocks[VBE_VALUE_BLOCKS_MAX];
    const uint8_t nv = vbe_session_list_value_blocks(ses, blocks);

    FuriString* text = furi_string_alloc_printf(
        "%d/32 keys found.\n%d value block%s.", keys, nv, nv == 1 ? "" : "s");

    uint8_t locked[VBE_SECTORS];
    uint8_t nl = 0;
    for(uint8_t s = 0; s < VBE_SECTORS; s++) {
        if(!vbe_session_sector_available(ses, s)) locked[nl++] = s;
    }
    if(nl > 3) {
        furi_string_cat_printf(text, "\n%d sectors locked.", nl);
    } else if(nl > 0) {
        furi_string_cat_str(text, "\n");
        for(uint8_t i = 0; i < nl; i++) {
            furi_string_cat_printf(text, "%sS%d", i ? " " : "", locked[i]);
        }
        furi_string_cat_str(text, " locked.");
    }

    vbe_show_dialog(app, header, furi_string_get_cstr(text), NULL, "OK", NULL);
    furi_string_free(text);
}

bool vbe_scene_read_done_on_event(void* context, SceneManagerEvent event) {
    VbeApp* app = context;
    bool consumed = false;

    if((event.type == SceneManagerEventTypeCustom && event.event == VbeCustomEventDialogCenter) ||
       event.type == SceneManagerEventTypeBack) {
        scene_manager_next_scene(app->scene_manager, VbeSceneCard);
        consumed = true;
    }
    return consumed;
}

void vbe_scene_read_done_on_exit(void* context) {
    VbeApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
