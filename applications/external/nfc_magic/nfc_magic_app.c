#include "nfc_magic_app_i.h"
#include "magic/protocols/gen4/gen4.h"

bool nfc_magic_app_custom_event_callback(void* context, uint32_t event) {
    furi_assert(context);
    NfcMagicApp* instance = context;

    return scene_manager_handle_custom_event(instance->scene_manager, event);
}

bool nfc_magic_app_back_event_callback(void* context) {
    furi_assert(context);
    NfcMagicApp* instance = context;

    return scene_manager_handle_back_event(instance->scene_manager);
}

void nfc_magic_app_tick_event_callback(void* context) {
    furi_assert(context);
    NfcMagicApp* instance = context;

    scene_manager_handle_tick_event(instance->scene_manager);
}

void nfc_magic_app_show_loading_popup(void* context, bool show) {
    NfcMagicApp* instance = context;

    if(show) {
        // Raise timer priority so that animations can play
        furi_timer_set_thread_priority(FuriTimerThreadPriorityElevated);
        view_dispatcher_switch_to_view(instance->view_dispatcher, NfcMagicAppViewLoading);
    } else {
        // Restore default timer priority
        furi_timer_set_thread_priority(FuriTimerThreadPriorityNormal);
    }
}

NfcMagicApp* nfc_magic_app_alloc() {
    NfcMagicApp* instance = malloc(sizeof(NfcMagicApp));

    instance->view_dispatcher = view_dispatcher_alloc();
    instance->scene_manager = scene_manager_alloc(&nfc_magic_scene_handlers, instance);
    view_dispatcher_set_event_callback_context(instance->view_dispatcher, instance);
    view_dispatcher_set_custom_event_callback(
        instance->view_dispatcher, nfc_magic_app_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        instance->view_dispatcher, nfc_magic_app_back_event_callback);
    view_dispatcher_set_tick_event_callback(
        instance->view_dispatcher, nfc_magic_app_tick_event_callback, 100);

    // NFC source device
    instance->source_dev = nfc_device_alloc();
    nfc_device_set_loading_callback(
        instance->source_dev, nfc_magic_app_show_loading_popup, instance);
    instance->file_path = furi_string_alloc_set(NFC_APP_FOLDER);
    instance->file_name = furi_string_alloc();

    // NFC target device
    instance->target_dev = nfc_device_alloc();

    // NFC dump data
    instance->dump_data = mf_classic_alloc();

    // Open GUI record
    instance->gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(
        instance->view_dispatcher, instance->gui, ViewDispatcherTypeFullscreen);

    // Open Notification record
    instance->notifications = furi_record_open(RECORD_NOTIFICATION);

    // Open Dialogs
    instance->dialogs = furi_record_open(RECORD_DIALOGS);

    // Open Storage
    instance->storage = furi_record_open(RECORD_STORAGE);

    // Submenu
    instance->submenu = submenu_alloc();
    view_dispatcher_add_view(
        instance->view_dispatcher, NfcMagicAppViewMenu, submenu_get_view(instance->submenu));

    // Popup
    instance->popup = popup_alloc();
    view_dispatcher_add_view(
        instance->view_dispatcher, NfcMagicAppViewPopup, popup_get_view(instance->popup));

    // Loading
    instance->loading = loading_alloc();
    view_dispatcher_add_view(
        instance->view_dispatcher, NfcMagicAppViewLoading, loading_get_view(instance->loading));

    // Text Input
    instance->text_input = text_input_alloc();
    view_dispatcher_add_view(
        instance->view_dispatcher,
        NfcMagicAppViewTextInput,
        text_input_get_view(instance->text_input));

    // Byte Input
    instance->byte_input = byte_input_alloc();
    view_dispatcher_add_view(
        instance->view_dispatcher,
        NfcMagicAppViewByteInput,
        byte_input_get_view(instance->byte_input));

    // Custom Widget
    instance->widget = widget_alloc();
    view_dispatcher_add_view(
        instance->view_dispatcher, NfcMagicAppViewWidget, widget_get_view(instance->widget));

    instance->gen4_data = gen4_alloc();

    // Dict attack
    instance->dict_attack = dict_attack_alloc();
    view_dispatcher_add_view(
        instance->view_dispatcher,
        NfcMagicAppViewDictAttack,
        dict_attack_get_view(instance->dict_attack));

    // Write problems
    instance->write_problems = write_problems_alloc();
    view_dispatcher_add_view(
        instance->view_dispatcher,
        NfcMagicAppViewWriteProblems,
        write_problems_get_view(instance->write_problems));

    instance->nfc = nfc_alloc();
    // iso15693_poller is allocated on demand by the ISO15693 scenes (see nfc_magic_app_i.h).
    instance->iso15693_poller = NULL;
    instance->iso15693_data = iso15693_3_alloc();
    instance->scanner = nfc_magic_scanner_alloc(instance->nfc, instance->storage);

    return instance;
}

