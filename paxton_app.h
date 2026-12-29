#pragma once

#include <dialogs/dialogs.h>
#include <furi.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/modules/widget.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include "hitag2_reader.h"
#include "paxton_file.h"
#include "paxton_fob.h"
#include "paxton_view.h"
#include "scenes/scenes.h"

#define PAXTON_NAME_SIZE (40)

typedef enum {
    PaxtonAppViewSubmenu,
    PaxtonAppViewTextInput,
    PaxtonAppViewWidget,
    PaxtonAppViewScreen,
} PaxtonAppView;

typedef struct {
    Gui* gui;
    Storage* storage;
    DialogsApp* dialogs;
    NotificationApp* notifications;
    SceneManager* scene_manager;
    ViewDispatcher* view_dispatcher;

    Submenu* submenu;
    TextInput* text_input;
    Widget* widget;
    PaxtonView* view;

    Hitag2Reader* reader; // NULL unless the Read scene is reading: it takes a lot of memory

    // The fob in hand
    PaxtonFob fob;
    PaxtonInfo info;
    FuriString* path; // where it is saved, empty when it is not

    PaxtonScreen screen; // what the view shows
    char name[PAXTON_NAME_SIZE];
} PaxtonApp;

/** Take a fob in hand. @param path where it is saved, or NULL */
void paxton_app_set_fob(PaxtonApp* app, const PaxtonFob* fob, const char* path);

static inline bool paxton_app_is_saved(const PaxtonApp* app) {
    return !furi_string_empty(app->path);
}

/** Take a saved fob in hand, or tell the user that the file is no good. */
bool paxton_app_open(PaxtonApp* app, const char* path);

void paxton_app_show(PaxtonApp* app);

/** A SubmenuItemCallback that hands the index to the scene. */
void paxton_app_submenu_callback(void* context, uint32_t index);

/** Tell the user that something worked, on the Done screen. */
void paxton_app_done(PaxtonApp* app, PaxtonMessage message);

/** Export the number and say how it went. */
void paxton_app_export(PaxtonApp* app);
