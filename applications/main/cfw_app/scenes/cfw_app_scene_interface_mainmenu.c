#include "../cfw_app.h"
#include <loader/loader.h>

enum VarItemListIndex {
    VarItemListIndexMenuStyle,
    VarItemListIndexStartPoint,
    VarItemListIndexResetMenu,
    VarItemListIndexItem,
    VarItemListIndexAddItem,
    VarItemListIndexMoveItem,
    VarItemListIndexRemoveItem,
};

static void mainmenu_start_refresh(CFWApp* app, VariableItem* item) {
    size_t count = CharList_size(app->mainmenu_app_labels);
    uint32_t start = cfw_settings.start_point;
    const char* label;
    if(start < count) {
        label = *CharList_get(app->mainmenu_app_labels, start);
    } else if(start == LoaderMenuIndexLast) {
        label = FLIPPER_EXTERNAL_APPS[FLIPPER_EXTERNAL_APPS_COUNT - 1].name;
    } else if(start == LoaderMenuIndexSettings) {
        label = "Settings";
    } else {
        label = "Apps Menu";
    }
    variable_item_set_current_value_text(item, label);
    variable_item_set_current_value_index(item, 1);
}

static void mainmenu_start_changed(VariableItem* item) {
    CFWApp* app = variable_item_get_context(item);
    size_t count = CharList_size(app->mainmenu_app_labels);
    uint32_t start = cfw_settings.start_point;
    size_t position = start < count                    ? start + 1 :
                      start == LoaderMenuIndexLast     ? count + 1 :
                      start == LoaderMenuIndexSettings ? count + 2 :
                                                         0;
    uint8_t direction = variable_item_get_current_value_index(item);
    if(direction == 0) position = position ? position - 1 : count + 2;
    if(direction == 2) position = (position + 1) % (count + 3);
    cfw_settings.start_point = position == 0         ? LoaderMenuIndexApplications :
                               position <= count     ? position - 1 :
                               position == count + 1 ? LoaderMenuIndexLast :
                                                       LoaderMenuIndexSettings;
    app->save_settings = true;
    mainmenu_start_refresh(app, item);
}

