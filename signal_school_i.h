#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>

#include "ss_events.h"

#define SS_TAG "SignalSchool"

typedef enum {
    SsViewIdWidget,
    SsViewIdSubmenu,
    SsViewIdLive,
    SsViewIdCard,
} SsViewId;

typedef struct SignalSchoolApp {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    Widget* widget;
    Submenu* submenu;
} SignalSchoolApp;
