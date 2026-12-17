#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/file_browser.h>
#include <gui/modules/submenu.h>
#include <input/input.h>
#include <storage/storage.h>

#include "vmu_core.h"
#include "vmu_screen.h"
#include "vmu_splash.h"

/* How much card a game gets: the BIOS's own maximum game size (128 blocks), which
 * also holds every save the games make -- the emulated BIOS refuses writes
 * outside a game's own blocks. */
#define VMU_FLASH_BYTES VMU_CORE_GAME_BYTES

/* VMU time per emulated frame, not a PAL/NTSC choice: the VMU has no video output
 * and games run off its own crystal, so this only sets how much VMU time passes
 * per host frame. */
#define VMU_FRAME_US 16667u

/* A stall is not VMU time: upstream clamps the per-frame step to 50 ms. */
#define VMU_MAX_STEP_US 50000u

/* Ceiling on how often the picture is pushed. Each redraw ships the panel's whole
 * 1 KiB framebuffer, so 60/s exceeds the display link and the surplus shows as
 * flicker rather than as frames. Identical frames are skipped too. */
#define VMU_DRAW_HZ     20u
#define VMU_DRAW_MIN_MS (1000u / VMU_DRAW_HZ)

/* How long Back must be held during play to reach the menu. The firmware's own
 * Long fires after 300 ms, far too short when Back is the VMU's A and a long A
 * press is ordinary play; five seconds means no A-hold is mistaken for it. */
#define VMU_HOLD_BACK_MS 5000u

/* Games live here on the SD card; the browser starts here too. */
#define VMU_APPS_PATH "/ext/apps_data/vmzero"
#define VMU_EXTENSION ".vms"
/* Saves sit beside the game with the same stem: one .sav, as one card would. */
#define VMU_SAV_EXT   ".sav"

/* The buzzer, in the core's units: one count of the 32,768 Hz quartz divided by
 * 6, so a timer period of `p` counts is VMU_TONE_HZ(p) hertz. The speaker's PWM
 * tops out at 42667 Hz (period 4), and anything above that is ultrasonic anyway,
 * so shorter periods are played as silence rather than folded down. */
#define VMU_TONE_HZ(period) (196608.0f / (float)(period))
#define VMU_TONE_MIN_PERIOD 5u

/* Where the notification service keeps the speaker volume the Settings menu edits.
 * Not in the SDK's headers, so the layout is mirrored in vmu_sound_volume(). */
#define VMU_NOTIFICATION_SETTINGS "/int/.notification.settings"

/* The four screens. Listed in the order the player meets them, which is also the
 * order their views are torn down. */
enum {
    VmuViewMenu,
    VmuViewBrowser,
    VmuViewEmulator,
    VmuViewSplash,
};

/* How long the splash takes to draw itself in: long enough to read as an
 * animation rather than a flicker, short enough not to be in the way. Any press
 * ends it early. */
#define VMU_SPLASH_US 700000u

/* Ceiling on how often the splash is pushed to the panel, for the same reason as
 * VMU_DRAW_HZ. */
#define VMU_SPLASH_HZ     24u
#define VMU_SPLASH_MIN_MS (1000u / VMU_SPLASH_HZ)

/* How many redraws the reveal is cut into, taken from the frame period rather than
 * from VMU_SPLASH_US so the real duration and the intended one cannot drift
 * apart. Rounded up, which puts the duration just over rather than just under. */
#define VMU_SPLASH_STEPS \
    ((VMU_SPLASH_US + (VMU_SPLASH_MIN_MS * 1000u) / 2) / (VMU_SPLASH_MIN_MS * 1000u))

/* How many frames the finished spiral is held before the menu takes over: the
 * last frame is the only one showing the whole spiral, so without a hold the
 * complete logo would never actually be seen. */
#define VMU_SPLASH_HOLD_FRAMES 2u

/* The splash must not try to redraw faster than the tick, or it would advance
 * on ticks that arrive unevenly relative to its own clock and stutter. */