void nfc_magic_app_free(NfcMagicApp* instance) {
    furi_assert(instance);

    // Nfc source device
    nfc_device_free(instance->source_dev);
    furi_string_free(instance->file_name);
    furi_string_free(instance->file_path);

    // Nfc target device
    nfc_device_free(instance->target_dev);

    // Nfc dump data
    mf_classic_free(instance->dump_data);

    // Submenu
    view_dispatcher_remove_view(instance->view_dispatcher, NfcMagicAppViewMenu);
    submenu_free(instance->submenu);

    // Popup
    view_dispatcher_remove_view(instance->view_dispatcher, NfcMagicAppViewPopup);
    popup_free(instance->popup);

    // Loading
    view_dispatcher_remove_view(instance->view_dispatcher, NfcMagicAppViewLoading);
    loading_free(instance->loading);

    // Text Input
    view_dispatcher_remove_view(instance->view_dispatcher, NfcMagicAppViewTextInput);
    text_input_free(instance->text_input);

    // Byte Input
    view_dispatcher_remove_view(instance->view_dispatcher, NfcMagicAppViewByteInput);
    byte_input_free(instance->byte_input);

    // Custom Widget
    view_dispatcher_remove_view(instance->view_dispatcher, NfcMagicAppViewWidget);
    widget_free(instance->widget);

    // Dict attack
    view_dispatcher_remove_view(instance->view_dispatcher, NfcMagicAppViewDictAttack);
    dict_attack_free(instance->dict_attack);

    // Write problems
    view_dispatcher_remove_view(instance->view_dispatcher, NfcMagicAppViewWriteProblems);
    write_problems_free(instance->write_problems);

    // View Dispatcher
    view_dispatcher_free(instance->view_dispatcher);

    // Scene Manager
    scene_manager_free(instance->scene_manager);

    // GUI
    furi_record_close(RECORD_GUI);
    instance->gui = NULL;

    // Notifications
    furi_record_close(RECORD_NOTIFICATION);
    instance->notifications = NULL;

    // Dialogs
    furi_record_close(RECORD_DIALOGS);
    instance->dialogs = NULL;

    gen4_free(instance->gen4_data);

    iso15693_3_free(instance->iso15693_data);
    nfc_magic_scanner_free(instance->scanner);
    nfc_free(instance->nfc);

    // Storage, closed after the scanner: the scanner borrows this handle for its key cache lookups.
    furi_record_close(RECORD_STORAGE);
    instance->storage = NULL;

    free(instance);
}

// The dict attack owns exactly one key source at a time: a KeysDict for a dictionary phase, a
// MfcKeyCache for the key cache phase. Freeing through here and dropping the pointer keeps every
// exit path -- the phase chain, the scene's on_exit, a write-check back-out -- from freeing the
// same one twice.
void nfc_magic_app_free_dict_attack_keys(NfcMagicApp* instance) {
    furi_assert(instance);

    if(instance->nfc_dict_context.dict) {
        keys_dict_free(instance->nfc_dict_context.dict);
        instance->nfc_dict_context.dict = NULL;
    }
    if(instance->nfc_dict_context.key_cache) {
        mfc_key_cache_free(instance->nfc_dict_context.key_cache);
        instance->nfc_dict_context.key_cache = NULL;
    }
}

