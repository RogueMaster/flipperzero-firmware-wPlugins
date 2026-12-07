#include "../value_block_editor_i.h"

void vbe_scene_block_info_on_enter(void* context) {
    VbeApp* app = context;
    VbeSession* ses = app->session;
    const uint8_t blk = app->edit_block;
    const MfClassicBlock* b = &ses->pend[blk];

    FuriString* text = furi_string_alloc();
    FuriString* title = furi_string_alloc_printf("Block %d (S%d B%d)", blk, blk >> 2, blk & 3);

    for(uint8_t i = 0; i < 16; i++) {
        furi_string_cat_printf(text, "%02X", b->data[i]);
        if(i == 7) furi_string_cat_str(text, "\n");
    }
    furi_string_cat_str(text, "\n");

    int32_t value;
    uint8_t addr;
    if(mf_classic_block_to_value(b, &value, &addr)) {
        furi_string_cat_printf(text, "Value %ld\nAddr byte %02X\n", (long)value, addr);
    } else {
        furi_string_cat_str(text, "Not a value block\n");
    }

    uint8_t c[3];
    vbe_session_access_bits(ses, blk, c);
    const VbePermissions p = vbe_session_permissions(ses, blk);
    furi_string_cat_printf(
        text,
        "Access bits %d%d%d\nWrite %s  Inc %s\nDec %s",
        c[0],
        c[1],
        c[2],
        p.write ? "yes" : "no",
        p.inc ? "yes" : "no",
        p.dec ? "yes" : "no");

    widget_add_string_element(
        app->widget, 2, 0, AlignLeft, AlignTop, FontPrimary, furi_string_get_cstr(title));
    widget_add_text_scroll_element(app->widget, 0, 13, 128, 51, furi_string_get_cstr(text));

    furi_string_free(text);
    furi_string_free(title);

    vbe_switch_view(app, VbeViewWidget);
}

bool vbe_scene_block_info_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void vbe_scene_block_info_on_exit(void* context) {
    VbeApp* app = context;
    widget_reset(app->widget);
}
