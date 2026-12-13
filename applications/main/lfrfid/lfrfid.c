#include "lfrfid_i.h"
#include <dolphin/dolphin.h>
#include <loader/loader.h>
#include <flipper_application/application_manifest.h>
#include <lfrfid_icons.h>

#define TAG "LfRfid"
#include <applications/main/archive/helpers/archive_helpers_ext.h>

//TODO: use .txt file in resources for passwords.
const uint32_t default_passwords[] = {
    0x00000000, 0x00000001, 0x00000002, 0x0000000A, 0x0000000B, 0x00012323, 0x000D8787, 0x00434343,
    0x01010101, 0x01020304, 0x01234567, 0x02030405, 0x03040506, 0x04050607, 0x05060708, 0x05D73B9F,
    0x06070809, 0x0708090A, 0x07CEE75D, 0x07D7BB0B, 0x08090A0B, 0x090A0B0C, 0x0A0B0C0D, 0x0B0C0D0E,
    0x0C0D0E0F, 0x0CB7E7FC, 0x10000000, 0x10041004, 0x10101010, 0x11111111, 0x11112222, 0x11223344,
    0x12121212, 0x121AD038, 0x12341234, 0x12344321, 0x12345678, 0x1234ABCD, 0x126C248A, 0x13131313,
    0x19721972, 0x19920427, 0x1C0B5848, 0x20000000, 0x20002000, 0x20206666, 0x22222222, 0x22334455,
    0x27182818, 0x30000000, 0x31415926, 0x314159E0, 0x33333333, 0x33445566, 0x40000000, 0x44444444,
    0x444E4752, 0x44556677, 0x44B44CAE, 0x4E457854, 0x4F271149, 0x50000000, 0x50415353, 0x50520901,
    0x50524F58, 0x51243648, 0x5469616E, 0x55555555, 0x55667788, 0x55AA55AA, 0x575F4F4B, 0x57721566,
    0x60000000, 0x65857569, 0x66666666, 0x66778899, 0x69314718, 0x69696969, 0x70000000, 0x7686962A,
    0x77777777, 0x778899AA, 0x7854794A, 0x80000000, 0x87654321, 0x88661858, 0x88888888, 0x8899AABB,
    0x89A69E60, 0x90000000, 0x932D9963, 0x93C467E3, 0x9636EF8F, 0x99999999, 0x99AABBCC, 0x9E3779B9,
    0xA0000000, 0xA0A1A2A3, 0xA5B4C3D2, 0xAA55AA55, 0xAA55BBBB, 0xAAAAAAAA, 0xAABBCCDD, 0xABCD1234,
    0xB0000000, 0xB0B1B2B3, 0xB5F44686, 0xBBBBBBBB, 0xBBCCDDEE, 0xC0000000, 0xC0F5009A, 0xC6EF3720,
    0xCCCCCCCC, 0xCCDDEEFF, 0xD0000000, 0xDDDDDDDD, 0xDEADC0DE, 0xE0000000, 0xE4204998, 0xE9920427,
    0xEEEEEEEE, 0xF0000000, 0xF1EA5EED, 0xF9DCEBA0, 0xFABADA11, 0xFEEDBEEF, 0xFFFFFFFF};

const uint32_t* lfrfid_get_t5577_default_passwords(uint8_t* len) {
    *len = sizeof(default_passwords) / sizeof(uint32_t);
    return default_passwords;
}

