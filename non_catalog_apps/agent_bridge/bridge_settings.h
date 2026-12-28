/* bridge_settings: the firmware-independent part of the app's settings and notification policy.
 *
 * The owner's settings live in settings.txt in the app's data folder as key=value lines
 * (settings_parse reads them tolerantly, settings_format writes them):
 *   - four master toggles: sound, vibro, led, wake;
 *   - the General choices: the order of the home list, what the app does when the computer link
 *     drops, when an alert opens its session, the alert banner, and the two readers (NFC, IR
 *     remote), both off unless the owner turns them on;
 *   - one level per event (off, light, buzz, light+buzz, all): how much the device does when a
 *     question arrives, a turn ends, a tool runs, a subagent starts, ...
 *   - the question reminder: how often the device buzzes again while a question waits, how many
 *     times, how long the LED keeps blinking, and in which colour.
 * The Settings screen opens on a short list (settings_top_*): a Profile row, the Silence
 * switch (no sound and no buzz, whatever the profile says), the three groups (General, Alerts,
 * Question reminder), About and Reset. A profile (Loud, Normal, Quiet, Silent) is
 * a preset of the four masters and every event level; it is not stored: settings_profile compares
 * the values with the presets and says Custom when none matches, so it cannot go stale and the
 * file format has no key for it. Every row has a one-line description (settings_desc,
 * settings_group_desc, settings_profile_desc) kept in the same tables as its label.
 * What the device does for an event is one table, policy[], holding the most that event may do
 * (LED colour and blink pattern, vibration, sound, backlight); notify_plan cuts it down to the
 * event's level and the master toggles. The app turns a plan into firmware notification sequences
 * in one place (fire_notification in agent_bridge.c). No furi dependency, so the host tests build
 * it too (see tests/run.sh).
 *
 * Every default is in settings_defaults (the Normal profile) and the events table; the app has no
 * other copy of them.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bridge_msg.h" /* State, SessionOrder, MsgEv */

/* The app's version, shown on Settings > About. It has one home: `fap_version` in
 * application.fam. ufbt passes it as FAP_VERSION; tests/run.sh passes the same. */
#ifndef FAP_VERSION
#error "FAP_VERSION is not set: build with ufbt or with fap/tests/run.sh"
#endif
#define APP_VERSION FAP_VERSION

/* ---------- events ------------------------------------------------------------------- */

/* What happened, as far as notifications care. The order is the order of the Settings rows. */
typedef enum {
    NotifyEvNone, /* nothing to signal (a removal, no session) */
    NotifyEvQuestion, /* a message asked a question */
    NotifyEvDone, /* state done: the turn ended */
    NotifyEvFailed, /* state failed */
    NotifyEvAttention, /* state idle, not quiet: "Needs you", "No answer", a note */
    NotifyEvUpdate, /* state running, not quiet: an agent's own flipper_notify */
    NotifyEvTool, /* ev=tool: a tool call (the activity feed) */
    NotifyEvTask, /* ev=task: a new prompt */
    NotifyEvSubagent, /* ev=subagent: a subagent started */
    NotifyEvSubagentDone, /* ev=subagent_done: a subagent finished */
    NotifyEvSession, /* ev=session: a session opened */
    NotifyEvLinkLost, /* the computer link dropped */
    NotifyEvQuiet, /* any other quiet update: a replay, a stats refresh; never configurable */
    NotifyEvCount,
} NotifyEvent;

#define NOTIFY_EV_FIRST    NotifyEvQuestion /* the configurable events are [FIRST, LAST] */
#define NOTIFY_EV_LAST     NotifyEvLinkLost
#define NOTIFY_EV_SETTINGS (NOTIFY_EV_LAST - NOTIFY_EV_FIRST + 1)

/* ---------- settings ----------------------------------------------------------------- */

#define SETTINGS_TOGGLES 4 /* sound, vibro, led, wake */
#define SETTINGS_GENERAL_CHOICES \
    8 /* sort, link_lost, open_on, banner, nfc, ir_remote, night, silent */
#define SETTINGS_REMINDER 4 /* remind_every, remind_max, remind_light, remind_led */
#define SETTINGS_COUNT \
    (SETTINGS_TOGGLES + SETTINGS_GENERAL_CHOICES + NOTIFY_EV_SETTINGS + SETTINGS_REMINDER)
