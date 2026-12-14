#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>
#include <notification/notification.h>
#include <stdatomic.h>

#include "core/rd_buttons.h"
#include "core/rd_hold.h"
#include "helpers/rd_decoder.h"
#include "helpers/rd_rx.h"
#include "rd_events.h"
#include "scenes/rd_scene.h"
#include "views/rd_report_view.h"

typedef enum {
    RdViewIdWidget,
    RdViewIdSubmenu,
    RdViewIdReport,
} RdViewId;

/* Where the results on screen came from. Live and demo results never mix. */
typedef enum {
    RdSourceLive,
    RdSourceDemo,
} RdSource;

/* Scene state of the two test scenes: entered from the menu, or come back to. */
typedef enum {
    RdTestEntryFresh, /* start over */
    RdTestEntryContinue, /* keep the results, as after Back from the verdict */
} RdTestEntry;

typedef struct {
    Gui* gui;
    NotificationApp* notifications;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    Widget* widget;
    Submenu* submenu;
    RdReportView* report_view;

    RdDecoder* decoder;
    RdRx* rx;

    FuriMutex* latest_mutex; /* guards the three below: the receiver thread writes them */
    RdSignal latest; /* the last whole signal */
    uint32_t latest_number; /* goes up with every whole signal */
    uint16_t progress_frames; /* frames decoded so far in the signal going on */
    atomic_bool is_heard_event_queued; /* at most one RdEventHeard waits in the queue */
    atomic_bool is_feeding_demo; /* the UI thread plays a demo: no events, it reads latest itself */

    /* Below here only the UI thread reads and writes. */
    RdSource source;
    uint32_t seen_number; /* the last signal a test scene already counted */
    RdSignal heard; /* the signal a test scene is counting: too big for the stack */
    RdButtonTest buttons;
    RdHoldResult hold;
    bool has_hold;
} RemoteDoctorApp;

/* A copy of the latest whole signal and its number. Any thread. Copies about a
 * kilobyte: call it only when the number changed. */
uint32_t remote_doctor_latest_number(RemoteDoctorApp* app);
void remote_doctor_copy_latest(RemoteDoctorApp* app, RdSignal* signal);
uint16_t remote_doctor_progress_frames(RemoteDoctorApp* app);

/* Clears both tests and switches to source when the results came from another. */
void remote_doctor_use_source(RemoteDoctorApp* app, RdSource source);

/* Plays a demo remote's presses and hold into the tests, replacing any results. */
void remote_doctor_run_demo(RemoteDoctorApp* app, RdDemoRemoteId remote);

/* Starts the receiver, or shows "IR is busy" and returns false. */
bool remote_doctor_start_listening(RemoteDoctorApp* app);

/* True once for each new whole signal, which is then in app->heard. UI thread. */
bool remote_doctor_take_new_signal(RemoteDoctorApp* app);

/* A short blink: blue when a code was read, red when the press was garbled. */
void remote_doctor_blink(RemoteDoctorApp* app, bool is_garbled);