static const NotificationSequence nfc_magic_sequence_blink_start_cyan = {
    &message_blink_start_10,
    &message_blink_set_color_cyan,
    &message_do_not_reset,
    NULL,
};

static const NotificationSequence nfc_magic_sequence_blink_stop = {
    &message_blink_stop,
    NULL,
};

void nfc_magic_app_blink_start(NfcMagicApp* instance) {
    notification_message(instance->notifications, &nfc_magic_sequence_blink_start_cyan);
}

void nfc_magic_app_blink_stop(NfcMagicApp* instance) {
    notification_message(instance->notifications, &nfc_magic_sequence_blink_stop);
}

static bool nfc_magic_set_shadow_file_path(FuriString* file_path, FuriString* shadow_file_path) {
    furi_assert(file_path);
    furi_assert(shadow_file_path);

    bool shadow_file_path_set = false;
    if(furi_string_end_with(file_path, NFC_APP_SHADOW_EXTENSION)) {
        furi_string_set(shadow_file_path, file_path);
        shadow_file_path_set = true;
    } else if(furi_string_end_with(file_path, NFC_APP_EXTENSION)) {
        size_t path_len = furi_string_size(file_path);
        // Cut .nfc
        furi_string_set_n(shadow_file_path, file_path, 0, path_len - 4);
        furi_string_cat_printf(shadow_file_path, "%s", NFC_APP_SHADOW_EXTENSION);
        shadow_file_path_set = true;
    }

    return shadow_file_path_set;
}

static bool nfc_magic_has_shadow_file_internal(NfcMagicApp* instance, FuriString* path) {
    furi_assert(path);

    bool has_shadow_file = false;
    FuriString* shadow_file_path = furi_string_alloc();
    do {
        if(furi_string_empty(path)) break;
        if(!nfc_magic_set_shadow_file_path(path, shadow_file_path)) break;
        has_shadow_file =
            storage_common_exists(instance->storage, furi_string_get_cstr(shadow_file_path));
    } while(false);

    furi_string_free(shadow_file_path);

    return has_shadow_file;
}

bool nfc_magic_load_file(NfcMagicApp* instance, FuriString* path, bool show_dialog) {
    furi_assert(instance);
    furi_assert(path);
    bool result = false;

    FuriString* load_path = furi_string_alloc();
    if(nfc_magic_has_shadow_file_internal(instance, path)) {
        nfc_magic_set_shadow_file_path(path, load_path);
    } else if(furi_string_end_with(path, NFC_APP_SHADOW_EXTENSION)) {
        size_t path_len = furi_string_size(path);
        furi_string_set_n(load_path, path, 0, path_len - 4);
        furi_string_cat_printf(load_path, "%s", NFC_APP_EXTENSION);
    } else {
        furi_string_set(load_path, path);
    }

    result = nfc_device_load(instance->source_dev, furi_string_get_cstr(load_path));

    if(result) {
        path_extract_filename(load_path, instance->file_name, true);
    }

    if((!result) && (show_dialog)) {
        dialog_message_show_storage_error(instance->dialogs, "Cannot load\nkey file");
    }

    furi_string_free(load_path);

    return result;
}

bool nfc_magic_load_from_file_select(NfcMagicApp* instance) {
    furi_assert(instance);

    DialogsFileBrowserOptions browser_options;
    dialog_file_browser_set_basic_options(&browser_options, NFC_APP_EXTENSION, &I_Nfc_10px);
    browser_options.base_path = NFC_APP_FOLDER;
    browser_options.hide_dot_files = true;

    // Input events and views are managed by file_browser
    bool result = dialog_file_browser_show(
        instance->dialogs, instance->file_path, instance->file_path, &browser_options);

    if(result) {
        result = nfc_magic_load_file(instance, instance->file_path, true);
    }

    return result;
}