#define SETTINGS_TEXT_MAX    640 /* settings_format always fits in this (incl. NUL) */
#define SETTINGS_FILE_MAX    1024 /* the app reads at most this much of settings.txt */
#define SETTINGS_DESC_LEN    480 /* settings_describe needs at most this much (incl. NUL) */
#define NOTIFY_DESC_LEN      88 /* notify_plan_describe needs at most this much (incl. NUL) */
#define SETTINGS_HELP_MAX    32 /* the longest row description, in characters */
#define SETTINGS_SUMMARY_LEN 16 /* settings_group_summary needs at most this much (incl. NUL) */
#define NOTIFY_SUMMARY_LEN   32 /* notify_plan_summary needs at most this much (incl. NUL) */

/* Order of the home list (the `sort` setting). */
typedef enum {
    SortNewest, /* the most recently updated session first */
    SortActive, /* sessions that need you, then working, idle, failed, done; newest first within */
    SortCount,
} SortMode;

/* What the app does after the computer link drops (the `link_lost` setting). */
typedef enum {
    LinkLost10s, /* close after 10 s */
    LinkLost30s, /* close after 30 s */
    LinkLost2m, /* close after 2 min */
    LinkLostStay, /* stay open until Back */
    LinkLostCount,
} LinkLostMode;

/* When a loud message (done, failed, needs you, update) opens its session's screen by itself (the
 * `open_on` setting). A question always takes the screen: it waits for an answer. */
typedef enum {
    OpenAlways, /* every loud message opens its session, wherever the owner is */
    OpenFromHome, /* only while the home list is on screen; never over something being read */
    OpenNever, /* the row updates, the screen stays */
    OpenCount,
} OpenMode;

/* When the alert banner (the event's name and session at the top of the screen for a few
 * seconds, OK jumps to the session) appears (the `banner` setting). */
typedef enum {
    BannerOff,
    BannerBuzz, /* for events that vibrate or sound: the ones that made the owner look */
    BannerAll, /* for every event that lights, buzzes or sounds */
    BannerCount,
} BannerMode;

/* The question reminder (the remind_* settings). Every value is a choice; the seconds are in
 * remind_every_seconds / remind_light_seconds. */
typedef enum {
    RemindOff,
    Remind1m,
    Remind2m,
    Remind5m,
    RemindEveryCount,
} RemindEvery;

typedef enum {
    RemindMax1,
    RemindMax2,
    RemindMax3,
    RemindMax5,
    RemindMaxCount,
} RemindMax;

typedef enum {
    RemindLightOff,
    RemindLight1m,
    RemindLight2m,
    RemindLight5m,
    RemindLightAlways, /* until the question is answered */
    RemindLightCount,
} RemindLight;

/* Groups of the Settings screen, in order. */
typedef enum {
    GroupGeneral, /* the masters, the list order, link lost */
    GroupAlerts, /* one level per event */
    GroupReminder, /* the question reminder */
    GroupCount,
} SettingGroup;

/* Rows of the first Settings page, in order. */
typedef enum {
    TopProfile, /* the preset: Left/Right pick one */
    TopSilence, /* the silent switch: OK/Left/Right flip it */
    TopGeneral,
    TopAlerts,
    TopReminder,
    TopAbout, /* link state, sessions, version */
    TopReset, /* every setting back to its default, after a confirmation */
    TopCount,
} SettingsTop;

/* A preset of the four masters and every event level. Normal is what settings_defaults gives. */
typedef enum {
    ProfileLoud, /* sound for nearly every event */
    ProfileNormal, /* the defaults */
    ProfileQuiet, /* no sound; vibration for what needs the owner */
    ProfileSilent, /* the LED only, for what needs the owner */
    ProfileCount,
    ProfileCustom = ProfileCount, /* the values match no preset; never applied, only reported */
} Profile;

/* How much the device does for an event (one per event; see policy[] for what "all" is). */
typedef enum {
    LevelOff, /* nothing */
    LevelLight, /* the LED only */
    LevelBuzz, /* vibration only */
    LevelLightBuzz, /* LED and vibration */
    LevelAll, /* LED, vibration, sound and (a question) the backlight */
    LevelCount,
} NotifyLevel;

