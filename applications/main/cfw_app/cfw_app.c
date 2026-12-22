#include "cfw_app.h"
#include <string.h>

static bool cfw_app_custom_event_callback(void* context, uint32_t event) {
    furi_assert(context);
    CFWApp* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

void callback_reboot(void* context) {
    UNUSED(context);
    Power* power = furi_record_open(RECORD_POWER);
    power_reboot(power, PowerBootModeNormal);
}

// True if any byte is non-zero (an all-zero buffer is the "real / not set" sentinel).
bool cfw_app_bytes_any_set(const uint8_t* data, size_t size) {
    for(size_t i = 0; i < size; i++) {
        if(data[i]) return true;
    }
    return false;
}

DialogMessageButton cfw_app_mainmenu_message(
    CFWApp* app,
    const char* header,
    const char* text,
    const char* left,
    const char* right) {
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, header, 64, 8, AlignCenter, AlignCenter);
    dialog_message_set_text(message, text, 64, 31, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, left, NULL, right);
    DialogMessageButton result = dialog_message_show(app->dialogs, message);
    dialog_message_free(message);
    return result;
}

bool cfw_app_apply(CFWApp* app) {
    if(app->save_gamemenu_apps) {
        size_t count = CharList_size(app->gamemenu_app_exes);
        const char* const* paths =
            count ? (const char* const*)CharList_get(app->gamemenu_app_exes, 0) : NULL;
        if(!game_menu_save(app->storage, paths, count)) {
            cfw_app_gamemenu_save_error(app);
            return true;
        }
        app->save_gamemenu_apps = false;
    }
    if(app->save_mainmenu_apps) {
        if(app->mainmenu_config.state == MainMenuPartial &&
           cfw_app_mainmenu_message(
               app,
               "Main Menu damaged",
               "Save the recovered list\nwith your edits?",
               "Back",
               "Save") != DialogMessageButtonRight) {
            return true;
        }
        size_t count = CharList_size(app->mainmenu_app_exes);
        const char* const* entries =
            count ? (const char* const*)CharList_cget(app->mainmenu_app_exes, 0) : NULL;
        if(!main_menu_config_save(app->storage, app->mainmenu_config, entries, count)) {
            if(cfw_app_mainmenu_message(
                   app,
                   "Main Menu not saved",
                   "Check storage. Press\nBack to retry.",
                   "Discard",
                   "Keep") != DialogMessageButtonLeft) {
                return true;
            }
            cfw_settings.start_point = app->mainmenu_saved_start;
        }
        app->save_mainmenu_apps = false;
    }

    if(app->save_desktop) {
        desktop_api_set_settings(app->desktop, &app->desktop_settings);
    }

    if(app->save_subghz_freqs) {
        FlipperFormat* file = flipper_format_file_alloc(app->storage);
        do {
            FrequencyList_it_t it;
            if(!flipper_format_file_open_always(file, EXT_PATH("subghz/assets/setting_user.txt")))
                break;

            if(!flipper_format_write_header_cstr(
                   file, SUBGHZ_SETTING_FILE_TYPE, SUBGHZ_SETTING_FILE_VERSION))
                break;

            while(flipper_format_delete_key(file, "Add_standard_frequencies"))
                ;
            flipper_format_write_bool(
                file, "Add_standard_frequencies", &app->subghz_use_defaults, 1);

            if(!flipper_format_rewind(file)) break;
            while(flipper_format_delete_key(file, "Frequency"))
                ;
            FrequencyList_it(it, app->subghz_static_freqs);
            for(size_t i = 0; i < FrequencyList_size(app->subghz_static_freqs); i++) {
                flipper_format_write_uint32(
                    file, "Frequency", FrequencyList_get(app->subghz_static_freqs, i), 1);
            }

            if(!flipper_format_rewind(file)) break;
            while(flipper_format_delete_key(file, "Hopper_frequency"))
                ;
            for(size_t i = 0; i < FrequencyList_size(app->subghz_hopper_freqs); i++) {
                flipper_format_write_uint32(
                    file, "Hopper_frequency", FrequencyList_get(app->subghz_hopper_freqs, i), 1);
            }
        } while(false);
        flipper_format_free(file);
    }

    if(app->save_subghz) {
        FlipperFormat* file = flipper_format_file_alloc(app->storage);
        do {
            if(!flipper_format_file_open_always(file, "/ext/subghz/assets/extend_range.txt"))
                break;
            if(!flipper_format_write_header_cstr(file, "Flipper SubGhz Setting File", 1)) break;
            if(!flipper_format_write_comment_cstr(
                   file, "Whether to allow extended ranges that can break your flipper"))
                break;
            if(!flipper_format_write_bool(
                   file, "use_ext_range_at_own_risk", &app->subghz_extend, 1))
                break;
            if(!flipper_format_write_bool(file, "ignore_default_tx_region", &app->subghz_bypass, 1))
                break;
        } while(0);
        flipper_format_free(file);
    }

    if(app->save_name) {
        // save_name doubles as "rewrite name.settings" for all three spoof fields.
        // device_name starts as the real OTP name; only write it once spoofed.
        bool has_name = app->name_spoofed && app->device_name[0] != '\0';
        bool has_mac = cfw_app_bytes_any_set(app->spoof_mac, sizeof(app->spoof_mac));
        bool has_serial = cfw_app_bytes_any_set(app->spoof_serial, sizeof(app->spoof_serial));

        if(!has_name && !has_mac && !has_serial) {
            // Only delete the file when NOTHING is spoofed: clearing just the name
            // must not silently wipe a MAC / serial spoof.
            storage_simply_remove(app->storage, NAMESPOOF_PATH);
        } else {
            FlipperFormat* file = flipper_format_file_alloc(app->storage);

            // open_always truncates (CREATE_ALWAYS), so stale keys never survive.
            do {
                if(!flipper_format_file_open_always(file, NAMESPOOF_PATH)) break;
                if(!flipper_format_write_header_cstr(file, NAMESPOOF_HEADER, NAMESPOOF_VERSION))
                    break;
                if(has_name &&
                   !flipper_format_write_string_cstr(file, NAMESPOOF_KEY_NAME, app->device_name))
                    break;
                if(has_mac && !flipper_format_write_hex(
                                  file, NAMESPOOF_KEY_MAC, app->spoof_mac, sizeof(app->spoof_mac)))
                    break;
                if(has_serial &&
                   !flipper_format_write_hex(
                       file, NAMESPOOF_KEY_SERIAL, app->spoof_serial, sizeof(app->spoof_serial)))
                    break;
            } while(0);

            flipper_format_free(file);
        }
    }

    if(app->save_dolphin) {
        if(app->save_xp) {
            app->dolphin->state->data.icounter = app->dolphin_xp;
        }
        if(app->save_angry) {
            app->dolphin->state->data.butthurt = app->dolphin_angry;
        }
        app->dolphin->state->dirty = true;
        dolphin_flush(app->dolphin);
        dolphin_reload_state(app->dolphin);
    }

    if(app->save_backlight) {
        rgb_backlight_save_settings();
    }

    if(app->save_settings) {
        cfw_settings_save();
    }

    if(app->show_slideshow) {
        callback_reboot(NULL);
    } else if(app->require_reboot) {
        popup_set_header(app->popup, "Rebooting...", 64, 26, AlignCenter, AlignCenter);
        popup_set_text(app->popup, "Applying changes...", 64, 40, AlignCenter, AlignCenter);
        popup_set_callback(app->popup, callback_reboot);
        popup_set_context(app->popup, app);
        popup_set_timeout(app->popup, 1000);
        popup_enable_timeout(app->popup);
        view_dispatcher_switch_to_view(app->view_dispatcher, CFWAppViewPopup);
        return true;
    } else if(app->apply_pack) {
        asset_packs_free();
        popup_set_header(app->popup, "Reloading...", 64, 26, AlignCenter, AlignCenter);
        popup_set_text(app->popup, "Applying asset pack...", 64, 40, AlignCenter, AlignCenter);
        popup_set_callback(app->popup, NULL);
        popup_set_context(app->popup, NULL);
        popup_set_timeout(app->popup, 0);
        popup_disable_timeout(app->popup);
        view_dispatcher_switch_to_view(app->view_dispatcher, CFWAppViewPopup);
        asset_packs_init();
    }
    return false;
}