uint8_t nfc_magic_app_get_write_uid_len(const NfcMagicApp* instance) {
    furi_assert(instance);

    switch(instance->protocol) {
    case NfcMagicProtocolGen1:
        // 0 when the tag never activated: its length is unknown, and guessing it could put a
        // 4-byte layout on a 7-byte tag or the other way round.
        return instance->gen1_uid_len;
    case NfcMagicProtocolGen2:
    case NfcMagicProtocolClassic:
        return (instance->card_uid_len == 4 || instance->card_uid_len == 7) ?
                   instance->card_uid_len :
                   0;
    case NfcMagicProtocolGen4:
        // The config decides what the card announces, whatever block 0 holds.
        return gen4_config_get_write_uid_len(&instance->gen4_data->config);
    case NfcMagicProtocolUscuidUl:
    case NfcMagicProtocolUscuidUlNotDetected:
        return 7; // an Ultralight UID is always double size
    default:
        return 0;
    }
}

uint16_t nfc_magic_app_get_missing_blocks(const NfcMagicApp* instance, uint8_t* bitmap) {
    furi_assert(instance);

    if(bitmap) memset(bitmap, 0, GEN2_POLLER_BLOCK_BITMAP_SIZE);
    if(nfc_device_get_protocol(instance->source_dev) != NfcProtocolMfClassic) return 0;

    const MfClassicData* mfc_data =
        nfc_device_get_data(instance->source_dev, NfcProtocolMfClassic);
    const uint16_t total_blocks = mf_classic_get_total_block_num(mfc_data->type);
    uint16_t missing = 0;
    for(uint16_t i = 0; i < total_blocks; i++) {
        if(mf_classic_is_block_read(mfc_data, i)) continue;
        if(bitmap) bitmap[i >> 3] |= (1u << (i & 7u));
        missing++;
    }
    return missing;
}

bool nfc_magic_app_is_source_empty(const NfcMagicApp* instance) {
    furi_assert(instance);

    if(nfc_device_get_protocol(instance->source_dev) != NfcProtocolMfClassic) return false;
    const MfClassicData* mfc_data =
        nfc_device_get_data(instance->source_dev, NfcProtocolMfClassic);
    return nfc_magic_app_get_missing_blocks(instance, NULL) ==
           mf_classic_get_total_block_num(mfc_data->type);
}

void nfc_magic_app_switch_to_card_menu(NfcMagicApp* instance) {
    furi_assert(instance);

    // Only one of these is ever on the stack: the scan leads to the menu of the card it found.
    static const uint32_t card_menus[] = {
        NfcMagicSceneGen1Menu,
        NfcMagicSceneGen2Menu,
        NfcMagicSceneMfClassicMenu,
        NfcMagicSceneGen4Menu,
        NfcMagicSceneUscuidUlMenu,
        NfcMagicSceneIso15693,
        NfcMagicSceneStart, // always there, should a menu ever be missing from this list
    };
    scene_manager_search_and_switch_to_previous_scene_one_of(
        instance->scene_manager, card_menus, COUNT_OF(card_menus));
}

bool nfc_magic_app_retry(NfcMagicApp* instance) {
    furi_assert(instance);

    if(instance->gen2_card_changed &&
       scene_manager_search_and_switch_to_previous_scene(
           instance->scene_manager, NfcMagicSceneMfClassicDictAttack)) {
        return true;
    }
    return scene_manager_previous_scene(instance->scene_manager);
}

void nfc_magic_app_start_write_uid(NfcMagicApp* instance) {
    furi_assert(instance);

    instance->new_uid_len = nfc_magic_app_get_write_uid_len(instance);
    furi_check(instance->new_uid_len == 4 || instance->new_uid_len == 7);

    if(instance->card_uid_len == instance->new_uid_len) {
        memcpy(instance->new_uid, instance->card_uid, instance->new_uid_len);
    } else {
        // A tag that only answered its backdoor gave no UID to start from.
        memset(instance->new_uid, 0, sizeof(instance->new_uid));
    }
    instance->write_uid_mode = true;
}

int32_t nfc_magic_app(void* p) {
    UNUSED(p);
    NfcMagicApp* instance = nfc_magic_app_alloc();

    scene_manager_next_scene(instance->scene_manager, NfcMagicSceneStart);

    view_dispatcher_run(instance->view_dispatcher);

    nfc_magic_app_free(instance);

    return 0;
}
