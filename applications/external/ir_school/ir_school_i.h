#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>
#include <notification/notification.h>
#include <stdatomic.h>

#include "core/irs_demo_remote.h"
#include "core/irs_tv.h"
#include "helpers/irs_decoder.h"
#include "helpers/irs_rx.h"
#include "irs_events.h"
#include "scenes/irs_scene.h"
#include "views/irs_card_view.h"
#include "views/irs_live_view.h"
#include "views/irs_tv_view.h"

typedef enum {
    IrsViewIdWidget,
    IrsViewIdSubmenu,
    IrsViewIdLive,
    IrsViewIdCard,
    IrsViewIdTv,
} IrsViewId;

typedef enum {
    IrsNoticeHeard,
    IrsNoticeSuccess,
    IrsNoticeRefused,
} IrsNotice;

typedef struct {
    Gui* gui;
    NotificationApp* notifications;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    Widget* widget;
    Submenu* submenu;
    IrsLiveView* live_view;
    IrsCardView* card_view;
    IrsTvView* tv_view;

    IrsDecoder* decoder;
    IrsRx* rx;

    FuriMutex* latest_mutex; /* guards latest and latest_press: the receiver thread writes them */
    IrsCapture latest;
    uint32_t latest_press; /* goes up with every new press, so screens tell repeats apart */
    atomic_bool is_capture_event_queued; /* at most one IrsEventCaptured waits in the queue */

    /* Below here only the UI thread reads and writes. */
    IrsCapture marked;
    bool has_marked;
    uint32_t card_press; /* the press the card shows */
    uint32_t live_press; /* the press the Listen screen already opened */
    bool is_latest_heard; /* latest came from the receiver, not from an example */

    IrsTv tv;
    uint32_t tv_press; /* the press the TV heard last */
    uint16_t tv_repeats; /* repeats of tv_press it heard */
    IrsDemoRemote demo_remote;
    IrsTvButton demo_button;
} IrSchoolApp;

/* The press number, repeat count and code of the latest capture. Any thread. */
typedef struct {
    uint32_t press;
    uint16_t repeat_count;
    IrsCode code;
} IrsLatestPress;

IrsLatestPress ir_school_latest_press(IrSchoolApp* app);

/* LED and vibration, as far as the Flipper's own settings allow them. */
void ir_school_notify(IrSchoolApp* app, IrsNotice notice);