static bool cfw_app_back_event_callback(void* context) {
    furi_assert(context);
    CFWApp* app = context;

    if(!scene_manager_has_previous_scene(app->scene_manager, CFWAppSceneStart)) {
        if(cfw_app_apply(app)) {
            return true;
        }
    }

    return scene_manager_handle_back_event(app->scene_manager);
}

static void cfw_app_push_mainmenu_app_raw(CFWApp* app, FuriString* label, FuriString* exe) {
    CharList_push_back(app->mainmenu_app_exes, strdup(furi_string_get_cstr(exe)));
    // Display logic mimics applications/services/gui/modules/menu.c
    if(furi_string_equal(label, "CFW")) {
        furi_string_set(label, "CFW");
    } else if(furi_string_equal(label, "125 kHz RFID")) {
        furi_string_set(label, "RFID");
    } else if(furi_string_equal(label, "Sub-GHz")) {
        furi_string_set(label, "SubGHz");
    } else if(furi_string_start_with_str(label, "[")) {
        size_t trim = furi_string_search_str(label, "] ", 1);
        if(trim != FURI_STRING_FAILURE) {
            furi_string_right(label, trim + 2);
        }
    }
    CharList_push_back(app->mainmenu_app_labels, strdup(furi_string_get_cstr(label)));
}

