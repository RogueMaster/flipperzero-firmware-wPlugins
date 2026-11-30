#pragma once

#include <furi.h>
#include <dolphin/dolphin.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/submenu.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/widget.h>
#include <expansion/expansion.h>
#include <notification/notification_messages.h>

#include "core/export.h"
#include "core/record.h"
#include "core/settings.h"
#include "core/stats.h"
#include "core/store.h"
#include "core/uart.h"
#include "scenes/scene.h"
#include "views/view_log.h"

typedef enum {
    FlipperLogViewIdLog,
    FlipperLogViewIdMenu,
    FlipperLogViewIdSettings,
    FlipperLogViewIdWidget,
} FlipperLogViewId;

typedef enum {
    FlipperLogEventOpenMenu,
    FlipperLogEventClearLog,
    FlipperLogEventSaveLog,
    FlipperLogEventOpenSettings,
    FlipperLogEventOpenHelp,
    FlipperLogEventCloseSave,
} FlipperLogEvent;

typedef struct {
    Gui* gui;
    Expansion* expansion;
    NotificationApp* notifications;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    Submenu* submenu;
    VariableItemList* variable_item_list;
    Widget* widget;
    FlipperLogViewLog* view_log;
    FlipperLogStore* store;
    FlipperLogStats* stats;
    FlipperLogUart* uart;
    FlipperLogUartStatus uart_status;
    FlipperLogSettings settings;
    FlipperLogSettings applied_settings;
    uint32_t last_alert_tick;
    bool usage_rewarded;
} FlipperLogApp;

void flipperlog_app_apply_settings(FlipperLogApp* app);
void flipperlog_app_clear_log(FlipperLogApp* app);
