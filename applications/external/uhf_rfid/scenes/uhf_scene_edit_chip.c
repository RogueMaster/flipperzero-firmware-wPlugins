#include "../uhf_app_i.h"
#include "../uhf_tag_chip_db.h"

// Lists of registered makers, and of a maker's chips, for the TID builder.
// The scene state tells which one; picking a maker goes on to its chips.

// Items are positions in the chip tables. Offset, to not clash with the custom events.
#define UHF_CHIP_ITEM_FIRST  0x1000
#define UHF_CHIP_ITEM_CUSTOM (UHF_CHIP_ITEM_FIRST - 1)

static void uhf_scene_edit_chip_callback(void* ctx, uint32_t index) {
    UHFApp* uhf_app = ctx;
    view_dispatcher_send_custom_event(uhf_app->view_dispatcher, index);
}

static void uhf_scene_edit_chip_show_vendors(UHFApp* uhf_app) {
    Submenu* submenu = uhf_app->submenu;
    submenu_set_header(submenu, "Maker");
    submenu_add_item(
        submenu, "Enter Number...", UHF_CHIP_ITEM_CUSTOM, uhf_scene_edit_chip_callback, uhf_app);
    // by name: the table is sorted by number
    const char* last = "";
    for(size_t added = 0; added < uhf_tag_vendors_count; added++) {
        size_t next = uhf_tag_vendors_count;
        for(size_t i = 0; i < uhf_tag_vendors_count; i++) {
            if(strcasecmp(uhf_tag_vendors[i].name, last) <= 0) continue;
            if(next == uhf_tag_vendors_count ||
               strcasecmp(uhf_tag_vendors[i].name, uhf_tag_vendors[next].name) < 0) {
                next = i;
            }
        }
        if(next == uhf_tag_vendors_count) break;
        last = uhf_tag_vendors[next].name;
        submenu_add_item(
            submenu, last, UHF_CHIP_ITEM_FIRST + next, uhf_scene_edit_chip_callback, uhf_app);
        if(uhf_tag_vendors[next].mdid == uhf_app->editor.tid.value[UHFTidMdid]) {
            submenu_set_selected_item(submenu, UHF_CHIP_ITEM_FIRST + next);
        }
    }
}

static bool uhf_scene_edit_chip_has_models(uint16_t mdid) {
    for(size_t i = 0; i < uhf_tag_models_count; i++) {
        if(uhf_tag_models[i].mdid == mdid) return true;
    }
    return false;
}

static void uhf_scene_edit_chip_show_models(UHFApp* uhf_app) {
    Submenu* submenu = uhf_app->submenu;
    const UHFTidSpec* spec = &uhf_app->editor.tid;
    const char* vendor = uhf_tag_chip_vendor(spec->value[UHFTidMdid]);
    submenu_set_header(submenu, vendor ? vendor : "Model");
    submenu_add_item(
        submenu, "Enter Number...", UHF_CHIP_ITEM_CUSTOM, uhf_scene_edit_chip_callback, uhf_app);
    for(size_t i = 0; i < uhf_tag_models_count; i++) {
        if(uhf_tag_models[i].mdid != spec->value[UHFTidMdid]) continue;
        submenu_add_item(
            submenu,
            uhf_tag_models[i].name,
            UHF_CHIP_ITEM_FIRST + i,
            uhf_scene_edit_chip_callback,
            uhf_app);
        if(uhf_tag_models[i].tmn == spec->value[UHFTidTmn]) {
            submenu_set_selected_item(submenu, UHF_CHIP_ITEM_FIRST + i);
        }
    }
}

static void uhf_scene_edit_chip_show(UHFApp* uhf_app) {
    submenu_reset(uhf_app->submenu);
    if(scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneEditChip) ==
       UHFChipListModels) {
        uhf_scene_edit_chip_show_models(uhf_app);
    } else {
        uhf_scene_edit_chip_show_vendors(uhf_app);
    }
}

void uhf_scene_edit_chip_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    uhf_scene_edit_chip_show(uhf_app);
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewMenu);
}

bool uhf_scene_edit_chip_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    UHFTidSpec* spec = &uhf_app->editor.tid;
    if(event.type != SceneManagerEventTypeCustom || event.event < UHF_CHIP_ITEM_CUSTOM) {
        return false;
    }
    bool models = scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneEditChip) ==
                  UHFChipListModels;
    if(event.event == UHF_CHIP_ITEM_CUSTOM) {
        uhf_app->editor.target = UHFEditTidNumber;
        uhf_app->editor.number_field = models ? UHFTidTmn : UHFTidMdid;
        // the keyboard goes back to the builder, not to this list
        scene_manager_previous_scene(uhf_app->scene_manager);
        scene_manager_next_scene(uhf_app->scene_manager, UHFSceneEditBytes);
        return true;
    }
    size_t index = event.event - UHF_CHIP_ITEM_FIRST;
    if(models) {
        spec->value[UHFTidTmn] = uhf_tag_models[index].tmn;
        return scene_manager_previous_scene(uhf_app->scene_manager);
    }
    uint16_t mdid = uhf_tag_vendors[index].mdid;
    if(spec->value[UHFTidMdid] != mdid) spec->value[UHFTidTmn] = 0; // was another maker's
    spec->value[UHFTidMdid] = mdid;
    if(!uhf_scene_edit_chip_has_models(mdid)) {
        return scene_manager_previous_scene(uhf_app->scene_manager);
    }
    scene_manager_set_scene_state(uhf_app->scene_manager, UHFSceneEditChip, UHFChipListModels);
    uhf_scene_edit_chip_show(uhf_app);
    return true;
}

void uhf_scene_edit_chip_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    submenu_reset(uhf_app->submenu);
}