static void cfw_app_push_mainmenu_app(CFWApp* app, FuriString* exe) {
    FuriString* label = furi_string_alloc();
    if(furi_string_start_with(exe, "/")) {
        uint8_t unused_icon[FAP_MANIFEST_MAX_ICON_SIZE];
        uint8_t* unused_icon_ptr = unused_icon;
        if(!flipper_application_load_name_and_icon(exe, app->storage, &unused_icon_ptr, label)) {
            const char* end = strrchr(furi_string_get_cstr(exe), '/');
            furi_string_set(label, end ? end + 1 : furi_string_get_cstr(exe));
        }
        cfw_app_push_mainmenu_app_raw(app, label, exe);
    } else {
        bool found = false;
        for(size_t i = 0; !found && i < FLIPPER_APPS_COUNT; i++) {
            if(!strcmp(furi_string_get_cstr(exe), FLIPPER_APPS[i].name)) {
                furi_string_set(label, FLIPPER_APPS[i].name);
                found = true;
            }
        }
        for(size_t i = 0; !found && i < FLIPPER_EXTERNAL_APPS_COUNT; i++) {
            if(!strcmp(furi_string_get_cstr(exe), FLIPPER_EXTERNAL_APPS[i].name)) {
                furi_string_set(label, FLIPPER_EXTERNAL_APPS[i].name);
                found = true;
            }
        }
        // Ignore unknown apps just like in main menu, prevents "ghost" apps when saving
        if(!furi_string_empty(label)) {
            cfw_app_push_mainmenu_app_raw(app, label, exe);
        }
    }
    furi_string_free(label);
}

static void cfw_app_read_mainmenu_entry(FuriString* entry, void* context) {
    cfw_app_push_mainmenu_app(context, entry);
}

static const char* cfw_app_mainmenu_identity(const char* name) {
    if(name[0] != '/') {
        for(size_t i = 0; i < FLIPPER_EXTERNAL_APPS_COUNT; i++) {
            if(strcmp(name, FLIPPER_EXTERNAL_APPS[i].name) == 0)
                return FLIPPER_EXTERNAL_APPS[i].path;
        }
    }
    return name;
}

