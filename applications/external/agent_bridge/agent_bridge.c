/* Agent Bridge: the Flipper end of flipper-agent-bridge.
 *
 * Started over Bluetooth RPC with args "RPC". The computer pushes small key=value text messages
 * with App.DataExchange; every message belongs to a session (one agent in one project). The home
 * screen lists all sessions with a state badge; a session's detail has seven tabs (Feed: the title
 * and the activity feed or the turn's answer; Stats; Subs: running and finished subagents; Queue:
 * canned messages to send; Files and Diff: the agent's folder, browsed page by page from the
 * computer; Info); a question shows options and the chosen button goes back the same way. Back on
 * the home list closes the app, and holding Back closes it from any screen. When the computer link
 * drops, a full-screen notice counts down to exit. The home list ends with two rows: Launch (the
 * launch templates that live on the computer; OK on one, then a confirmation, starts it) and
 * Settings (a profile, the Silence switch, three groups of rows saved on the SD card that decide
 * what the LED, the vibration motor, the speaker and the backlight do, About and Reset); every
 * notification goes through fire_notification, which applies the settings (events table in
 * bridge_settings.c).
 *
 * The device's own readers, both off unless the owner turns them on in Settings > General: the NFC
 * reader (a tag's UID goes to the computer as op=tag; a question with badge=1 is answered by the
 * owner's badge, not by a button) and the infrared receiver (a decoded remote key goes out as
 * op=irkey). The computer may also send an infrared signal to transmit (op=ir). Every NFC and
 * infrared firmware object lives on one worker thread (hw_thread); see "hardware" below.
 */
#include <furi.h>
#include <furi_hal_infrared.h>
#include <furi_hal_nfc.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <infrared.h>
#include <infrared_transmit.h>
#include <infrared_worker.h>
#include <input/input.h>
#include <nfc/nfc.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller_sync.h>
#include <notification/notification_messages.h>
#include <rpc/rpc_app.h>
#include <storage/storage.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "agent_bridge_icons.h"
#include "bridge_hw.h"
#include "bridge_log.h"
#include "bridge_msg.h"
#include "bridge_canned.h"
#include "bridge_settings.h"

#define TAG "AgentBridge"

#define PANEL_W     42
#define TEXT_X      2 /* detail and question screens use the whole width, 2 px off the bezel */
#define TEXT_W      124 /* up to the scrollbar column */
#define SCROLLBAR_X 127 /* the column right of the text area; text never reaches it */

#define TICK_MS           500
/* After the computer link drops the app closes after the `link_lost` setting's delay (or stays);
 * opened from the Flipper menu without a computer it closes after MANUAL_EXIT_TICKS. */
#define MANUAL_EXIT_TICKS 16 /* 8 s when opened from the Flipper menu */
#define AUTO_HOME_TICKS   12 /* 6 s on a detail screen after a new message */
#define HOME_HOLD_TICKS   4 /* 2 s after Back to the list, a message does not open its screen */

#define HOME_ROWS         4
#define HOME_ROW_H        12
#define HOME_LIST_Y       13
#define HOME_MARK_X       14 /* the agent's 10 px mark, after the 10 px state badge */
#define HOME_NAME_X       26 /* after the badge and the agent mark */
#define HOME_RIGHT_EDGE   125 /* row text ends here; 126-127 hold the list scrollbar */
#define HOME_STATUS_W_MAX 50 /* the right column (state or title) takes at most this much */
#define HOME_COL_GAP      3

/* Rolling body text. At TEXT_W a BODY_LEN body wraps into about 40-45 lines; the cap bounds the
 * work per draw whatever the text (newlines included). */
#define BODY_MAX_LINES    48
#define ASK_LINE_H        9
#define SCROLL_STEP_TICKS 2 /* one line per second */
#define SCROLL_HOLD_TICKS 4 /* 2 s pause at the top and at the bottom */

/* Detail tabs. Title (FontPrimary) at TITLE_Y, one or two lines on Feed, the tab's name on the
 * others; the tab strip 1 px under its descenders; the body from 1 px under the strip, in TAB_FONT
 * at its minimum leading (9 px on firmware 1.5: 7 px capitals + 2 px descenders); on Feed the
 * footer keeps the bottom line.
 *
 * TAB_FONT: FontSecondary is the denser small font here. FontKeyboard (profont11) has the same
 * 7 px capitals but a fixed 6 px advance against about 4.3 px, so TEXT_W holds 13 of its
 * characters instead of about 18. Everything below measures the font, so either one works. */
#define TAB_FONT            FontSecondary
#define TAB_LINE_H_FALLBACK 9 /* used only if the firmware's font table looks wrong */
#define TITLE_Y             9 /* the title row is the first row: mark, title, state badge */
#define TITLE_LINE_H        11
#define TAB_BAR_Y \
    0 /* inside a session the tab bar is the only chrome: four 29 px segments, 10 px high */
#define TAB_BAR_H         10
#define TAB_PAD           1 /* inside a segment, each side of the label */
#define TAB_GAP           1 /* between segments */
#define TAB_MARK_W        4 /* the "more tabs this way" mark at an end of the bar */
#define BADGE_X           118 /* the state badge sits right of the tab bar */
#define TITLE_X           13 /* after the 10 px agent mark */
#define TITLE_W           (118 - TITLE_X - 2) /* up to the state badge */
#define STAT_BAR_X        48 /* Stats rows: the bar starts after the label column */
#define STAT_BAR_W        50
#define STAT_VALUE_MIN_X  44 /* a Stats value never runs into its label */
#define TOKENS_ICON_W     6 /* the down-arrow glyph before the token count, plus 1 px */
#define FOLDER_ICON_W     12 /* the folder glyph before the working directory */
#define NOTICE_TICKS      8 /* 4 s: how long a result notice stays without a key press */
#define TOAST_TICKS       6 /* 3 s: how long the alert banner stays */
#define TOAST_H           14 /* rows the banner covers at the top */
#define BROWSE_WAIT_TICKS 16 /* 8 s for a page from the computer before "No answer" */
#define SUB_INDENT        5 /* subagent names after a 2 px bullet */
#define SUBDONE_MAX_LINES 10 /* one finished entry (SUBDONE_LEN) wrapped at TEXT_W - SUB_INDENT */
#define HEADING_RULE_GAP  3 /* between "Finished" and the rule after it */

#define OFFLINE_BODY_CAP \
    80 /* "Computer link lost. Waiting 120 s, then closing. Back = close now." */

/* The app's own log, pulled by the computer with `flipper-bridge device-log` (see
 * bridge_log.h). APP_DATA_PATH resolves to /ext/apps_data/agent_bridge/ for this app's thread,
 * the only one that touches it. */
#define LOG_PATH      APP_DATA_PATH("log.txt")
#define LOG_BODY_HEAD 20 /* characters of a message's body the msg log line quotes */
#define LOG_OLD_PATH  APP_DATA_PATH("log.1.txt")

/* The owner's toggles (see bridge_settings.h), read once at start and written on Back from the
 * Settings screen: to SETTINGS_TMP_PATH first, then renamed over SETTINGS_PATH, so a write cut
 * short never leaves a half file behind. App thread only, like the log. */
#define SETTINGS_PATH     APP_DATA_PATH("settings.txt")
#define SETTINGS_TMP_PATH APP_DATA_PATH("settings.tmp")
/* The Queue tab's canned messages (see bridge_canned.h), read once at start; the defaults are
 * written there when the file is missing so the owner can edit it. App thread only. */
#define MESSAGES_PATH     APP_DATA_PATH("messages.txt")
_Static_assert(CANNED_TEXT_MAX <= CANNED_FILE_MAX, "canned_load formats into its read buffer");
#define SEND_MSG_CAP 160 /* "op=send\nsid=<40>\ntext=<60>\n" */

/* Settings and Launch pages, all 64 rows: a FontPrimary header (capitals on rows 0-7, a descender
 * down to 9) with the list position at its right; 9 px rows in FontSecondary from row 10 (capitals
 * on rows top+1..top+7), SET_ROWS of them on a Settings page and PAGE_ROWS on the Launch list,
 * with the detail tabs' scrollbar when there are more; on a Settings page one help line about the
 * selected row (capitals on rows 47-53); the key hints in an inverted band on rows 55-63. */
#define SET_HEADER_Y   8
#define SET_LIST_Y     10 /* top of the first row */
#define SET_ROW_H      9
#define SET_ROWS       4 /* rows of a Settings page */
#define PAGE_ROWS      5 /* rows of a page without a help line */
#define SET_LABEL_X    4
#define SET_VALUE_X    124 /* values end here (122 with the scrollbar) */
#define SET_HELP_Y     54 /* help line baseline */
#define FOOT_Y         55 /* the hint band: rows FOOT_Y .. 63 */
#define FOOT_TEXT_Y    63 /* hint baseline: capitals on rows 56-62 */
#define PAGE_TEXT_Y    19 /* first baseline of a page's plain text (9 px lines) */
#define SET_NOTE_TICKS 6 /* 3 s: how long the help line shows what a test played */
_Static_assert(
    SET_LIST_Y + SET_ROWS * SET_ROW_H <= SET_HELP_Y - 7,
    "the Settings rows must end above the help line");
_Static_assert(
    SET_LIST_Y + PAGE_ROWS * SET_ROW_H <= FOOT_Y,
    "the Launch rows must end above the hints");

/* What to do when the computer link is missing, for the empty home list, the Launch page and
 * About. The computer side connects by itself; when it does not, the usual causes are Bluetooth
 * switched off and the phone's Flipper app holding the one connection the Flipper accepts. */
#define NO_LINK_HELP \
    "The computer connects by itself. If not: Bluetooth on? Phone's Flipper app closed?"

/* The same in the two lines About has left under its rows. */
#define NO_LINK_ABOUT "No link. Bluetooth on? Phone's Flipper app closed?"

/* Tool calls and quiet updates signal at most once per this long: tool activity can stream
 * several updates a second, and each blink would queue behind the last. */
#define QUIET_BLINK_GAP_MS 1000

/* The readers' worker thread (hw_thread). It is woken by a thread flag; bit 0 belongs to the
 * firmware's synchronous NFC read, which waits on the calling thread's flags. */
#define HW_FLAG_WAKE       (1UL << 1)
#define HW_STACK_SIZE      (4 * 1024) /* what the firmware gives its own NFC scanner thread */
#define NFC_POLL_MS        300 /* pause between two reads; the field is off in between */
#define NFC_KIND           "ISO14443-3A" /* the only tag type read: the `kind` of op=tag */
/* Free heap a reader needs before it is started: the firmware aborts on a failed allocation, so a
 * reader is refused instead (the NFC worker has an 8 KiB stack; the infrared worker holds two
 * buffers of 1024 timings). */
#define HW_HEAP_MIN_THREAD (12 * 1024)
#define HW_HEAP_MIN_NFC    (20 * 1024)
#define HW_HEAP_MIN_IR     (28 * 1024)

typedef enum {
    ScreenHome,
    ScreenDetail,
    ScreenAsk,
    ScreenSettings,
    ScreenLaunch, /* the launch templates from the computer; its confirmation and result too */
    ScreenConfirm, /* "Queue for <project>?" for a canned message picked on the Queue tab */
    ScreenNotice, /* a short result ("Queued" / "Not queued"), any key or a few seconds back to the session */
} Screen;

typedef enum {
    TabFeed, /* the title and the body: the activity feed while working, the answer when done */
    TabStats,
    TabSubs,
    TabQueue, /* the canned messages the owner can send to the session */
    TabFiles, /* the agent's folder, browsed page by page from the computer */
    TabDiff, /* the folder's version-control changes: staged and modified files, each file's diff */
    TabInfo, /* the session: agent, id, model, working directory */
    TabCount,
} Tab;

static const char* const tab_log_names[TabCount] =
    {"feed", "stats", "subs", "queue", "files", "diff", "info"};

typedef enum {
    BrowseFiles,
    BrowseDiff,
} BrowseMode;

/* The rows after the sessions on the home list. */
typedef enum {
    HomeSession, /* a session row is selected */
    HomeLaunch,
    HomeSettings,
} HomeExtra;
#define HOME_EXTRA_ROWS 2

/* What the Settings screen shows. */
typedef enum {
    SetPageTop, /* Profile, the groups, About, Reset */
    SetPageGroup, /* the rows of settings_group */
    SetPageAbout,
    SetPageReset, /* "Reset settings?" */
    SetPageDisconnect, /* "Disconnect?", from General's last row */
} SetPage;

/* What the Launch screen shows. */
typedef enum {
    LaunchViewList,
    LaunchViewConfirm, /* "Start <name>?" */
    LaunchViewNotice, /* waiting for the computer's answer, then the answer */
} LaunchView;

typedef enum {
    EvInput,
    EvMessage,
    EvExit,
    EvOffline,
    EvTick,
    EvIr, /* an op=ir message: a signal to transmit (from the RPC callback) */
    EvHw, /* something a reader did (from the readers' thread or the infrared worker) */
} EvType;

/* What a reader reports to the app thread. */
typedef enum {
    HwEvTag, /* a tag was read: uid, code = its length */
    HwEvIrKey, /* a remote key was decoded: proto, addr, cmd, repeat */
    HwEvNfcStart, /* the NFC reader runs */
    HwEvNfcStop,
    HwEvNfcFail, /* it could not start: code = HwFail */
    HwEvIrRxStart, /* the infrared receiver runs */
    HwEvIrRxStop,
    HwEvIrRxFail, /* code = HwFail */
    HwEvIrSent, /* a signal was transmitted: proto, code = times */
    HwEvIrDrop, /* a signal was not transmitted: the port was busy */
} HwEv;

typedef enum {
    HwFailBusy, /* the hardware is in use or does not answer */
    HwFailHeap, /* too little free memory to start it safely */
} HwFail;

static const char* const hw_fail_names[] = {"busy", "heap"};

typedef struct {
    uint8_t kind; /* HwEv */
    uint8_t code;
    bool repeat;
    int8_t proto; /* InfraredProtocol */
    uint8_t uid[TAG_UID_MAX];
    uint32_t addr;
    uint32_t cmd;
    uint32_t ms; /* log_now_ms() when it happened */
} HwInfo;

/* What one message did, captured by the RPC callback right after the parse, so the app thread
 * signals each message once and for what it was, even when several wait in the queue. */
typedef struct {
    int8_t slot; /* the session it touched, -1 for none (a removal, a rejected payload) */
    State state; /* that session's state right after it */
    bool quiet; /* it carried quiet=1 */
    bool browse; /* it was a browser page (op=list / op=file) */
    uint8_t launch; /* LaunchMsg: it was a Launch answer (op=launchlist / op=launched) */
    uint8_t hw; /* HwMsg: it was a reader's result (op=tagged / op=irdone) */
    uint8_t kind; /* MsgEv: its ev key */
    bool asked; /* it opened the active question */
    bool flag; /* EvOffline: a question was dropped; EvMessage: the message was a removal */
    uint8_t reject; /* 0 = a message; 1 = DataExchange without bytes; 2 = another RPC event */
    uint8_t ignored; /* lines apply_message skipped */
    uint8_t rpc_type; /* the raw RPC event type for reject == 2 */
    uint16_t bytes; /* payload size */
} MsgInfo;

typedef struct {
    EvType type;
    union { /* by type */
        InputEvent input; /* EvInput */
        MsgInfo msg; /* EvMessage; EvOffline uses its flag */
        IrCmd ir; /* EvIr */
        HwInfo hw; /* EvHw */
    };
} Event;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    NotificationApp* notif;
    FuriMessageQueue* queue;
    FuriTimer* timer;
    FuriMutex* mutex;
    RpcAppSystem* rpc;

    BridgeModel model; /* sessions and the active question; see bridge_msg.h */

    Screen screen;
    int8_t
        home_slot; /* the selected session on the list (its slot, so it keeps the selection when the
                         list reorders); -1 = none yet */
    uint8_t home_extra; /* HomeExtra: the Launch or the Settings row is selected */
    uint8_t home_top; /* list position of the first row on screen */
    uint8_t detail;
    uint8_t auto_home_ticks;
    uint8_t home_hold_ticks; /* after Back to the list, messages leave that screen alone */
    Tab tab; /* the detail's tab; Feed whenever a session's detail opens */

    /* TAB_FONT metrics, read once by the draw callback (0 = not yet) */
    uint8_t tab_line_h;
    uint8_t tab_cap_h;
    uint8_t tab_desc_h;

    /* Rolling body on the detail and question screens. body_lines and body_visible are written by
     * the draw callback (the only place that can measure text) and read by the tick and input
     * handlers, all under the mutex. */
    uint8_t scroll; /* first visible body line */
    uint8_t scroll_ticks;
    bool scroll_auto; /* false after a manual scroll until the next message, tab or screen change */
    bool scroll_pinned; /* Feed while working: the window follows the newest line (terminal style) */
    uint8_t body_lines; /* wrapped line count of the body on screen, 0 until drawn */
    uint8_t body_visible; /* lines the window shows */

    /* One rolling text line: the selected row's name on the list, the title on Feed. The draw
     * callback (the only place that can measure text) records whether the text from roll_offset
     * fits; the tick holds, steps, holds and starts over. */
    uint8_t roll_offset; /* first character shown */
    uint8_t roll_ticks;
    bool roll_fits;

    bool linked; /* RPC session alive */
    bool exit_requested;
    volatile bool force_exit; /* input callback: Back did not fit in the queue; leave anyway */
    volatile bool tick_pending; /* a tick is already queued; the timer must not fill the queue */
    /* rpc_callback runs (counted on entry, before any lock, with __atomic builtins): the exit path
     * waits for 0 before it frees anything the callback touches */
    uint32_t cb_active;
    /* app-thread sends in flight on app->rpc (rpc_hold .. rpc_release_send), under the mutex:
     * SessionClose waits for 0, because the firmware frees the session once its callback returns */
    uint8_t rpc_holds;
    bool was_linked;
    uint8_t spin; /* the working badge's frame, one step per tick */
    uint16_t offline_ticks;

    /* Device log: any thread queues lines under log_mutex (always taken last, never held while
     * taking another lock); only the app thread writes them to LOG_PATH, in log_flush. */
    Storage* storage;
    FuriMutex* log_mutex;
    LogRing log;
    const char* exit_reason; /* set where the main loop decides to stop; logged on the way out */

    /* Settings: settings is read by the draw callback and fire_notification and changed by the
     * input handler, under the mutex. The rest is app thread only: settings_saved is what the file
     * holds, settings_save_due asks the main loop to write it after the current event. */
    Canned canned; /* the Queue tab's messages */
    uint8_t send_cursor; /* the selected message on the Queue tab, also the one being confirmed */
    bool watch; /* Info tab: keep this session on screen with the backlight on (OK toggles) */
    /* The alert banner: the event and its session across the top for TOAST_TICKS, OK jumps to
     * the session, Back closes it. App thread and draw callback, under the mutex. */
    int8_t toast_slot;
    uint8_t toast_ev; /* NotifyEvent */
    uint8_t toast_ticks; /* 0 = no banner */

    /* The file browser (ScreenBrowse): the page the computer sent is in model.browse; the app keeps
     * the cursor, whether a request is in flight and the path it asked for. */
    uint8_t browse_cursor;
    uint8_t browse_wait; /* ticks left waiting for the computer's page, 0 = not waiting */
    char browse_path[CWD_LEN + 1]; /* the path requested (so Back knows where to go) */
    uint8_t browse_mode; /* BrowseFiles: the folder; BrowseDiff: version-control changes */
    bool browse_staged; /* Diff: the file picked is under the Staged heading */
    int8_t browse_slot; /* the row and tab the page in model.browse was asked for: a tab the
                           owner arrives at with another row, or the other mode, asks afresh */
    uint8_t browse_for;

    const char* notice_title; /* ScreenNotice: fixed strings, set by the app thread */
    const char* notice_body;
    uint8_t notice_ticks; /* ticks left before the notice closes by itself */

    BridgeSettings settings;
    BridgeSettings settings_saved;
    uint8_t settings_page; /* SetPage */
    int8_t settings_group; /* the open group on SetPageGroup */
    uint8_t settings_cursor; /* the selected row of the page (SetPageTop: a SettingsTop) */
    uint8_t settings_top; /* first row on screen (same unit as the cursor) */
    uint8_t settings_top_row; /* the first page's row a sub-page goes back to */
    /* The owner's own mix of masters and levels, kept while the app runs so the Profile row can
     * step through the presets and come back to it (custom_valid: there is one). */
    BridgeSettings custom_keep;
    bool custom_valid;
    /* The help line shows this instead of the row's description for settings_note_ticks: what a
     * test played, "Defaults restored". */
    char settings_note[NOTIFY_SUMMARY_LEN];
    uint8_t settings_note_ticks;
    uint32_t link_ticks; /* ticks with the link up, for About */

    /* The Launch screen: the templates are in model.launches. App thread and draw callback, under
     * the mutex; launch_refresh_due asks the main loop to request the list again. */
    uint8_t launch_view; /* LaunchView */
    uint8_t launch_cursor;
    uint8_t launch_top; /* first row on screen */
    bool launch_have; /* the list arrived since the screen opened */
    uint8_t launch_wait; /* ticks left waiting for the list, 0 = not waiting */
    uint8_t launch_start_wait; /* ticks left waiting for op=launched, 0 = not waiting */
    uint8_t launch_ticks; /* ticks left before a result closes by itself */
    bool launch_refresh_due;
    char launch_name[LAUNCH_NAME_LEN + 1]; /* the template being confirmed or started */
    char launch_desc[LAUNCH_DESC_LEN + 1]; /* its description, "" when it has none */
    const char* launch_title; /* the notice: a fixed string */
    char launch_text[LAUNCH_NAME_LEN + LAUNCH_NOTE_LEN + 3]; /* "<name>: <note>" */

    /* The question reminder (the remind_* settings): while a question waits, the LED blinks in
     * hardware (no CPU, no traffic) and the device buzzes again every remind_every seconds, at
     * most remind_max times. App thread only. */
    bool remind_blinking; /* the hardware blink is running: stop it when the question goes */
    uint32_t remind_ticks; /* ticks since the question opened */
    uint8_t remind_count; /* reminder buzzes sent */
    bool settings_save_due;
    bool quiet_blinked; /* quiet_blink_tick is set */
    uint32_t quiet_blink_tick; /* furi tick of the last quiet-update blink */

    /* The readers. hw_thread (NULL until a reader is first wanted or a signal is to be sent) owns
     * every NFC and infrared firmware object. The app thread tells it what to do through the
     * fields below, under the mutex, and wakes it; it answers with EvHw events. */
    FuriThread* hw_thread;
    bool hw_want_nfc; /* the NFC reader should run now (setting on, and the screen is one it reads on) */
    bool hw_want_rx; /* the infrared receiver should run now */
    bool hw_quit; /* the thread frees everything and returns */
    uint8_t hw_nfc_gen; /* one more each time hw_want_nfc turns on: a failed start is tried again */
    bool hw_tx_pending; /* hw_tx_msg waits to be transmitted (one slot: the newest wins) */
    uint8_t hw_tx_n;
    InfraredMessage hw_tx_msg;
    bool nfc_failed; /* the last start failed (About, the badge question); under the mutex */
    bool ir_failed;
    /* app thread only */
    TagDebounce tag_seen;
    KeyDebounce key_seen;
    EchoGuard ir_echo;
    bool ir_echo_logged; /* one "echo" log line per transmit */
    /* A reader's short message ("Unknown tag", "Not linked") in a box over any screen for
     * NOTICE_TICKS; any key closes it and still does what it does. Under the mutex. */
    char hw_note[HW_NOTE_LEN + 1];
    uint8_t hw_note_ticks; /* 0 = none */
} App;