static bool lfrfid_debug_custom_event_callback(void* context, uint32_t event) {
    furi_assert(context);
    LfRfid* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool lfrfid_debug_back_event_callback(void* context) {
    furi_assert(context);
    LfRfid* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static void rpc_command_callback(const RpcAppSystemEvent* event, void* context) {
    furi_assert(context);
    LfRfid* app = (LfRfid*)context;

    if(event->type == RpcAppEventTypeSessionClose) {
        view_dispatcher_send_custom_event(app->view_dispatcher, LfRfidEventRpcSessionClose);
        // Detach RPC
        rpc_system_app_set_callback(app->rpc_ctx, NULL, NULL);
        app->rpc_ctx = NULL;
    } else if(event->type == RpcAppEventTypeAppExit) {
        view_dispatcher_send_custom_event(app->view_dispatcher, LfRfidEventExit);
    } else if(event->type == RpcAppEventTypeLoadFile) {
        furi_assert(event->data.type == RpcAppSystemEventDataTypeString);
        furi_string_set(app->file_path, event->data.string);
        view_dispatcher_send_custom_event(app->view_dispatcher, LfRfidEventRpcLoadFile);
    } else {
        rpc_system_app_confirm(app->rpc_ctx, false);
    }
}

static LfRfid* lfrfid_alloc(void) {
    LfRfid* lfrfid = malloc(sizeof(LfRfid));

    lfrfid->variable_item_list = NULL;
    lfrfid->storage = furi_record_open(RECORD_STORAGE);
    lfrfid->dialogs = furi_record_open(RECORD_DIALOGS);

    lfrfid->file_name = furi_string_alloc();
    lfrfid->raw_file_name = furi_string_alloc();
    lfrfid->file_path = furi_string_alloc_set(LFRFID_APP_FOLDER);

    lfrfid->dict = protocol_dict_alloc(lfrfid_protocols, LFRFIDProtocolMax);

    size_t size = protocol_dict_get_max_data_size(lfrfid->dict);
    lfrfid->new_key_data = (uint8_t*)malloc(size);
    lfrfid->old_key_data = (uint8_t*)malloc(size);

    lfrfid->lfworker = lfrfid_worker_alloc(lfrfid->dict);

    lfrfid->view_dispatcher = view_dispatcher_alloc();
    lfrfid->scene_manager = scene_manager_alloc(&lfrfid_scene_handlers, lfrfid);
    view_dispatcher_set_event_callback_context(lfrfid->view_dispatcher, lfrfid);
    view_dispatcher_set_custom_event_callback(
        lfrfid->view_dispatcher, lfrfid_debug_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        lfrfid->view_dispatcher, lfrfid_debug_back_event_callback);

    // Open GUI record
    lfrfid->gui = furi_record_open(RECORD_GUI);

    // Open Notification record
    lfrfid->notifications = furi_record_open(RECORD_NOTIFICATION);

    // Submenu
    lfrfid->submenu = submenu_alloc();
    view_dispatcher_add_view(
        lfrfid->view_dispatcher, LfRfidViewSubmenu, submenu_get_view(lfrfid->submenu));

    // Dialog
    lfrfid->dialog_ex = dialog_ex_alloc();
    view_dispatcher_add_view(
        lfrfid->view_dispatcher, LfRfidViewDialogEx, dialog_ex_get_view(lfrfid->dialog_ex));

    // Popup
    lfrfid->popup = popup_alloc();
    view_dispatcher_add_view(
        lfrfid->view_dispatcher, LfRfidViewPopup, popup_get_view(lfrfid->popup));

    // Widget
    lfrfid->widget = widget_alloc();
    view_dispatcher_add_view(
        lfrfid->view_dispatcher, LfRfidViewWidget, widget_get_view(lfrfid->widget));

    // Text Input
    lfrfid->text_input = text_input_alloc();
    view_dispatcher_add_view(
        lfrfid->view_dispatcher, LfRfidViewTextInput, text_input_get_view(lfrfid->text_input));

    // Byte Input
    lfrfid->byte_input = byte_input_alloc();
    view_dispatcher_add_view(
        lfrfid->view_dispatcher, LfRfidViewByteInput, byte_input_get_view(lfrfid->byte_input));

    // Number Input
    lfrfid->number_input = number_input_alloc();
    view_dispatcher_add_view(
        lfrfid->view_dispatcher,
        LfRfidViewNumberInput,
        number_input_get_view(lfrfid->number_input));

    // Read custom view
    lfrfid->read_view = lfrfid_view_read_alloc();
    view_dispatcher_add_view(
        lfrfid->view_dispatcher, LfRfidViewRead, lfrfid_view_read_get_view(lfrfid->read_view));

    lfrfid->extra_options = 0;
    lfrfid->password2 = (uint8_t*)malloc(4);
    memset(lfrfid->password2, 0, 4);
    lfrfid->new_password = (uint8_t*)malloc(4);
    memset(lfrfid->new_password, 0, 4);

    lfrfid->write_page = 0;
    lfrfid->write_block = 0;

    return lfrfid;
} //-V773

static void lfrfid_free(LfRfid* lfrfid) {
    furi_assert(lfrfid);

    furi_string_free(lfrfid->raw_file_name);
    furi_string_free(lfrfid->file_name);
    furi_string_free(lfrfid->file_path);
    protocol_dict_free(lfrfid->dict);

    lfrfid_worker_free(lfrfid->lfworker);

    if(lfrfid->rpc_ctx) {
        rpc_system_app_set_callback(lfrfid->rpc_ctx, NULL, NULL);
        rpc_system_app_send_exited(lfrfid->rpc_ctx);
    }

    free(lfrfid->new_key_data);
    free(lfrfid->old_key_data);

    free(lfrfid->password2);
    free(lfrfid->new_password);

    // Submenu
    view_dispatcher_remove_view(lfrfid->view_dispatcher, LfRfidViewSubmenu);
    submenu_free(lfrfid->submenu);

    // DialogEx
    view_dispatcher_remove_view(lfrfid->view_dispatcher, LfRfidViewDialogEx);
    dialog_ex_free(lfrfid->dialog_ex);

    // Popup
    view_dispatcher_remove_view(lfrfid->view_dispatcher, LfRfidViewPopup);
    popup_free(lfrfid->popup);

    // Widget
    view_dispatcher_remove_view(lfrfid->view_dispatcher, LfRfidViewWidget);
    widget_free(lfrfid->widget);

    // TextInput
    view_dispatcher_remove_view(lfrfid->view_dispatcher, LfRfidViewTextInput);
    text_input_free(lfrfid->text_input);

    // ByteInput
    view_dispatcher_remove_view(lfrfid->view_dispatcher, LfRfidViewByteInput);
    byte_input_free(lfrfid->byte_input);

    // Number Input
    view_dispatcher_remove_view(lfrfid->view_dispatcher, LfRfidViewNumberInput);
    number_input_free(lfrfid->number_input);

    // Variable Item List - only allocated if the user opened a settings page
    if(lfrfid->variable_item_list) {
        view_dispatcher_remove_view(lfrfid->view_dispatcher, LfRfidViewVariableItemList);
        variable_item_list_free(lfrfid->variable_item_list);
    }

    // Read custom view
    view_dispatcher_remove_view(lfrfid->view_dispatcher, LfRfidViewRead);
    lfrfid_view_read_free(lfrfid->read_view);

    // View Dispatcher
    view_dispatcher_free(lfrfid->view_dispatcher);

    // Scene Manager
    scene_manager_free(lfrfid->scene_manager);

    // GUI
    furi_record_close(RECORD_GUI);
    lfrfid->gui = NULL;

    // Notifications
    furi_record_close(RECORD_NOTIFICATION);
    lfrfid->notifications = NULL;

    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_DIALOGS);

    free(lfrfid);
}

// The file the saved list opens on, for a launch argument naming a dump. Not this app's own
// string: the dump may have been renamed or deleted by the app that was handed it, and the
// argument can come from a favourite or the CLI, so anything that is not a file in this app's
// folder falls back to the folder rather than pointing the browser somewhere it cannot return
// from.
static void lfrfid_set_browse_path(LfRfid* app, const char* path) {
    // Asked of the storage service rather than compared here: /ext is case-insensitive and has
    // aliases, so a path that is in the folder can still fail a byte compare against it.
    if(!*path || !storage_common_is_subdir(app->storage, LFRFID_APP_FOLDER, path)) {
        FURI_LOG_W(TAG, "Browse path outside %s: %s", LFRFID_APP_FOLDER, path);
        furi_string_set(app->file_path, LFRFID_APP_FOLDER);
        return;
    }

    furi_string_set_str(app->file_path, path);
    if(storage_file_exists(app->storage, path)) return;

    // The usual way here: the dump was renamed or deleted in the app it was handed to, and the
    // argument was built before that happened. The folder it was in is still the right place to
    // open - the renamed file is in it - so only the name is given up.
    FURI_LOG_W(TAG, "Browse path is gone, opening its folder: %s", path);
    FuriString* folder = furi_string_alloc();
    path_extract_dirname(path, folder);
    furi_string_set(app->file_path, folder);
    furi_string_free(folder);
}

int32_t lfrfid_app(char* args) {
    LfRfid* app = lfrfid_alloc();

    lfrfid_make_app_folder(app);

    bool is_favorite = process_favorite_launch(&args);
    if(args && strlen(args)) {
        uint32_t rpc_ctx_ptr = 0;
        if(sscanf(args, "RPC %lX", &rpc_ctx_ptr) == 1) {
            app->rpc_ctx = (RpcAppSystem*)rpc_ctx_ptr;
            rpc_system_app_set_callback(app->rpc_ctx, rpc_command_callback, app);
            rpc_system_app_send_started(app->rpc_ctx);
            view_dispatcher_attach_to_gui(
                app->view_dispatcher, app->gui, ViewDispatcherTypeDesktop);
            scene_manager_next_scene(app->scene_manager, LfRfidSceneRpc);
            dolphin_deed(DolphinDeedRfidEmulate);
        } else {
            furi_string_set(app->file_path, args);
            if(furi_string_end_withi(app->file_path, T5577_FILE_EXTENSION)) {
                // A dump is not a key this app can emulate, so a path to one means the saved
                // list opened on it: the argument this app queues for itself behind a handoff,
                // and what a favourite or the CLI gets instead of an app that quits on startup.
                // The list sits on the start menu, as it does when opened from there.
                lfrfid_set_browse_path(app, args);
                view_dispatcher_attach_to_gui(
                    app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
                scene_manager_set_scene_state(
                    app->scene_manager, LfRfidSceneStart, LfRfidMenuIndexSaved);
                scene_manager_next_scene(app->scene_manager, LfRfidSceneStart);
                scene_manager_next_scene(app->scene_manager, LfRfidSceneSelectKey);
            } else if(lfrfid_load_key_data(app, app->file_path, true)) {
                view_dispatcher_attach_to_gui(
                    app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
                app->fav_timeout = is_favorite;
                scene_manager_next_scene(app->scene_manager, LfRfidSceneEmulate);
                dolphin_deed(DolphinDeedRfidEmulate);
            } else {
                view_dispatcher_stop(app->view_dispatcher);
            }
        }
    } else {
        view_dispatcher_attach_to_gui(
            app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
        scene_manager_next_scene(app->scene_manager, LfRfidSceneStart);
    }

    view_dispatcher_run(app->view_dispatcher);
    // loader close stops the loop without leaving the current scene
    scene_manager_stop(app->scene_manager);

    lfrfid_free(app);

    return 0;
}

bool lfrfid_save_key(LfRfid* app) {
    furi_assert(app);

    bool result = false;

    lfrfid_make_app_folder(app);

    if(furi_string_end_with(app->file_path, LFRFID_APP_FILENAME_EXTENSION)) {
        size_t filename_start = furi_string_search_rchar(app->file_path, '/');
        furi_string_left(app->file_path, filename_start);
    }

    furi_string_cat_printf(
        app->file_path,
        "/%s%s",
        furi_string_get_cstr(app->file_name),
        LFRFID_APP_FILENAME_EXTENSION);

    result = lfrfid_save_key_data(app, app->file_path);
    return result;
}

// Extensions are hidden in the list, so a dump and a key saved off the same tag come out as the
// same line. The icon is what tells them apart, and it is the T5577 app's own: the same glyph
// marks the file here, in the archive, and in the app the file opens in.
//
// The browser owns a fixed-size buffer, but an asset's encoded frame can be shorter.
// Copy only the frame bytes and clear the unused tail instead of reading past the asset.
static bool lfrfid_file_browser_item_callback(
    FuriString* path,
    void* context,
    uint8_t** icon,
    FuriString* item_name) {
    UNUSED(context);
    UNUSED(item_name); // left empty, so the browser names the item the way it always does

    if(!furi_string_end_withi(path, T5577_FILE_EXTENSION)) return false;

    const uint8_t* frame = icon_get_frame_data(&I_t5577_10px, 0);
    size_t frame_size =
        1u + ((icon_get_width(&I_t5577_10px) + 7u) / 8u) * icon_get_height(&I_t5577_10px);
    if(frame[0]) {
        // Heatshrink assets have a four-byte header with a little-endian payload size.
        frame_size = 4u + frame[2] + ((size_t)frame[3] << 8);
    }
    if(frame_size > FAP_MANIFEST_MAX_ICON_SIZE) return false;
    memset(*icon, 0, FAP_MANIFEST_MAX_ICON_SIZE);
    memcpy(*icon, frame, frame_size);
    return true;
}

bool lfrfid_select_key_file(LfRfid* app) {
    furi_assert(app);

    DialogsFileBrowserOptions browser_options;
    dialog_file_browser_set_basic_options(
        &browser_options, LFRFID_APP_FILENAME_EXTENSION "|" T5577_FILE_EXTENSION, &I_125_10px);
    browser_options.base_path = LFRFID_APP_FOLDER;
    browser_options.item_loader_callback = lfrfid_file_browser_item_callback;

    // Input events and views are managed by file_browser
    return dialog_file_browser_show(
        app->dialogs, app->file_path, app->file_path, &browser_options);
}

static void lfrfid_say(LfRfid* app, const char* header, const char* text) {
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, header, 64, 4, AlignCenter, AlignTop);
    dialog_message_set_text(message, text, 64, 34, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, NULL, "OK", NULL);
    dialog_message_show(app->dialogs, message);
    dialog_message_free(message);
}

bool lfrfid_run_t5577_app(LfRfid* app) {
    furi_assert(app);

    // Asked here rather than left to the loader. The loader does report a missing app and still
    // runs the relaunch queued behind it, so the list does come back - but the app it names is
    // one the user never asked for, and the answer is "App Not Found" where it could say which
    // app is missing and how to get it. Checking first also saves closing this app to find out.
    if(!storage_file_exists(app->storage, T5577_APP_PATH)) {
        lfrfid_say(app, "No T5577 app", "Install the T5577 app\nfrom your RM build\nSD resources");
        return false;
    }

    Loader* loader = furi_record_open(RECORD_LOADER);

    loader_enqueue_launch(
        loader, T5577_APP_PATH, furi_string_get_cstr(app->file_path), LoaderDeferredLaunchFlagGui);

    // This app again behind that one, told to reopen the saved list on the file it handed over:
    // returning to a start menu would make a look at one dump cost the walk back to the list.
    // By launch path, so it works whether this app is built into the firmware or is a .fap.
    // Same handoff as nfc_app_run_external(), which chains mfkey32 the same way.
    FuriString* self_path = furi_string_alloc();
    if(loader_get_application_launch_path(loader, self_path)) {
        loader_enqueue_launch(
            loader,
            furi_string_get_cstr(self_path),
            furi_string_get_cstr(app->file_path),
            LoaderDeferredLaunchFlagGui);
    } else {
        // Not worth refusing the handoff over: the dump still opens, and the user comes back to
        // the desktop instead of to the list.
        FURI_LOG_W(TAG, "No launch path for self, the saved list will not reopen");
    }
    furi_string_free(self_path);
    furi_record_close(RECORD_LOADER);

    view_dispatcher_stop(app->view_dispatcher);
    return true;
}

bool lfrfid_load_raw_key_from_file_select(LfRfid* app) {
    furi_assert(app);

    DialogsFileBrowserOptions browser_options;
    dialog_file_browser_set_basic_options(&browser_options, ".raw", &I_125_10px);
    browser_options.base_path = LFRFID_APP_FOLDER;

    // Input events and views are managed by file_browser
    bool result =
        dialog_file_browser_show(app->dialogs, app->file_path, app->file_path, &browser_options);

    if(result) {
        // Extract .raw
        path_extract_filename(app->file_path, app->file_name, true);
        //path_extract_filename(app->file_name, app->file_name, true);
    }

    return result;
}

bool lfrfid_delete_key_file(LfRfid* app, const FuriString* path) {
    furi_assert(app);
    furi_assert(path);

    return storage_simply_remove(app->storage, furi_string_get_cstr(path));
}

bool lfrfid_delete_key(LfRfid* app) {
    furi_assert(app);

    return lfrfid_delete_key_file(app, app->file_path);
}

bool lfrfid_load_key_data(LfRfid* app, FuriString* path, bool show_dialog) {
    bool result = false;

    do {
        app->protocol_id = lfrfid_dict_file_load(app->dict, furi_string_get_cstr(path));
        if(app->protocol_id == PROTOCOL_NO) break;

        path_extract_filename(path, app->file_name, true);
        result = true;
    } while(0);

    if((!result) && (show_dialog)) {
        dialog_message_show_storage_error(app->dialogs, "Cannot load\nkey file");
    }

    return result;
}

bool lfrfid_save_key_data(LfRfid* app, FuriString* path) {
    bool result = lfrfid_dict_file_save(app->dict, app->protocol_id, furi_string_get_cstr(path));

    if(!result) {
        dialog_message_show_storage_error(app->dialogs, "Cannot save\nkey file");
    }

    return result;
}

void lfrfid_make_app_folder(LfRfid* app) {
    furi_assert(app);

    if(!storage_simply_mkdir(app->storage, LFRFID_APP_FOLDER)) {
        dialog_message_show_storage_error(app->dialogs, "Cannot create\napp folder");
    }
}

void lfrfid_text_store_set(LfRfid* app, const char* text, ...) {
    furi_assert(app);
    va_list args;
    va_start(args, text);

    // sizeof, not LFRFID_TEXT_STORE_SIZE: the buffer carries the extra byte for the terminator,
    // so passing the size without it cost every caller one character.
    vsnprintf(app->text_store, sizeof(app->text_store), text, args);

    va_end(args);
}

void lfrfid_text_store_clear(LfRfid* app) {
    furi_assert(app);
    memset(app->text_store, 0, sizeof(app->text_store));
}

void lfrfid_popup_timeout_callback(void* context) {
    LfRfid* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, LfRfidEventPopupClosed);
}

void lfrfid_widget_callback(GuiButtonType result, InputType type, void* context) {
    LfRfid* app = context;
    if(type == InputTypeShort) {
        view_dispatcher_send_custom_event(app->view_dispatcher, result);
    }
}

void lfrfid_text_input_callback(void* context) {
    LfRfid* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, LfRfidEventNext);
}