static bool cfw_app_mainmenu_has_item(CFWApp* app, const char* name) {
    const char* identity = cfw_app_mainmenu_identity(name);
    size_t count = CharList_size(app->mainmenu_app_exes);
    for(size_t i = 0; i <= count; i++) {
        const char* current = i < count ?
                                  *CharList_cget(app->mainmenu_app_exes, i) :
                                  FLIPPER_EXTERNAL_APPS[FLIPPER_EXTERNAL_APPS_COUNT - 1].path;
        current = cfw_app_mainmenu_identity(current);
        if(!strcmp(identity, current) ||
           (identity[0] == '/' && current[0] == '/' &&
            storage_common_equivalent_path(app->storage, identity, current)))
            return true;
    }
    return false;
}

bool cfw_app_add_mainmenu_app(CFWApp* app, FuriString* exe) {
    if(cfw_app_mainmenu_has_item(app, furi_string_get_cstr(exe)) &&
       cfw_app_mainmenu_message(
           app, "Already in Main Menu", "Add another shortcut?", "Cancel", "Add") !=
           DialogMessageButtonRight)
        return false;
    size_t count = CharList_size(app->mainmenu_app_exes);
    cfw_app_push_mainmenu_app(app, exe);
    if(CharList_size(app->mainmenu_app_exes) == count) return false;
    app->mainmenu_app_index = count;
    app->save_mainmenu_apps = true;
    return true;
}

void cfw_app_load_mainmenu_apps(CFWApp* app) {
    app->mainmenu_saved_start = cfw_settings.start_point;
    app->mainmenu_config =
        main_menu_config_load(app->storage, cfw_app_read_mainmenu_entry, app, true);
    if(app->mainmenu_config.state == MainMenuMissing ||
       app->mainmenu_config.state == MainMenuUnreadable ||
       app->mainmenu_config.state == MainMenuUnsupported) {
        FuriString* label = furi_string_alloc();
        FuriString* entry = furi_string_alloc();
        for(size_t i = 0; i < FLIPPER_APPS_COUNT; i++) {
            furi_string_set(label, FLIPPER_APPS[i].name);
            furi_string_set(entry, FLIPPER_APPS[i].name);
            cfw_app_push_mainmenu_app_raw(app, label, entry);
        }
        // The loader provides the final CFW Settings shortcut.
        for(size_t i = 0; i < FLIPPER_EXTERNAL_APPS_COUNT - 1; i++) {
            furi_string_set(label, FLIPPER_EXTERNAL_APPS[i].name);
            furi_string_set(entry, FLIPPER_EXTERNAL_APPS[i].name);
            cfw_app_push_mainmenu_app_raw(app, label, entry);
        }
        furi_string_free(entry);
        furi_string_free(label);
    }
}

void cfw_app_empty_mainmenu_apps(CFWApp* app) {
    CharList_it_t it;
    for(CharList_it(it, app->mainmenu_app_labels); !CharList_end_p(it); CharList_next(it)) {
        free(*CharList_cref(it));
    }
    CharList_reset(app->mainmenu_app_labels);
    for(CharList_it(it, app->mainmenu_app_exes); !CharList_end_p(it); CharList_next(it)) {
        free(*CharList_cref(it));
    }
    CharList_reset(app->mainmenu_app_exes);
}

bool cfw_app_push_gamemenu_app(CFWApp* app, const char* path) {
    for(size_t i = 0; i < CharList_size(app->gamemenu_app_exes); i++) {
        if(strcmp(*CharList_get(app->gamemenu_app_exes, i), path) == 0) return false;
    }
    FuriString* exe = furi_string_alloc_set_str(path);
    FuriString* label = furi_string_alloc();
    uint8_t unused_icon[FAP_MANIFEST_MAX_ICON_SIZE];
    uint8_t* unused_icon_ptr = unused_icon;
    flipper_application_load_name_and_icon(exe, app->storage, &unused_icon_ptr, label);
    if(furi_string_start_with(label, "[")) {
        size_t trim = furi_string_search_str(label, "] ", 1);
        if(trim != FURI_STRING_FAILURE) furi_string_right(label, trim + 2);
    }
    CharList_push_back(app->gamemenu_app_exes, strdup(path));
    CharList_push_back(app->gamemenu_app_labels, strdup(furi_string_get_cstr(label)));
    furi_string_free(label);
    furi_string_free(exe);
    return true;
}