/* The disconnected notice replaces every screen once a live link is lost. */
static bool offline_screen(const App* app) {
    return !app->linked && app->was_linked;
}

static void reset_roll(App* app) {
    app->roll_offset = 0;
    app->roll_ticks = 0;
    app->roll_fits = true;
}

/* The body on screen changed or the screen did: show it from the top, auto-rolling. */
static void reset_scroll(App* app) {
    app->scroll = 0;
    app->scroll_ticks = 0;
    app->scroll_auto = true;
    app->scroll_pinned = true;
    app->body_lines = 0;
    app->body_visible = 0;
    reset_roll(app);
}

/* One tick of the rolling line: hold at the start, step one character at a time until the rest
 * fits, hold, start over. Nothing to do while the whole text fits. */
static void roll_tick(App* app) {
    if(app->roll_fits && app->roll_offset == 0) return;
    uint8_t wait = (app->roll_offset == 0 || app->roll_fits) ? SCROLL_HOLD_TICKS : 1;
    if(++app->roll_ticks < wait) return;
    app->roll_ticks = 0;
    if(app->roll_fits) {
        app->roll_offset = 0;
    } else if(app->roll_offset < UINT8_MAX) {
        app->roll_offset++;
    }
}

static SessionOrder list_order(const App* app) {
    return settings_order(&app->settings);
}

static void app_log(App* app, const char* fmt, ...) __attribute__((format(printf, 2, 3)));

/* The home list: every session in the settings' order, then the Launch and the Settings row. */
static int home_entries(const App* app) {
    return session_count(&app->model) + HOME_EXTRA_ROWS;
}

/* The list position of the selection: the Launch or the Settings row (the last two positions) or
 * the selected session; 0 (and the first session selected) when the selection is gone or was never
 * made. */
static int home_cursor(App* app) {
    int count = session_count(&app->model);
    if(app->home_extra == HomeLaunch) return count;
    if(app->home_extra == HomeSettings) return count + 1;
    int cursor = session_ordinal(&app->model, app->home_slot, list_order(app));
    if(cursor >= count) {
        cursor = 0;
        app->home_slot = (int8_t)session_nth(&app->model, 0, list_order(app));
    }
    return cursor;
}

/* Select list position n (wrapping over the sessions and the two rows after them); the rolling
 * row starts over. */
static void home_select(App* app, int n) {
    int count = session_count(&app->model);
    int entries = count + HOME_EXTRA_ROWS;
    n = ((n % entries) + entries) % entries;
    app->home_extra = n < count ? HomeSession : n == count ? HomeLaunch : HomeSettings;
    if(n < count) app->home_slot = (int8_t)session_nth(&app->model, n, list_order(app));
    reset_roll(app);
}

/* The owner's own mix is worth keeping when the values match no preset: the Profile row can then
 * come back to it after a walk through the presets. */
static void settings_custom_track(App* app) {
    if(settings_profile(&app->settings) != ProfileCustom) return;
    app->custom_keep = app->settings;
    app->custom_valid = true;
}

static void open_settings(App* app) {
    app->screen = ScreenSettings;
    app->settings_page = SetPageTop;
    app->settings_group = 0;
    app->settings_cursor = 0;
    app->settings_top = 0;
    app->settings_top_row = 0;
    app->settings_note_ticks = 0;
    settings_custom_track(app);
    reset_roll(app);
    app_log(app, "settings open");
}

/* Open the Launch screen from the list; the caller then asks the computer for the templates
 * (launch_send_list, mutex released). */
static void open_launch(App* app) {
    app->screen = ScreenLaunch;
    app->launch_view = LaunchViewList;
    app->launch_cursor = 0;
    app->launch_top = 0;
    app->launch_have = false;
    app->launch_wait = 1; /* "Loading..." until launch_send_list has set the real wait */
    app->launch_start_wait = 0;
    app->launch_ticks = 0;
    reset_roll(app);
    app_log(app, "launch open");
}

/* The Launch or the Settings row of the home list: an icon and the word, like a session row. */
static void draw_extra_row(
    Canvas* canvas,
    int32_t y,
    bool sel,
    bool scrollbar,
    const Icon* icon,
    const char* label) {
    if(sel) {
        canvas_draw_rbox(canvas, 0, y + 1, scrollbar ? 125 : 128, HOME_ROW_H - 2, 1);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_icon(canvas, 2, y + 1, icon);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, HOME_MARK_X, y + 9, label);
    canvas_set_color(canvas, ColorBlack);
}

/* Up/Down on a detail tab, Left/Right on a question: move the body window by hand and stop the
 * auto-roll. Uses the line count from the last draw; the next draw clamps again. */
static void scroll_by(App* app, int dir) {
    app->scroll_auto = false;
    app->scroll = scroll_move(app->scroll, app->body_lines, app->body_visible, dir);
    /* back at the bottom: follow new lines again */
    app->scroll_pinned = app->scroll >= scroll_max(app->body_lines, app->body_visible);
}

/* ---------- device log ----------------------------------------------------------- */

static uint32_t log_now_ms(void) {
    return (uint32_t)((uint64_t)furi_get_tick() * 1000 / furi_kernel_get_tick_frequency());
}

/* Queue one log line. Any thread, with or without app->mutex held; memory only, no file I/O. */
static void app_log(App* app, const char* fmt, ...) {
    char line[LOG_LINE_LEN];
    va_list ap;
    va_start(ap, fmt);
    size_t n = log_line_vformat(line, sizeof(line), log_now_ms(), fmt, ap);
    va_end(ap);
    if(n == 0) return;
    furi_mutex_acquire(app->log_mutex, FuriWaitForever);
    log_ring_push(&app->log, line);
    furi_mutex_release(app->log_mutex);
}

/* App thread only. Append the queued lines to LOG_PATH (and FURI_LOG), rotating it to LOG_OLD_PATH
 * before it would pass LOG_FILE_CAP. If the file cannot be opened (no SD card, or the computer is
 * reading it right now) the lines wait for the next call; once the queue is full, or on the last
 * call (final), they go to FURI_LOG only, so a missing card never stalls anything. */
static void log_flush(App* app, bool final) {
    furi_mutex_acquire(app->log_mutex, FuriWaitForever);
    uint8_t queued = log_ring_count(&app->log);
    furi_mutex_release(app->log_mutex);
    if(queued == 0) return;

    File* file = storage_file_alloc(app->storage);
    bool ok = storage_file_open(file, LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND);
    if(ok || final || queued >= LOG_RING_LEN) {
        uint64_t size = ok ? storage_file_size(file) : 0;
        bool can_rotate = true;
        char line[LOG_LINE_LEN];
        for(;;) {
            furi_mutex_acquire(app->log_mutex, FuriWaitForever);
            bool got = log_ring_pop(&app->log, line, sizeof(line));
            uint16_t dropped = got ? 0 : log_ring_take_dropped(&app->log);
            furi_mutex_release(app->log_mutex);
            if(!got && !dropped) break;
            if(!got) {
                log_line_format(
                    line,
                    sizeof(line),
                    log_now_ms(),
                    "log: %u lines dropped, queue full",
                    (unsigned)dropped);
            }
            size_t len = strlen(line);
            FURI_LOG_I(TAG, "%.*s", (int)(len ? len - 1 : 0), line);
            if(!ok) continue;
            if(can_rotate && log_should_rotate(size, len, LOG_FILE_CAP)) {
                storage_file_close(file);
                /* a failed rename (old log open elsewhere) keeps appending; retried next flush */
                can_rotate = storage_common_rename(app->storage, LOG_PATH, LOG_OLD_PATH) == FSE_OK;
                ok = storage_file_open(file, LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND);
                if(!ok) continue;
                size = storage_file_size(file);
            }
            size_t written = storage_file_write(file, line, len);
            size += written;
            if(written != len) ok = false;
        }
    }
    storage_file_close(file);
    storage_file_free(file);
}

/* ---------- settings file (app thread) ------------------------------------------- */

/* Read SETTINGS_PATH once at start. A missing file, no SD card or a failed read gives the
 * defaults; a corrupt line keeps that toggle's default (settings_parse). */
static void settings_load(App* app) {
    BridgeSettings s;
    settings_defaults(&s);
    const char* reason = NULL; /* why the defaults are used; NULL when the file was read */
    int err = FSE_OK;
    unsigned keys = 0;
    { /* own scope: the read buffer and the log text below share the 4 KB stack */
        char text[SETTINGS_FILE_MAX];
        File* file = storage_file_alloc(app->storage);
        if(!storage_file_open(file, SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
            err = storage_file_get_error(file);
            reason = err == FSE_NOT_EXIST ? "no-file" : "open-failed";
        } else {
            size_t n = storage_file_read(file, text, sizeof(text));
            err = storage_file_get_error(file);
            if(err != FSE_OK || n > sizeof(text)) {
                reason = "read-failed";
            } else {
                /* a file longer than the buffer: drop the line the read cut in two */
                if(n == sizeof(text)) n = settings_whole_lines(text, n);
                keys = settings_parse(text, n, &s);
            }
        }
        storage_file_close(file);
        storage_file_free(file);
    }

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->settings = s;
    furi_mutex_release(app->mutex);
    app->settings_saved = s;

    char desc[SETTINGS_DESC_LEN];
    settings_describe(&s, desc, sizeof(desc));
    if(reason) {
        app_log(app, "settings load defaults reason=%s err=%d %s", reason, err, desc);
    } else {
        app_log(app, "settings load ok keys=%u %s", keys, desc);
    }
}

/* Write the settings if they changed since the last load or save: the whole text to
 * SETTINGS_TMP_PATH, then a rename over SETTINGS_PATH. On a failure the toggles stay as set in
 * memory and the next call tries again. */
static void settings_save(App* app) {
    app->settings_save_due = false;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    BridgeSettings s = app->settings;
    furi_mutex_release(app->mutex);
    if(settings_equal(&s, &app->settings_saved)) return;

    char text[SETTINGS_TEXT_MAX];
    size_t len = settings_format(&s, text, sizeof(text));
    const char* failed = len ? NULL : "format";
    int err = FSE_OK;
    if(!failed) {
        File* file = storage_file_alloc(app->storage);
        if(!storage_file_open(file, SETTINGS_TMP_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            failed = "open";
            err = storage_file_get_error(file);
        } else {
            if(storage_file_write(file, text, len) != len) {
                failed = "write";
                err = storage_file_get_error(file);
            }
            if(!storage_file_close(file) && !failed) failed = "close";
        }
        storage_file_free(file);
    }
    if(!failed) {
        FS_Error e = storage_common_rename(app->storage, SETTINGS_TMP_PATH, SETTINGS_PATH);
        if(e != FSE_OK) {
            failed = "rename";
            err = e;
        }
    }

    char desc[SETTINGS_DESC_LEN];
    settings_describe(&s, desc, sizeof(desc));
    if(failed) {
        app_log(app, "settings save failed step=%s err=%d %s", failed, err, desc);
        return;
    }
    app->settings_saved = s;
    app_log(app, "settings save ok %s", desc);
}

/* ---------- RPC (runs on the RPC thread) ----------------------------------------- */

/* Mutex held, app thread. The link for one send, or NULL without one. The session stays alive
 * until rpc_release_send: the SessionClose callback waits for every hold to be given back. */
static RpcAppSystem* rpc_hold(App* app) {
    if(app->rpc) app->rpc_holds++;
    return app->rpc;
}

/* Mutex released. Send n bytes over a link from rpc_hold when send is set, then give it back. */
static void rpc_release_send(App* app, RpcAppSystem* rpc, const void* data, size_t n, bool send) {
    if(!rpc) return;
    if(send && n) rpc_system_app_exchange_data(rpc, (const uint8_t*)data, n);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->rpc_holds) app->rpc_holds--;
    furi_mutex_release(app->mutex);
}

/* Mutex held. The session in slot was removed or evicted, and a new session may take the slot
 * before the next draw: whatever showed it leaves it (its screens go home, its banner and its
 * browser page go), so nothing meant for the old session reaches the new one. */
static void session_gone(App* app, int slot) {
    if(app->toast_slot == slot) app->toast_ticks = 0;
    if(app->browse_slot == slot) app->browse_slot = -1;
    if(app->detail != slot) return;
    if(app->screen == ScreenDetail || app->screen == ScreenConfirm ||
       app->screen == ScreenNotice) {
        app->screen = ScreenHome;
        app->auto_home_ticks = 0;
        reset_scroll(app);
    }
}

static const char* state_label(State state);

/* The log lines for one message event, written on the app thread from the model (the raw payload
 * is gone by now, so lengths are of the stored fields). */
static void log_message_event(App* app, const MsgInfo* msg) {
    if(msg->reject == 1) {
        app_log(app, "reject data type=%u", msg->rpc_type);
        return;
    }
    if(msg->reject == 2) {
        app_log(app, "reject rpc event type=%u", msg->rpc_type);
        return;
    }
    if(msg->launch == LaunchMsgList) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        unsigned n = app->model.launches.n;
        furi_mutex_release(app->mutex);
        app_log(app, "launchlist n=%u bytes=%u", n, msg->bytes);
        return;
    }
    if(msg->launch == LaunchMsgResult) {
        LaunchResult r;
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        r = app->model.launched;
        furi_mutex_release(app->mutex);
        app_log(app, "launched ok=%d name=%s note=%s", r.ok, r.name, r.note);
        return;
    }
    if(msg->hw == HwMsgTagged || msg->hw == HwMsgIrDone) {
        HwNote r;
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        r = msg->hw == HwMsgTagged ? app->model.tagged : app->model.irdone;
        furi_mutex_release(app->mutex);
        app_log(
            app, "%s ok=%d note=%s", msg->hw == HwMsgTagged ? "tagged" : "irdone", r.ok, r.note);
        return;
    }
    char tabs[TAB_DESC_LEN];
    char sid[SID_LEN + 1] = "-";
    char ask_id[ID_LEN + 1] = "-";
    char head[LOG_BODY_HEAD + 1] =
        ""; /* the start of the body, so the log says what is on screen */
    unsigned title = 0, body = 0, n_opts = 0;
    const char* state = "-";
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    describe_tab_keys(&app->model, tabs, sizeof(tabs));
    if(msg->slot >= 0 && msg->slot < MAX_SESSIONS && app->model.sessions[msg->slot].used) {
        const Session* s = &app->model.sessions[msg->slot];
        memcpy(sid, s->sid, sizeof(sid));
        title = strlen(s->title);
        body = strlen(s->body);
        state = state_label(s->state);
        for(unsigned i = 0; i < LOG_BODY_HEAD && s->body[i]; i++) {
            head[i] = s->body[i] == '\n' ? '|' : s->body[i];
            head[i + 1] = 0;
        }
    }
    if(msg->asked && app->model.ask.active) {
        memcpy(ask_id, app->model.ask.id, sizeof(ask_id));
        n_opts = app->model.ask.n_opts;
    }
    furi_mutex_release(app->mutex);
    app_log(
        app,
        "msg op=%s sid=%s state=%s title=%u body=%u quiet=%d bytes=%u ignored=%u slot=%d head=\"%s\"%s",
        msg->flag ? "remove" : "show",
        sid,
        state,
        title,
        body,
        msg->quiet,
        msg->bytes,
        msg->ignored,
        msg->slot,
        head,
        tabs);
    if(msg->asked)
        app_log(
            app, "ask open id=%s opts=%u slot=%d", ask_id[0] ? ask_id : "-", n_opts, msg->slot);
}

/* Runs on the RPC thread, whose stack is small: no formatting, no logging and no big locals
 * here. Everything worth a log line is recorded in the event and written by the app thread. */
static void rpc_callback(const RpcAppSystemEvent* event, void* ctx) {
    App* app = ctx;
    __atomic_add_fetch(&app->cb_active, 1, __ATOMIC_SEQ_CST); /* first: see agent_bridge_app */
    Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.msg.slot = -1;
    RpcAppSystem* rpc;
    bool is_ir = false; /* the message was op=ir: the event carries the signal, not a MsgInfo */
    IrCmd ir;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    rpc = app->rpc;
    furi_mutex_release(app->mutex);

    switch(event->type) {
    case RpcAppEventTypeSessionClose:
        /* The firmware frees the session once the callback is cleared and this returns. */
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        ev.msg.flag = app->model.ask.active;
        app->rpc = NULL; /* no new sends from the app thread */
        app->linked = false;
        app->offline_ticks = 0;
        app->model.ask.active = false;
        furi_mutex_release(app->mutex);
        /* a send the app thread already started still uses the session: wait for it (bounded,
         * as the firmware's own wait is) */
        for(int i = 0; i < 1000; i++) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            uint8_t holds = app->rpc_holds;
            furi_mutex_release(app->mutex);
            if(!holds) break;
            furi_delay_ms(1);
        }
        if(rpc) rpc_system_app_set_callback(rpc, NULL, NULL);
        ev.type = EvOffline;
        break;
    case RpcAppEventTypeAppExit:
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->exit_requested = true;
        furi_mutex_release(app->mutex);
        if(rpc) rpc_system_app_confirm(rpc, true);
        ev.type = EvExit;
        break;
    case RpcAppEventTypeDataExchange:
        if(event->data.type == RpcAppSystemEventDataTypeBytes && event->data.bytes.ptr) {
            const char* data = (const char*)event->data.bytes.ptr;
            size_t size = event->data.bytes.size;
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            apply_message(&app->model, data, size);
            if(app->model.last_hw == HwMsgIr) {
                is_ir = true;
                ir = app->model.ir;
            }
            int slot = app->model.last_sess;
            /* after apply_message a session is in StateAsk only if this message asked */
            bool asked = slot >= 0 && app->model.ask.active && app->model.ask.sess == slot &&
                         app->model.sessions[slot].state == StateAsk;
            ev.msg.slot = (int8_t)slot;
            ev.msg.state = slot >= 0 ? app->model.sessions[slot].state : StateIdle;
            ev.msg.quiet = app->model.last_quiet;
            ev.msg.browse = app->model.last_browse;
            ev.msg.launch = app->model.last_launch;
            ev.msg.hw = app->model.last_hw;
            ev.msg.kind = app->model.last_ev;
            ev.msg.asked = asked;
            ev.msg.flag = app->model.last_removed;
            ev.msg.ignored = (uint8_t)app->model.last_ignored;
            ev.msg.bytes = size > 65535 ? 65535 : (uint16_t)size;
            if(app->model.last_gone >= 0) session_gone(app, app->model.last_gone);
            furi_mutex_release(app->mutex);
        } else {
            /* only a bytes payload is a message. The event still goes out with slot -1: a redraw,
             * no screen change, no notification. */
            ev.msg.reject = 1;
            ev.msg.rpc_type = (uint8_t)event->data.type;
        }
        if(rpc) rpc_system_app_confirm(rpc, true);
        ev.type = EvMessage;
        if(is_ir) { /* transmitted by the readers' thread, never here: a transmit takes up to
                       a few hundred ms and this thread must go back to the link */
            ev.type = EvIr;
            ev.ir = ir;
        }
        break;
    default:
        if(rpc) rpc_system_app_confirm(rpc, false);
        ev.msg.reject = 2;
        ev.msg.rpc_type = (uint8_t)event->type;
        ev.type = EvMessage;
        break;
    }
    furi_message_queue_put(app->queue, &ev, 0);
    __atomic_sub_fetch(&app->cb_active, 1, __ATOMIC_SEQ_CST); /* last: app may be freed after */
}

static void send_reply(App* app, int index) {
    char out[128];
    char id[ID_LEN + 1];
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    RpcAppSystem* rpc = rpc_hold(app);
    int n = format_reply(&app->model, index, out, sizeof(out));
    memcpy(id, app->model.ask.id, sizeof(id));
    if(app->model.ask.active) {
        app->detail = app->model.ask.sess;
        apply_reply(&app->model, index);
    }
    app->screen = ScreenDetail;
    app->tab = TabFeed;
    app->auto_home_ticks = AUTO_HOME_TICKS;
    reset_scroll(app);
    furi_mutex_release(app->mutex);
    rpc_release_send(app, rpc, out, n > 0 ? (size_t)n : 0, n > 0);
    app_log(app, "ask answer id=%s index=%d sent=%d", id[0] ? id : "-", index, rpc && n > 0);
}

/* Ask the computer for a page of the agent's folder ("op=ls") or the head of a file ("op=cat"),
 * then show the browser waiting for it. */