typedef struct {
    bool sound; /* master: sounds at all */
    bool vibro; /* master: vibration at all */
    bool led; /* master: LED blinks at all */
    bool wake; /* master: a question may turn the backlight on */
    uint8_t sort; /* SortMode */
    uint8_t link_lost; /* LinkLostMode */
    uint8_t open_on; /* OpenMode */
    uint8_t banner; /* BannerMode */
    bool nfc; /* read NFC tags (home list, Launch, a badge question); off: the chip is never powered */
    bool ir_remote; /* the infrared receiver runs while the app is open; off: it never starts */
    bool night; /* night mode: no sound for any event; light and buzz are unchanged */
    bool silent; /* Silence: no sound and no buzz for any event; the LED and the screen are unchanged */
    uint8_t level[NOTIFY_EV_SETTINGS]; /* NotifyLevel per event, index ev - NOTIFY_EV_FIRST */
    uint8_t remind_every; /* RemindEvery: buzz again while a question waits */
    uint8_t remind_max; /* RemindMax: how many reminders at most */
    uint8_t remind_light; /* RemindLight: how long the LED keeps blinking */
    uint8_t remind_led; /* NotifyLed (never NotifyLedNone): the blink colour */
} BridgeSettings;

/* Index of each setting in the accessors below: the toggles, the two choices, then one row per
 * configurable event in NotifyEvent order (SettingEvent + ev - NOTIFY_EV_FIRST). */
typedef enum {
    SettingSound,
    SettingVibro,
    SettingLed,
    SettingWake,
    SettingSort,
    SettingLinkLost,
    SettingOpenOn,
    SettingBanner,
    SettingNfc,
    SettingIrRemote,
    SettingNight,
    SettingSilent, /* not in a group: the Silence row of the first Settings page */
    SettingEvent, /* the first event row; the reminder rows follow the events */
    SettingRemindEvery = SettingEvent + NOTIFY_EV_SETTINGS,
    SettingRemindMax,
    SettingRemindLight,
    SettingRemindLed,
} SettingIndex;

/* Masters on and the event levels of the Normal profile; newest first; close 30 s after the link
 * drops; open alerts from home; banner for what buzzes; NFC and IR remote off; reminder every
 * 2 min, 3 times, 5 min of yellow blinking. */
void settings_defaults(BridgeSettings* s);
bool settings_equal(const BridgeSettings* a, const BridgeSettings* b);

/* The file key ("sound", ..., "sort", "link_lost", "ev_question", "ev_tool", ...) and the screen
 * label of setting i; "" for an index out of range. */
const char* settings_key(unsigned i);
const char* settings_label(unsigned i);
/* One line saying what setting i does, for the Settings screen's help line: never empty for a
 * setting, at most SETTINGS_HELP_MAX characters; "" out of range. */
const char* settings_desc(unsigned i);
/* How many values setting i takes: 2 for a toggle, SortCount, LinkLostCount, LevelCount; 0 out
 * of range. */
unsigned settings_choices(unsigned i);
/* The value of setting i: 0/1 for a toggle, the choice index otherwise; 0 out of range or NULL. */
unsigned settings_get(const BridgeSettings* s, unsigned i);
/* Set setting i; a toggle takes any non-zero as on. A value past settings_choices(i), an index out
 * of range or NULL changes nothing. */
void settings_set(BridgeSettings* s, unsigned i, unsigned value);
/* Step setting i to its next value, wrapping: a toggle flips, a choice advances. */
void settings_next(BridgeSettings* s, unsigned i);
/* The file word ("on"/"off", "newest", "stay", "light+buzz", ...) and the screen label ("on",
 * "Newest first", "stay open", "light + buzz", ...) of value v of setting i; "" out of range. */
const char* settings_value_word(unsigned i, unsigned v);
const char* settings_value_label(unsigned i, unsigned v);

/* The list order the `sort` setting asks for (OrderNewest for NULL or a bad value). */
SessionOrder settings_order(const BridgeSettings* s);
/* Seconds the app waits after the link drops before closing; 0 = stay open. 30 for NULL or a bad value. */
unsigned settings_link_lost_seconds(const BridgeSettings* s);
/* Whether a loud message may open its session's screen now: on_home says the home list is on
 * screen. A question is not asked here; it always may. OpenFromHome for NULL or a bad value. */
bool settings_open_on(const BridgeSettings* s, bool on_home);
/* Whether the alert banner shows for an event: loud says the event vibrates or sounds. BannerBuzz
 * for NULL or a bad value. */
bool settings_banner_shows(const BridgeSettings* s, bool loud);
/* Whether the owner turned a reader on (false for NULL): the NFC reader, the infrared receiver.
 * Neither is part of a profile. */
