#pragma once
#include "furi.h"

#define RECORD_DIALOGS "dialogs"

typedef struct {
    size_t errors; // that were shown
} DialogsApp;
extern DialogsApp shim_dialogs;

typedef struct {
    const char* base_path;
} DialogsFileBrowserOptions;

static inline void dialog_message_show_storage_error(DialogsApp* dialogs, const char* text) {
    UNUSED(text);
    dialogs->errors++;
}
static inline void dialog_file_browser_set_basic_options(
    DialogsFileBrowserOptions* options,
    const char* extension,
    const void* icon) {
    UNUSED(options);
    UNUSED(extension);
    UNUSED(icon);
}
/** Picks shim_picked_file. */
bool dialog_file_browser_show(
    DialogsApp* dialogs,
    FuriString* result,
    FuriString* path,
    const DialogsFileBrowserOptions* options);
extern const char* shim_picked_file;