static void cfw_app_load_game(const char* path, void* context) {
    cfw_app_push_gamemenu_app(context, path);
}

void cfw_app_load_gamemenu_apps(CFWApp* app) {
    app->gamemenu_source = game_menu_load(app->storage, cfw_app_load_game, app);
    app->gamemenu_apps_loaded = true;
}

void cfw_app_empty_gamemenu_apps(CFWApp* app) {
    for(size_t i = 0; i < CharList_size(app->gamemenu_app_labels); i++) {
        free(*CharList_get(app->gamemenu_app_labels, i));
        free(*CharList_get(app->gamemenu_app_exes, i));
    }
    CharList_reset(app->gamemenu_app_labels);
    CharList_reset(app->gamemenu_app_exes);
}

void cfw_app_gamemenu_save_error(CFWApp* app) {
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "Game menu not saved", 64, 8, AlignCenter, AlignCenter);
    dialog_message_set_text(
        message,
        "Check storage and retry.\nYour edits are still here.",
        64,
        32,
        AlignCenter,
        AlignCenter);
    dialog_message_set_buttons(message, NULL, NULL, "OK");
    dialog_message_show(app->dialogs, message);
    dialog_message_free(message);
}

CFWApp* cfw_app_alloc() {
    CFWApp* app = malloc(sizeof(CFWApp));
    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->desktop = furi_record_open(RECORD_DESKTOP);
    app->dolphin = furi_record_open(RECORD_DOLPHIN);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->expansion = furi_record_open(RECORD_EXPANSION);
    app->notification = furi_record_open(RECORD_NOTIFICATION);

    // View Dispatcher and Scene Manager
    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&cfw_app_scene_handlers, app);

    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);

    view_dispatcher_set_custom_event_callback(app->view_dispatcher, cfw_app_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, cfw_app_back_event_callback);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    // Gui Modules
    app->var_item_list = variable_item_list_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher,
        CFWAppViewVarItemList,
        variable_item_list_get_view(app->var_item_list));

    app->submenu = submenu_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, CFWAppViewSubmenu, submenu_get_view(app->submenu));

    app->text_input = text_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, CFWAppViewTextInput, text_input_get_view(app->text_input));

    app->byte_input = byte_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, CFWAppViewByteInput, byte_input_get_view(app->byte_input));

    app->number_input = number_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, CFWAppViewNumberInput, number_input_get_view(app->number_input));

    app->popup = popup_alloc();
    view_dispatcher_add_view(app->view_dispatcher, CFWAppViewPopup, popup_get_view(app->popup));

    app->dialog_ex = dialog_ex_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, CFWAppViewDialogEx, dialog_ex_get_view(app->dialog_ex));

    app->widget = widget_alloc();
    view_dispatcher_add_view(app->view_dispatcher, CFWAppViewWidget, widget_get_view(app->widget));

    // Settings init

    app->asset_pack_index = 0;
    CharList_init(app->asset_pack_names);
    File* folder = storage_file_alloc(app->storage);
    FileInfo info;
    char* name = malloc(ASSET_PACKS_NAME_LEN);
    if(storage_dir_open(folder, ASSET_PACKS_PATH)) {
        while(storage_dir_read(folder, &info, name, ASSET_PACKS_NAME_LEN)) {
            if(info.flags & FSF_DIRECTORY && name[0] != '.') {
                char* copy = strdup(name);
                size_t idx = 0;
                for(; idx < CharList_size(app->asset_pack_names); idx++) {
                    char* comp = *CharList_get(app->asset_pack_names, idx);
                    if(strcasecmp(copy, comp) < 0) {
                        break;
                    }
                }
                CharList_push_at(app->asset_pack_names, idx, copy);
                if(app->asset_pack_index != 0) {
                    if(idx < app->asset_pack_index) app->asset_pack_index++;
                } else {
                    if(strcmp(copy, cfw_settings.asset_pack) == 0) app->asset_pack_index = idx + 1;
                }
            }
        }
    }
    free(name);
    storage_file_free(folder);

    CharList_init(app->mainmenu_app_labels);
    CharList_init(app->mainmenu_app_exes);
    cfw_app_load_mainmenu_apps(app);
    CharList_init(app->gamemenu_app_labels);
    CharList_init(app->gamemenu_app_exes);
    app->gamemenu_app_index = 0;
    app->gamemenu_apps_loaded = false;
    app->save_gamemenu_apps = false;

    desktop_api_get_settings(app->desktop, &app->desktop_settings);

    FlipperFormat* file = flipper_format_file_alloc(app->storage);
    FrequencyList_init(app->subghz_static_freqs);
    FrequencyList_init(app->subghz_hopper_freqs);
    app->subghz_use_defaults = true;
    do {
        uint32_t temp;
        if(!flipper_format_file_open_existing(file, EXT_PATH("subghz/assets/setting_user.txt")))
            break;

        flipper_format_read_bool(file, "Add_standard_frequencies", &app->subghz_use_defaults, 1);

        if(!flipper_format_rewind(file)) break;
        while(flipper_format_read_uint32(file, "Frequency", &temp, 1)) {
            if(furi_hal_subghz_is_frequency_valid(temp)) {
                FrequencyList_push_back(app->subghz_static_freqs, temp);
            }
        }

        if(!flipper_format_rewind(file)) break;
        while(flipper_format_read_uint32(file, "Hopper_frequency", &temp, 1)) {
            if(furi_hal_subghz_is_frequency_valid(temp)) {
                FrequencyList_push_back(app->subghz_hopper_freqs, temp);
            }
        }
    } while(false);
    flipper_format_free(file);

    file = flipper_format_file_alloc(app->storage);
    if(flipper_format_file_open_existing(file, "/ext/subghz/assets/extend_range.txt")) {
        flipper_format_read_bool(file, "use_ext_range_at_own_risk", &app->subghz_extend, 1);
        flipper_format_read_bool(file, "ignore_default_tx_region", &app->subghz_bypass, 1);
    }
    flipper_format_free(file);

    strlcpy(app->device_name, furi_hal_version_get_name_ptr(), FURI_HAL_VERSION_ARRAY_NAME_LENGTH);

    // Seed the MAC/serial spoof from the file (not the live HAL) so the spoof
    // scene can distinguish Real (all-zero) from Custom and pre-fill the editor.
    memset(app->spoof_mac, 0, sizeof(app->spoof_mac));
    memset(app->spoof_serial, 0, sizeof(app->spoof_serial));
    app->name_spoofed = false;
    {
        FlipperFormat* ns_file = flipper_format_file_alloc(app->storage);
        FuriString* ns_str = furi_string_alloc();
        do {
            uint32_t ns_version;
            if(!flipper_format_file_open_existing(ns_file, NAMESPOOF_PATH)) break;
            if(!flipper_format_read_header(ns_file, ns_str, &ns_version)) break;
            if(furi_string_cmp_str(ns_str, NAMESPOOF_HEADER) || ns_version != NAMESPOOF_VERSION)
                break;
            flipper_format_rewind(ns_file);
            app->name_spoofed = flipper_format_read_string(ns_file, NAMESPOOF_KEY_NAME, ns_str) &&
                                furi_string_size(ns_str) > 0;
            flipper_format_rewind(ns_file);
            flipper_format_read_hex(
                ns_file, NAMESPOOF_KEY_MAC, app->spoof_mac, sizeof(app->spoof_mac));
            flipper_format_rewind(ns_file);
            flipper_format_read_hex(
                ns_file, NAMESPOOF_KEY_SERIAL, app->spoof_serial, sizeof(app->spoof_serial));
        } while(false);
        furi_string_free(ns_str);
        flipper_format_free(ns_file);
    }

    DolphinStats stats = dolphin_stats(app->dolphin);
    app->dolphin_xp = stats.icounter;
    app->dolphin_angry = stats.butthurt;

    // Will be "(version) (commit or date)"
    app->version_tag = furi_string_alloc_set(version_get_version(NULL));
    size_t separator = furi_string_size(app->version_tag);
    // Need canvas to calculate text length
    Canvas* canvas = gui_direct_draw_acquire(app->gui);
    canvas_set_font(canvas, FontPrimary);
    if(furi_string_equal(app->version_tag, "rm-dev")) {
        // Add space, add commit sha
        furi_string_cat_printf(app->version_tag, " %s", version_get_githash(NULL));
        // Make uppercase
        for(size_t i = 0; i < furi_string_size(app->version_tag); ++i) {
            furi_string_set_char(
                app->version_tag, i, toupper(furi_string_get_char(app->version_tag, i)));
        }
        // Remove sha digits if necessary
        while(canvas_string_width(canvas, furi_string_get_cstr(app->version_tag)) >=
              canvas_width(canvas) - 8) {
            furi_string_left(app->version_tag, furi_string_size(app->version_tag) - 1);
        }
    } else {
        // Make uppercase, add space, add build date
        furi_string_replace(app->version_tag, "rm", "RM");
        furi_string_cat_printf(app->version_tag, " %s", version_get_builddate(NULL));
    }
    // Add spaces to align right
    while(canvas_string_width(canvas, furi_string_get_cstr(app->version_tag)) <=
          canvas_width(canvas) - 13) {
        furi_string_replace_at(app->version_tag, separator, 0, " ");
    }
    gui_direct_draw_release(app->gui);

    return app;
}