static void browse_send(App* app, const char* path, bool file) {
    char out[CWD_LEN + SID_LEN + 48];
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    RpcAppSystem* rpc = rpc_hold(app);
    const char* sid = app->detail < MAX_SESSIONS ? app->model.sessions[app->detail].sid : "";
    bool diff = app->browse_mode == BrowseDiff;
    const char* op = diff ? "diff" : file ? "cat" : "ls";
    const char* part = diff && file && app->browse_staged ? "part=staged\n" : "";
    int n = snprintf(out, sizeof(out), "op=%s\nsid=%s\npath=%s\n%s", op, sid, path, part);
    bool ok = rpc && n > 0 && (size_t)n < sizeof(out);
    strncpy(app->browse_path, path, CWD_LEN);
    app->browse_path[CWD_LEN] = 0;
    app->browse_cursor = 0;
    app->browse_wait = ok ? BROWSE_WAIT_TICKS : 1; /* 1: the next tick shows "No answer" */
    app->model.browse.active = false;
    app->browse_slot = (int8_t)app->detail;
    app->browse_for = app->tab;
    reset_scroll(app);
    furi_mutex_release(app->mutex);
    rpc_release_send(app, rpc, out, ok ? (size_t)n : 0, ok);
    app_log(app, "browse %s path=%.40s %ssent=%d", op, path, part[0] ? "staged " : "", ok);
}

/* Ask the computer for the launch templates ("op=launches"); the Launch screen shows "Loading..."
 * until the op=launchlist answer or BROWSE_WAIT_TICKS. Without a link nothing is sent and the
 * screen says so. */
static void launch_send_list(App* app) {
    static const char out[] = "op=launches\n";
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    RpcAppSystem* rpc = rpc_hold(app);
    bool ok = rpc != NULL;
    app->launch_refresh_due = false;
    app->launch_wait = ok ? BROWSE_WAIT_TICKS : 1; /* 1: the next tick shows "No answer" */
    furi_mutex_release(app->mutex);
    rpc_release_send(app, rpc, out, sizeof(out) - 1, ok);
    app_log(app, "launch list sent=%d", ok);
}

/* The confirmed template to the computer ("op=launch name=<template>"), then the notice that waits
 * for its op=launched answer. */
static void launch_send_start(App* app) {
    char out[LAUNCH_NAME_LEN + 24]; /* "op=launch\nname=<24>\n" */
    char name[LAUNCH_NAME_LEN + 1];
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    RpcAppSystem* rpc = rpc_hold(app);
    memcpy(name, app->launch_name, sizeof(name));
    int n = snprintf(out, sizeof(out), "op=launch\nname=%s\n", name);
    bool ok = rpc && name[0] && n > 0 && (size_t)n < sizeof(out);
    app->launch_view = LaunchViewNotice;
    if(ok) {
        app->launch_title = "Starting...";
        snprintf(app->launch_text, sizeof(app->launch_text), "%s", name);
        app->launch_start_wait = BROWSE_WAIT_TICKS;
        app->launch_ticks = 0;
    } else {
        app->launch_title = "Not started";
        snprintf(app->launch_text, sizeof(app->launch_text), "No computer link.");
        app->launch_start_wait = 0;
        app->launch_ticks = NOTICE_TICKS;
    }
    furi_mutex_release(app->mutex);
    rpc_release_send(app, rpc, out, ok ? (size_t)n : 0, ok);
    app_log(app, "launch name=%s sent=%d", name, ok);
}

/* The confirmed canned message to the computer: "op=send sid=<row> text=<message>", the same
 * channel as a question's answer. The daemon queues it for the session's next Stop hook. */
static void send_message(App* app) {
    char out[SEND_MSG_CAP];
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    RpcAppSystem* rpc = rpc_hold(app);
    char sid_copy[SID_LEN + 1];
    char text_copy[CANNED_LEN + 1];
    snprintf(text_copy, sizeof(text_copy), "%s", canned_get(&app->canned, app->send_cursor));
    /* the session may have gone since the confirmation showed: nothing is sent for it then */
    bool here = app->detail < MAX_SESSIONS && app->model.sessions[app->detail].used;
    snprintf(sid_copy, sizeof(sid_copy), "%s", here ? app->model.sessions[app->detail].sid : "");
    int n = snprintf(out, sizeof(out), "op=send\nsid=%s\ntext=%s\n", sid_copy, text_copy);
    bool ok = rpc && here && n > 0 && (size_t)n < sizeof(out);
    app->tab = TabFeed;
    reset_scroll(app);
    /* the result, so the owner never wonders whether the press did anything: the computer can
     * only hand a message to the agent when its turn ends, so a working agent gets it at once
     * and an idle one at the end of its next turn */
    app->screen = ScreenNotice;
    app->notice_ticks = NOTICE_TICKS;
    if(!ok) {
        app->notice_title = "Not queued";
        app->notice_body = here ? "No computer link. Reconnect and try again." :
                                  "The session has ended.";
    } else if(app->detail < MAX_SESSIONS && app->model.sessions[app->detail].state == StateRunning) {
        app->notice_title = "Queued";
        app->notice_body = "The agent takes it when its current turn ends.";
    } else {
        app->notice_title = "Queued";
        app->notice_body = "The agent is idle: it takes it when its next turn ends.";
    }
    furi_mutex_release(app->mutex);
    rpc_release_send(app, rpc, out, ok ? (size_t)n : 0, ok);
    app_log(app, "send sid=%.40s text=%.24s sent=%d", sid_copy, text_copy, ok);
}

/* The Queue tab's messages from the card; the defaults, written back, when the file is missing or
 * holds nothing usable. */
