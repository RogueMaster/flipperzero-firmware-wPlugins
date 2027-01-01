#include "convert.h"
#include <dialogs/dialogs.h>
#include <furi.h>
#include <furi_hal_subghz.h>
#include <gui/gui.h>
#include <gui/modules/loading.h>
#include <gui/view_holder.h>
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    Storage* storage;
    DialogsApp* dialogs;
    ViewHolder* holder;
    Loading* loading;
    FuriString* path;
    Capture capture;
    BinFile result;
    char buffer[1024];
} App;

static DialogMessageButton prompt(
    App* app,
    const char* title,
    const char* body,
    const char* left,
    const char* center,
    const char* right) {
    DialogMessage* dialog = dialog_message_alloc();
    dialog_message_set_header(dialog, title, 64, 2, AlignCenter, AlignTop);
    dialog_message_set_text(dialog, body, 64, 31, AlignCenter, AlignCenter);
    dialog_message_set_buttons(dialog, left, center, right);
    DialogMessageButton button = dialog_message_show(app->dialogs, dialog);
    dialog_message_free(dialog);
    return button;
}

static const char* read_capture(App* app) {
    File* file = storage_file_alloc(app->storage);
    const char* error = "Cannot read file.\nCheck SD card.";
    capture_init(&app->capture);
    if(storage_file_open(file, furi_string_get_cstr(app->path), FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t remaining = storage_file_size(file);
        if(remaining > 8 * 1024 * 1024) {
            error = "File exceeds 8 MiB.";
        } else {
            while(remaining) {
                size_t size = remaining < sizeof(app->buffer) ? (size_t)remaining :
                                                                sizeof(app->buffer);
                if(storage_file_read(file, app->buffer, size) != size) break;
                if(!capture_feed(&app->capture, app->buffer, size)) {
                    error = "Invalid RAW data.\nChoose a RAW .sub.";
                    break;
                }
                remaining -= size;
            }
            if(!remaining) error = capture_finish(&app->capture) ? NULL : "Incomplete RAW file.";
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    return error;
}

// Exclusive creation protects the input and every previous conversion.
static bool save_new(App* app, bool volpe, FuriString* dest) {
    const char* source = furi_string_get_cstr(app->path);
    const char* ext = strrchr(source, '.');
    if(!ext) return false;
    File* file = storage_file_alloc(app->storage);
    bool ok = false;
    for(unsigned i = 0; i < 1000; i++) {
        furi_string_set(dest, source);
        furi_string_left(dest, ext - source);
        furi_string_cat_str(dest, volpe ? "_Volpe" : "_Bin");
        if(i) furi_string_cat_printf(dest, "_%u", i);
        furi_string_cat_str(dest, ".sub");
        const char* path = furi_string_get_cstr(dest);
        if(!storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_NEW)) {
            FS_Error code = storage_file_get_error(file);
            storage_file_close(file);
            if(code == FSE_EXIST) continue;
            break;
        }
        size_t size = strlen(app->result.file);
        ok = storage_file_write(file, app->result.file, size) == size && storage_file_sync(file);
        if(!storage_file_close(file)) ok = false;
        if(!ok) storage_common_remove(app->storage, path);
        break;
    }
    storage_file_free(file);
    return ok;
}

static void convert_selected(App* app) {
    view_holder_set_view(app->holder, loading_get_view(app->loading));
    const char* error = read_capture(app);
    view_holder_set_view(app->holder, NULL);
    if(error) {
        prompt(app, "RAW to BinRAW", error, NULL, "OK", NULL);
        return;
    }
    uint32_t hz = app->capture.frequency;
    if(!furi_hal_subghz_is_frequency_valid(hz)) {
        prompt(app, "RAW to BinRAW", "Invalid frequency.", NULL, "OK", NULL);
        return;
    }
    bool volpe = false;
    char message[108];
    if(hz >= 326000000 && hz <= 328000000) {
        snprintf(
            message,
            sizeof(message),
            "RAW %lu.%03lu MHz\nVolpe = fixed profile",
            (unsigned long)(hz / 1000000),
            (unsigned long)((hz / 1000) % 1000));
        DialogMessageButton mode = prompt(app, "RAW to BinRAW", message, "Auto", NULL, "Volpe");
        if(mode == DialogMessageButtonBack) return;
        volpe = mode == DialogMessageButtonRight;
    }
    BinFile* out = &app->result;
    ConvertMode mode = volpe ? ModeVolpe : ModeAuto;
    for(;;) {
        if(!convert_capture(&app->capture, mode, out)) {
            if(mode == ModeOriginal) {
                prompt(
                    app, "Original too long", "Use Auto to build\na tone block.", NULL, "OK", NULL);
                mode = ModeAuto;
                continue;
            }
            prompt(
                app,
                "Cannot fit BinRAW",
                "No usable repeat.\nTry a shorter RAW.",
                NULL,
                "OK",
                NULL);
            return;
        }
        if(mode != ModeAuto) break;
        char pulse[42], preset[42];
        if(out->pulse_hz) {
            snprintf(
                pulse,
                sizeof(pulse),
                "%lu Hz / %lu%% ON",
                (unsigned long)out->pulse_hz,
                (unsigned long)out->duty_percent);
        } else {
            snprintf(pulse, sizeof(pulse), "No steady OOK tone");
        }
        if(out->baud) {
            snprintf(preset, sizeof(preset), "OOK %lu baud", (unsigned long)out->baud);
        } else {
            snprintf(preset, sizeof(preset), "Original preset");
        }
        snprintf(message, sizeof(message), "%s\n%s", pulse, preset);
        DialogMessageButton choice = prompt(app, "Auto analysis", message, "Orig", "Next", NULL);
        if(choice == DialogMessageButtonCenter) break;
        if(choice != DialogMessageButtonLeft) return;
        mode = ModeOriginal;
    }
    if(volpe) {
        snprintf(message, sizeof(message), "327.7 MHz / 32768 Hz\nSDR profile, 3479 bits");
    } else if(out->synthesized) {
        snprintf(
            message,
            sizeof(message),
            "%lu bits / TE %lu us\nFrom %lu cycles",
            (unsigned long)out->bits,
            (unsigned long)out->te,
            (unsigned long)out->cycles);
    } else {
        snprintf(
            message,
            sizeof(message),
            "%lu bits / TE %lu us\n%s / error %lu us",
            (unsigned long)out->bits,
            (unsigned long)out->te,
            out->reduced ? "Block" : "Full",
            (unsigned long)out->max_error);
    }
    const char* title = volpe            ? "Volpe preset" :
                        out->synthesized ? "Rebuilt tone" :
                        out->max_error   ? "Approx. BinRAW" :
                        out->reduced     ? "Repeated block" :
                                           "Exact BinRAW";
    if(prompt(app, title, message, "Back", "Save", NULL) != DialogMessageButtonCenter) return;
    FuriString* dest = furi_string_alloc();
    if(save_new(app, volpe, dest)) {
        const char* name = strrchr(furi_string_get_cstr(dest), '/') + 1;
        size_t len = strlen(name);
        if(len > 19) {
            name += len - 16;
            while(((unsigned char)*name & 0xC0) == 0x80)
                name++;
        }
        snprintf(
            message, sizeof(message), "Same folder as RAW\n%s%s", len > 19 ? "..." : "", name);
        prompt(app, "BinRAW saved", message, NULL, "OK", NULL);
    } else {
        prompt(app, "Save failed", "Check card space\nand file name.", NULL, "OK", NULL);
    }
    furi_string_free(dest);
}

int32_t raw_to_bin_app(void* args) {
    UNUSED(args);
    if(memmgr_heap_get_max_free_block() < sizeof(App) + 128 ||
       memmgr_get_free_heap() < sizeof(App) + 8192) {
        DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
        dialog_message_show_storage_error(dialogs, "Low RAM.\nRestart Flipper.");
        furi_record_close(RECORD_DIALOGS);
        return 1;
    }
    App* app = malloc(sizeof(App));
    app->storage = furi_record_open(RECORD_STORAGE);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    Gui* gui = furi_record_open(RECORD_GUI);
    app->holder = view_holder_alloc();
    view_holder_attach_to_gui(app->holder, gui);
    app->loading = loading_alloc();
    app->path = furi_string_alloc_set_str(EXT_PATH("subghz"));
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, ".sub", NULL);
    options.base_path = EXT_PATH("subghz");
    options.hide_ext = false;
    while(dialog_file_browser_show(app->dialogs, app->path, app->path, &options)) {
        convert_selected(app);
    }
    furi_string_free(app->path);
    view_holder_free(app->holder);
    loading_free(app->loading);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_STORAGE);
    free(app);
    return 0;
}