void cfw_app_free(CFWApp* app) {
    furi_assert(app);

    // Gui modules
    view_dispatcher_remove_view(app->view_dispatcher, CFWAppViewVarItemList);
    variable_item_list_free(app->var_item_list);
    view_dispatcher_remove_view(app->view_dispatcher, CFWAppViewSubmenu);
    submenu_free(app->submenu);
    view_dispatcher_remove_view(app->view_dispatcher, CFWAppViewTextInput);
    text_input_free(app->text_input);
    view_dispatcher_remove_view(app->view_dispatcher, CFWAppViewByteInput);
    byte_input_free(app->byte_input);
    view_dispatcher_remove_view(app->view_dispatcher, CFWAppViewNumberInput);
    number_input_free(app->number_input);
    view_dispatcher_remove_view(app->view_dispatcher, CFWAppViewPopup);
    popup_free(app->popup);
    view_dispatcher_remove_view(app->view_dispatcher, CFWAppViewDialogEx);
    dialog_ex_free(app->dialog_ex);
    view_dispatcher_remove_view(app->view_dispatcher, CFWAppViewWidget);
    widget_free(app->widget);

    // View Dispatcher and Scene Manager
    view_dispatcher_free(app->view_dispatcher);
    scene_manager_free(app->scene_manager);

    // Settings deinit

    CharList_it_t it;
    for(CharList_it(it, app->asset_pack_names); !CharList_end_p(it); CharList_next(it)) {
        free(*CharList_cref(it));
    }
    CharList_clear(app->asset_pack_names);

    cfw_app_empty_mainmenu_apps(app);
    CharList_clear(app->mainmenu_app_labels);
    CharList_clear(app->mainmenu_app_exes);
    cfw_app_empty_gamemenu_apps(app);
    CharList_clear(app->gamemenu_app_labels);
    CharList_clear(app->gamemenu_app_exes);

    FrequencyList_clear(app->subghz_static_freqs);
    FrequencyList_clear(app->subghz_hopper_freqs);

    furi_string_free(app->version_tag);

    // Records
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_EXPANSION);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_DOLPHIN);
    furi_record_close(RECORD_DESKTOP);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
}

extern int32_t cfw_app(void* p) {
    CFWApp* app = cfw_app_alloc();
    passport_settings_load(&app->passport);

    // Check for command line arguments to navigate to specific scenes
    uint32_t first_scene = CFWAppSceneStart;
    if(p && strlen(p)) {
        if(!strcmp(p, "MiscScreen")) {
            first_scene = CFWAppSceneMiscScreen;
        } else if(!strcmp(p, "Interface")) {
            first_scene = CFWAppSceneInterface;
        }
    }

    scene_manager_next_scene(app->scene_manager, first_scene);
    view_dispatcher_run(app->view_dispatcher);
    cfw_app_free(app);
    return 0;
}