static void canned_load(App* app) {
    Canned c;
    c.n = 0;
    char text[CANNED_FILE_MAX];
    const char* reason = NULL;
    int err = FSE_OK;
    File* file = storage_file_alloc(app->storage);
    if(!storage_file_open(file, MESSAGES_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        err = storage_file_get_error(file);
        reason = err == FSE_NOT_EXIST ? "no-file" : "open-failed";
    } else {
        size_t n = storage_file_read(file, text, sizeof(text));
        err = storage_file_get_error(file);
        if(err != FSE_OK || n > sizeof(text)) {
            reason = "read-failed";
        } else {
            if(n == sizeof(text)) n = settings_whole_lines(text, n); /* drop a cut last line */
            if(canned_parse(text, n, &c) == 0) reason = "empty";
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    if(c.n == 0) canned_defaults(&c);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->canned = c;
    app->send_cursor = 0;
    furi_mutex_release(app->mutex);
    if(!reason) {
        app_log(app, "messages load ok n=%u", (unsigned)c.n);
        return;
    }
    app_log(app, "messages load defaults reason=%s err=%d n=%u", reason, err, (unsigned)c.n);
    if(err != FSE_NOT_EXIST && strcmp(reason, "empty") != 0)
        return; /* a card error: leave the file */
    /* write the defaults so the owner finds the file to edit (the read buffer is free again) */
    size_t len = canned_format(&c, text, sizeof(text));
    file = storage_file_alloc(app->storage);
    bool ok = len && storage_file_open(file, MESSAGES_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              storage_file_write(file, text, len) == len;
    storage_file_close(file);
    storage_file_free(file);
    app_log(app, "messages defaults written=%d", ok);
}

/* ---------- hardware: the NFC reader and the infrared port ------------------------- */

/* Who touches what:
 *   - hw_thread ("BridgeHw") allocates, uses and frees every firmware object: the Nfc instance
 *     (the firmware wants it freed by the thread that allocated it), the InfraredWorker (receive)
 *     and the blocking infrared_send. Nothing else calls into NFC or infrared, so a transmit can
 *     never meet a running receiver and the app thread never waits for hardware.
 *   - The app thread decides (hw_sync, hw_submit_ir): it writes the hw_* fields under app->mutex
 *     and sets HW_FLAG_WAKE. The thread reads them at the top of every round.
 *   - The thread and the infrared worker's receive callback report with EvHw events on the app's
 *     queue (never blocking: a full queue drops the event, and a tag or a held key comes again).
 *     They never touch the model, the screen or the log.
 * The thread ends only in hw_stop, on the way out of the app, whatever the reason for leaving. */

static void hw_post(App* app, HwEv kind, uint8_t code) {
    Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = EvHw;
    ev.hw.kind = (uint8_t)kind;
    ev.hw.code = code;
    ev.hw.ms = log_now_ms();
    furi_message_queue_put(app->queue, &ev, 0);
}

/* Runs on the infrared worker's thread for every received signal. Raw (undecoded) signals are not
 * keys. */
static void ir_rx_callback(void* ctx, InfraredWorkerSignal* signal) {
    App* app = ctx;
    if(!signal || !infrared_worker_signal_is_decoded(signal)) return;
    const InfraredMessage* message = infrared_worker_get_decoded_signal(signal);
    if(!message || !infrared_is_protocol_valid(message->protocol)) return;
    Event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = EvHw;
    ev.hw.kind = HwEvIrKey;
    ev.hw.proto = (int8_t)message->protocol;
    ev.hw.addr = message->address;
    ev.hw.cmd = message->command;
    ev.hw.repeat = message->repeat;
    ev.hw.ms = log_now_ms();
    furi_message_queue_put(app->queue, &ev, 0);
}

static int32_t hw_thread(void* ctx) {
    App* app = ctx;
    Nfc* nfc = NULL;
    InfraredWorker* irw = NULL;
    bool rx_on = false; /* irw is receiving */
    bool rx_failed = false; /* a start failed: wait for the setting to change or a transmit */
    bool nfc_failed = false; /* a start failed: wait for the next screen entry (another gen) */
    uint8_t nfc_failed_gen = 0;

    for(;;) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        bool quit = app->hw_quit;
        bool want_nfc = app->hw_want_nfc;
        bool want_rx = app->hw_want_rx;
        uint8_t gen = app->hw_nfc_gen;
        bool tx = app->hw_tx_pending;
        InfraredMessage tx_msg = app->hw_tx_msg;
        uint8_t tx_n = app->hw_tx_n;
        app->hw_tx_pending = false;
        furi_mutex_release(app->mutex);
        if(quit) break;

        /* transmit: the receiver is stopped first (the port does one thing at a time, and the
         * app's own signal must not come back as a key) and started again below */
        if(tx) {
            if(rx_on) {
                infrared_worker_rx_stop(irw);
                rx_on = false;
            }
            if(furi_hal_infrared_is_busy()) {
                hw_post(app, HwEvIrDrop, HwFailBusy);
            } else {
                infrared_send(&tx_msg, tx_n); /* returns when the last frame is out */
                Event ev;
                memset(&ev, 0, sizeof(ev));
                ev.type = EvHw;
                ev.hw.kind = HwEvIrSent;
                ev.hw.code = tx_n;
                ev.hw.proto = (int8_t)tx_msg.protocol;
                ev.hw.ms = log_now_ms();
                furi_message_queue_put(app->queue, &ev, 0);
            }
            rx_failed = false;
        }

        /* the infrared receiver */
        if(!want_rx) {
            if(irw) {
                if(rx_on) infrared_worker_rx_stop(irw);
                infrared_worker_free(irw);
                irw = NULL;
                rx_on = false;
                hw_post(app, HwEvIrRxStop, 0);
            }
            rx_failed = false;
        } else if(!rx_on && !rx_failed) {
            if(furi_hal_infrared_is_busy()) {
                rx_failed = true;
                hw_post(app, HwEvIrRxFail, HwFailBusy);
            } else if(!irw && memmgr_get_free_heap() < HW_HEAP_MIN_IR) {
                rx_failed = true;
                hw_post(app, HwEvIrRxFail, HwFailHeap);
            } else {
                bool fresh = irw == NULL;
                if(fresh) {
                    irw = infrared_worker_alloc();
                    infrared_worker_rx_enable_signal_decoding(irw, true);
                    infrared_worker_rx_enable_blink_on_receiving(irw, false);
                    infrared_worker_rx_set_received_signal_callback(irw, ir_rx_callback, app);
                }
                infrared_worker_rx_start(irw);
                rx_on = true;
                if(fresh) hw_post(app, HwEvIrRxStart, 0); /* not after every transmit */
            }
        }

        /* the NFC reader */
        if(!want_nfc) {
            if(nfc) {
                nfc_free(nfc);
                nfc = NULL;
                hw_post(app, HwEvNfcStop, 0);
            }
        } else if(!nfc && !(nfc_failed && nfc_failed_gen == gen)) {
            nfc_failed = false;
            /* nfc_alloc aborts when the chip is taken or does not answer: ask first */
            if(furi_hal_nfc_is_hal_ready() != FuriHalNfcErrorNone) {
                nfc_failed = true;
                hw_post(app, HwEvNfcFail, HwFailBusy);
            } else if(memmgr_get_free_heap() < HW_HEAP_MIN_NFC) {
                nfc_failed = true;
                hw_post(app, HwEvNfcFail, HwFailHeap);
            } else {
                nfc = nfc_alloc();
                hw_post(app, HwEvNfcStart, 0);
            }
            nfc_failed_gen = gen;
        }
        if(nfc) { /* one read: the field is on for its length only */
            Iso14443_3aData data;
            memset(&data, 0, sizeof(data));
            if(iso14443_3a_poller_sync_read(nfc, &data) == Iso14443_3aErrorNone) {
                size_t len = 0;
                const uint8_t* uid = iso14443_3a_get_uid(&data, &len);
                if(uid && len >= TAG_UID_MIN && len <= TAG_UID_MAX) {
                    Event ev;
                    memset(&ev, 0, sizeof(ev));
                    ev.type = EvHw;
                    ev.hw.kind = HwEvTag;
                    ev.hw.code = (uint8_t)len;
                    memcpy(ev.hw.uid, uid, len);
                    ev.hw.ms = log_now_ms();
                    furi_message_queue_put(app->queue, &ev, 0);
                }
            }
        }

        /* until the app thread wants something else; with the reader on, until the next read */
        furi_thread_flags_wait(
            HW_FLAG_WAKE, FuriFlagWaitAny, nfc ? furi_ms_to_ticks(NFC_POLL_MS) : FuriWaitForever);
    }

    if(irw) {
        if(rx_on) infrared_worker_rx_stop(irw);
        infrared_worker_free(irw);
    }
    if(nfc) nfc_free(nfc);
    return 0;
}

/* App thread. Wake the readers' thread, starting it first when there is none. False when it does
 * not run and cannot be started (too little memory). */
static bool hw_wake(App* app) {
    if(!app->hw_thread) {
        if(memmgr_get_free_heap() < HW_HEAP_MIN_THREAD) return false;
        app->hw_thread = furi_thread_alloc_ex("BridgeHw", HW_STACK_SIZE, hw_thread, app);
        furi_thread_start(app->hw_thread);
        app_log(app, "hw thread start");
    }
    furi_thread_flags_set(furi_thread_get_id(app->hw_thread), HW_FLAG_WAKE);
    return true;
}

/* App thread, on the way out: the thread stops the receiver, frees the readers and returns; this
 * waits for it (at most one NFC read or one transmit). The mutex must not be held. */
static void hw_stop(App* app) {
    if(!app->hw_thread) return;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->hw_quit = true;
    furi_mutex_release(app->mutex);
    furi_thread_flags_set(furi_thread_get_id(app->hw_thread), HW_FLAG_WAKE);
    furi_thread_join(app->hw_thread);
    furi_thread_free(app->hw_thread);
    app->hw_thread = NULL;
    app_log(app, "hw thread stop");
}

/* Show a reader's short message over whatever is on screen, and light the screen for it: it
 * answers something the owner just did with a tag or a remote. */
static void hw_notice(App* app, const char* text) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    snprintf(app->hw_note, sizeof(app->hw_note), "%s", text);
    app->hw_note_ticks = NOTICE_TICKS;
    furi_mutex_release(app->mutex);
    notification_message(app->notif, &sequence_display_backlight_on);
}

/* Whether the NFC reader should run: the setting is on and the home list or the Launch screen
 * shows, or a badge question is open. Never on the disconnected notice. Mutex held. */
static bool nfc_wanted(const App* app) {
    if(!settings_nfc(&app->settings) || offline_screen(app)) return false;
    if(app->model.ask.active && app->model.ask.badge) return true;
    return app->screen == ScreenHome || app->screen == ScreenLaunch;
}

/* App thread, after every event (mutex released): tell the readers' thread what should run now.
 * With both settings off nothing here ever starts the thread. */
static void hw_sync(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool want_nfc = nfc_wanted(app);
    bool want_rx = settings_ir_remote(&app->settings) && !offline_screen(app);
    bool nfc_rise = want_nfc && !app->hw_want_nfc;
    bool changed = want_nfc != app->hw_want_nfc || want_rx != app->hw_want_rx;
    if(nfc_rise) app->hw_nfc_gen++;
    app->hw_want_nfc = want_nfc;
    app->hw_want_rx = want_rx;
    if(!settings_nfc(&app->settings)) app->nfc_failed = false;
    if(!settings_ir_remote(&app->settings)) app->ir_failed = false;
    furi_mutex_release(app->mutex);
    if(!changed) return;
    /* a tag left on the device while the reader was off is still the same tap */
    if(nfc_rise) tag_debounce_resume(&app->tag_seen, log_now_ms());
    if(!app->hw_thread && !want_nfc && !want_rx) return; /* nothing runs, nothing to stop */
    if(hw_wake(app)) return;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(want_nfc) app->nfc_failed = true;
    if(want_rx) app->ir_failed = true;
    furi_mutex_release(app->mutex);
    app_log(app, "hw fail reason=heap free=%u", (unsigned)memmgr_get_free_heap());
    hw_notice(app, want_nfc ? "NFC not available" : "IR not available");
}

/* App thread: an op=ir message. Everything is checked before the signal reaches the port: the
 * parser's rules (bridge_msg.c), then that the firmware knows the protocol and that the address
 * and the command fit it. A signal that fails is dropped with one log line; nothing is retried. */
static void hw_submit_ir(App* app, const IrCmd* c) {
    if(c->drop != IrDropNone) {
        app_log(app, "ir drop reason=%s", ir_drop_name((IrDrop)c->drop));
        return;
    }
    InfraredProtocol proto = infrared_get_protocol_by_name(c->proto);
    if(!infrared_is_protocol_valid(proto)) {
        app_log(app, "ir drop reason=unknown-proto proto=%s", c->proto);
        return;
    }
    uint8_t addr_bits = infrared_get_protocol_address_length(proto);
    uint8_t cmd_bits = infrared_get_protocol_command_length(proto);
    if((addr_bits < 32 && (c->addr >> addr_bits)) || (cmd_bits < 32 && (c->cmd >> cmd_bits))) {
        app_log(app, "ir drop reason=range proto=%s", c->proto);
        return;
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool superseded = app->hw_tx_pending;
    app->hw_tx_msg.protocol = proto;
    app->hw_tx_msg.address = c->addr;
    app->hw_tx_msg.command = c->cmd;
    app->hw_tx_msg.repeat = false;
    app->hw_tx_n = c->n;
    app->hw_tx_pending = true;
    furi_mutex_release(app->mutex);
    if(superseded) app_log(app, "ir drop reason=superseded"); /* the newest wins */
    if(!hw_wake(app)) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->hw_tx_pending = false;
        furi_mutex_release(app->mutex);
        app_log(app, "ir drop reason=heap proto=%s", c->proto);
    }
}

/* App thread: a tag was read. Its UID goes to the computer once per tap (bridge_hw.c); what it
 * means is the computer's business. The UID is not written to the log. */
static void hw_tag(App* app, const HwInfo* hw) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool wanted = nfc_wanted(app);
    RpcAppSystem* rpc = wanted ? rpc_hold(app) : NULL;
    furi_mutex_release(app->mutex);
    if(!wanted) return; /* read just before the screen changed */
    if(!tag_debounce(&app->tag_seen, hw->uid, hw->code, hw->ms)) {
        rpc_release_send(app, rpc, NULL, 0, false);
        return;
    }
    if(!rpc) {
        app_log(app, "tag drop reason=not-linked uid_len=%u", (unsigned)hw->code);
        hw_notice(app, "Not linked");
        return;
    }
    char out[TAG_MSG_CAP];
    size_t n = format_tag(hw->uid, hw->code, NFC_KIND, out, sizeof(out));
    rpc_release_send(app, rpc, out, n, n > 0);
    app_log(app, "tag uid_len=%u kind=%s sent=%d", (unsigned)hw->code, NFC_KIND, n > 0);
}

/* App thread: a remote key was decoded. It goes to the computer once per press (a held key once
 * per KEY_HOLD_MS); never the app's own signal, and nothing without a link. */
static void hw_irkey(App* app, const HwInfo* hw) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool wanted = settings_ir_remote(&app->settings);
    furi_mutex_release(app->mutex);
    if(!wanted) return;
    if(echo_guard_blocks(&app->ir_echo, hw->ms)) {
        if(!app->ir_echo_logged) app_log(app, "irkey drop reason=echo");
        app->ir_echo_logged = true;
        return;
    }
    if(!key_debounce(&app->key_seen, hw->proto, hw->addr, hw->cmd, hw->ms)) return;
    const char* name = infrared_is_protocol_valid((InfraredProtocol)hw->proto) ?
                           infrared_get_protocol_name((InfraredProtocol)hw->proto) :
                           NULL;
    char out[IRKEY_MSG_CAP];
    size_t n = format_irkey(name, hw->addr, hw->cmd, out, sizeof(out));
    if(n == 0) {
        app_log(app, "irkey drop reason=bad-proto");
        return;
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    RpcAppSystem* rpc = rpc_hold(app);
    furi_mutex_release(app->mutex);
    if(!rpc) {
        app_log(app, "irkey drop reason=not-linked proto=%s", name);
        return;
    }
    rpc_release_send(app, rpc, out, n, true);
    app_log(
        app,
        "irkey proto=%s addr=%lX cmd=%lX sent=1",
        name,
        (unsigned long)hw->addr,
        (unsigned long)hw->cmd);
}

/* App thread: one EvHw event. */
static void hw_event(App* app, const HwInfo* hw) {
    const char* why = hw->code < COUNT_OF(hw_fail_names) ? hw_fail_names[hw->code] : "?";
    switch(hw->kind) {
    case HwEvTag:
        hw_tag(app, hw);
        break;
    case HwEvIrKey:
        hw_irkey(app, hw);
        break;
    case HwEvNfcStart:
    case HwEvNfcStop:
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->nfc_failed = false;
        furi_mutex_release(app->mutex);
        app_log(app, "%s", hw->kind == HwEvNfcStart ? "nfc start" : "nfc stop");
        break;
    case HwEvNfcFail:
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->nfc_failed = true;
        furi_mutex_release(app->mutex);
        app_log(app, "nfc fail reason=%s", why);
        hw_notice(app, "NFC not available");
        break;
    case HwEvIrRxStart:
    case HwEvIrRxStop:
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->ir_failed = false;
        furi_mutex_release(app->mutex);
        app_log(app, "%s", hw->kind == HwEvIrRxStart ? "ir rx start" : "ir rx stop");
        break;
    case HwEvIrRxFail:
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->ir_failed = true;
        furi_mutex_release(app->mutex);
        app_log(app, "ir rx fail reason=%s", why);
        hw_notice(app, "IR not available");
        break;
    case HwEvIrSent:
        echo_guard_mark(&app->ir_echo, hw->ms);
        app->ir_echo_logged = false;
        app_log(
            app,
            "ir send proto=%s n=%u",
            infrared_is_protocol_valid((InfraredProtocol)hw->proto) ?
                infrared_get_protocol_name((InfraredProtocol)hw->proto) :
                "?",
            (unsigned)hw->code);
        break;
    case HwEvIrDrop:
        app_log(app, "ir drop reason=busy");
        break;
    default:
        break;
    }
}

/* App thread: op=tagged or op=irdone, the computer's answer to a tag or a key, as a notice. With a
 * badge question open, a refused tag is "Wrong badge" and the question stays; an accepted one
 * answered it, so the question closes here the way a button answer closes it. */
static void hw_result(App* app, uint8_t kind) {
    HwNote r;
    bool wrong = false;
    bool accepted = false;
    char id[ID_LEN + 1] = "";
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    r = kind == HwMsgTagged ? app->model.tagged : app->model.irdone;
    Ask* a = &app->model.ask;
    if(kind == HwMsgTagged && a->active && a->badge) {
        memcpy(id, a->id, sizeof(id));
        if(r.ok) {
            accepted = true;
            bool on_it = app->screen == ScreenAsk;
            app->detail = a->sess;
            apply_reply(&app->model, 0);
            if(on_it) {
                app->screen = ScreenDetail;
                app->tab = TabFeed;
                app->auto_home_ticks = AUTO_HOME_TICKS;
                reset_scroll(app);
            }
        } else {
            wrong = true;
        }
    }
    furi_mutex_release(app->mutex);
    if(accepted) app_log(app, "ask badge accepted id=%s", id[0] ? id : "-");
    if(wrong) app_log(app, "ask badge wrong id=%s", id[0] ? id : "-");
    if(wrong) {
        hw_notice(app, "Wrong badge");
    } else if(r.note[0]) {
        hw_notice(app, r.note);
    } else if(kind == HwMsgTagged) {
        hw_notice(app, r.ok ? "Tag accepted" : "Tag refused");
    }
}

/* ---------- drawing (GUI thread, mutex held) --------------------------------------- */

/* The agent's 10x10 mark on the home rows, the session screens and the banner (agent_kind in
 * bridge_msg.c decides which). */
static const Icon* const agent_marks_small[AgentKindCount] = {
    [AgentGeneric] = &I_agent_generic_s,
    [AgentClaude] = &I_agent_claude_s,
    [AgentCursor] = &I_agent_cursor_s,
    [AgentCodex] = &I_agent_codex_s,
    [AgentGemini] = &I_agent_gemini_s,
    [AgentCopilot] = &I_agent_copilot_s,
    [AgentWindsurf] = &I_agent_windsurf_s,
    [AgentPi] = &I_agent_pi_s,
};

static const Icon* agent_icon_small(const char* agent) {
    AgentKind k = agent_kind(agent);
    return (unsigned)k < AgentKindCount ? agent_marks_small[k] : &I_agent_generic_s;
}

static const Icon* state_badge(State state, uint8_t spin) {
    static const Icon* const run[4] = {
        &I_badge_running_a, &I_badge_running_b, &I_badge_running_c, &I_badge_running_d};
    switch(state) {
    case StateRunning:
        return run[spin & 3];
    case StateAsk:
        return &I_badge_ask;
    case StateDone:
        return &I_badge_done;
    case StateFailed:
        return &I_badge_failed;
    default:
        return &I_badge_idle;
    }
}

static const char* state_label(State state) {
    switch(state) {
    case StateRunning:
        return "Working";
    case StateAsk:
        return "Needs you";
    case StateDone:
        return "Done";
    case StateFailed:
        return "Failed";
    default:
        return "Idle";
    }
}

/* Copy s into buf (holds TITLE_LEN + 3), cut with ".." if wider than w in the current font. */
static void fit_str(Canvas* canvas, char* buf, uint16_t w, const char* s) {
    size_t n = strlen(s);
    if(n > TITLE_LEN) n = TITLE_LEN;
    memcpy(buf, s, n);
    buf[n] = 0;
    if(canvas_string_width(canvas, buf) <= w) return;
    while(n > 1) {
        n--;
        memcpy(buf, s, n);
        buf[n] = '.';
        buf[n + 1] = '.';
        buf[n + 2] = 0;
        if(canvas_string_width(canvas, buf) <= w) break;
    }
}

/* Draw s at (x, y), cut with ".." if wider than w. */
static void draw_fit(Canvas* canvas, int32_t x, int32_t y, uint16_t w, const char* s) {
    char buf[TITLE_LEN + 3];
    fit_str(canvas, buf, w, s);
    canvas_draw_str(canvas, x, y, buf);
}

/* Same, right-aligned: the text ends just before x_end. */
static void draw_fit_right(Canvas* canvas, int32_t x_end, int32_t y, uint16_t w, const char* s) {
    char buf[TITLE_LEN + 3];
    fit_str(canvas, buf, w, s);
    canvas_draw_str(canvas, x_end - canvas_string_width(canvas, buf), y, buf);
}

/* Draw s at (x, y), rolling when wider than w: the text from app->roll_offset, cut to w without a
 * mark. Records in app->roll_fits whether the rest of the text fits, for roll_tick. */
static void draw_roll(Canvas* canvas, App* app, int32_t x, int32_t y, uint16_t w, const char* s) {
    if(canvas_string_width(canvas, s) <= w) {
        app->roll_offset = 0;
        app->roll_fits = true;
        canvas_draw_str(canvas, x, y, s);
        return;
    }
    size_t len = strlen(s);
    if(app->roll_offset >= len) app->roll_offset = 0;
    char buf[TITLE_LEN + 1];
    size_t n = len - app->roll_offset;
    if(n > TITLE_LEN) n = TITLE_LEN;
    memcpy(buf, s + app->roll_offset, n);
    buf[n] = 0;
    app->roll_fits = canvas_string_width(canvas, buf) <= w;
    while(n > 1 && canvas_string_width(canvas, buf) > w)
        buf[--n] = 0;
    canvas_draw_str(canvas, x, y, buf);
}

/* wrap_text callbacks: measure with the canvas font; draw the lines in [first, first + visible),
 * each one line_h lower than the last. visible = 0 only counts. */
typedef struct {
    Canvas* canvas;
    int32_t x;
    int32_t y;
    uint8_t line_h;
    uint8_t first;
    uint8_t visible;
} WrapDraw;

static uint16_t wrap_measure(void* ctx, const char* s) {
    return canvas_string_width(((WrapDraw*)ctx)->canvas, s);
}

static void wrap_emit(void* ctx, uint8_t index, const char* line) {
    WrapDraw* d = ctx;
    if(index < d->first || index - d->first >= d->visible) return;
    canvas_draw_str(d->canvas, d->x, d->y + (index - d->first) * d->line_h, line);
}

/* Word-wrap text into at most max_lines lines of width w and draw them all; over-long words are
 * cut. Returns the number of lines drawn. */
static uint8_t draw_wrapped(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint16_t w,
    uint8_t line_h,
    uint8_t max_lines,
    const char* text) {
    WrapDraw d = {
        .canvas = canvas, .x = x, .y = y, .line_h = line_h, .first = 0, .visible = max_lines};
    return wrap_text(text, w, max_lines, wrap_measure, wrap_emit, &d);
}

/* Lines text wraps into at width w, capped at max_lines; draws nothing. */
static uint8_t count_wrapped(Canvas* canvas, uint16_t w, uint8_t max_lines, const char* text) {
    WrapDraw d = {.canvas = canvas, .visible = 0};
    return wrap_text(text, w, max_lines, wrap_measure, wrap_emit, &d);
}

/* A 1 px scrollbar at SCROLLBAR_X: dotted track from y_top to y_bottom, solid thumb for the
 * window [pos, pos + visible) of total lines. */
static void draw_vbar(
    Canvas* canvas,
    int32_t y_top,
    int32_t y_bottom,
    uint8_t pos,
    uint8_t visible,
    uint8_t total) {
    int32_t h = y_bottom - y_top + 1;
    if(h < 3 || total <= visible) return;
    for(int32_t y = y_top; y <= y_bottom; y += 2)
        canvas_draw_dot(canvas, SCROLLBAR_X, y);
    int32_t thumb_h = h * visible / total;
    if(thumb_h < 2) thumb_h = 2;
    int32_t thumb_y = y_top + (h - thumb_h) * pos / (total - visible);
    canvas_draw_box(canvas, SCROLLBAR_X, thumb_y, 1, (size_t)thumb_h);
}

/* The body window on the detail and question screens: lines [scroll, scroll + visible) of the
 * wrapped body in the current font, first baseline at y. Records the line count for the tick and
 * input handlers (they cannot measure text) and clamps the scroll to the text. */
static void draw_body(
    Canvas* canvas,
    App* app,
    int32_t y,
    uint8_t line_h,
    uint8_t visible,
    const char* text) {
    if(visible == 0) { /* no room: nothing to show, nothing to roll */
        app->body_lines = 0;
        app->body_visible = 0;
        return;
    }
    uint8_t lines = count_wrapped(canvas, TEXT_W, BODY_MAX_LINES, text);
    uint8_t max_scroll = scroll_max(lines, visible);
    if(app->scroll > max_scroll) app->scroll = max_scroll;
    app->body_lines = lines;
    app->body_visible = visible;
    WrapDraw d = {
        .canvas = canvas,
        .x = TEXT_X,
        .y = y,
        .line_h = line_h,
        .first = app->scroll,
        .visible = visible,
    };
    wrap_text(text, TEXT_W, BODY_MAX_LINES, wrap_measure, wrap_emit, &d);
    if(lines > visible) {
        /* the track spans the window: top of the first line to just under the last baseline */
        draw_vbar(canvas, y - 7, y + (visible - 1) * line_h + 1, app->scroll, visible, lines);
    }
}

/* The first row of a session screen: the agent's small mark, the session title in bold, the state
 * badge at the right. Which agent it is was chosen on the list; the mark is the reminder. */
static void draw_title_row(
    Canvas* canvas,
    const App* app,
    const Session* s,
    State state,
    const char* title) {
    canvas_draw_icon(canvas, 0, 0, agent_icon_small(s->agent));
    canvas_set_font(canvas, FontPrimary);
    draw_fit(canvas, TITLE_X, TITLE_Y, TITLE_W, title);
    canvas_draw_icon(canvas, 118, 0, state_badge(state, app->spin));
}

static void draw_home(Canvas* canvas, App* app) {
    int count = session_count(&app->model);
    bool pending = false;
    for(int i = 0; i < MAX_SESSIONS; i++) {
        if(app->model.sessions[i].used && app->model.sessions[i].state == StateAsk) pending = true;
    }

    /* status line: agent count left; a pending question and the link state right */
    canvas_set_font(canvas, FontPrimary);
    char hdr[24];
    snprintf(hdr, sizeof(hdr), "Agents  %d", count);
    canvas_draw_str(canvas, 2, 9, app->linked ? hdr : "Not linked");
    canvas_draw_icon(canvas, 118, 1, app->linked ? &I_bt_on : &I_bt_off);
    if(pending) canvas_draw_icon(canvas, 104, 0, &I_badge_ask);
    if(app->settings.silent) { /* Silence is on: say so where the owner looks first */
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, pending ? 101 : 115, 9, AlignRight, AlignBottom, "silent");
    }
    canvas_draw_line(canvas, 0, 11, 127, 11);

    canvas_set_font(canvas, FontSecondary);
    if(count == 0) { /* no rows: the notice (rows 13-39), then the Launch and Settings rows */
        if(app->home_extra == HomeSession) app->home_extra = HomeLaunch;
        if(app->linked) {
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(canvas, 64, 20, AlignCenter, AlignCenter, "No agents yet");
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str_aligned(
                canvas, 64, 31, AlignCenter, AlignCenter, "Linked. Waiting for agents");
        } else { /* opened by hand: what to do about the missing link, three 9 px lines */
            draw_wrapped(canvas, TEXT_X, 20, TEXT_W, 9, 3, NO_LINK_HELP);
        }
        int32_t y = HOME_LIST_Y + 27;
        draw_extra_row(canvas, y, app->home_extra == HomeLaunch, false, &I_icon_launch, "Launch");
        draw_extra_row(
            canvas,
            y + HOME_ROW_H,
            app->home_extra == HomeSettings,
            false,
            &I_icon_gear,
            "Settings");
        return;
    }
    int entries = home_entries(app);
    int cursor = home_cursor(app);
    if(cursor < app->home_top) app->home_top = (uint8_t)cursor;
    if(cursor >= app->home_top + HOME_ROWS) app->home_top = (uint8_t)(cursor - HOME_ROWS + 1);
    if(app->home_top + HOME_ROWS > entries)
        app->home_top = entries > HOME_ROWS ? (uint8_t)(entries - HOME_ROWS) : 0;

    bool scrollbar = entries > HOME_ROWS;
    const uint16_t row_w = HOME_RIGHT_EDGE - HOME_NAME_X;
    SessionOrder order = list_order(app);
    int32_t y = HOME_LIST_Y;
    for(int row = 0; row < HOME_ROWS; row++) {
        int ord = app->home_top + row;
        if(ord >= entries) break;
        if(ord >= count) { /* the Launch and the Settings row close the list */
            bool launch = ord == count;
            draw_extra_row(
                canvas,
                y,
                ord == cursor,
                scrollbar,
                launch ? &I_icon_launch : &I_icon_gear,
                launch ? "Launch" : "Settings");
            y += HOME_ROW_H;
            continue;
        }
        int slot = session_nth(&app->model, ord, order);
        if(slot < 0) break;
        Session* s = &app->model.sessions[slot];
        bool sel = (ord == cursor);

        /* the agent is its mark; the row names the project (the agent when there is none) and
         * says what the session is doing: the tool title while it works, else its state */
        const char* name = s->project[0] ? s->project : s->agent;
        const char* right = (s->state == StateRunning && s->title[0]) ? s->title :
                                                                        state_label(s->state);

        canvas_set_font(canvas, FontSecondary);
        uint16_t right_w = canvas_string_width(canvas, right);
        if(right_w > HOME_STATUS_W_MAX) right_w = HOME_STATUS_W_MAX;
        uint16_t name_w = row_w - right_w - HOME_COL_GAP;

        if(sel) { /* 1 px above and below so neighbouring rows stay apart */
            canvas_draw_rbox(canvas, 0, y + 1, scrollbar ? 125 : 128, HOME_ROW_H - 2, 1);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_icon(canvas, 2, y + 1, state_badge(s->state, app->spin));
        canvas_draw_icon(canvas, HOME_MARK_X, y + 1, agent_icon_small(s->agent));
        draw_fit_right(canvas, HOME_RIGHT_EDGE, y + 9, right_w, right);
        canvas_set_font(canvas, FontPrimary);
        if(sel) {
            draw_roll(canvas, app, HOME_NAME_X, y + 9, name_w, name); /* the selected row rolls */
        } else {
            draw_fit(canvas, HOME_NAME_X, y + 9, name_w, name);
        }
        canvas_set_color(canvas, ColorBlack);
        y += HOME_ROW_H;
    }
    if(scrollbar) {
        int32_t bar_h = 50 * HOME_ROWS / entries;
        int32_t bar_y = HOME_LIST_Y + (50 - bar_h) * app->home_top / (entries - HOME_ROWS);
        canvas_draw_line(canvas, 127, HOME_LIST_Y, 127, 62);
        canvas_draw_box(canvas, 126, bar_y, 2, bar_h);
    }
}

/* ---------- detail tabs ------------------------------------------------------------ */

/* TAB_FONT's line pitch, capital height and descender, from the firmware's font table. Read once:
 * the table is constant, and only the draw callback has a canvas to ask. */
static void measure_tab_font(Canvas* canvas, App* app) {
    if(app->tab_line_h) return;
    const CanvasFontParameters* f = canvas_get_font_params(canvas, TAB_FONT);
    uint8_t line_h = f ? f->leading_min : 0;
    uint8_t cap = f ? f->height : 0;
    uint8_t desc = f ? f->descender : 0;
    if(line_h < 8 || line_h > 12 || cap < 5 || desc > 3 || cap + desc > line_h) {
        line_h = TAB_LINE_H_FALLBACK;
        cap = 7;
        desc = 2;
    }
    app->tab_cap_h = cap;
    app->tab_desc_h = desc;
    app->tab_line_h = line_h;
}

static bool tab_has_content(const Session* s, Tab tab) {
    switch(tab) {
    case TabStats:
        return s->ctx_pct != TAB_NONE || s->turns != TAB_NONE || s->model[0] || s->meta[0] ||
               s->plan5h != TAB_NONE || s->plan7d != TAB_NONE || s->cost[0];
    case TabSubs:
        return s->n_subs > 0 || s->subn > 0 || s->n_subdone > 0;
    case TabQueue:
    case TabFiles:
    case TabDiff:
    case TabInfo:
        return true;
    default:
        return true;
    }
}

static const char* const tab_labels[TabCount] =
    {"Feed", "Stats", "Subs", "Queue", "Files", "Diff", "Info"};

/* The label of tab t for session s: "Subs(N)" while N subagents run (the larger of the count
 * the daemon sent and the names it listed), the plain name otherwise. */
static const char* tab_label(const Session* s, int t, char* buf, size_t cap) {
    if(t == (int)TabSubs) {
        int running = s->subn > 0 ? s->subn : 0;
        if(s->n_subs > running) running = s->n_subs;
        if(running > 0) {
            snprintf(buf, cap, "Subs(%d)", running);
            return buf;
        }
    }
    return tab_labels[t];
}

static int32_t tab_width(Canvas* canvas, const Session* s, int t) {
    char buf[16];
    return (int32_t)canvas_string_width(canvas, tab_label(s, t, buf, sizeof(buf))) + TAB_PAD * 2;
}

/* The tab bar shows as many tabs as fit before the badge, always including the active one: the
 * window starts at the lowest tab that still leaves the active one on screen. A 2 px mark at
 * either end says more tabs lie that way. */
static void draw_tab_bar(Canvas* canvas, const Session* s, Tab active) {
    canvas_set_font(canvas, FontSecondary);
    const int32_t avail = BADGE_X - 2;
    /* the window [first, active]: widen it to the left while it fits with its end marks */
    int first = (int)active;
    int32_t used = tab_width(canvas, s, first);
    int32_t right_mark = active < TabCount - 1 ? TAB_MARK_W : 0;
    while(first > 0) {
        int32_t more = TAB_GAP + tab_width(canvas, s, first - 1);
        int32_t left_mark = first - 1 > 0 ? TAB_MARK_W : 0;
        if(left_mark + used + more + right_mark > avail) break;
        first--;
        used += more;
    }
    int32_t x = first > 0 ? TAB_MARK_W : 0;
    if(first > 0) canvas_draw_box(canvas, 0, TAB_BAR_Y + 3, 2, TAB_BAR_H - 6); /* more left */
    for(int t = first; t < TabCount; t++) {
        int32_t w = tab_width(canvas, s, t);
        int32_t limit = t == TabCount - 1 ? avail : avail - TAB_MARK_W;
        if(x + w > limit) { /* no room: the mark says tabs follow */
            canvas_draw_box(canvas, avail - 2, TAB_BAR_Y + 3, 2, TAB_BAR_H - 6);
            break;
        }
        if(t == (int)active) {
            canvas_draw_rbox(canvas, x, TAB_BAR_Y, w, TAB_BAR_H, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        char label[16];
        canvas_draw_str_aligned(
            canvas,
            x + w / 2,
            TAB_BAR_Y + TAB_BAR_H - 2,
            AlignCenter,
            AlignBottom,
            tab_label(s, t, label, sizeof(label)));
        canvas_set_color(canvas, ColorBlack);
        if(t != (int)active && tab_has_content(s, (Tab)t)) {
            canvas_draw_line(
                canvas,
                x + TAB_PAD,
                TAB_BAR_Y + TAB_BAR_H,
                x + w - TAB_PAD - 1,
                TAB_BAR_Y + TAB_BAR_H);
        }
        x += w + TAB_GAP;
    }
}

/* A tab body as a list of lines: each producer asks tab_next for the line's baseline and draws only
 * when it falls in the window [first, first + visible). visible = 0 only counts. */
typedef struct {
    Canvas* canvas;
    const App* app; /* for the Queue tab's selection */
    int32_t y; /* baseline of the window's first line */
    uint8_t line_h;
    uint8_t cap_h;
    uint8_t first;
    uint8_t visible;
    uint8_t n; /* lines produced so far */
} TabLines;

static bool tab_next(TabLines* t, int32_t* y) {
    uint8_t i = t->n;
    if(t->n < UINT8_MAX) t->n++;
    if(i < t->first || i - t->first >= t->visible) return false;
    *y = t->y + (int32_t)(i - t->first) * t->line_h;
    return true;
}

static void tab_text(TabLines* t, const char* text) {
    int32_t y;
    if(tab_next(t, &y)) draw_fit(t->canvas, TEXT_X, y, TEXT_W, text);
}

static uint16_t tab_measure(void* ctx, const char* s) {
    return canvas_string_width(((TabLines*)ctx)->canvas, s);
}

static void tab_emit(void* ctx, uint8_t index, const char* line) {
    UNUSED(index);
    TabLines* t = ctx;
    int32_t y;
    if(tab_next(t, &y)) canvas_draw_str(t->canvas, TEXT_X, y, line);
}

static void tab_wrapped(TabLines* t, const char* text, uint8_t max_lines) {
    wrap_text(text, TEXT_W, max_lines, tab_measure, tab_emit, t);
}

/* One Stats row with a bar: the label left, a STAT_BAR_W bar from STAT_BAR_X filled to pct, the
 * percentage right-aligned. */
static void stat_bar(TabLines* t, const char* label, int pct) {
    int32_t y;
    if(!tab_next(t, &y)) return;
    Canvas* c = t->canvas;
    canvas_draw_str(c, TEXT_X, y, label);
    int32_t top = y - t->cap_h;
    canvas_draw_frame(c, STAT_BAR_X, top, STAT_BAR_W, t->cap_h);
    int32_t inner = STAT_BAR_W - 2;
    int32_t fill = inner * pct / 100;
    if(pct > 0 && fill == 0) fill = 1;
    if(fill > inner) fill = inner;
    if(fill > 0 && t->cap_h > 2)
        canvas_draw_box(c, STAT_BAR_X + 1, top + 1, (size_t)fill, t->cap_h - 2u);
    char text[8];
    snprintf(text, sizeof(text), "%d%%", pct);
    canvas_draw_str_aligned(c, TEXT_X + TEXT_W, y, AlignRight, AlignBottom, text);
}

/* One Stats row with a value: the label left, the value right-aligned and cut so it never runs
 * into the label ("Context tokens" is wider than STAT_VALUE_MIN_X). */
static void stat_text(TabLines* t, const char* label, const char* value) {
    int32_t y;
    if(!tab_next(t, &y)) return;
    canvas_draw_str(t->canvas, TEXT_X, y, label);
    int32_t room = TEXT_W - (int32_t)canvas_string_width(t->canvas, label) - 4;
    if(room > TEXT_W - STAT_VALUE_MIN_X) room = TEXT_W - STAT_VALUE_MIN_X;
    if(room < 8) return;
    draw_fit_right(t->canvas, TEXT_X + TEXT_W, y, (uint16_t)room, value);
}

/* Stats: one stat per line, a bar for every percentage (context window, the plan's 5-hour and
 * 7-day windows), then the plain values (cost, model, turns, the token line). Only what is known. */
static void fill_stats(TabLines* t, const Session* s) {
    if(s->ctx_pct != TAB_NONE) stat_bar(t, "Context", s->ctx_pct);
    if(s->plan5h != TAB_NONE) stat_bar(t, "Plan 5h", s->plan5h);
    if(s->reset5h[0]) stat_text(t, "5h resets in", s->reset5h);
    if(s->plan7d != TAB_NONE) stat_bar(t, "Plan week", s->plan7d);
    if(s->reset7d[0]) stat_text(t, "Week resets in", s->reset7d);
    if(s->cost[0]) stat_text(t, "Cost", s->cost);
    if(s->model[0]) stat_text(t, "Model", s->model);
    if(s->turns != TAB_NONE) {
        char text[16];
        snprintf(text, sizeof(text), "%d", s->turns);
        stat_text(t, s->turns == 1 ? "Turn" : "Turns", text);
    }
    if(s->meta[0]) stat_text(t, "Context tokens", s->meta);
    if(s->tok[0]) stat_text(t, "Turn output", s->tok);
    if(t->n == 0) tab_text(t, "No stats yet");
}

/* A finished subagent's entry, wrapped right of the bullet column: the bullet on its first line. */
static void entry_emit(void* ctx, uint8_t index, const char* line) {
    TabLines* t = ctx;
    int32_t y;
    if(!tab_next(t, &y)) return;
    if(index == 0) canvas_draw_box(t->canvas, TEXT_X + 1, y - 4, 2, 2);
    canvas_draw_str(t->canvas, TEXT_X + SUB_INDENT, y, line);
}

/* Subs: how many subagents run, their names, and how many more run than are named; then the
 * last finished ones (newest first) under a "Finished" heading, each with its final text. */
static void fill_agents(TabLines* t, const Session* s) {
    unsigned count = s->n_subs;
    if(s->subn != TAB_NONE && (unsigned)s->subn > count) count = (unsigned)s->subn;
    char text[24]; /* sized for any unsigned, though count is at most SUBN_MAX */
    if(count == 0) {
        tab_text(t, s->n_subdone ? "none running" : "none");
    } else {
        snprintf(text, sizeof(text), "%u running", count);
        tab_text(t, text);
    }
    for(uint8_t i = 0; i < s->n_subs && i < MAX_SUBS; i++) {
        int32_t y;
        if(!tab_next(t, &y)) continue;
        canvas_draw_box(t->canvas, TEXT_X + 1, y - 4, 2, 2);
        draw_fit(t->canvas, TEXT_X + SUB_INDENT, y, TEXT_W - SUB_INDENT, s->subs[i]);
    }
    if(count > s->n_subs) {
        snprintf(text, sizeof(text), "+%u more", count - s->n_subs);
        tab_text(t, text);
    }
    if(s->n_subdone == 0) return;
    int32_t y;
    if(tab_next(t, &y)) {
        static const char heading[] = "Finished";
        canvas_draw_str(t->canvas, TEXT_X, y, heading);
        int32_t x = TEXT_X + (int32_t)canvas_string_width(t->canvas, heading) + HEADING_RULE_GAP;
        int32_t rule_y = y - (int32_t)(t->cap_h / 2); /* through the middle of the capitals */
        if(x < TEXT_X + TEXT_W)
            canvas_draw_line(t->canvas, x, rule_y, TEXT_X + TEXT_W - 1, rule_y);
    }
    for(uint8_t i = 0; i < s->n_subdone && i < MAX_SUBDONE; i++) {
        wrap_text(
            s->subdone[i], TEXT_W - SUB_INDENT, SUBDONE_MAX_LINES, tab_measure, entry_emit, t);
    }
}

/* Queue: the owner's canned messages, one per line, the selected one inverted. OK on the detail
 * opens the confirmation; the message goes to the computer, which hands it to the agent as its
 * next instruction when its turn ends. */
static void fill_send(TabLines* t) {
    const Canned* c = &t->app->canned;
    if(c->n == 0) {
        tab_text(t, "No messages: edit messages.txt");
        return;
    }
    for(unsigned i = 0; i < c->n && i < CANNED_MAX; i++) {
        int32_t y;
        if(!tab_next(t, &y)) continue;
        bool sel = i == t->app->send_cursor;
        if(sel) {
            canvas_draw_rbox(t->canvas, TEXT_X - 2, y - t->cap_h - 1, TEXT_W + 2, t->line_h, 1);
            canvas_set_color(t->canvas, ColorWhite);
        }
        draw_fit(t->canvas, TEXT_X, y, TEXT_W - 2, canned_get(c, i));
        canvas_set_color(t->canvas, ColorBlack);
    }
}

/* text broken wherever the line is full, character by character (a path has no spaces to break
 * at), at most max_lines lines */
static void chars_emit(void* ctx, uint8_t index, const char* line) {
    UNUSED(index);
    tab_text(ctx, line);
}

static void tab_chars(TabLines* t, const char* text, uint8_t max_lines) {
    wrap_chars(text, TEXT_W, max_lines, tab_measure, chars_emit, t);
}

/* One selectable action row (inverted when selected). */
static void action_row(TabLines* t, bool sel, const char* label, const char* value) {
    int32_t y;
    if(!tab_next(t, &y)) return;
    if(sel) {
        canvas_draw_rbox(t->canvas, TEXT_X - 2, y - t->cap_h - 1, TEXT_W + 2, t->line_h, 1);
        canvas_set_color(t->canvas, ColorWhite);
    }
    canvas_draw_str(t->canvas, TEXT_X, y, label);
    draw_fit_right(t->canvas, TEXT_X + TEXT_W - 2, y, TEXT_W / 2, value);
    canvas_set_color(t->canvas, ColorBlack);
}

static void fill_info(TabLines* t, const Session* s) {
    /* "Keep screen on": this session stays on screen with the backlight lit until Back */
    action_row(t, true, "Keep screen on", t->app->watch ? "on (OK)" : "off (OK)");
    stat_text(t, "Agent", s->agent);
    stat_text(t, "Session", s->sid);
    if(s->model[0]) stat_text(t, "Model", s->model);
    int32_t y;
    if(tab_next(t, &y)) {
        canvas_draw_icon(t->canvas, TEXT_X, y - t->cap_h - 1, &I_icon_folder);
        canvas_draw_str(
            t->canvas, TEXT_X + FOLDER_ICON_W, y, s->cwd[0] ? "Folder" : "Folder unknown");
    }
    if(s->cwd[0]) tab_chars(t, s->cwd, 4);
}

static void fill_tab(TabLines* t, const Session* s, Tab tab) {
    switch(tab) {
    case TabStats:
        fill_stats(t, s);
        break;
    case TabSubs:
        fill_agents(t, s);
        break;
    case TabQueue:
        fill_send(t);
        break;
    case TabFiles:
    case TabDiff:
        break; /* drawn from the computer's page, see draw_browse_tab */
    case TabInfo:
        fill_info(t, s);
        break;
    default:
        tab_wrapped(t, s->body, BODY_MAX_LINES);
        break;
    }
}

/* The turn's output tokens ("5.7k", from the transcript) for the Feed title line; "" when unknown. */
static void turn_status(const Session* s, char* out, size_t cap) {
    snprintf(out, cap, "%s", s->tok);
}

/* The tab body: count its lines, clamp the scroll, draw the window from baseline y, and a
 * scrollbar when it does not fit. Records the line count for the tick and input handlers. */
static void draw_tab_body(Canvas* canvas, App* app, const Session* s, int32_t y, uint8_t visible) {
    TabLines t = {
        .canvas = canvas,
        .app = app,
        .y = y,
        .line_h = app->tab_line_h,
        .cap_h = app->tab_cap_h,
        .first = 0,
        .visible = 0,
    };
    fill_tab(&t, s, app->tab);
    uint8_t lines = t.n;
    uint8_t max_scroll = scroll_max(lines, visible);
    /* Feed, while the session works, is a terminal: the newest line at the bottom stays in view
     * until the owner scrolls up; scrolling back to the bottom pins it again */
    if(app->tab == TabFeed && s->state == StateRunning && app->scroll_pinned)
        app->scroll = max_scroll;
    if(app->tab == TabQueue && visible) { /* the selected message stays in the window */
        if(app->send_cursor < app->scroll) app->scroll = app->send_cursor;
        if(app->send_cursor >= app->scroll + visible) app->scroll = app->send_cursor - visible + 1;
    }
    if(app->scroll > max_scroll) app->scroll = max_scroll;
    if(app->scroll == max_scroll) app->scroll_pinned = true;
    app->body_lines = lines;
    app->body_visible = visible;
    if(visible == 0) return;
    t.n = 0;
    t.first = app->scroll;
    t.visible = visible;
    fill_tab(&t, s, app->tab);
    if(lines > visible) {
        int32_t bottom = y + (int32_t)(visible - 1) * app->tab_line_h + 1;
        draw_vbar(canvas, y - app->tab_cap_h, bottom, app->scroll, visible, lines);
    }
}

/* One line of a diff, as the Diff tab shows it: added lines inverted (white on black), removed
 * lines plain with their '-', a hunk mark ("@@ 12": the line in the new file) with a rule over
 * it, context lines plain. Each line is cut to the width: a diff reads line by line. */
static void draw_diff_line(Canvas* canvas, const App* app, int32_t y, const char* line) {
    char kind = line[0];
    if(kind == '@') {
        canvas_draw_line(
            canvas, TEXT_X, y - app->tab_cap_h - 1, TEXT_X + TEXT_W - 1, y - app->tab_cap_h - 1);
        draw_fit(canvas, TEXT_X, y, TEXT_W, line);
        return;
    }
    if(kind == '+') {
        canvas_draw_box(canvas, TEXT_X - 2, y - app->tab_cap_h - 1, TEXT_W + 2, app->tab_line_h);
        canvas_set_color(canvas, ColorWhite);
        draw_fit(canvas, TEXT_X, y, TEXT_W - 2, line);
        canvas_set_color(canvas, ColorBlack);
        return;
    }
    draw_fit(canvas, TEXT_X, y, TEXT_W, line);
}

/* A diff as scrolling lines (Up/Down), styled by draw_diff_line. The line count feeds the same
 * scroll bookkeeping as draw_body so scroll_by works unchanged. */
static void
    draw_diff_text(Canvas* canvas, App* app, int32_t y, uint8_t visible, const char* text) {
    uint8_t lines = 1;
    for(const char* p = text; *p; p++)
        if(*p == '\n' && lines < BODY_MAX_LINES) lines++;
    uint8_t max_scroll = scroll_max(lines, visible);
    if(app->scroll > max_scroll) app->scroll = max_scroll;
    app->body_lines = lines;
    app->body_visible = visible;
    const char* p = text;
    for(uint8_t i = 0; i < lines && *p; i++) {
        const char* nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if(i >= app->scroll && i - app->scroll < visible) {
            char line[64];
            if(len > sizeof(line) - 1) len = sizeof(line) - 1;
            memcpy(line, p, len);
            line[len] = 0;
            draw_diff_line(canvas, app, y + (int32_t)(i - app->scroll) * app->tab_line_h, line);
        }
        if(!nl) break;
        p = nl + 1;
    }
    if(lines > visible) {
        draw_vbar(
            canvas, y - 7, y + (visible - 1) * app->tab_line_h + 1, app->scroll, visible, lines);
    }
}

/* The cursor of a listing never rests on a heading ("#..." entries of the Diff tab). */
static void browse_cursor_fix(App* app, int dir) {
    app->browse_cursor = browse_pick(&app->model.browse, app->browse_cursor, dir);
}

/* The Files and Diff tabs: the page the computer sent for this row, under the tab bar. Files: the
 * folder listing (a directory ends with '/'), the path on the first line below the root, or a
 * file's head. Diff: the changed files under their headings (status letter, then the name), or
 * one file's diff. "Loading..." while the computer answers. */
static void draw_browse_tab(Canvas* canvas, App* app, int32_t y, uint8_t visible) {
    const Browse* b = &app->model.browse;
    const Session* s = &app->model.sessions[app->detail];
    if(!s->cwd[0]) {
        draw_wrapped(
            canvas,
            TEXT_X,
            y,
            TEXT_W,
            app->tab_line_h,
            visible,
            "Folder unknown: the agent has not sent one yet.");
        return;
    }
    if(!b->active) {
        draw_wrapped(
            canvas,
            TEXT_X,
            y,
            TEXT_W,
            app->tab_line_h,
            visible,
            app->browse_wait ? "Loading..." : "No answer from the computer (OK: retry)");
        return;
    }
    if(b->is_file) {
        if(app->browse_mode == BrowseDiff) {
            draw_diff_text(canvas, app, y, visible, b->text[0] ? b->text : "(no diff)");
        } else {
            draw_body(
                canvas, app, y, app->tab_line_h, visible, b->text[0] ? b->text : "(empty file)");
        }
        return;
    }
    if(app->browse_mode == BrowseFiles && app->browse_path[0] && visible) {
        canvas_draw_icon(canvas, TEXT_X, y - app->tab_cap_h - 1, &I_icon_folder);
        draw_fit(canvas, TEXT_X + FOLDER_ICON_W, y, TEXT_W - FOLDER_ICON_W, app->browse_path);
        y += app->tab_line_h;
        visible--;
    }
    if(b->n == 0) {
        canvas_draw_str(canvas, TEXT_X, y, "(empty folder)");
        return;
    }
    if(visible == 0) return;
    browse_cursor_fix(app, 1);
    /* a listing the computer cut (more=1) ends with a note row, shown with the last entry */
    uint8_t rows = b->n + (b->more ? 1 : 0);
    uint8_t want = b->more && app->browse_cursor + 1u == b->n ? b->n : app->browse_cursor;
    uint8_t top = want >= visible ? want - visible + 1 : 0;
    if(b->more && b->n >= top && b->n < top + visible) {
        draw_fit(
            canvas,
            TEXT_X,
            y + (int32_t)(b->n - top) * app->tab_line_h,
            TEXT_W - 2,
            "... more not shown");
    }
    for(uint8_t i = top; i < b->n && i < top + visible; i++) {
        int32_t row_y = y + (int32_t)(i - top) * app->tab_line_h;
        const char* item = b->items[i];
        if(item[0] == '#') { /* a heading: bold, never selected */
            canvas_set_font(canvas, FontPrimary);
            draw_fit(canvas, TEXT_X, row_y, TEXT_W, item + 1);
            canvas_set_font(canvas, TAB_FONT);
            continue;
        }
        if(i == app->browse_cursor && item[0] != '(') { /* "(...)" rows are notes, not picks */
            canvas_draw_rbox(
                canvas, TEXT_X - 2, row_y - app->tab_cap_h - 1, TEXT_W + 2, app->tab_line_h, 1);
            canvas_set_color(canvas, ColorWhite);
        }
        draw_fit(canvas, TEXT_X, row_y, TEXT_W - 2, item);
        canvas_set_color(canvas, ColorBlack);
    }
    if(rows > visible) {
        draw_vbar(
            canvas,
            y - app->tab_cap_h,
            y + (visible - 1) * app->tab_line_h + 1,
            top,
            visible,
            rows);
    }
}

static void draw_detail(Canvas* canvas, App* app) {
    Session* s = &app->model.sessions[app->detail];
    if(app->tab >= TabCount) app->tab = TabFeed;
    measure_tab_font(canvas, app);
    draw_tab_bar(canvas, s, app->tab);
    canvas_draw_icon(canvas, BADGE_X, 0, state_badge(s->state, app->spin));

    int32_t y = TAB_BAR_Y + TAB_BAR_H + 2 + app->tab_cap_h;
    if(app->tab ==
       TabFeed) { /* the title (the tool's name while it works) left, the turn's output tokens
                     right, like the terminal's spinner line; the body below */
        char status[32];
        turn_status(s, status, sizeof(status));
        canvas_set_font(canvas, FontSecondary);
        uint16_t status_w = status[0] ? canvas_string_width(canvas, status) + TOKENS_ICON_W : 0;
        if(status_w) { /* the down arrow Claude Code prints before its token count, then the number */
            int32_t sx = TEXT_X + TEXT_W - (int32_t)status_w;
            canvas_draw_icon(canvas, sx, y + 1 - 10, &I_icon_tokens);
            canvas_draw_str(canvas, sx + TOKENS_ICON_W, y + 1, status);
        }
        canvas_set_font(canvas, FontPrimary);
        uint16_t title_w = status_w ? TEXT_W - status_w - 4 : TEXT_W;
        draw_roll(
            canvas, app, TEXT_X, y + 1, title_w, s->title[0] ? s->title : state_label(s->state));
        y += app->tab_line_h + 2;
    }
    canvas_set_font(canvas, TAB_FONT);
    int32_t last = 64 - app->tab_desc_h;
    uint8_t visible = y <= last ? (uint8_t)((last - y) / app->tab_line_h + 1) : 0;
    if(app->tab == TabFiles || app->tab == TabDiff) {
        draw_browse_tab(canvas, app, y, visible);
    } else {
        draw_tab_body(canvas, app, s, y, visible);
    }
}

/* A question's skip hint, bottom left: Back skips it (Left and Right scroll the body, so the
 * stock left-button hint would name the wrong key). */
static void draw_back_skip(Canvas* canvas) {
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 1, 63, "Back: skip");
}

static void draw_ask(Canvas* canvas, App* app) {
    Ask* a = &app->model.ask;
    Session* s = &app->model.sessions[a->sess];
    draw_title_row(canvas, app, s, StateAsk, s->title[0] ? s->title : "Question");

    if(a->badge) {
        /* a badge question: no option rows. The body (up to three lines, rolling), then what to
         * do in a frame: tap the badge, or why that cannot work here. Back skips; OK does nothing. */
        int32_t by = 11;
        canvas_set_font(canvas, FontSecondary);
        uint8_t lines = s->body[0] ? 3 : 0;
        draw_body(canvas, app, by + 8, ASK_LINE_H, lines, s->body);
        if(lines) by += (app->body_lines < lines ? app->body_lines : lines) * ASK_LINE_H + 1;
        const char* what = !settings_nfc(&app->settings) ? "Turn NFC on in Settings" :
                           app->nfc_failed               ? "NFC not available" :
                                                           "Tap badge to approve";
        canvas_draw_rframe(canvas, 0, by, 128, 12, 2);
        canvas_draw_str_aligned(canvas, 64, by + 9, AlignCenter, AlignBottom, what);
        draw_back_skip(canvas);
        return;
    }

    /* body lines, then the options; the stock button hints at the bottom when they fit */
    int32_t y = 11;
    const uint8_t opt_h = 11;
    const int32_t hint_h = 11;
    int32_t room = 64 - y - a->n_opts * opt_h;
    bool hint = room >= hint_h;
    if(hint) room -= hint_h;
    uint8_t body_lines = 0;
    if(s->body[0]) {
        while(body_lines < 2 && room >= ASK_LINE_H) {
            body_lines++;
            room -= ASK_LINE_H;
        }
    }

    canvas_set_font(canvas, FontSecondary);
    draw_body(canvas, app, y + 8, ASK_LINE_H, body_lines, s->body);
    if(body_lines) {
        uint8_t drawn = app->body_lines < body_lines ? app->body_lines : body_lines;
        y += drawn * ASK_LINE_H + 1;
    }
    for(uint8_t i = 0; i < a->n_opts; i++) {
        if(i == a->cursor) {
            canvas_draw_rbox(canvas, 0, y, 128, opt_h - 1, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        draw_fit(canvas, 4, y + 8, 120, a->opts[i]);
        canvas_set_color(canvas, ColorBlack);
        y += opt_h;
    }
    if(hint) {
        draw_back_skip(canvas);
        elements_button_center(canvas, "Pick");
    }
}

/* Ticks the app waits after the link dropped before it closes; 0 = it stays open (the `link_lost`
 * setting). */
static unsigned offline_exit_ticks(const App* app) {
    return settings_link_lost_seconds(&app->settings) * 1000u / TICK_MS;
}

/* Full-width notice after the computer link dropped: what happened, the countdown (or that the
 * app waits), the way out. */
static void draw_offline(Canvas* canvas, const App* app) {
    unsigned total = offline_exit_ticks(app);
    unsigned left = app->offline_ticks < total ? total - app->offline_ticks : 0;
    char body[OFFLINE_BODY_CAP];
    if(total == 0) {
        snprintf(
            body, sizeof(body), "Computer link lost. Waiting for it to come back. Back = close.");
    } else {
        unsigned secs = (left + 1) * TICK_MS / 1000;
        snprintf(
            body,
            sizeof(body),
            "Computer link lost. Waiting %u s, then closing. Back = close now.",
            secs);
    }

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_icon(canvas, 2, 1, &I_badge_offline);
    canvas_draw_str(canvas, 16, 10, "Disconnected");
    canvas_draw_icon(canvas, 118, 2, &I_bt_off);
    canvas_draw_line(canvas, 0, 13, 127, 13);

    canvas_set_font(canvas, FontSecondary);
    draw_wrapped(canvas, 2, 24, 124, 10, 4, body);

    /* time left as a shrinking bar; no bar while the app waits for the link */
    if(total == 0) return;
    canvas_draw_frame(canvas, 2, 59, 124, 5);
    size_t bar = 122u * left / total;
    if(bar) canvas_draw_box(canvas, 3, 60, bar, 3);
}

/* ---------- Settings and Launch pages ------------------------------------------------ */

/* The header of a page: its title in bold (cut when too wide) and, at the right, the position in
 * its list ("3/11") or another short text. */
static void draw_page_header(Canvas* canvas, const char* title, const char* right) {
    uint16_t right_w = 0;
    if(right && right[0]) {
        canvas_set_font(canvas, FontSecondary);
        right_w = canvas_string_width(canvas, right) + 4;
        canvas_draw_str_aligned(canvas, 126, SET_HEADER_Y, AlignRight, AlignBottom, right);
    }
    canvas_set_font(canvas, FontPrimary);
    draw_fit(canvas, 2, SET_HEADER_Y, (uint16_t)(124 - right_w), title);
    canvas_set_font(canvas, FontSecondary);
}

/* The key hints of a page: white on a black band along the bottom, the same on every page. */
static void draw_page_footer(Canvas* canvas, const char* hints) {
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_box(canvas, 0, FOOT_Y, 128, 64 - FOOT_Y);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str_aligned(canvas, 64, FOOT_TEXT_Y, AlignCenter, AlignBottom, hints);
    canvas_set_color(canvas, ColorBlack);
}

/* One row of a page's list: the selection box when selected (the colour stays white for the
 * caller's text; it sets black again). Returns the row's baseline. */
static int32_t draw_page_row(Canvas* canvas, unsigned row, bool sel, bool scrollbar) {
    int32_t top = SET_LIST_Y + (int32_t)row * SET_ROW_H;
    if(sel) {
        canvas_draw_rbox(canvas, 0, top, scrollbar ? 125 : 128, SET_ROW_H, 1);
        canvas_set_color(canvas, ColorWhite);
    }
    return top + SET_ROW_H - 1;
}

/* Rows of the Settings page on screen: the first page's, or the open group's settings and
 * actions. */
static unsigned settings_rows(const App* app) {
    return app->settings_page == SetPageGroup ?
               settings_group_rows((unsigned)app->settings_group) :
               (unsigned)TopCount;
}

/* The value at the right of a row of the first Settings page: the profile, a group's summary and
 * the mark that it opens, the link state. */
static void settings_top_value(const App* app, unsigned row, char* out, size_t cap) {
    out[0] = 0;
    int group = settings_top_group(row);
    if(row == TopProfile) {
        snprintf(out, cap, "%s", settings_profile_label(settings_profile(&app->settings)));
    } else if(row == TopSilence) {
        unsigned on = settings_get(&app->settings, SettingSilent);
        snprintf(out, cap, "%s", settings_value_label(SettingSilent, on));
    } else if(group >= 0) {
        char summary[SETTINGS_SUMMARY_LEN];
        settings_group_summary(&app->settings, (unsigned)group, summary, sizeof(summary));
        snprintf(out, cap, "%s >", summary);
    } else if(row == TopAbout) {
        snprintf(out, cap, "%s >", app->linked ? "linked" : "no link");
    }
}

/* About: the link (and for how long), the sessions of the most the list holds, the readers (NFC,
 * infrared receive), the version in the header, then what to do about a missing link, or where the
 * app's files are. */
static void draw_about(Canvas* canvas, const App* app) {
    draw_page_header(canvas, "About", "v" APP_VERSION);
    char value[32];
    if(app->linked) {
        char age[16];
        format_age(app->link_ticks / (1000 / TICK_MS), age, sizeof(age));
        snprintf(value, sizeof(value), "linked %s", age);
    } else {
        snprintf(value, sizeof(value), "not linked");
    }
    canvas_draw_str(canvas, SET_LABEL_X, SET_LIST_Y + 8, "Link");
    canvas_draw_str_aligned(canvas, SET_VALUE_X, SET_LIST_Y + 8, AlignRight, AlignBottom, value);
    snprintf(value, sizeof(value), "%d of %d", session_count(&app->model), MAX_SESSIONS);
    canvas_draw_str(canvas, SET_LABEL_X, SET_LIST_Y + 17, "Sessions");
    canvas_draw_str_aligned(canvas, SET_VALUE_X, SET_LIST_Y + 17, AlignRight, AlignBottom, value);
    /* the readers: what the settings ask for, "err" when one could not start */
    snprintf(
        value,
        sizeof(value),
        "NFC %s  IR %s",
        !settings_nfc(&app->settings) ? "off" :
        app->nfc_failed               ? "err" :
                                        "on",
        !settings_ir_remote(&app->settings) ? "off" :
        app->ir_failed                      ? "err" :
                                              "rx");
    canvas_draw_str(canvas, SET_LABEL_X, SET_LIST_Y + 26, "Readers");
    canvas_draw_str_aligned(canvas, SET_VALUE_X, SET_LIST_Y + 26, AlignRight, AlignBottom, value);
    draw_wrapped(
        canvas,
        SET_LABEL_X,
        SET_LIST_Y + 35,
        TEXT_W - 2,
        SET_ROW_H,
        2,
        app->linked ? "Files: SD card, apps_data/agent_bridge" : NO_LINK_ABOUT);
    draw_page_footer(canvas, "Back=up");
}

/* Reset: what it does, OK to do it. */
static void draw_reset(Canvas* canvas) {
    draw_page_header(canvas, "Reset settings?", NULL);
    draw_wrapped(
        canvas,
        TEXT_X,
        PAGE_TEXT_Y,
        TEXT_W,
        SET_ROW_H,
        3,
        "Every setting goes back to its default (the Normal profile). Queue messages are kept.");
    draw_page_footer(canvas, "OK=reset   Back=cancel");
}

/* Disconnect: in the style of the Queue tab's confirmation; OK sends op=pause, closes the app. */
static void draw_disconnect(Canvas* canvas) {
    canvas_set_font(canvas, FontPrimary);
    draw_fit(canvas, TEXT_X, TITLE_Y, TEXT_W, settings_action_text(ActionDisconnect, ActionTitle));
    canvas_draw_line(canvas, 0, 12, 127, 12);
    canvas_set_font(canvas, FontSecondary);
    draw_fit(canvas, TEXT_X, 24, TEXT_W, settings_action_text(ActionDisconnect, ActionLine1));
    draw_fit(canvas, TEXT_X, 34, TEXT_W, settings_action_text(ActionDisconnect, ActionLine2));
    elements_button_left(canvas, "Cancel");
    elements_button_center(canvas, "OK");
}

/* Settings. The first page: the Profile row (Left/Right pick a preset), the three groups with a
 * summary of what they are set to, About, Reset. A group's page: its rows with their values
 * (Left/Right change one; on Alerts OK plays the row's event as it is set). SET_ROWS rows at a
 * time, the selected one inverted, a scrollbar when there are more; then one line about the
 * selected row and the key hints. Back goes up one level and saves from the first page. */
static void draw_settings(Canvas* canvas, App* app) {
    if(app->settings_page == SetPageAbout) {
        draw_about(canvas, app);
        return;
    }
    if(app->settings_page == SetPageReset) {
        draw_reset(canvas);
        return;
    }
    if(app->settings_page == SetPageDisconnect) {
        draw_disconnect(canvas);
        return;
    }
    bool top_page = app->settings_page == SetPageTop;
    unsigned group = (unsigned)app->settings_group;
    unsigned rows = settings_rows(app);
    unsigned first = top_page ? 0 : settings_group_first(group);
    uint8_t top = list_window(&app->settings_cursor, &app->settings_top, rows, SET_ROWS);
    unsigned cursor = app->settings_cursor;

    char pos[12];
    snprintf(pos, sizeof(pos), "%u/%u", cursor + 1, rows);
    draw_page_header(canvas, top_page ? "Settings" : settings_group_label(group), pos);

    bool scrollbar = rows > SET_ROWS;
    int32_t value_x = scrollbar ? SET_VALUE_X - 2 : SET_VALUE_X;
    for(unsigned row = 0; row < SET_ROWS; row++) {
        unsigned n = top + row;
        if(n >= rows) break;
        int32_t baseline = draw_page_row(canvas, row, n == cursor, scrollbar);
        char top_value[SETTINGS_SUMMARY_LEN + 4];
        const char* label;
        const char* value;
        SettingsAction action = top_page ? ActionNone : settings_group_action(group, n);
        if(top_page) {
            settings_top_value(app, n, top_value, sizeof(top_value));
            label = settings_top_label(n);
            value = top_value;
        } else if(action != ActionNone) { /* an action row: no value */
            label = settings_action_text(action, ActionLabel);
            value = "";
        } else {
            label = settings_label(first + n);
            value = settings_value_label(first + n, settings_get(&app->settings, first + n));
        }
        canvas_draw_str(canvas, SET_LABEL_X, baseline, label);
        canvas_draw_str_aligned(canvas, value_x, baseline, AlignRight, AlignBottom, value);
        canvas_set_color(canvas, ColorBlack);
    }
    if(scrollbar) {
        draw_vbar(
            canvas,
            SET_LIST_Y,
            SET_LIST_Y + SET_ROWS * SET_ROW_H - 1,
            top,
            SET_ROWS,
            (uint8_t)rows);
    }

    /* the help line: what the selected row does, or for a moment what a test just played */
    const char* help;
    const char* hints;
    if(top_page) {
        help = cursor == TopProfile ? settings_profile_desc(settings_profile(&app->settings)) :
                                      settings_top_desc(cursor);
        hints = cursor == TopProfile ? "<> change   Back=save" :
                cursor == TopSilence ? "OK=on/off   Back=save" :
                cursor == TopReset   ? "OK=reset   Back=save" :
                                       "OK=open   Back=save";
    } else if(settings_group_action(group, cursor) != ActionNone) {
        help = settings_action_text(settings_group_action(group, cursor), ActionDesc);
        hints = "OK=open   Back=up";
    } else {
        help = settings_desc(first + cursor);
        hints = group == GroupAlerts ? "<> change  OK=test  Back=up" : "<> change   Back=up";
    }
    if(app->settings_note_ticks) help = app->settings_note;
    draw_roll(canvas, app, TEXT_X, SET_HELP_Y, TEXT_W, help);
    draw_page_footer(canvas, hints);
}

/* The mark of a template that runs now: a 3 px wide play triangle in the row's capital rows. */
static void draw_run_mark(Canvas* canvas, int32_t x, int32_t baseline) {
    canvas_draw_line(canvas, x, baseline - 6, x, baseline - 2);
    canvas_draw_line(canvas, x + 1, baseline - 5, x + 1, baseline - 3);
    canvas_draw_dot(canvas, x + 2, baseline - 4);
}

/* Launch: the launch templates that live on the computer. The list (name left, a mark when it
 * runs now, when it runs next at the right), or why there is none; "Start <name>?" after OK on a
 * row, with the template's description when it has one; then the computer's answer. */
static void draw_launch(Canvas* canvas, App* app) {
    const LaunchList* l = &app->model.launches;
    if(app->launch_view == LaunchViewConfirm) {
        char title[LAUNCH_NAME_LEN + 8];
        snprintf(title, sizeof(title), "Start %s?", app->launch_name);
        draw_page_header(canvas, title, NULL);
        draw_wrapped(
            canvas,
            TEXT_X,
            PAGE_TEXT_Y,
            TEXT_W,
            SET_ROW_H,
            4,
            app->launch_desc[0] ? app->launch_desc :
                                  "The computer starts an agent from this template now.");
        draw_page_footer(canvas, "OK=start   Back=cancel");
        return;
    }
    if(app->launch_view == LaunchViewNotice) {
        draw_page_header(canvas, app->launch_title ? app->launch_title : "", NULL);
        draw_wrapped(canvas, TEXT_X, PAGE_TEXT_Y, TEXT_W, SET_ROW_H, 4, app->launch_text);
        draw_page_footer(canvas, app->launch_start_wait ? "Back=close" : "OK=close");
        return;
    }

    const char* text = NULL; /* a plain text instead of the list */
    const char* hints = "Back=home";
    if(!app->linked) {
        text = "Not linked. " NO_LINK_HELP;
    } else if(!app->launch_have) {
        text = app->launch_wait ? "Loading..." : "No answer from the computer (OK: retry)";
        if(!app->launch_wait) hints = "OK=retry   Back=home";
    } else if(l->n == 0) {
        text = "No templates. Add one on the computer: flipper-bridge launch add";
        hints = "OK=reload   Back=home";
    }
    if(text) {
        draw_page_header(canvas, "Launch", NULL);
        draw_wrapped(canvas, TEXT_X, PAGE_TEXT_Y, TEXT_W, SET_ROW_H, 4, text);
        draw_page_footer(canvas, hints);
        return;
    }

    unsigned rows = l->n < LAUNCH_MAX ? l->n : LAUNCH_MAX;
    uint8_t top = list_window(&app->launch_cursor, &app->launch_top, rows, PAGE_ROWS);
    char pos[12];
    snprintf(pos, sizeof(pos), "%u/%u", (unsigned)app->launch_cursor + 1, rows);
    draw_page_header(canvas, "Launch", pos);
    bool scrollbar = rows > PAGE_ROWS;
    int32_t value_x = scrollbar ? SET_VALUE_X - 2 : SET_VALUE_X;
    const int32_t name_x = SET_LABEL_X + 5; /* after the run mark's column */
    for(unsigned row = 0; row < PAGE_ROWS; row++) {
        unsigned n = top + row;
        if(n >= rows) break;
        bool sel = n == app->launch_cursor;
        int32_t baseline = draw_page_row(canvas, row, sel, scrollbar);
        if(l->run[n]) draw_run_mark(canvas, SET_LABEL_X - 1, baseline);
        uint16_t next_w = canvas_string_width(canvas, l->next[n]);
        canvas_draw_str(canvas, value_x - (int32_t)next_w, baseline, l->next[n]);
        uint16_t name_w = (uint16_t)(value_x - name_x - (next_w ? next_w + 4 : 0));
        if(sel) {
            draw_roll(canvas, app, name_x, baseline, name_w, l->names[n]); /* the selected rolls */
        } else {
            draw_fit(canvas, name_x, baseline, name_w, l->names[n]);
        }
        canvas_set_color(canvas, ColorBlack);
    }
    if(scrollbar) {
        draw_vbar(
            canvas,
            SET_LIST_Y,
            SET_LIST_Y + PAGE_ROWS * SET_ROW_H - 1,
            top,
            PAGE_ROWS,
            (uint8_t)rows);
    }
    draw_page_footer(canvas, "OK=select   Back=home");
}

/* The alert banner: an inverted band across the top with the session's mark, the event's name in
 * bold and the session's project, and "OK>" at the right as the way in. */
static void draw_toast(Canvas* canvas, const App* app) {
    const Session* s = &app->model.sessions[app->toast_slot];
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rbox(canvas, 0, 0, 128, TOAST_H, 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_icon(canvas, 2, 2, agent_icon_small(s->agent));
    canvas_set_font(canvas, FontPrimary);
    const char* label = notify_event_label((NotifyEvent)app->toast_ev);
    canvas_draw_str(canvas, 14, 10, label);
    uint16_t label_w = canvas_string_width(canvas, label);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, "OK>");
    uint16_t right_w = canvas_string_width(canvas, "OK>") + 4;
    int32_t x = 14 + (int32_t)label_w + 4;
    int32_t room = 126 - (int32_t)right_w - x;
    const char* who = s->project[0] ? s->project : s->agent;
    if(room > 12) draw_fit(canvas, x, 10, (uint16_t)room, who);
    canvas_set_color(canvas, ColorBlack);
}

/* A reader's message: a framed box in the middle of the screen, up to two lines. */
static void draw_hw_note(Canvas* canvas, const App* app) {
    canvas_set_font(canvas, FontSecondary);
    uint8_t lines = count_wrapped(canvas, 116, 2, app->hw_note);
    if(lines == 0) return;
    int32_t h = lines * 10 + 8;
    int32_t top = (64 - h) / 2;
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 1, top - 1, 126, (size_t)h + 2);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 2, top, 124, (size_t)h, 3);
    if(lines == 1) {
        canvas_draw_str_aligned(canvas, 64, top + 13, AlignCenter, AlignBottom, app->hw_note);
    } else {
        draw_wrapped(canvas, 6, top + 12, 116, 10, 2, app->hw_note);
    }
}

/* A result notice: a bold title, a short body, OK to close (it also closes by itself). */
static void draw_notice(Canvas* canvas, const App* app) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, TEXT_X, TITLE_Y, app->notice_title ? app->notice_title : "");
    canvas_draw_line(canvas, 0, 12, 127, 12);
    canvas_set_font(canvas, FontSecondary);
    draw_wrapped(canvas, TEXT_X, 24, TEXT_W, 10, 3, app->notice_body ? app->notice_body : "");
    elements_button_center(canvas, "OK");
}