bool settings_nfc(const BridgeSettings* s);
bool settings_ir_remote(const BridgeSettings* s);
/* The level of a configurable event (LevelOff for any other event, NULL or a stray byte). */
NotifyLevel settings_level(const BridgeSettings* s, NotifyEvent ev);
/* The setting row of a configurable event, or -1. */
int settings_event_index(NotifyEvent ev);
/* The question reminder: seconds between reminder buzzes (0 = off), how many at most, seconds the
 * LED keeps blinking (0 = off, UINT32_MAX = until answered) and its colour. Defaults for NULL. */
unsigned remind_every_seconds(const BridgeSettings* s);
unsigned remind_max_count(const BridgeSettings* s);
uint32_t remind_light_seconds(const BridgeSettings* s);
/* remind_led (the blink colour) is declared with the policy types below. */
/* The Settings groups: label, first setting index and count of group g; "" / 0 out of range. */
const char* settings_group_label(unsigned g);
const char* settings_group_desc(unsigned g);
unsigned settings_group_first(unsigned g);
unsigned settings_group_count(unsigned g);
/* What group g is set to, short enough for the right of its row: General "all on" / "no sound" /
 * "2 outputs off" (the masters), Alerts the profile its levels match ("Normal", "Custom"),
 * Question reminder "2m x3" / "blink only" / "off". All or nothing like settings_format: returns
 * the length, or 0 with out "" for a bad group, NULL or a cap too small. SETTINGS_SUMMARY_LEN
 * always fits. */
size_t settings_group_summary(const BridgeSettings* s, unsigned g, char* out, size_t cap);

/* Action rows: after its settings, a group's page may end with rows that do something instead of
 * holding a value. They have no file key and nothing of them is saved. General ends with
 * Disconnect: OK opens its confirmation, whose OK has the computer drop the link and stay away
 * until `flipper-bridge connect`, and closes the app. */
typedef enum {
    ActionNone, /* a setting row, or out of range */
    ActionDisconnect,
    ActionCount,
} SettingsAction;

/* The texts of an action: its row (label, help line) and its confirmation (title, two lines). */
typedef enum {
    ActionLabel,
    ActionDesc,
    ActionTitle,
    ActionLine1,
    ActionLine2,
    ActionTextCount,
} ActionText;

/* Rows of group g's page: its settings, then its actions; 0 out of range. */
unsigned settings_group_rows(unsigned g);
/* The action of row r of group g's page, ActionNone for a setting row or out of range. */
SettingsAction settings_group_action(unsigned g, unsigned r);
/* Text t of action a; "" for ActionNone or out of range. */
const char* settings_action_text(SettingsAction a, ActionText t);

/* The first Settings page: the label and description of row r (SettingsTop), and the group it
 * opens (-1 for the rows that are not a group). "" / -1 out of range. The Profile row's
 * description is the current profile's (settings_profile_desc). */
const char* settings_top_label(unsigned r);
const char* settings_top_desc(unsigned r);
int settings_top_group(unsigned r);

/* Profiles. settings_profile: the preset whose masters and event levels s holds, else
 * ProfileCustom (also for NULL). settings_alerts_profile: the same by the event levels alone.
 * settings_apply_profile sets the masters and every event level of preset p and nothing else;
 * ProfileCustom or a bad p changes nothing. settings_copy_profile copies those same fields from
 * src (how the app puts the owner's own mix back). */
Profile settings_profile(const BridgeSettings* s);
Profile settings_alerts_profile(const BridgeSettings* s);
void settings_apply_profile(BridgeSettings* s, Profile p);
void settings_copy_profile(BridgeSettings* dst, const BridgeSettings* src);
/* "Loud", ..., "Custom" and one line about it; "" for a bad p. */
const char* settings_profile_label(Profile p);
const char* settings_profile_desc(Profile p);
/* The profile one step from cur (dir > 0 forward, else back), wrapping over the presets; Custom is
 * one more stop after the last preset only when has_custom (the app still holds the owner's own
 * mix). From Custom without has_custom: forward to the first preset, back to the last. */
Profile settings_profile_step(Profile cur, int dir, bool has_custom);

/* Parse len bytes of settings text (not necessarily NUL-terminated) into *s, starting from the
 * defaults. One key=value per line; spaces, tabs and CR around keys and values are ignored, and
 * keys and values are case-insensitive. Toggle values: 1/on/true/yes and 0/off/false/no; a choice
 * takes one of its words. Blank lines, lines starting with '#' or ';', lines without '=', unknown
 * keys and bad values are skipped (a bad value keeps what the setting had); the last good line for a
 * key wins. NULL text reads as empty. Returns the number of lines applied. */
