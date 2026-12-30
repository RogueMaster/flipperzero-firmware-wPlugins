#include "app_config.h"
#include "ir_storage.h"

#include <dialogs/dialogs.h>
#include <flipper_format/flipper_format.h>
#include <gui/gui.h>
#include <gui/modules/text_input.h>
#include <gui/modules/validators.h>
#include <gui/view_dispatcher.h>
#include <storage/storage.h>
#include <string.h>

#define APP_CONFIG_PATH    APP_DATA_PATH("sweetir.conf")
#define APP_CONFIG_HEADER  "SweetIR Config"
#define APP_CONFIG_VERSION 1
#define REMOTE_NAME_MAX    64

static void app_config_ensure_file(Storage* storage) {
    storage_simply_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX);
    if(!storage_file_exists(storage, APP_CONFIG_PATH)) {
        FlipperFormat* ff = flipper_format_file_alloc(storage);
        if(flipper_format_file_open_new(ff, APP_CONFIG_PATH)) {
            flipper_format_write_header_cstr(ff, APP_CONFIG_HEADER, APP_CONFIG_VERSION);
            flipper_format_file_close(ff);
        }
        flipper_format_free(ff);
    }
}

static bool app_config_read_remote_path(Storage* storage, FuriString* out_path) {
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    FuriString* header = furi_string_alloc();
    bool ok = false;

    do {
        if(!flipper_format_file_open_existing(ff, APP_CONFIG_PATH)) break;
        uint32_t version = 0;
        if(!flipper_format_read_header(ff, header, &version)) break;
        if(furi_string_cmp_str(header, APP_CONFIG_HEADER) != 0 || version != APP_CONFIG_VERSION) {
            break;
        }
        if(!flipper_format_read_string(ff, "remote_path", out_path)) break;
        if(furi_string_empty(out_path)) break;
        ir_storage_recover(storage, furi_string_get_cstr(out_path));
        if(!storage_file_exists(storage, furi_string_get_cstr(out_path))) break;
        ok = true;
    } while(false);

    flipper_format_file_close(ff);
    flipper_format_free(ff);
    furi_string_free(header);
    return ok;
}

static bool app_config_save_remote_path(const char* remote_path) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX);

    FlipperFormat* ff = flipper_format_file_alloc(storage);
    bool ok = false;

    do {
        if(!flipper_format_file_open_always(ff, APP_CONFIG_PATH)) break;
        if(!flipper_format_write_header_cstr(ff, APP_CONFIG_HEADER, APP_CONFIG_VERSION)) break;
        if(!flipper_format_write_string_cstr(ff, "remote_path", remote_path)) break;
        ok = true;
    } while(false);

    flipper_format_file_close(ff);
    flipper_format_free(ff);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

typedef struct {
    ViewDispatcher* view_dispatcher;
    bool confirmed;
} TextInputModalCtx;

static void text_input_done_cb(void* ctx) {
    TextInputModalCtx* modal = ctx;
    modal->confirmed = true;
    view_dispatcher_stop(modal->view_dispatcher);
}

static bool text_input_back_cb(void* ctx) {
    TextInputModalCtx* modal = ctx;
    modal->confirmed = false;
    view_dispatcher_stop(modal->view_dispatcher);
    return true;
}

static bool show_new_remote_filename_dialog(char* name_buf, size_t name_buf_size) {
    Gui* gui = furi_record_open(RECORD_GUI);
    ViewDispatcher* vd = view_dispatcher_alloc();
    TextInput* ti = text_input_alloc();

    TextInputModalCtx modal = {
        .view_dispatcher = vd,
        .confirmed = false,
    };

    strlcpy(name_buf, "Remote", name_buf_size);

    text_input_set_header_text(ti, "New remote name");
    text_input_set_minimum_length(ti, 1);
    text_input_set_result_callback(ti, text_input_done_cb, &modal, name_buf, name_buf_size, true);

    ValidatorIsFile* validator = validator_is_file_alloc_init(SWEETIR_IR_DIR, ".ir", NULL);
    text_input_set_validator(ti, validator_is_file_callback, validator);

    view_dispatcher_set_event_callback_context(vd, &modal);
    view_dispatcher_set_navigation_event_callback(vd, text_input_back_cb);
    view_dispatcher_add_view(vd, 0, text_input_get_view(ti));
    view_dispatcher_attach_to_gui(vd, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(vd, 0);
    view_dispatcher_run(vd);

    view_dispatcher_remove_view(vd, 0);
    validator_is_file_free(validator);
    text_input_free(ti);
    view_dispatcher_free(vd);
    furi_record_close(RECORD_GUI);

    return modal.confirmed && name_buf[0] != '\0';
}

bool app_config_prompt_new_remote(FuriString* out_remote_path) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, SWEETIR_IR_DIR);
    furi_record_close(RECORD_STORAGE);

    char name_buf[REMOTE_NAME_MAX] = {0};
    if(!show_new_remote_filename_dialog(name_buf, sizeof(name_buf))) {
        return false;
    }

    furi_string_printf(out_remote_path, "%s/%s.ir", SWEETIR_IR_DIR, name_buf);
    ir_storage_set_path(furi_string_get_cstr(out_remote_path));
    ir_storage_ensure_file();
    app_config_save_remote_path(furi_string_get_cstr(out_remote_path));
    return true;
}

bool app_config_prompt_open_remote(FuriString* out_remote_path) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, SWEETIR_IR_DIR);
    furi_record_close(RECORD_STORAGE);

    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogsFileBrowserOptions browser_opts;
    dialog_file_browser_set_basic_options(&browser_opts, ".ir", NULL);
    browser_opts.base_path = SWEETIR_IR_DIR;
    browser_opts.hide_ext = true;

    FuriString* preselect = furi_string_alloc_set(SWEETIR_IR_DIR);
    bool selected = dialog_file_browser_show(dialogs, out_remote_path, preselect, &browser_opts);
    furi_string_free(preselect);
    furi_record_close(RECORD_DIALOGS);

    if(!selected) {
        return false;
    }

    ir_storage_set_path(furi_string_get_cstr(out_remote_path));
    app_config_save_remote_path(furi_string_get_cstr(out_remote_path));
    return true;
}

bool app_config_load_or_setup(FuriString* out_remote_path, bool* out_created) {
    *out_created = false;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool have_remote = app_config_read_remote_path(storage, out_remote_path);
    if(!have_remote) {
        app_config_ensure_file(storage);
        storage_simply_mkdir(storage, SWEETIR_IR_DIR);
    }
    furi_record_close(RECORD_STORAGE);

    if(have_remote) {
        return true;
    }

    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogMessage* msg = dialog_message_alloc();
    dialog_message_set_header(msg, "SweetIR", 64, 4, AlignCenter, AlignTop);
    dialog_message_set_text(
        msg, "Create a new remote\nor open an existing one?", 64, 30, AlignCenter, AlignCenter);
    dialog_message_set_buttons(msg, "Open", NULL, "New");

    bool configured = false;

    while(!configured) {
        DialogMessageButton res = dialog_message_show(dialogs, msg);

        if(res == DialogMessageButtonRight) {
            configured = app_config_prompt_new_remote(out_remote_path);
            *out_created = configured;
        } else if(res == DialogMessageButtonLeft) {
            configured = app_config_prompt_open_remote(out_remote_path);
        } else {
            break;
        }
    }

    dialog_message_free(msg);
    furi_record_close(RECORD_DIALOGS);

    return configured;
}