static void draw_confirm(Canvas* canvas, const App* app) {
    const Session* s = app->detail < MAX_SESSIONS ? &app->model.sessions[app->detail] : NULL;
    char title[PROJECT_LEN + 16];
    snprintf(title, sizeof(title), "Queue for %s?", s && s->project[0] ? s->project : "agent");
    canvas_set_font(canvas, FontPrimary);
    draw_fit(canvas, TEXT_X, TITLE_Y, TEXT_W, title);
    canvas_draw_line(canvas, 0, 12, 127, 12);
    canvas_set_font(canvas, FontSecondary);
    draw_wrapped(canvas, TEXT_X, 24, TEXT_W, 10, 3, canned_get(&app->canned, app->send_cursor));
    elements_button_left(canvas, "Cancel");
    elements_button_center(canvas, "Queue");
}

/* Mutex held. A question screen whose question went, or a session screen (its tabs, the Queue
 * confirmation) whose session went, gives way to the list. The draw and the keys both start
 * here. True when the screen changed. */
static bool screen_check(App* app) {
    bool ask_gone = app->screen == ScreenAsk &&
                    (!app->model.ask.active || app->model.ask.sess >= MAX_SESSIONS ||
                     !app->model.sessions[app->model.ask.sess].used);
    bool row_gone = (app->screen == ScreenDetail || app->screen == ScreenConfirm) &&
                    (app->detail >= MAX_SESSIONS || !app->model.sessions[app->detail].used);
    if(!ask_gone && !row_gone) return false;
    app->screen = ScreenHome;
    return true;
}

