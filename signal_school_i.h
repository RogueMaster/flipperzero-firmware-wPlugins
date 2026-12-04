#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>

#include "core/ss_burst.h"
#include "helpers/ss_decoder.h"
#include "helpers/ss_radio.h"
#include "scenes/ss_scene.h"
#include "ss_events.h"
#include "views/ss_card_view.h"
#include "views/ss_live_view.h"

typedef enum {
    SsViewIdWidget,
    SsViewIdSubmenu,
    SsViewIdLive,
    SsViewIdCard,
} SsViewId;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    Widget* widget;
    Submenu* submenu;
    SsLiveView* live_view;
    SsCardView* card_view;

    SsDecoder* decoder;
    SsRadio* radio;
    uint8_t frequency_index;

    FuriMutex* latest_mutex; /* guards latest: the radio thread writes it */
    SsCapture latest;

    /* Below here only the UI thread reads and writes. */
    SsCapture marked;
    bool has_marked;
    SsCapture burst_snapshot;
    SsBurst burst;
    uint32_t frames_seen; /* decoder frame count already told to burst */
    uint32_t listening_since_ms;
    bool latest_is_heard; /* latest came from the radio, not from an example */
} SignalSchoolApp;

/* Makes a capture the latest one and tells the current scene. Any thread. */
void signal_school_publish_capture(SignalSchoolApp* app, const SsCapture* capture);