void cfw_app_scene_interface_mainmenu_var_item_list_callback(void* context, uint32_t index) {
    CFWApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

const char* const menu_style_names[MenuStyleCount] = {
    "List",
    "Wii",
    "DSi",
    "PS4",
    "Vertical",
    "C64",
    "Compact",
    "MNTM",
    "CoverFlow",
    "Grid",
    "Macintosh",
    "3D",
    "Terminal",
    "Eurocorp",
    "App Grid Compact",
    "App Grid Shelf",
    "Snowfall",
};
static void cfw_app_scene_interface_mainmenu_menu_style_changed(VariableItem* item) {
    CFWApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    if(index >= MenuStyleCount) return;
    variable_item_set_current_value_text(item, menu_style_names[index]);
    cfw_settings.menu_style = index;
    Loader* loader = furi_record_open(RECORD_LOADER);
    loader_set_menu_style(loader, cfw_menu_style_get_plugin_name(cfw_settings.menu_style));
    furi_record_close(RECORD_LOADER);
    app->save_settings = true;
}

static void mainmenu_item_refresh(CFWApp* app, VariableItem* item) {
    const size_t count = CharList_size(app->mainmenu_app_labels);
    if(count) {
        app->mainmenu_app_index = MIN(app->mainmenu_app_index, count - 1);
        char label[32];
        snprintf(label, sizeof(label), "Item  %zu/%zu", app->mainmenu_app_index + 1, count);
        variable_item_set_item_label(item, label);
        variable_item_set_current_value_text(
            item, *CharList_cget(app->mainmenu_app_labels, app->mainmenu_app_index));
    } else {
        app->mainmenu_app_index = 0;
        variable_item_set_item_label(item, "Item");
        variable_item_set_current_value_text(item, "None");
    }
    // The widget has 8-bit values. Use them for direction and keep the index in the editor.
    variable_item_set_values_count(item, count > 1 ? 3 : 0);
    variable_item_set_current_value_index(item, count > 1 ? 1 : 0);
}

static void mainmenu_item_changed(VariableItem* item) {
    CFWApp* app = variable_item_get_context(item);
    size_t count = CharList_size(app->mainmenu_app_labels);
    if(count > 1) {
        size_t current = app->mainmenu_app_index;
        uint8_t direction = variable_item_get_current_value_index(item);
        if(direction == 0)
            app->mainmenu_app_index = current ? current - 1 : count - 1;
        else if(direction == 2)
            app->mainmenu_app_index = (current + 1) % count;
    }
    mainmenu_item_refresh(app, item);
}

static void cfw_app_scene_interface_mainmenu_move_app_changed(VariableItem* item) {
    CFWApp* app = variable_item_get_context(item);
    const size_t index = app->mainmenu_app_index;
    uint8_t direction = variable_item_get_current_value_index(item);
    size_t target = index;
    if(direction == 2 && index + 1 < CharList_size(app->mainmenu_app_labels)) target++;
    if(direction == 0 && index > 0) target--;
    if(target != index) {
        CharList_swap_at(app->mainmenu_app_labels, index, target);
        CharList_swap_at(app->mainmenu_app_exes, index, target);
        app->mainmenu_app_index = target;
        if(cfw_settings.start_point == index) {
            cfw_settings.start_point = target;
            app->save_settings = true;
        } else if(cfw_settings.start_point == target) {
            cfw_settings.start_point = index;
            app->save_settings = true;
        }
        app->save_mainmenu_apps = true;
        view_dispatcher_send_custom_event(app->view_dispatcher, VarItemListIndexMoveItem);
    }
    variable_item_set_current_value_index(item, 1);
}

void cfw_app_scene_interface_mainmenu_on_enter(void* context) {
    CFWApp* app = context;
    VariableItemList* var_item_list = app->var_item_list;
    VariableItem* item;

    if((uint32_t)cfw_settings.menu_style >= MenuStyleCount) {
        cfw_settings.menu_style = MenuStyleList;
        app->save_settings = true;
    }

    item = variable_item_list_add(
        var_item_list,
        "Menu Style",
        MenuStyleCount,
        cfw_app_scene_interface_mainmenu_menu_style_changed,
        app);
    variable_item_set_current_value_text(item, menu_style_names[cfw_settings.menu_style]);
    variable_item_set_current_value_index(item, cfw_settings.menu_style);

    item = variable_item_list_add(var_item_list, "Start Point", 3, mainmenu_start_changed, app);
    mainmenu_start_refresh(app, item);

    variable_item_list_add(var_item_list, "Reset Menu", 0, NULL, app);
    item = variable_item_list_add(var_item_list, "Item", 0, mainmenu_item_changed, app);
    mainmenu_item_refresh(app, item);
    const size_t count = CharList_size(app->mainmenu_app_labels);

    variable_item_list_add(var_item_list, "Add Item", 0, NULL, app);

    item = variable_item_list_add(
        var_item_list, "Move Item", 3, cfw_app_scene_interface_mainmenu_move_app_changed, app);
    variable_item_set_current_value_text(item, "");
    variable_item_set_current_value_index(item, 1);
    variable_item_set_locked(item, count < 2, "Can't move\nwith less\nthan 2 apps!");

    variable_item_list_add(var_item_list, "Remove Item", 0, NULL, app);

    variable_item_list_set_enter_callback(
        var_item_list, cfw_app_scene_interface_mainmenu_var_item_list_callback, app);

    variable_item_list_set_selected_item(
        var_item_list,
        scene_manager_get_scene_state(app->scene_manager, CFWAppSceneInterfaceMainmenu));

    view_dispatcher_switch_to_view(app->view_dispatcher, CFWAppViewVarItemList);
}

bool cfw_app_scene_interface_mainmenu_on_event(void* context, SceneManagerEvent event) {
    CFWApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        scene_manager_set_scene_state(
            app->scene_manager, CFWAppSceneInterfaceMainmenu, event.event);
        consumed = true;
        switch(event.event) {
        case VarItemListIndexMenuStyle:
            scene_manager_next_scene(app->scene_manager, CFWAppSceneInterfaceMainmenuStyle);
            break;
        case VarItemListIndexStartPoint:
            scene_manager_next_scene(app->scene_manager, CFWAppSceneInterfaceMainmenuStart);
            break;
        case VarItemListIndexResetMenu:
            scene_manager_next_scene(app->scene_manager, CFWAppSceneInterfaceMainmenuReset);
            break;
        case VarItemListIndexRemoveItem: {
            size_t count = CharList_size(app->mainmenu_app_labels);
            size_t index = app->mainmenu_app_index;
            if(index >= count || cfw_app_mainmenu_message(
                                     app,
                                     "Remove Menu Item?",
                                     *CharList_cget(app->mainmenu_app_labels, index),
                                     "Cancel",
                                     "Remove") != DialogMessageButtonRight)
                break;
            if(cfw_settings.start_point == index) {
                cfw_settings.start_point = LoaderMenuIndexApplications;
                app->save_settings = true;
            } else if(cfw_settings.start_point < count && cfw_settings.start_point > index) {
                cfw_settings.start_point--;
                app->save_settings = true;
            }
            free(*CharList_get(app->mainmenu_app_labels, index));
            free(*CharList_get(app->mainmenu_app_exes, index));
            CharList_remove_v(app->mainmenu_app_labels, index, index + 1);
            CharList_remove_v(app->mainmenu_app_exes, index, index + 1);
            app->save_mainmenu_apps = true;
            VariableItem* move =
                variable_item_list_get(app->var_item_list, VarItemListIndexMoveItem);
            variable_item_set_locked(move, count <= 2, "Can't move\nwith less\nthan 2 apps!");
        }
            /* fall through */
        case VarItemListIndexMoveItem:
            mainmenu_item_refresh(
                app, variable_item_list_get(app->var_item_list, VarItemListIndexItem));
            mainmenu_start_refresh(
                app, variable_item_list_get(app->var_item_list, VarItemListIndexStartPoint));
            break;
        case VarItemListIndexAddItem:
            scene_manager_next_scene(app->scene_manager, CFWAppSceneInterfaceMainmenuAdd);
            break;
        default:
            break;
        }
    }

    return consumed;
}

void cfw_app_scene_interface_mainmenu_on_exit(void* context) {
    CFWApp* app = context;
    variable_item_list_reset(app->var_item_list);
}