static void draw_callback(Canvas* canvas, void* ctx) {
    App* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    screen_check(app);

    if(offline_screen(app)) {
        draw_offline(canvas, app);
    } else {
        if(app->toast_ticks && app->toast_slot >= 0 && app->toast_slot < MAX_SESSIONS &&
           !app->model.sessions[app->toast_slot].used) {
            app->toast_ticks = 0; /* the session went away: no banner for it */
        }
        switch(app->screen) {
        case ScreenAsk:
            draw_ask(canvas, app);
            break;
        case ScreenDetail:
            draw_detail(canvas, app);
            break;
        case ScreenSettings:
            draw_settings(canvas, app);
            break;
        case ScreenLaunch:
            draw_launch(canvas, app);
            break;
        case ScreenConfirm:
            draw_confirm(canvas, app);
            break;
        case ScreenNotice:
            draw_notice(canvas, app);
            break;
        default:
            draw_home(canvas, app);
            break;
        }
        if(app->toast_ticks && app->toast_slot >= 0 && app->toast_slot < MAX_SESSIONS)
            draw_toast(canvas, app);
        if(app->hw_note_ticks) draw_hw_note(canvas, app);
    }
    furi_mutex_release(app->mutex);
}

/* ---------- plumbing ------------------------------------------------------------- */

static void input_callback(InputEvent* input, void* ctx) {
    App* app = ctx;
    /* A fullscreen viewport owns every key. The firmware will not close the app. If Back does
     * not fit in the queue (a burst of messages filled it), leave anyway. */
    bool back = input->key == InputKeyBack;
    bool back_exit = back && (input->type == InputTypeShort || input->type == InputTypeLong ||
                              input->type == InputTypeRepeat);
    Event ev = {.type = EvInput, .input = *input};
    if(furi_message_queue_put(app->queue, &ev, 0) != FuriStatusOk && back_exit)
        app->force_exit = true;
}

static void timer_callback(void* ctx) {
    App* app = ctx;
    if(app->tick_pending) return; /* one tick waiting is enough; do not crowd out button presses */
    app->tick_pending = true;
    Event ev = {.type = EvTick};
    if(furi_message_queue_put(app->queue, &ev, 0) != FuriStatusOk) app->tick_pending = false;
}

/* ---------- notifications (app thread) ---------------------------------------------- */

/* Each stock sequence used below does one thing. The stock sequence_success and sequence_error
 * would also turn on the backlight, an LED and the motor, so the sound comes from these copies of
 * their tones alone. A long buzz is one 300 ms pulse, played like every sequence by the
 * notification service on its own thread, which always ends it with the motor off. */
static const NotificationSequence seq_vibro_long = {
    &message_vibro_on,
    &message_delay_250,
    &message_delay_50,
    &message_vibro_off,
    NULL,
};

