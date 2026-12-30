#include "nfc_magic_app_i.h"
#include "magic/protocols/gen4/gen4.h"

#include "nfc_magic_icons.h"

bool nfc_magic_app_custom_event_callback(void* context, uint32_t event) {
    furi_assert(context);
    NfcMagicApp* instance = context;
    // A key that was pressed on a screen that is gone
    if(!magic_view_take_event(instance->magic_view, &event)) return true;

    if(scene_manager_handle_custom_event(instance->scene_manager, event)) return true;
    // The left button is the way out, the same as Back but where a scene says otherwise
    return event == MagicViewEventLeft && scene_manager_handle_back_event(instance->scene_manager);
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

static void nfc_magic_app_magic_view_callback(void* context, uint32_t event) {
    NfcMagicApp* instance = context;

    view_dispatcher_send_custom_event(instance->view_dispatcher, event);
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

    // The app's own screens
    instance->magic_view = magic_view_alloc(nfc_magic_app_magic_view_callback, instance);
    view_dispatcher_add_view(
        instance->view_dispatcher,
        NfcMagicAppViewMagic,
        magic_view_get_view(instance->magic_view));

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

    instance->nfc = nfc_alloc();
    instance->iso15693_data = iso15693_3_alloc();

    instance->plugin_loader = nfc_magic_plugin_loader_alloc(instance->storage);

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

    // The app's own screens
    view_dispatcher_remove_view(instance->view_dispatcher, NfcMagicAppViewMagic);
    magic_view_free(instance->magic_view);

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
    nfc_magic_plugin_loader_free(instance->plugin_loader);
    nfc_free(instance->nfc);

    // Storage, closed after the plugins: they are loaded with this handle.
    furi_record_close(RECORD_STORAGE);
    instance->storage = NULL;

    free(instance);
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

// The firmware loads a MIFARE Classic dump of an old format, before "Data format version: 2", but marks
// none of its blocks as read: that format had no way to tell. A sector that was never read is all zeros
// in it, and zeros are not valid access bits, so those tell. Without this such a file looks empty.
static void nfc_magic_app_restore_read_blocks(NfcMagicApp* instance) {
    if(nfc_device_get_protocol(instance->source_dev) != NfcProtocolMfClassic) return;
    if(!nfc_magic_app_is_source_empty(instance)) return;

    MfClassicData* data = mf_classic_alloc();
    mf_classic_copy(data, nfc_device_get_data(instance->source_dev, NfcProtocolMfClassic));
    for(uint16_t i = 0; i < mf_classic_get_total_block_num(data->type); i++) {
        const MfClassicSectorTrailer* trailer =
            mf_classic_get_sector_trailer_by_sector(data, mf_classic_get_sector_by_block(i));
        const uint8_t* bits = trailer->access_bits.data;
        if(bits[0] || bits[1] || bits[2]) FURI_BIT_SET(data->block_read_mask[i / 32], i % 32);
    }
    nfc_device_set_data(instance->source_dev, NfcProtocolMfClassic, data);
    mf_classic_free(data);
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
        nfc_magic_app_restore_read_blocks(instance);
        path_extract_filename(load_path, instance->file_name, true);
    }

    if((!result) && (show_dialog)) {
        dialog_message_show_storage_error(instance->dialogs, "Cannot load\nthe file");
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

bool nfc_magic_app_is_source_in_pages(const NfcMagicApp* instance) {
    furi_assert(instance);

    return nfc_device_get_protocol(instance->source_dev) == NfcProtocolMfUltralight;
}

uint16_t nfc_magic_app_get_source_size(const NfcMagicApp* instance) {
    furi_assert(instance);

    const NfcProtocol protocol = nfc_device_get_protocol(instance->source_dev);
    if(protocol == NfcProtocolMfClassic) {
        const MfClassicData* data = nfc_device_get_data(instance->source_dev, protocol);
        return mf_classic_get_total_block_num(data->type);
    }
    if(protocol == NfcProtocolMfUltralight) {
        const MfUltralightData* data = nfc_device_get_data(instance->source_dev, protocol);
        return MAX(data->pages_total, data->pages_read);
    }
    return 0;
}

bool nfc_magic_app_is_in_source(const NfcMagicApp* instance, uint16_t index) {
    furi_assert(instance);

    const NfcProtocol protocol = nfc_device_get_protocol(instance->source_dev);
    if(protocol == NfcProtocolMfClassic) {
        return mf_classic_is_block_read(
            nfc_device_get_data(instance->source_dev, protocol), index);
    }
    if(protocol == NfcProtocolMfUltralight) {
        const MfUltralightData* data = nfc_device_get_data(instance->source_dev, protocol);
        return index < data->pages_read;
    }
    return true;
}

uint16_t nfc_magic_app_get_source_gaps(const NfcMagicApp* instance) {
    const uint16_t size = nfc_magic_app_get_source_size(instance);
    uint16_t gaps = 0;
    for(uint16_t i = 0; i < size; i++) {
        if(!nfc_magic_app_is_in_source(instance, i)) gaps++;
    }
    return gaps;
}

bool nfc_magic_app_is_only_password_missing(const NfcMagicApp* instance) {
    furi_assert(instance);

    if(!nfc_magic_app_is_source_in_pages(instance)) return false;
    const MfUltralightData* data =
        nfc_device_get_data(instance->source_dev, NfcProtocolMfUltralight);
    if(data->type == MfUltralightTypeMfulC) return !mf_ultralight_3des_key_valid(data);
    const uint8_t password_page = mf_ultralight_get_pwd_page_num(data->type);
    return password_page && data->pages_read == password_page;
}

bool nfc_magic_app_is_source_empty(const NfcMagicApp* instance) {
    const uint16_t size = nfc_magic_app_get_source_size(instance);
    return size && nfc_magic_app_get_source_gaps(instance) == size;
}

bool nfc_magic_app_has_keys(const NfcMagicApp* instance) {
    furi_assert(instance);

    return instance->protocol == NfcMagicProtocolGen2 ||
           instance->protocol == NfcMagicProtocolClassic;
}

void nfc_magic_app_switch_to_card_menu(NfcMagicApp* instance) {
    furi_assert(instance);

    // Only one card's menu is ever on the stack: the scan leads to the menu of the card it found.
    static const uint32_t card_menus[] = {
        NfcMagicSceneGen1Menu,
        NfcMagicSceneGen2Menu,
        NfcMagicSceneGen4Menu,
        NfcMagicSceneUscuidUlMenu,
        NfcMagicSceneIso15693,
        NfcMagicSceneGen4ActionsMenu, // a reset needs no scan, so no card menu either
        NfcMagicSceneStart, // always there: a plugin can fail to load before there is a card menu
    };
    scene_manager_search_and_switch_to_previous_scene_one_of(
        instance->scene_manager, card_menus, COUNT_OF(card_menus));
}

void nfc_magic_app_switch_to_start(NfcMagicApp* instance) {
    furi_assert(instance);

    scene_manager_search_and_switch_to_previous_scene(instance->scene_manager, NfcMagicSceneStart);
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

static void
    nfc_magic_app_next_scene(NfcMagicApp* instance, NfcMagicScene scene, uint32_t scene_state) {
    furi_assert(instance);

    scene_manager_set_scene_state(instance->scene_manager, scene, scene_state);
    scene_manager_next_scene(instance->scene_manager, scene);
}

void nfc_magic_app_show_success(NfcMagicApp* instance, NfcMagicSuccess success) {
    nfc_magic_app_next_scene(instance, NfcMagicSceneSuccess, success);
}

void nfc_magic_app_show_fail(NfcMagicApp* instance, NfcMagicFailReason reason) {
    nfc_magic_app_next_scene(instance, NfcMagicSceneFail, reason);
}

void nfc_magic_app_show_partial(NfcMagicApp* instance, bool is_wipe) {
    nfc_magic_app_next_scene(instance, NfcMagicScenePartial, is_wipe);
}

void nfc_magic_app_show_wrong_file(NfcMagicApp* instance, NfcMagicWrongFile reason) {
    nfc_magic_app_next_scene(instance, NfcMagicSceneWrongCard, reason);
}

MagicModel* nfc_magic_app_open_screen(
    NfcMagicApp* instance,
    MagicScreen screen,
    const char* title,
    const char* info) {
    furi_assert(instance);

    return magic_view_open(instance->magic_view, screen, title, info);
}

void nfc_magic_app_show_screen(NfcMagicApp* instance) {
    furi_assert(instance);

    magic_view_commit(instance->magic_view);
    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcMagicAppViewMagic);
}

void nfc_magic_app_show_card_search(NfcMagicApp* instance, bool same_card) {
    MagicModel* model = nfc_magic_app_open_screen(instance, MagicScreenCard, NULL, NULL);
    magic_model_set_message(
        model, InkGlyphNone, same_card ? "Same card" : "Hold a card", "to the back", NULL);
    nfc_magic_app_show_screen(instance);
}

void nfc_magic_app_show_progress(
    NfcMagicApp* instance,
    const char* title,
    const char* info,
    bool is_pages) {
    MagicModel* model = nfc_magic_app_open_screen(instance, MagicScreenProgress, title, info);
    model->progress.unit = is_pages ? "pages" : "blocks";
    model->progress.done = instance->write_progress_current;
    model->progress.total = instance->write_progress_total;
    // Back is off for ISO15693 once the card is found, see its write scene
    model->footer = (instance->protocol == NfcMagicProtocolIso15693) ?
                        "Keep still, it can't be stopped" :
                        "Keep the card still";
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_app_is_working(NfcMagicApp* instance) {
    furi_assert(instance);

    return magic_view_get_screen(instance->magic_view) == MagicScreenProgress;
}

void nfc_magic_app_update_progress(NfcMagicApp* instance) {
    if(!nfc_magic_app_is_working(instance)) return;

    const NfcMagicPlugin* plugin = nfc_magic_plugin_loader_get(instance->plugin_loader);
    if(plugin->get_progress) instance->write_progress_current = plugin->get_progress(instance);
    magic_view_set_progress(
        instance->magic_view, instance->write_progress_current, instance->write_progress_total);
}

bool nfc_magic_app_load_plugin(NfcMagicApp* instance, NfcMagicPluginId id) {
    furi_assert(instance);

    const NfcMagicPluginError error = nfc_magic_plugin_loader_load(instance->plugin_loader, id);
    if(error == NfcMagicPluginErrorNone) return true;

    nfc_magic_app_show_fail(
        instance,
        (error == NfcMagicPluginErrorMemory) ? NfcMagicFailReasonNoMemory :
                                               NfcMagicFailReasonNoPlugin);
    return false;
}

void nfc_magic_app_start_job(NfcMagicApp* instance, NfcMagicJob job) {
    furi_assert(instance);

    instance->write_progress_current = 0;
    instance->write_failed_count = 0;
    memset(instance->write_failed_bitmap, 0, sizeof(instance->write_failed_bitmap));
    instance->card_lost = false;
    instance->gen2_card_changed = false;

    nfc_magic_app_blink_start(instance);
    instance->job = job;
    nfc_magic_plugin_loader_get(instance->plugin_loader)->start(instance);
}

void nfc_magic_app_stop_job(NfcMagicApp* instance) {
    furi_assert(instance);

    if(instance->job == NfcMagicJobNone) return;

    nfc_magic_plugin_loader_get(instance->plugin_loader)->stop(instance);
    instance->job = NfcMagicJobNone;
    nfc_magic_app_blink_stop(instance);
}

MagicModel* nfc_magic_app_open_card_menu(NfcMagicApp* instance) {
    furi_assert(instance);

    instance->write_uid_mode = false;
    char info[NFC_MAGIC_TEXT_UID_SIZE];
    nfc_magic_text_uid_end(info, sizeof(info), instance->card_uid, instance->card_uid_len);
    return nfc_magic_app_open_screen(
        instance, MagicScreenList, nfc_magic_app_get_card_name(instance), info);
}

const char* nfc_magic_app_get_card_name(const NfcMagicApp* instance) {
    furi_assert(instance);

    switch(instance->protocol) {
    case NfcMagicProtocolClassic:
        return "Classic";
    case NfcMagicProtocolGen4:
        return "Gen 4";
    case NfcMagicProtocolUscuidUl:
        // The variant, UL21 (Ultra) for one, is on the screen of the scan. This is the type that
        // decides which files fit.
        return instance->uscuid_ul_data.type_known ?
                   uscuid_ul_type_name(instance->uscuid_ul_data.type) :
                   nfc_magic_protocols_get_name(instance->protocol);
    case NfcMagicProtocolUscuidUlNotDetected:
        return "Ultralight";
    case NfcMagicProtocolIso15693:
        return "NfcV";
    default:
        return nfc_magic_protocols_get_name(instance->protocol);
    }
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

void nfc_magic_app_enter_write_uid(NfcMagicApp* instance) {
    nfc_magic_app_start_write_uid(instance);
    nfc_magic_app_next_scene(instance, NfcMagicSceneWriteUidSource, 0);
}

int32_t nfc_magic_app(void* p) {
    UNUSED(p);
    NfcMagicApp* instance = nfc_magic_app_alloc();

    scene_manager_next_scene(instance->scene_manager, NfcMagicSceneStart);

    view_dispatcher_run(instance->view_dispatcher);

    // The system can close the app on any screen, and its work must end while its plugin is still there
    scene_manager_stop(instance->scene_manager);

    nfc_magic_app_free(instance);

    return 0;
}
