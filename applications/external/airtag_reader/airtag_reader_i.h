#pragma once

#include "reader/tag_reader.h"
#include "scenes/scenes.h"

#include <gui/gui.h>
#include <gui/modules/popup.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>
#include <notification/notification_messages.h>

// Text areas that show only whole lines, on an empty screen and above the button row
#define TEXT_AREA_FULL         0, 2, 128, 56
#define TEXT_AREA_WITH_BUTTONS 0, 2, 128, 45

typedef enum {
    AirtagReaderViewSubmenu,
    AirtagReaderViewPopup,
    AirtagReaderViewWidget,
} AirtagReaderView;

typedef enum {
    AirtagReaderEventMenuRead,
    AirtagReaderEventMenuAbout,
    AirtagReaderEventRetry,
    AirtagReaderEventShowLink,
    /** Offset for TagReaderEvent values. Such an event may still arrive after its scene was left,
     * so it must not be mistaken for one of the events above. */
    AirtagReaderEventReader,
} AirtagReaderEvent;

typedef struct {
    Gui* gui;
    NotificationApp* notifications;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;

    Submenu* submenu;
    Popup* popup;
    Widget* widget;

    TagReader* reader;
} AirtagReader;