static const NotificationSequence seq_sound_success = {
    &message_note_c5,
    &message_delay_50,
    &message_note_e5,
    &message_delay_50,
    &message_note_g5,
    &message_delay_50,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_sound_error = {
    &message_note_c5,
    &message_delay_100,
    &message_sound_off,
    &message_delay_100,
    &message_note_c5,
    &message_delay_100,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_sound_chime = {
    &message_note_e5,
    &message_delay_50,
    &message_note_g5,
    &message_delay_50,
    &message_note_c6,
    &message_delay_100,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_sound_warn = {
    &message_note_a4,
    &message_delay_250,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_sound_tick = {
    &message_note_c7,
    &message_delay_25,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_sound_blip_up = {
    &message_note_e6,
    &message_delay_50,
    &message_note_a6,
    &message_delay_50,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_sound_blip_down = {
    &message_note_a6,
    &message_delay_50,
    &message_note_e6,
    &message_delay_50,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_sound_note = {
    &message_note_g5,
    &message_delay_50,
    &message_sound_off,
    NULL,
};

static const NotificationSequence seq_sound_chirp = {
    &message_note_c6,
    &message_delay_25,
    &message_note_e6,
    &message_delay_25,
    &message_note_g6,
    &message_delay_50,
    &message_sound_off,
    NULL,
};

/* LED sequences: every colour in every blink pattern, built from the firmware's channel messages.
 * ON_x / OFF_x list the channels a colour uses (the stock blink sequences cover single channels
 * only). */
#define ON_red      &message_red_255
#define OFF_red     &message_red_0
#define ON_green    &message_green_255
#define OFF_green   &message_green_0
#define ON_blue     &message_blue_255
#define OFF_blue    &message_blue_0
#define ON_cyan     &message_green_255, &message_blue_255
#define OFF_cyan    &message_green_0, &message_blue_0
#define ON_magenta  &message_red_255, &message_blue_255
#define OFF_magenta &message_red_0, &message_blue_0
#define ON_yellow   &message_red_255, &message_green_255
#define OFF_yellow  &message_red_0, &message_green_0
#define ON_white    &message_red_255, &message_green_255, &message_blue_255
#define OFF_white   &message_red_0, &message_green_0, &message_blue_0

#define LED_SEQS(c)                                            \
    static const NotificationSequence seq_led_##c##_short = {  \
        ON_##c, &message_delay_100, OFF_##c, NULL};            \
    static const NotificationSequence seq_led_##c##_double = { \
        ON_##c,                                                \
        &message_delay_100,                                    \
        OFF_##c,                                               \
        &message_delay_100,                                    \
        ON_##c,                                                \
        &message_delay_100,                                    \
        OFF_##c,                                               \
        NULL};                                                 \
    static const NotificationSequence seq_led_##c##_long = {   \
        ON_##c, &message_delay_500, OFF_##c, NULL};

LED_SEQS(red)
LED_SEQS(green)
LED_SEQS(blue)
LED_SEQS(cyan)
LED_SEQS(magenta)
LED_SEQS(yellow)
LED_SEQS(white)

#define LED_ROW(c) {NULL, &seq_led_##c##_short, &seq_led_##c##_double, &seq_led_##c##_long}

static const NotificationSequence* const led_sequences[NotifyLedCount][NotifyBlinkCount] = {
    [NotifyLedNone] = {NULL, NULL, NULL, NULL},
    [NotifyLedMagenta] = LED_ROW(magenta),
    [NotifyLedGreen] = LED_ROW(green),
    [NotifyLedRed] = LED_ROW(red),
    [NotifyLedYellow] = LED_ROW(yellow),
    [NotifyLedBlue] = LED_ROW(blue),
    [NotifyLedCyan] = LED_ROW(cyan),
    [NotifyLedWhite] = LED_ROW(white),
};

static const NotificationSequence* const vibro_sequences[NotifyVibroCount] = {
    [NotifyVibroNone] = NULL,
    [NotifyVibroSingle] = &sequence_single_vibro,
    [NotifyVibroDouble] = &sequence_double_vibro,
    [NotifyVibroLong] = &seq_vibro_long,
};

static const NotificationSequence* const sound_sequences[NotifySoundCount] = {
    [NotifySoundNone] = NULL,
    [NotifySoundSuccess] = &seq_sound_success,
    [NotifySoundError] = &seq_sound_error,
    [NotifySoundChime] = &seq_sound_chime,
    [NotifySoundWarn] = &seq_sound_warn,
    [NotifySoundTick] = &seq_sound_tick,
    [NotifySoundBlipUp] = &seq_sound_blip_up,
    [NotifySoundBlipDown] = &seq_sound_blip_down,
    [NotifySoundNote] = &seq_sound_note,
    [NotifySoundChirp] = &seq_sound_chirp,
};

/* The one place the app drives the backlight, the LED, the motor and the speaker. ev is what
 * happened (notify_event_for, or NotifyEvLinkLost); notify_plan applies the owner's settings to
 * the policy row. Called once per event, on the app thread with the mutex released:
 * notification_message only queues the sequence for the notification service, but waits while
 * that queue is full. The Flipper's own Settings > Notifications (volume, vibration, LED
 * brightness, stealth mode) still apply on top. */
static void fire_notification(App* app, NotifyEvent ev, int slot) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    BridgeSettings settings = app->settings;
    bool night = app->model.night;
    furi_mutex_release(app->mutex);
    NotifyPlan plan = notify_plan(ev, &settings);
    if(night)
        plan.sound =
            NotifySoundNone; /* night mode (host config): light and buzz stay, sound goes */
    if(notify_plan_empty(&plan)) return;
    if(ev == NotifyEvQuiet || ev == NotifyEvTool) { /* these can come several times a second */
        uint32_t now = furi_get_tick();
        if(app->quiet_blinked &&
           now - app->quiet_blink_tick < furi_ms_to_ticks(QUIET_BLINK_GAP_MS))
            return;
        app->quiet_blinked = true;
        app->quiet_blink_tick = now;
    }
    /* the banner names what buzzed or lit, so the owner never has to guess; not for the session
     * already on screen, and only as loud as the Alert banner setting asks */
    bool loud = plan.vibro != NotifyVibroNone || plan.sound != NotifySoundNone;
    if(slot >= 0 && settings_banner_shows(&settings, loud)) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        bool on_it = (app->screen == ScreenDetail || app->screen == ScreenAsk) &&
                     app->detail == slot;
        if(!on_it && !offline_screen(app)) {
            app->toast_slot = (int8_t)slot;
            app->toast_ev = (uint8_t)ev;
            app->toast_ticks = TOAST_TICKS;
        }
        furi_mutex_release(app->mutex);
    }
    if(plan.wake) notification_message(app->notif, &sequence_display_backlight_on);
    if((unsigned)plan.led < NotifyLedCount && (unsigned)plan.blink < NotifyBlinkCount &&
       led_sequences[plan.led][plan.blink]) {
        notification_message(app->notif, led_sequences[plan.led][plan.blink]);
    }
    if((unsigned)plan.vibro < NotifyVibroCount && vibro_sequences[plan.vibro]) {
        notification_message(app->notif, vibro_sequences[plan.vibro]);
    }
    if((unsigned)plan.sound < NotifySoundCount && sound_sequences[plan.sound]) {
        notification_message(app->notif, sound_sequences[plan.sound]);
    }
    char desc[NOTIFY_DESC_LEN];
    notify_plan_describe(ev, &plan, desc, sizeof(desc));
    app_log(app, "notify %s slot=%d", desc, slot);
}

/* The hardware blink for a waiting question, one start sequence per colour; the LED controller
 * keeps blinking with no CPU work until sequence_blink_stop. */
#define BLINK_START(c)                                   \
    static const NotificationSequence seq_remind_##c = { \
        &message_blink_start_100, &message_blink_set_color_##c, &message_do_not_reset, NULL};
BLINK_START(red)
BLINK_START(green)
BLINK_START(blue)
BLINK_START(cyan)
BLINK_START(magenta)
BLINK_START(yellow)
BLINK_START(white)

static const NotificationSequence* const remind_sequences[NotifyLedCount] = {
    [NotifyLedNone] = NULL,
    [NotifyLedMagenta] = &seq_remind_magenta,
    [NotifyLedGreen] = &seq_remind_green,
    [NotifyLedRed] = &seq_remind_red,
    [NotifyLedYellow] = &seq_remind_yellow,
    [NotifyLedBlue] = &seq_remind_blue,
    [NotifyLedCyan] = &seq_remind_cyan,
    [NotifyLedWhite] = &seq_remind_white,
};

static void remind_blink_stop(App* app) {
    if(!app->remind_blinking) return;
    app->remind_blinking = false;
    notification_message(app->notif, &sequence_blink_stop);
    app_log(app, "remind blink stop");
}

/* Called on the app thread (mutex released) after anything that can open or close the question
 * and on every tick: keeps the reminder state in step with the question. */
static void remind_sync(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool waiting = app->model.ask.active;
    BridgeSettings settings = app->settings;
    furi_mutex_release(app->mutex);
    if(!waiting) {
        remind_blink_stop(app);
        app->remind_ticks = 0;
        app->remind_count = 0;
        return;
    }
    uint32_t light_s = remind_light_seconds(&settings);
    bool light_on = settings.led && light_s > 0 &&
                    (light_s == UINT32_MAX || app->remind_ticks < light_s * 1000u / TICK_MS);
    if(light_on && !app->remind_blinking) {
        NotifyLed led = remind_led(&settings);
        if(remind_sequences[led]) {
            app->remind_blinking = true;
            notification_message(app->notif, remind_sequences[led]);
            app_log(app, "remind blink start led=%s", notify_led_name(led));
        }
    } else if(!light_on) {
        remind_blink_stop(app);
    }
}

/* One tick while a question waits: count, and buzz again at every remind_every seconds up to
 * remind_max times (the question's own vibration; no sound, no backlight). */
static void remind_tick(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool waiting = app->model.ask.active;
    BridgeSettings settings = app->settings;
    furi_mutex_release(app->mutex);
    if(!waiting) return;
    if(app->remind_ticks < UINT32_MAX) app->remind_ticks++;
    unsigned every_s = remind_every_seconds(&settings);
    if(every_s == 0 || app->remind_count >= remind_max_count(&settings)) return;
    uint32_t every_ticks = every_s * 1000u / TICK_MS;
    if(every_ticks == 0 || app->remind_ticks % every_ticks != 0) return;
    app->remind_count++;
    NotifyPlan plan = notify_plan(NotifyEvQuestion, &settings);
    if((unsigned)plan.vibro < NotifyVibroCount && vibro_sequences[plan.vibro]) {
        notification_message(app->notif, vibro_sequences[plan.vibro]);
    }
    app_log(
        app, "remind buzz n=%u of %u", (unsigned)app->remind_count, remind_max_count(&settings));
}

/* Arriving on the Files or Diff tab (a key moved there, or the row changed under it): ask the
 * computer for the root page unless the page shown is already this row's and this tab's. */
static void browse_tab_arrive(App* app, bool* request, char* path) {
    if(app->tab != TabFiles && app->tab != TabDiff) return;
    if(app->browse_slot == (int8_t)app->detail && app->browse_for == app->tab) return;
    if(!app->model.sessions[app->detail].cwd[0]) return;
    app->browse_mode = app->tab == TabDiff ? BrowseDiff : BrowseFiles;
    app->browse_staged = false;
    path[0] = 0;
    *request = true;
}

/* A key on the Files or Diff tab. Up/Down move in the listing (over the headings) or scroll a
 * file; OK enters a folder, opens a file or a diff, or asks again after "No answer"; Back goes
 * up one folder, or from a file to its listing. Returns false when the key is not the page's:
 * Back at the root leaves the row, Left/Right change tabs. */
static bool
    browse_tab_key(App* app, const InputEvent* input, bool* request, bool* file, char* path) {
    Browse* b = &app->model.browse;
    bool waiting = app->browse_wait != 0;
    bool listing = b->active && !b->is_file;
    switch(input->key) {
    case InputKeyUp:
        if(b->active && b->is_file) {
            scroll_by(app, -1);
        } else if(listing && app->browse_cursor) {
            app->browse_cursor--;
            browse_cursor_fix(app, -1);
        }
        return true;
    case InputKeyDown:
        if(b->active && b->is_file) {
            scroll_by(app, 1);
        } else if(listing && app->browse_cursor + 1u < b->n) {
            app->browse_cursor++;
            browse_cursor_fix(app, 1);
        }
        return true;
    case InputKeyOk:
        if(waiting) return true;
        if(!b->active) { /* no answer came: ask again */
            app->browse_slot = -1;
            browse_tab_arrive(app, request, path);
            return true;
        }
        if(!listing || app->browse_cursor >= b->n) return true;
        const char* name = b->items[app->browse_cursor];
        if(name[0] == '#' || name[0] == '(') return true;
        if(app->browse_mode == BrowseDiff) { /* "M file": its diff on the side of its heading */
            if(strlen(name) < 3 || name[1] != ' ') return true;
            bool staged = false;
            for(int i = (int)app->browse_cursor; i >= 0; i--) {
                if(b->items[i][0] == '#') {
                    staged = strcmp(b->items[i], "#Staged") == 0;
                    break;
                }
            }
            app->browse_staged = staged;
            strncpy(path, name + 2, CWD_LEN);
            path[CWD_LEN] = 0;
            *request = true;
            *file = true;
            return true;
        }
        size_t nl = strlen(name);
        bool dir = nl && name[nl - 1] == '/';
        path_join(b->path, name, path, CWD_LEN + 1); /* cut to what the path field holds */
        *request = true;
        *file = !dir;
        return true;
    case InputKeyBack:
        if(app->browse_mode == BrowseDiff) {
            if(b->active && b->is_file) { /* the diff: back to the list of changes */
                path[0] = 0;
                *request = true;
                return true;
            }
            return false; /* the list: Back leaves the row */
        }
        if(b->active && b->is_file) { /* the file: back to its folder */
            path_parent(app->browse_path, path, CWD_LEN + 1);
            *request = true;
            return true;
        }
        if(app->browse_path[0]) { /* up one folder */
            path_parent(app->browse_path, path, CWD_LEN + 1);
            *request = true;
            return true;
        }
        return false; /* the root: Back leaves the row */
    default:
        return false;
    }
}

/* Step the selected setting of the open group one value forward or back (wrapping), and keep the
 * owner's own mix when the result matches no preset. */
static void settings_step(App* app, unsigned setting, int dir) {
    unsigned n = settings_choices(setting);
    if(n == 0) return;
    unsigned steps = dir > 0 ? 1 : n - 1; /* the previous value: one short of a full cycle */
    for(unsigned k = 0; k < steps; k++)
        settings_next(&app->settings, setting);
    settings_custom_track(app);
}

/* Left/Right/OK on the Profile row: the next preset, or back to the owner's own mix. */
static void settings_profile_key(App* app, int dir) {
    Profile next = settings_profile_step(settings_profile(&app->settings), dir, app->custom_valid);
    if(next == ProfileCustom) {
        settings_copy_profile(&app->settings, &app->custom_keep);
    } else {
        settings_apply_profile(&app->settings, next);
    }
    reset_roll(app); /* the help line now describes another profile */
    app_log(app, "settings profile %s", settings_profile_label(next));
}

/* OK/Left/Right on the Silence row: flip the switch. It is not part of a profile. */
static void settings_silence_key(App* app) {
    settings_next(&app->settings, SettingSilent);
    app_log(app, "settings silent %s", app->settings.silent ? "on" : "off");
}

/* Show text on the Settings help line for a few seconds. */
static void settings_show_note(App* app, const char* text) {
    snprintf(app->settings_note, sizeof(app->settings_note), "%s", text);
    app->settings_note_ticks = SET_NOTE_TICKS;
    reset_roll(app);
}

/* The confirmed Disconnect, mutex released: "op=pause" to the computer, which drops the link and
 * stays away until `flipper-bridge connect`. No answer is awaited; rpc_release_send returns once
 * the bytes went out. True when sent: the caller closes the app. Without a link nothing is sent
 * and the Settings help line says so. */
static bool send_pause(App* app) {
    static const char out[] = "op=pause\n";
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    RpcAppSystem* rpc = rpc_hold(app);
    if(!rpc) settings_show_note(app, "Not connected");
    furi_mutex_release(app->mutex);
    rpc_release_send(app, rpc, out, sizeof(out) - 1, rpc != NULL);
    app_log(app, "disconnect op=pause sent=%d", rpc != NULL);
    return rpc != NULL;
}

/* A key on the Settings screen, mutex held. *test_ev is set to the event to play (OK on an Alerts
 * row); the caller plays it with the mutex released. *pause is set by OK on the Disconnect
 * confirmation; the caller sends it with the mutex released. */
static void settings_input(
    App* app,
    const InputEvent* input,
    bool repeat,
    NotifyEvent* test_ev,
    bool* pause) {
    InputKey key = input->key;
    if(app->settings_page == SetPageDisconnect) {
        if(repeat) return;
        if(key == InputKeyOk) {
            *pause = true;
        } else if(key != InputKeyBack && key != InputKeyLeft) {
            return;
        }
        app->settings_page = SetPageGroup; /* on the Disconnect row; a sent pause closes the app */
        reset_roll(app);
        return;
    }
    if(app->settings_page == SetPageAbout || app->settings_page == SetPageReset) {
        if(repeat) return;
        if(app->settings_page == SetPageReset && key == InputKeyOk) {
            settings_defaults(&app->settings);
            app->custom_valid = false;
            app->settings_top_row = TopProfile;
            settings_show_note(app, "Defaults restored");
            app_log(app, "settings reset");
        } else if(key != InputKeyBack && key != InputKeyLeft) {
            return;
        }
        app->settings_page = SetPageTop; /* back to the row that opened the page */
        app->settings_cursor = app->settings_top_row;
        app->settings_top = 0;
        reset_roll(app);
        return;
    }
    bool top_page = app->settings_page == SetPageTop;
    unsigned rows = settings_rows(app);
    unsigned cursor = app->settings_cursor < rows ? app->settings_cursor : 0;
    unsigned setting = top_page ? 0u :
                                  settings_group_first((unsigned)app->settings_group) + cursor;
    unsigned group = (unsigned)app->settings_group;
    SettingsAction action = top_page ? ActionNone : settings_group_action(group, cursor);
    switch(key) {
    case InputKeyUp:
    case InputKeyDown:
        app->settings_cursor = (uint8_t)((cursor + (key == InputKeyDown ? 1 : rows - 1)) % rows);
        app->settings_note_ticks = 0;
        reset_roll(app);
        break;
    case InputKeyLeft:
    case InputKeyRight:
        if(repeat) break; /* one value per press */
        app->settings_note_ticks = 0;
        if(!top_page) {
            if(action == ActionNone) settings_step(app, setting, key == InputKeyRight ? 1 : -1);
        } else if(cursor == TopProfile) {
            settings_profile_key(app, key == InputKeyRight ? 1 : -1);
        } else if(cursor == TopSilence) {
            settings_silence_key(app);
        }
        break;
    case InputKeyOk:
        app->settings_note_ticks = 0;
        if(!top_page) {
            if(action == ActionDisconnect) {
                app->settings_page = SetPageDisconnect;
                reset_roll(app);
            } else if(app->settings_group == GroupAlerts) {
                *test_ev = (NotifyEvent)(NOTIFY_EV_FIRST + cursor); /* play it as it is set */
            } else {
                settings_step(app, setting, 1);
            }
        } else if(cursor == TopProfile) {
            settings_profile_key(app, 1);
        } else if(cursor == TopSilence) {
            settings_silence_key(app);
        } else {
            int group = settings_top_group(cursor);
            app->settings_top_row = (uint8_t)cursor;
            app->settings_page = group >= 0         ? SetPageGroup :
                                 cursor == TopAbout ? SetPageAbout :
                                                      SetPageReset;
            if(group >= 0) app->settings_group = (int8_t)group;
            app->settings_cursor = 0;
            app->settings_top = 0;
            reset_roll(app);
        }
        break;
    case InputKeyBack:
        app->settings_note_ticks = 0;
        reset_roll(app);
        if(!top_page) { /* up to the first page, on the group's row */
            app->settings_page = SetPageTop;
            app->settings_cursor = app->settings_top_row;
            app->settings_top = 0;
        } else { /* the main loop writes the file once this returns (mutex released) */
            app->screen = ScreenHome;
            app->settings_save_due = true;
            app->home_hold_ticks = HOME_HOLD_TICKS;
        }
        break;
    default:
        break;
    }
}

/* Back from a Launch result or its wait: the list again, asked afresh so the run marks are true. */
static void launch_notice_close(App* app) {
    app->launch_view = LaunchViewList;
    app->launch_start_wait = 0;
    app->launch_ticks = 0;
    app->launch_refresh_due = true;
    reset_roll(app);
}

/* A key on the Launch screen, mutex held. *request asks the caller to request the list again and
 * *start to send the confirmed template, both with the mutex released. */
static void
    launch_input(App* app, const InputEvent* input, bool repeat, bool* request, bool* start) {
    const LaunchList* l = &app->model.launches;
    InputKey key = input->key;
    if(app->launch_view == LaunchViewConfirm) {
        if(repeat) return;
        if(key == InputKeyOk) {
            *start = true;
        } else if(key == InputKeyBack || key == InputKeyLeft) {
            app->launch_view = LaunchViewList;
            reset_roll(app);
        }
        return;
    }
    if(app->launch_view == LaunchViewNotice) {
        if(!repeat) launch_notice_close(app); /* any key closes it */
        return;
    }
    bool listed = app->linked && app->launch_have && l->n > 0;
    unsigned rows = l->n < LAUNCH_MAX ? l->n : LAUNCH_MAX;
    switch(key) {
    case InputKeyUp:
    case InputKeyDown:
        if(!listed) break;
        app->launch_cursor = (uint8_t)(((app->launch_cursor < rows ? app->launch_cursor : 0) +
                                        (key == InputKeyDown ? 1 : rows - 1)) %
                                       rows);
        reset_roll(app);
        break;
    case InputKeyOk:
        if(!app->linked) break;
        if(!listed) { /* no answer, or no templates: ask again, unless already asking */
            if(!app->launch_wait) {
                app->launch_have = false;
                app->launch_wait = 1; /* "Loading..." at once; launch_send_list sets the wait */
                *request = true;
            }
            break;
        }
        if(app->launch_cursor >= rows) break;
        memcpy(app->launch_name, l->names[app->launch_cursor], sizeof(app->launch_name));
        memcpy(app->launch_desc, l->desc[app->launch_cursor], sizeof(app->launch_desc));
        app->launch_view = LaunchViewConfirm;
        break;
    case InputKeyBack:
        app->screen = ScreenHome;
        app->home_extra = HomeLaunch;
        app->home_hold_ticks = HOME_HOLD_TICKS;
        reset_roll(app);
        break;
    default:
        break;
    }
}

/* App thread, after every event. "Keep screen on" belongs to a session's screen: once the list
 * shows (its session went away), the backlight goes back to the Flipper's own timeout. */
static void watch_sync(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool end = app->watch && (app->screen == ScreenHome || app->screen == ScreenSettings ||
                              app->screen == ScreenLaunch);
    if(end) app->watch = false;
    furi_mutex_release(app->mutex);
    if(!end) return;
    notification_message(app->notif, &sequence_display_backlight_enforce_auto);
    app_log(app, "keep-on off reason=screen-gone");
}

/* returns false to exit the app */
static bool handle_input(App* app, const InputEvent* input) {
    /* Long Back, and the repeats that follow it, close the app from every screen. */
    if(input->key == InputKeyBack &&
       (input->type == InputTypeLong || input->type == InputTypeRepeat)) {
        app->exit_reason = input->type == InputTypeLong ? "long-back" : "held-back";
        return false;
    }
    bool repeat = input->type == InputTypeRepeat; /* held arrows keep moving; OK never repeats */
    if(input->type != InputTypeShort && !repeat) return true;
    if(repeat && input->key == InputKeyOk) return true;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(offline_screen(app)) { /* the disconnected notice: Back closes now */
        furi_mutex_release(app->mutex);
        if(input->key != InputKeyBack) return true;
        app->exit_reason = "back-on-disconnected";
        return false;
    }
    if(screen_check(app)) { /* the question or session under the key just went: the key does
                               nothing, so a Back meant for it never closes the app */
        furi_mutex_release(app->mutex);
        app_log(app, "key dropped: screen gone");
        return true;
    }
    if(app->toast_ticks &&
       !repeat) { /* the alert banner: OK goes to its session, Back closes it */
        int slot = app->toast_slot;
        app->toast_ticks = 0;
        if(input->key == InputKeyOk || input->key == InputKeyBack) {
            if(input->key == InputKeyOk && slot >= 0 && slot < MAX_SESSIONS &&
               app->model.sessions[slot].used) {
                app->detail = (uint8_t)slot;
                app->home_hold_ticks = 0;
                app->auto_home_ticks = 0;
                bool asking = app->model.ask.active && app->model.ask.sess == app->detail;
                app->screen = asking ? ScreenAsk : ScreenDetail;
                app->tab = TabFeed;
                reset_scroll(app);
                app_log(app, "banner open slot=%d", slot);
            }
            furi_mutex_release(app->mutex);
            return true;
        }
    }
    /* a reader's message closes on any key, and the key still does what it does */
    if(!repeat) app->hw_note_ticks = 0;
    /* opened by hand without a link: the app closes MANUAL_EXIT_TICKS after the last key, not
     * while the owner is still pressing them */
    if(!app->linked && !app->was_linked) app->offline_ticks = 0;
    Screen screen = app->screen;
    int count = session_count(&app->model);
    NotifyEvent test_ev = NotifyEvNone; /* Settings: play this event below, mutex released */
    char test_note[NOTIFY_SUMMARY_LEN];
    bool launch_request = false; /* Launch: ask for the templates below, mutex released */
    bool launch_start = false; /* Launch: send the confirmed template below */
    bool reply = false;
    int reply_index = -1;
    bool send_text = false; /* the confirmed canned message goes out below */
    bool pause = false; /* the confirmed Disconnect: op=pause goes out below, then the app ends */
    bool watch_backlight = false; /* the watch changed: set the backlight below, mutex released */
    bool browse_request = false; /* ask the computer for a folder page or a file, mutex released */
    bool browse_file = false;
    char browse_path[CWD_LEN + 1] = "";

    if(screen == ScreenAsk && app->model.ask.active) {
        Ask* a = &app->model.ask;
        switch(input->key) {
        case InputKeyUp:
            if(a->badge) break; /* a badge question has no options to move over */
            a->cursor = a->cursor ? a->cursor - 1 : a->n_opts - 1;
            break;
        case InputKeyDown:
            if(a->badge) break;
            a->cursor = (a->cursor + 1) % a->n_opts;
            break;
        case InputKeyLeft:
            scroll_by(app, -1);
            break;
        case InputKeyRight:
            scroll_by(app, 1);
            break;
        case InputKeyOk:
            if(a->badge) break; /* only the badge answers it; Back still dismisses */
            reply = true;
            reply_index = a->cursor;
            break;
        case InputKeyBack:
            reply = true;
            reply_index = -1;
            break;
        default:
            break;
        }
    } else if(
        screen == ScreenDetail && (app->tab == TabFiles || app->tab == TabDiff) &&
        browse_tab_key(app, input, &browse_request, &browse_file, browse_path)) {
        app->auto_home_ticks = 0; /* handled: a step inside the page */
    } else if(screen == ScreenDetail) {
        app->auto_home_ticks = 0;
        switch(input->key) {
        case InputKeyBack:
            app->screen = ScreenHome;
            app->home_slot = (int8_t)app->detail;
            app->home_hold_ticks = HOME_HOLD_TICKS;
            reset_scroll(app);
            if(app->watch) { /* leaving the session ends the watch */
                app->watch = false;
                watch_backlight = true;
            }
            break;
        case InputKeyUp:
            if(app->tab == TabQueue) {
                if(app->send_cursor) app->send_cursor--;
            } else {
                scroll_by(app, -1);
            }
            break;
        case InputKeyDown:
            if(app->tab == TabQueue) {
                if(app->send_cursor + 1u < app->canned.n) app->send_cursor++;
            } else {
                scroll_by(app, 1);
            }
            break;
        case InputKeyLeft:
        case InputKeyRight:
            if(!repeat) { /* one tab per press: a held arrow does not race through them */
                int step = input->key == InputKeyRight ? 1 : TabCount - 1;
                app->tab = (Tab)(((int)app->tab + step) % TabCount);
                reset_scroll(app);
                app_log(app, "tab %s slot=%u", tab_log_names[app->tab], (unsigned)app->detail);
                browse_tab_arrive(app, &browse_request, browse_path);
            }
            break;
        case InputKeyOk:
            if(app->tab == TabInfo) { /* keep screen on: stays here, lit, until Back */
                app->watch = !app->watch;
                watch_backlight = true;
                app_log(
                    app, "keep-on %s slot=%u", app->watch ? "on" : "off", (unsigned)app->detail);
            } else if(app->tab == TabQueue) {
                if(app->send_cursor < app->canned.n) app->screen = ScreenConfirm;
            } else if(app->model.ask.active && app->model.ask.sess == app->detail) {
                app->screen = ScreenAsk;
                reset_scroll(app);
            }
            break;
        default:
            break;
        }
    } else if(screen == ScreenConfirm) {
        if(input->key == InputKeyOk) {
            send_text = true; /* sent below, mutex released */
        } else if(input->key == InputKeyBack) {
            app->screen = ScreenDetail;
        }
    } else if(screen == ScreenNotice) {
        if(!repeat) app->screen = ScreenDetail; /* any key closes it */
    } else if(screen == ScreenSettings) {
        settings_input(app, input, repeat, &test_ev, &pause);
        if(test_ev != NotifyEvNone) { /* say what plays: the level and the masters decide */
            NotifyPlan plan = notify_plan(test_ev, &app->settings);
            notify_plan_summary(&plan, test_note, sizeof(test_note));
            settings_show_note(app, test_note);
        }
    } else if(screen == ScreenLaunch) {
        launch_input(app, input, repeat, &launch_request, &launch_start);
    } else { /* home */
        switch(input->key) {
        case InputKeyLeft:
            if(!repeat) open_settings(app);
            break;
        case InputKeyRight:
            if(!repeat) {
                open_launch(app);
                launch_request = true;
            }
            break;
        case InputKeyUp:
            home_select(app, home_cursor(app) - 1);
            break;
        case InputKeyDown:
            home_select(app, home_cursor(app) + 1);
            break;
        case InputKeyOk:
            if(count == 0 && app->home_extra == HomeSession) app->home_extra = HomeLaunch;
            if(app->home_extra == HomeSettings) {
                open_settings(app);
            } else if(app->home_extra == HomeLaunch) {
                open_launch(app);
                launch_request = true;
            } else {
                home_cursor(app); /* makes sure a session is selected */
                int slot = app->home_slot;
                if(slot < 0 || slot >= MAX_SESSIONS || !app->model.sessions[slot].used) break;
                app->detail = (uint8_t)slot;
                app->home_hold_ticks = 0;
                app->auto_home_ticks = 0;
                bool asking = app->model.ask.active && app->model.ask.sess == app->detail;
                app->screen = asking ? ScreenAsk : ScreenDetail;
                app->tab = TabFeed;
                reset_scroll(app);
            }
            break;
        case InputKeyBack:
            furi_mutex_release(app->mutex);
            app->exit_reason = "back-on-home";
            return false;
        default:
            break;
        }
    }
    if(app->screen == ScreenDetail && !browse_request)
        browse_tab_arrive(app, &browse_request, browse_path);
    bool watch = app->watch;
    furi_mutex_release(app->mutex);
    if(pause && send_pause(app)) { /* sent: out the way a long Back goes */
        app->exit_reason = "disconnect";
        return false;
    }
    if(reply) send_reply(app, reply_index);
    if(send_text) send_message(app);
    if(watch_backlight) {
        notification_message(
            app->notif,
            watch ? &sequence_display_backlight_enforce_on :
                    &sequence_display_backlight_enforce_auto);
    }
    if(browse_request) browse_send(app, browse_path, browse_file);
    if(test_ev != NotifyEvNone) {
        app->quiet_blinked = false; /* a test always plays, whatever blinked a moment ago */
        app_log(app, "settings test ev=%s", notify_event_name(test_ev));
        fire_notification(app, test_ev, -1);
    }
    if(launch_start) launch_send_start(app);
    if(launch_request) launch_send_list(app);
    return true;
}

/* One 500 ms tick, mutex held: heartbeat, body auto-roll, auto-home, offline countdown.
 * Returns false when the app should exit. */
static bool handle_tick(App* app) {
    bool running = true;
    app->spin = (app->spin + 1) & 3;
    if(app->home_hold_ticks) app->home_hold_ticks--;

    roll_tick(app); /* the selected row's name, or the Feed title */
    if(app->screen == ScreenNotice && app->notice_ticks && --app->notice_ticks == 0) {
        app->screen = ScreenDetail;
    }
    if(app->toast_ticks) app->toast_ticks--;
    if(app->hw_note_ticks) app->hw_note_ticks--;
    if(app->browse_wait) app->browse_wait--;
    if(app->linked && app->link_ticks < UINT32_MAX) app->link_ticks++;
    if(app->settings_note_ticks && --app->settings_note_ticks == 0) reset_roll(app);
    if(app->launch_wait) app->launch_wait--; /* at 0 without a list: "No answer" */
    if(app->screen == ScreenLaunch && app->launch_view == LaunchViewNotice) {
        if(app->launch_start_wait && --app->launch_start_wait == 0) {
            app->launch_title = "No answer";
            snprintf(
                app->launch_text,
                sizeof(app->launch_text),
                "The computer did not answer. It may still start.");
            app->launch_ticks = NOTICE_TICKS;
        } else if(app->launch_ticks && --app->launch_ticks == 0) {
            launch_notice_close(app);
        }
    }

    /* the question body rolls; the tabs move by hand (Feed follows the newest line by itself) */
    bool body_screen = app->screen == ScreenAsk;
    bool rolling = body_screen && app->body_lines > app->body_visible;
    if(rolling && app->scroll_auto) {
        uint8_t max_scroll = scroll_max(app->body_lines, app->body_visible);
        bool at_edge = app->scroll == 0 || app->scroll >= max_scroll;
        if(++app->scroll_ticks >= (at_edge ? SCROLL_HOLD_TICKS : SCROLL_STEP_TICKS)) {
            app->scroll_ticks = 0;
            app->scroll = app->scroll >= max_scroll ? 0 : app->scroll + 1;
        }
    }
    /* the detail screen goes home by itself a while after a message (the tabs do not roll, so
     * there is nothing to wait for; a key, or Keep screen on, stops it) */
    if(app->auto_home_ticks && app->screen == ScreenDetail && !app->watch) {
        if(--app->auto_home_ticks == 0) {
            app->home_slot = (int8_t)app->detail;
            app->screen = ScreenHome;
            reset_scroll(app);
        }
    }
    if(!app->linked && !app->was_linked && app->screen == ScreenSettings) {
        app->offline_ticks =
            0; /* opened by hand to change settings: no countdown while they show */
    } else if(!app->linked) {
        unsigned limit = app->was_linked ? offline_exit_ticks(app) : MANUAL_EXIT_TICKS;
        if(limit && app->offline_ticks < UINT16_MAX) app->offline_ticks++;
        if(limit && app->offline_ticks >= limit) {
            app->exit_reason = app->was_linked ? "link-lost-timeout" : "not-linked-timeout";
            running = false;
        }
    }
    return running;
}

int32_t agent_bridge_app(void* p) {
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->log_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    log_ring_init(&app->log);
    settings_defaults(&app->settings); /* until settings_load below has read the file */
    app->settings_saved = app->settings;
    app->storage = furi_record_open(RECORD_STORAGE);
    app->queue = furi_message_queue_alloc(32, sizeof(Event));
    app->gui = furi_record_open(RECORD_GUI);
    app->notif = furi_record_open(RECORD_NOTIFICATION);
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);
    app->timer = furi_timer_alloc(timer_callback, FuriTimerTypePeriodic, app);
    app->home_slot = -1;
    reset_scroll(app);

    const char* args = p;
    if(args && strncmp(args, "RPC ", 4) == 0) {
        uint32_t ctx = 0;
        if(sscanf(args, "RPC %lX", &ctx) == 1 && ctx) {
            app->rpc = (RpcAppSystem*)ctx;
            app->linked = true;
            app->was_linked = true;
            app_log(app, "start mode=rpc"); /* queued before the callback can queue anything */
            rpc_system_app_set_callback(app->rpc, rpc_callback, app);
            rpc_system_app_send_started(app->rpc);
        }
    }
    if(!app->linked) {
        if(args && args[0]) {
            app_log(app, "start mode=args args=%.32s", args);
        } else {
            app_log(app, "start mode=menu");
        }
    }
    /* after "started" went out, so a slow card never delays the computer; messages that arrive
     * meanwhile wait in the queue and are signalled with the loaded settings */
    settings_load(app);
    canned_load(app);
    log_flush(app, false);

    furi_timer_start(app->timer, furi_ms_to_ticks(TICK_MS));

    bool running = true;
    Event ev;
    while(running) {
        if(furi_message_queue_get(app->queue, &ev, FuriWaitForever) != FuriStatusOk) continue;
        if(app->force_exit) { /* a Back press was dropped; do not wait for the queue to drain */
            app->exit_reason = "held-back";
            break;
        }
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(app->exit_requested) running = false;
        furi_mutex_release(app->mutex);
        if(!running) {
            app->exit_reason = "app-exit-from-computer";
            break;
        }
        switch(ev.type) {
        case EvInput:
            running = handle_input(app, &ev.input);
            remind_sync(app); /* an answer closes the question */
            view_port_update(app->view_port);
            break;
        case EvMessage: {
            const MsgInfo* msg = &ev.msg;
            log_message_event(app, msg);
            if(msg->reject) { /* nothing to show: a redraw at most */
                view_port_update(app->view_port);
                break;
            }
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            if(msg->launch) { /* an answer for the Launch screen: nothing else moves */
                const LaunchResult* r = &app->model.launched;
                if(msg->launch == LaunchMsgList) {
                    app->launch_wait = 0;
                    app->launch_have = true;
                    if(app->launch_cursor >= app->model.launches.n) app->launch_cursor = 0;
                } else if(app->screen == ScreenLaunch) { /* the result of a start, as a notice */
                    app->launch_view = LaunchViewNotice;
                    app->launch_title = r->ok ? "Started" : "Not started";
                    snprintf(
                        app->launch_text,
                        sizeof(app->launch_text),
                        "%s%s%s",
                        r->name,
                        r->name[0] && r->note[0] ? ": " : "",
                        r->note);
                    app->launch_start_wait = 0;
                    app->launch_ticks = NOTICE_TICKS;
                }
                reset_roll(app);
                furi_mutex_release(app->mutex);
                view_port_update(app->view_port);
                break;
            }
            if(msg->hw) { /* what a tag or a remote key did: a notice, no screen change */
                furi_mutex_release(app->mutex);
                hw_result(app, msg->hw);
                remind_sync(app); /* an accepted badge closed the question */
                view_port_update(app->view_port);
                break;
            }
            if(msg->browse) { /* a page for the browser: nothing else moves */
                app->browse_wait = 0;
                app->browse_cursor = 0;
                reset_scroll(app);
                furi_mutex_release(app->mutex);
                view_port_update(app->view_port);
                break;
            }
            /* a later message may have removed the session since: nothing left to show then */
            int slot = msg->slot;
            if(slot >= MAX_SESSIONS || (slot >= 0 && !app->model.sessions[slot].used)) slot = -1;
            bool quiet = msg->quiet && !app->model.ask.active;
            /* Settings and Launch stay open (the rows still update) unless this message asked a
             * question */
            bool stay = (app->screen == ScreenSettings || app->screen == ScreenLaunch) &&
                        !msg->asked;
            /* Back just landed on the list: keep it there so the next Back can close the app.
             * A question still takes the screen. */
            bool hold_home = app->home_hold_ticks && !msg->asked;
            /* the body on screen is new when the screen moves, or when its session got the message
             * while its Feed tab shows (another tab keeps its place; the next draw clamps it). On the
             * list a quiet update changes a row, not the rolling name: nothing restarts. */
            bool now_shown = app->screen == ScreenDetail && slot == app->detail &&
                             app->tab == TabFeed;
            /* a loud message may take the screen when it asks a question, when its session is the
             * one on screen, or when the Open alerts setting allows it from where the owner is:
             * someone reading another session's answer is not pulled away by it */
            bool same_session = app->screen == ScreenDetail && slot == app->detail;
            bool may_open = msg->asked || same_session ||
                            settings_open_on(&app->settings, app->screen == ScreenHome);
            if(slot >= 0 && !stay && !hold_home && (!quiet || now_shown) && (quiet || may_open)) {
                reset_scroll(app);
            }
            if(slot >= 0 && !quiet && !stay && !hold_home && may_open) {
                if(app->screen == ScreenSettings)
                    app->settings_save_due = true; /* left by the question */
                app->tab = TabFeed;
                if(app->model.ask.active) {
                    app->screen = ScreenAsk;
                    app->detail = app->model.ask.sess;
                } else {
                    app->screen = ScreenDetail;
                    app->detail = slot;
                    app->auto_home_ticks = AUTO_HOME_TICKS;
                }
            }
            furi_mutex_release(app->mutex);
            /* signalled for what the message was, even if its row is already gone */
            if(msg->slot >= 0) {
                fire_notification(
                    app,
                    notify_event_for(msg->state, msg->quiet, msg->asked, (MsgEv)msg->kind),
                    msg->slot);
            }
            if(msg->asked) { /* a new question: the reminder starts over */
                app->remind_ticks = 0;
                app->remind_count = 0;
            }
            remind_sync(app);
            view_port_update(app->view_port);
            break;
        }
        case EvOffline:
            app_log(app, "link closed ask_dropped=%d", ev.msg.flag);
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->offline_ticks = 0;
            app->model.ask.active = false;
            furi_mutex_release(app->mutex);
            fire_notification(app, NotifyEvLinkLost, -1);
            remind_sync(app); /* the question went with the link */
            view_port_update(app->view_port);
            break;
        case EvExit:
            app_log(app, "app exit requested by the computer");
            app->exit_reason = "app-exit-from-computer";
            running = false;
            break;
        case EvIr:
            hw_submit_ir(app, &ev.ir);
            break;
        case EvHw:
            hw_event(app, &ev.hw);
            view_port_update(app->view_port);
            break;
        case EvTick:
            app->tick_pending = false;
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            running = handle_tick(app);
            furi_mutex_release(app->mutex);
            remind_tick(app);
            remind_sync(app);
            view_port_update(app->view_port);
            break;
        }
        if(app->settings_save_due) settings_save(app);
        if(app->launch_refresh_due) launch_send_list(app);
        watch_sync(app);
        hw_sync(app); /* the screen or a setting may have changed what the readers should do */
        log_flush(app, false);
    }

    furi_timer_stop(app->timer);
    furi_timer_free(app->timer);
    /* every way out comes through here: the readers are stopped and freed before anything they
     * post to or lock goes away */
    hw_stop(app);
    /* The link goes first, before the slow card writes below. A SessionClose arriving now waits
     * in its callback for the hold, so the session cannot be freed under these two calls; the
     * callback is cleared before "exited" goes out (CONTRIBUTING.md). */
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    RpcAppSystem* rpc = rpc_hold(app);
    app->rpc = NULL;
    furi_mutex_release(app->mutex);
    if(rpc) {
        rpc_system_app_set_callback(rpc, NULL, NULL);
        rpc_system_app_send_exited(rpc);
    }
    rpc_release_send(app, rpc, NULL, 0, false);
    /* A callback the firmware started before the clear may not have reached its first line yet:
     * give it a moment, then wait until no callback runs (none waits for this thread), as the
     * callback touches the mutex, the queue and the model freed below. */
    furi_delay_ms(5);
    for(int i = 0; i < 2000 && __atomic_load_n(&app->cb_active, __ATOMIC_SEQ_CST); i++)
        furi_delay_ms(1);
    remind_blink_stop(app); /* never leave the LED blinking behind */
    if(app->watch) notification_message(app->notif, &sequence_display_backlight_enforce_auto);
    settings_save(app); /* toggles changed but not saved yet (exit from the Settings screen) */
    /* free=: the heap left with the app still loaded; it shows a Flipper that is running out of memory */
    app_log(
        app,
        "exit reason=%s free=%u",
        app->exit_reason ? app->exit_reason : "unknown",
        (unsigned)memmgr_get_free_heap());
    log_flush(app, true);
    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_STORAGE);
    furi_message_queue_free(app->queue);
    furi_mutex_free(app->log_mutex);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