_Static_assert(
    VMU_SPLASH_MIN_MS >= VMU_FRAME_US / 1000u,
    "VMU_SPLASH_HZ must not exceed the tick rate");
_Static_assert(VMU_SPLASH_STEPS > 1, "the splash needs at least two frames");
_Static_assert(VMU_SPLASH_HOLD_FRAMES > 0, "the held frame is the whole point");

/* The menu's options. The indices mean the same in both menus, since one view is
 * refilled for the state it is shown in, so OK means "play" on both. */
enum {
    VmuMenuPlay, /* resume the loaded game, or pick one if none is loaded */
    VmuMenuOther, /* pick a different game; only while a game is loaded */
    VmuMenuExit,
};

/* Sent through the dispatcher from the GUI thread, handled on the GUI thread by
 * the dispatcher's own callbacks. */
enum {
    VmuEventExit,
};

typedef struct {
    Gui* gui;
    ViewDispatcher* dispatcher;
    Storage* storage;

    /* The picker. It writes the chosen path here, then calls our callback, which
     * only sets a flag: the run loop does the reading. */
    FileBrowser* browser;
    FuriString* browser_path;

    /* The menu and the view it lives in. One view for both menus, with `has_game`
     * deciding which is shown, so the two cannot drift apart. */
    Submenu* menu;
    View* menu_view;

    /* The game screen. */
    View* emulator_view;

    /* The splash: shown on launch and gone for good after one press or when it
     * finishes. `splash_step` is how far the spiral has been revealed -- a count,
     * not a time, so the same code draws every frame whatever the tick rate. */
    View* splash_view;
    bool splash_done;
    uint32_t splash_step;
    uint32_t splash_next_ms; /* when the next frame is due, paced at VMU_SPLASH_HZ */
    uint32_t splash_hold; /* frames left to show the finished spiral */

    /* The core, and the picture of it the draw callback blits. Both are only
     * touched from the app thread, so there is no lock to get wrong. */
    VmuCore* core; /* NULL until a game is loaded: allocated per game, sized to it */

    /* Two composed pictures: the app thread writes the back buffer and publishes
     * it by flipping the index, so the GUI thread only ever reads a frame finished
     * before the flip. A single buffer showed as streaking. */
    uint8_t frames[2][VMU_FRAME_BYTES];
    uint8_t back; /* buffer the app thread composes into */
    uint8_t front; /* buffer the GUI thread blits (published) */
    bool frame_on;

    /* Pacing: the core steps at 60 Hz, but the panel is only pushed when the
     * picture differs and never faster than VMU_DRAW_HZ. */
    uint32_t drawn_at_ms; /* when the panel was last pushed, for the pacing */
    uint8_t shown[VMU_FRAME_BYTES]; /* what is currently on the panel */
    bool shown_valid;

    /* "No game" and "paused" are the same screen, so:
     *   !running  menu, with `has_game` picking which one
     *  running  playing, the emulator stepping
     */
    bool running;
    bool in_browser; /* the picker is the front view; suppress the hold gesture */

    /* Back is the emulator's own button during play, not a host shortcut: a tap is
     * the VMU's A, so holding it (VMU_HOLD_BACK_MS) is the only way to the menu.
     * On the menu Back is the host's and leaves on a plain tap. */
    uint32_t back_held_us;
    bool hold_fired; /* this hold already moved up a level; wait for the release */
    /* Only one exit request may ever be in flight: nothing drains the dispatcher's
     * 16-deep event queue after stop, so a second could block forever. */
    bool exit_sent;

    char path[128];
    bool has_game;
    bool load_pending; /* a chosen file still has to be read into the core */
    char message[96]; /* explains a failed load, under the menu's header */

    /* The buzzer, and whether we hold the speaker. Ownership is exclusive, so it
     * is taken on the first note and given back when the game falls silent. */
    bool tone_on;
    uint32_t tone_period; /* 0 forces the next note to be re-sent */
} VmuApp;

int32_t vmzero_app(void* p);