unsigned settings_parse(const char* text, size_t len, BridgeSettings* s);

/* The length of text up to and including its last '\n' (0 when it has none): what is left of a
 * read that filled its buffer once a line cut in two is dropped. */
size_t settings_whole_lines(const char* text, size_t len);

/* Write the settings file: a comment line, then "key=word" per setting, each ending in '\n'. All
 * or nothing: returns the length without the NUL, or 0 (out set to "" when cap > 0) if cap is too
 * small. SETTINGS_TEXT_MAX always fits. */
size_t settings_format(const BridgeSettings* s, char* out, size_t cap);

/* One line for the log: "sound=on vibro=on led=on wake=on sort=newest link_lost=30s
 * ev_question=all ...". Cut to cap - 1; returns the length written. */
size_t settings_describe(const BridgeSettings* s, char* out, size_t cap);

/* ---------- notification policy ------------------------------------------------------ */

typedef enum {
    NotifyLedNone,
    NotifyLedMagenta,
    NotifyLedGreen,
    NotifyLedRed,
    NotifyLedYellow,
    NotifyLedBlue,
    NotifyLedCyan,
    NotifyLedWhite,
    NotifyLedCount,
} NotifyLed;

typedef enum {
    NotifyBlinkNone,
    NotifyBlinkShort, /* 100 ms */
    NotifyBlinkDouble, /* 100 ms, pause, 100 ms */
    NotifyBlinkLong, /* 500 ms */
    NotifyBlinkCount,
} NotifyBlink;

typedef enum {
    NotifyVibroNone,
    NotifyVibroSingle, /* 100 ms */
    NotifyVibroDouble, /* 100 ms, pause, 100 ms */
    NotifyVibroLong, /* 300 ms */
    NotifyVibroCount,
} NotifyVibro;

typedef enum {
    NotifySoundNone,
    NotifySoundSuccess, /* rising four notes: the turn ended well */
    NotifySoundError, /* two low notes: something failed */
    NotifySoundChime, /* three notes up: a question waits */
    NotifySoundWarn, /* one longer note: needs you */
    NotifySoundTick, /* one very short high note: a tool call */
    NotifySoundBlipUp, /* two short notes up: a subagent started */
    NotifySoundBlipDown, /* two short notes down: a subagent finished */
    NotifySoundNote, /* one short mid note: a new task */
    NotifySoundChirp, /* a quick rising chirp: a session opened */
    NotifySoundCount,
} NotifySound;

/* The effects to run for one event: one LED colour with its blink pattern, one vibration, one
 * sound, and whether to turn the backlight on. */
typedef struct {
    NotifyLed led;
    NotifyBlink blink;
    NotifyVibro vibro;
    NotifySound sound;
    bool wake;
} NotifyPlan;

/* The event a received message makes: asked (this message opened the active question) wins, then
 * the message's ev key (tool, task, subagent, ...), then quiet, then the session's state. */
NotifyEvent notify_event_for(State state, bool quiet, bool asked, MsgEv kind);

/* The reminder's blink colour (never NotifyLedNone; yellow by default). */
NotifyLed remind_led(const BridgeSettings* s);

/* The policy row for ev cut down to the event's level and the master toggles. NULL settings
 * means the defaults; an event out of range gives an empty plan. */
NotifyPlan notify_plan(NotifyEvent ev, const BridgeSettings* s);
bool notify_plan_empty(const NotifyPlan* p);

/* Log names; "?" out of range. */
const char* notify_event_name(NotifyEvent ev);
/* The event's name for the screen ("Question", "Subagent start", ...); "" for none/quiet or out of range. */
const char* notify_event_label(NotifyEvent ev);
const char* notify_led_name(NotifyLed led);
const char* notify_blink_name(NotifyBlink blink);
const char* notify_vibro_name(NotifyVibro vibro);
const char* notify_sound_name(NotifySound sound);
const char* notify_level_name(NotifyLevel level);

/* What a plan does, for the screen after a test: "green, buzz, sound", "magenta, buzz, sound,
 * wake", "nothing: it is off". Cut to cap - 1; returns the length written. NOTIFY_SUMMARY_LEN
 * always fits. */
size_t notify_plan_summary(const NotifyPlan* p, char* out, size_t cap);

/* One line for the log: "ev=done led=green:short vibro=single sound=success wake=0". Cut to
 * cap - 1; returns the length written. */
size_t notify_plan_describe(NotifyEvent ev, const NotifyPlan* p, char* out, size_t cap);
