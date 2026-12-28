/* bridge_settings: settings file and notification policy, no furi dependency. See bridge_settings.h. */
#include "bridge_settings.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SETTINGS_HEADER "# Agent Bridge settings"

/* ---------- events ------------------------------------------------------------------- */

typedef struct {
    const char* name; /* log name */
    const char* key; /* settings file key */
    const char* label; /* Settings screen label */
    const char* desc; /* Settings screen help line */
    NotifyPlan most; /* the most the event may do (level all, masters on) */
} EventRow;

#define EV(name_, key_, label_, desc_, led_, blink_, vibro_, sound_, wake_) \
    {                                                                       \
        name_, key_, label_, desc_, {                                       \
            led_, blink_, vibro_, sound_, wake_                             \
        }                                                                   \
    }

static const EventRow events[NotifyEvCount] = {
    [NotifyEvNone] =
        EV("none",
           "",
           "",
           "",
           NotifyLedNone,
           NotifyBlinkNone,
           NotifyVibroNone,
           NotifySoundNone,
           false),
    [NotifyEvQuestion] =
        EV("question",
           "ev_question",
           "Question",
           "An agent asks and waits",
           NotifyLedMagenta,
           NotifyBlinkDouble,
           NotifyVibroDouble,
           NotifySoundChime,
           true),
    [NotifyEvDone] =
        EV("done",
           "ev_done",
           "Done",
           "A turn ended",
           NotifyLedGreen,
           NotifyBlinkShort,
           NotifyVibroSingle,
           NotifySoundSuccess,
           false),
    [NotifyEvFailed] =
        EV("failed",
           "ev_failed",
           "Failed",
           "A turn failed",
           NotifyLedRed,
           NotifyBlinkLong,
           NotifyVibroLong,
           NotifySoundError,
           false),
    [NotifyEvAttention] =
        EV("attention",
           "ev_attention",
           "Needs you",
           "A prompt or note needs you",
           NotifyLedYellow,
           NotifyBlinkDouble,
           NotifyVibroSingle,
           NotifySoundWarn,
           false),
    [NotifyEvUpdate] =
        EV("update",
           "ev_update",
           "Update",
           "A note from a working agent",
           NotifyLedBlue,
           NotifyBlinkShort,
           NotifyVibroSingle,
           NotifySoundTick,
           false),
    [NotifyEvTool] =
        EV("tool",
           "ev_tool",
           "Tool call",
           "A tool runs (once a second)",
           NotifyLedCyan,
           NotifyBlinkShort,
           NotifyVibroSingle,
           NotifySoundTick,
           false),
    [NotifyEvTask] =
        EV("task",
           "ev_task",
           "New task",
           "A new prompt was sent",
           NotifyLedWhite,
           NotifyBlinkShort,
           NotifyVibroSingle,
           NotifySoundNote,
           false),
    [NotifyEvSubagent] =
        EV("subagent",
           "ev_subagent",
           "Subagent start",
           "A subagent started",
           NotifyLedBlue,
           NotifyBlinkDouble,
           NotifyVibroSingle,
           NotifySoundBlipUp,
           false),
    [NotifyEvSubagentDone] =
        EV("subagent_done",
           "ev_subagent_done",
           "Subagent done",
           "A subagent finished",
           NotifyLedCyan,
           NotifyBlinkDouble,
           NotifyVibroSingle,
           NotifySoundBlipDown,
           false),
    [NotifyEvSession] =
        EV("session",
           "ev_session",
           "Session open",
           "An agent session opened",
           NotifyLedWhite,
           NotifyBlinkDouble,
           NotifyVibroSingle,
           NotifySoundChirp,
           false),
    [NotifyEvLinkLost] =
        EV("link-lost",
           "ev_link_lost",
           "Link lost",
           "The computer link dropped",
           NotifyLedRed,
           NotifyBlinkDouble,
           NotifyVibroLong,
           NotifySoundWarn,
           false),
    [NotifyEvQuiet] =
        EV("quiet",
           "",
           "",
           "",
           NotifyLedNone,
           NotifyBlinkNone,
           NotifyVibroNone,
           NotifySoundNone,
           false),
};

int settings_event_index(NotifyEvent ev) {
    if((unsigned)ev < NOTIFY_EV_FIRST || (unsigned)ev > NOTIFY_EV_LAST) return -1;
    return (int)(SettingEvent + ((unsigned)ev - NOTIFY_EV_FIRST));
}

/* ---------- settings ----------------------------------------------------------------- */

/* One value of a choice setting: the word in the file and the label on the screen. */
typedef struct {
    const char* word;
    const char* label;
} Choice;

static const Choice toggle_choices[] = {{"off", "off"}, {"on", "on"}};
static const Choice sort_choices[SortCount] = {
    [SortNewest] = {"newest", "Newest first"},
    [SortActive] = {"active", "Active first"},
};
static const Choice link_lost_choices[LinkLostCount] = {
    [LinkLost10s] = {"10s", "close 10 s"},
    [LinkLost30s] = {"30s", "close 30 s"},
    [LinkLost2m] = {"2m", "close 2 min"},
    [LinkLostStay] = {"stay", "stay open"},
};
static const Choice level_choices[LevelCount] = {
    [LevelOff] = {"off", "off"},
    [LevelLight] = {"light", "light"},
    [LevelBuzz] = {"buzz", "buzz"},
    [LevelLightBuzz] = {"light+buzz", "light+buzz"},
    [LevelAll] = {"all", "all"},
};
static const Choice open_choices[OpenCount] = {
    [OpenAlways] = {"always", "always"},
    [OpenFromHome] = {"home", "from home"},
    [OpenNever] = {"never", "never"},
};
static const Choice banner_choices[BannerCount] = {
    [BannerOff] = {"off", "off"},
    [BannerBuzz] = {"buzz", "buzz+sound"},
    [BannerAll] = {"all", "all"},
};
static const Choice remind_every_choices[RemindEveryCount] = {
    [RemindOff] = {"off", "off"},
    [Remind1m] = {"1m", "every 1 min"},
    [Remind2m] = {"2m", "every 2 min"},
    [Remind5m] = {"5m", "every 5 min"},
};
static const unsigned remind_every_s[RemindEveryCount] = {0, 60, 120, 300};
static const Choice remind_max_choices[RemindMaxCount] = {
    [RemindMax1] = {"1", "1"},
    [RemindMax2] = {"2", "2"},
    [RemindMax3] = {"3", "3"},
    [RemindMax5] = {"5", "5"},
};
static const unsigned remind_max_n[RemindMaxCount] = {1, 2, 3, 5};
static const Choice remind_light_choices[RemindLightCount] = {
    [RemindLightOff] = {"off", "off"},
    [RemindLight1m] = {"1m", "1 min"},
    [RemindLight2m] = {"2m", "2 min"},
    [RemindLight5m] = {"5m", "5 min"},
    [RemindLightAlways] = {"always", "until answered"},
};
static const uint32_t remind_light_s[RemindLightCount] = {0, 60, 120, 300, UINT32_MAX};
/* the LED colours a user may pick for the reminder (the words match notify_led_name) */
static const Choice led_choices[NotifyLedCount] = {
    [NotifyLedNone] = {"none", "none"},
    [NotifyLedMagenta] = {"magenta", "magenta"},
    [NotifyLedGreen] = {"green", "green"},
    [NotifyLedRed] = {"red", "red"},
    [NotifyLedYellow] = {"yellow", "yellow"},
    [NotifyLedBlue] = {"blue", "blue"},
    [NotifyLedCyan] = {"cyan", "cyan"},
    [NotifyLedWhite] = {"white", "white"},
};
static const unsigned link_lost_seconds[LinkLostCount] = {
    [LinkLost10s] = 10,
    [LinkLost30s] = 30,
    [LinkLost2m] = 120,
    [LinkLostStay] = 0,
};

typedef struct {
    const char* key;
    const char* label;
    const char* desc; /* the help line */
    size_t offset; /* of a bool (toggle) or a uint8_t (choice) in BridgeSettings */
    bool toggle; /* on/off words, any on word accepted */
    const Choice* choices;
    unsigned n_choices;
} SettingField;

#define TOGGLE(key, label, desc, member) \
    {key, label, desc, offsetof(BridgeSettings, member), true, toggle_choices, 2}
#define CHOICE(key, label, desc, member, table) \
    {key,                                       \
     label,                                     \
     desc,                                      \
     offsetof(BridgeSettings, member),          \
     false,                                     \
     table,                                     \
     sizeof(table) / sizeof((table)[0])}

static const SettingField fixed_fields[SettingEvent] = {
    [SettingSound] = TOGGLE("sound", "Sound", "Master: sounds for any event", sound),
    [SettingVibro] = TOGGLE("vibro", "Vibration", "Master: buzz for any event", vibro),
    [SettingLed] = TOGGLE("led", "LED", "Master: LED for any event", led),
    [SettingWake] = TOGGLE("wake", "Wake screen", "A question lights the screen", wake),
    [SettingSort] =
        CHOICE("sort", "List order", "How the home list is sorted", sort, sort_choices),
    [SettingLinkLost] = CHOICE(
        "link_lost",
        "Link lost",
        "After the computer link drops",
        link_lost,
        link_lost_choices),
    [SettingOpenOn] =
        CHOICE("open_on", "Open alerts", "A loud alert opens its session", open_on, open_choices),
    [SettingBanner] =
        CHOICE("banner", "Alert banner", "Alert name across the top", banner, banner_choices),
    [SettingNfc] = TOGGLE("nfc", "NFC", "Read tags: home and Launch", nfc),
    [SettingIrRemote] =
        TOGGLE("ir_remote", "IR remote", "A TV remote answers questions", ir_remote),
    [SettingNight] = TOGGLE("night", "Night mode", "No sound; light and buzz stay", night),
    [SettingSilent] = TOGGLE("silent", "Silence", "No sound, no buzz; LED stays", silent),
};

static const SettingField remind_fields[SETTINGS_REMINDER] = {
    CHOICE(
        "remind_every",
        "Buzz again",
        "Buzz again if a question waits",
        remind_every,
        remind_every_choices),
    CHOICE("remind_max", "Buzz at most", "The most reminder buzzes", remind_max, remind_max_choices),
    CHOICE(
        "remind_light",
        "Keep blinking",
        "Blink while a question waits",
        remind_light,
        remind_light_choices),
    CHOICE("remind_led", "Blink colour", "Colour of the reminder blink", remind_led, led_choices),
};

typedef struct {
    const char* label;
    const char* desc; /* the help line */
    unsigned first;
    unsigned count;
} GroupRow;

static const GroupRow groups[GroupCount] = {
    /* General stops before SettingSilent: that one is a row of the first page, not of a group */
    [GroupGeneral] = {"General", "Outputs, list, link, readers", SettingSound, SettingSilent},
    [GroupAlerts] = {"Alerts", "How loud each event is", SettingEvent, NOTIFY_EV_SETTINGS},
    [GroupReminder] =
        {"Question reminder",
         "Nudges while a question waits",
         SettingRemindEvery,
         SETTINGS_REMINDER},
};

const char* settings_group_label(unsigned g) {
    return g < GroupCount ? groups[g].label : "";
}

const char* settings_group_desc(unsigned g) {
    return g < GroupCount ? groups[g].desc : "";
}

/* The first Settings page. A group row takes its label and description from groups[]. */
typedef struct {
    const char* label;
    const char* desc;
    int group; /* SettingGroup, or -1 */
} TopRow;

static const TopRow top_rows[TopCount] = {
    [TopProfile] = {"Profile", "", -1}, /* described by the profile it shows */
    [TopSilence] = {NULL, NULL, -1}, /* label and description of SettingSilent */
    [TopGeneral] = {NULL, NULL, GroupGeneral},
    [TopAlerts] = {NULL, NULL, GroupAlerts},
    [TopReminder] = {NULL, NULL, GroupReminder},
    [TopAbout] = {"About", "Link, sessions, version", -1},
    [TopReset] = {"Reset to defaults", "All settings back to default", -1},
};

const char* settings_top_label(unsigned r) {
    if(r >= TopCount) return "";
    if(r == TopSilence) return settings_label(SettingSilent);
    return top_rows[r].group >= 0 ? groups[top_rows[r].group].label : top_rows[r].label;
}

const char* settings_top_desc(unsigned r) {
    if(r >= TopCount) return "";
    if(r == TopSilence) return settings_desc(SettingSilent);
    return top_rows[r].group >= 0 ? groups[top_rows[r].group].desc : top_rows[r].desc;
}

int settings_top_group(unsigned r) {
    return r < TopCount ? top_rows[r].group : -1;
}

/* ---------- profiles ----------------------------------------------------------------- */

/* The presets: the four masters and one level per configurable event, in NotifyEvent order.
 * Normal is the default of every one of these settings (settings_defaults reads it from here). */
typedef struct {
    const char* label;
    const char* desc; /* the help line */
    bool sound;
    bool vibro;
    bool led;
    bool wake;
    uint8_t level[NOTIFY_EV_SETTINGS];
} ProfileRow;

_Static_assert(NOTIFY_EV_SETTINGS == 11, "one level per event in every profile row");

#define OFF LevelOff
#define LIT LevelLight
#define L_B LevelLightBuzz
#define ALL LevelAll

static const ProfileRow profiles[ProfileCount] = {
    /* question, done, failed, needs you, update, tool, task, sub start, sub done, session,
     * link lost */
    [ProfileLoud] =
        {"Loud",
         "Sound for nearly every event",
         true,
         true,
         true,
         true,
         {ALL, ALL, ALL, ALL, ALL, L_B, ALL, ALL, ALL, ALL, ALL}},
    [ProfileNormal] =
        {"Normal",
         "Sound when it matters",
         true,
         true,
         true,
         true,
         {ALL, ALL, ALL, ALL, OFF, OFF, OFF, ALL, OFF, OFF, LIT}},
    [ProfileQuiet] =
        {"Quiet",
         "No sound, buzz when needed",
         false,
         true,
         true,
         true,
         {ALL, L_B, L_B, L_B, OFF, OFF, OFF, LIT, OFF, OFF, LIT}},
    [ProfileSilent] =
        {"Silent",
         "LED only, for what needs you",
         false,
         false,
         true,
         false,
         {LIT, LIT, LIT, LIT, OFF, OFF, OFF, OFF, OFF, OFF, LIT}},
};

#undef OFF
#undef LIT
#undef L_B
#undef ALL

const char* settings_profile_label(Profile p) {
    if((unsigned)p < ProfileCount) return profiles[p].label;
    return p == ProfileCustom ? "Custom" : "";
}

const char* settings_profile_desc(Profile p) {
    if((unsigned)p < ProfileCount) return profiles[p].desc;
    return p == ProfileCustom ? "Your own mix of levels" : "";
}

void settings_apply_profile(BridgeSettings* s, Profile p) {
    if(!s || (unsigned)p >= ProfileCount) return;
    const ProfileRow* r = &profiles[p];
    s->sound = r->sound;
    s->vibro = r->vibro;
    s->led = r->led;
    s->wake = r->wake;
    memcpy(s->level, r->level, sizeof(s->level));
}

void settings_copy_profile(BridgeSettings* dst, const BridgeSettings* src) {
    if(!dst || !src) return;
    for(unsigned i = SettingSound; i <= SettingWake; i++)
        settings_set(dst, i, settings_get(src, i));
    for(unsigned i = SettingEvent; i < SettingRemindEvery; i++)
        settings_set(dst, i, settings_get(src, i));
}

/* Whether s holds preset p: its event levels, and with masters its four masters too. */
static bool profile_matches(const BridgeSettings* s, const ProfileRow* r, bool masters) {
    if(masters &&
       (settings_get(s, SettingSound) != r->sound || settings_get(s, SettingVibro) != r->vibro ||
        settings_get(s, SettingLed) != r->led || settings_get(s, SettingWake) != r->wake))
        return false;
    for(unsigned i = 0; i < NOTIFY_EV_SETTINGS; i++) {
        if(settings_get(s, SettingEvent + i) != r->level[i]) return false;
    }
    return true;
}

Profile settings_profile(const BridgeSettings* s) {
    for(unsigned p = 0; s && p < ProfileCount; p++) {
        if(profile_matches(s, &profiles[p], true)) return (Profile)p;
    }
    return ProfileCustom;
}

Profile settings_alerts_profile(const BridgeSettings* s) {
    for(unsigned p = 0; s && p < ProfileCount; p++) {
        if(profile_matches(s, &profiles[p], false)) return (Profile)p;
    }
    return ProfileCustom;
}

Profile settings_profile_step(Profile cur, int dir, bool has_custom) {
    int n = ProfileCount + (has_custom ? 1 : 0);
    int at = (int)cur;
    if(at < 0 || at >= n) return dir > 0 ? (Profile)0 : (Profile)(ProfileCount - 1);
    return (Profile)((at + (dir > 0 ? 1 : n - 1)) % n);
}

unsigned settings_group_first(unsigned g) {
    return g < GroupCount ? groups[g].first : 0;
}

unsigned settings_group_count(unsigned g) {
    return g < GroupCount ? groups[g].count : 0;
}

/* The texts of each action, in ActionText order. Each confirmation line fits the 124 px of text
 * width in the screen's small font (FontSecondary): 105 and 93 px. */
static const char* const action_texts[ActionCount][ActionTextCount] = {
    [ActionDisconnect] =
        {"Disconnect",
         "Turn the computer link off",
         "Disconnect?",
         "Link stays off. Reconnect:",
         "flipper-bridge connect"},
};

unsigned settings_group_rows(unsigned g) {
    return settings_group_count(g) + (g == GroupGeneral ? 1u : 0u);
}

SettingsAction settings_group_action(unsigned g, unsigned r) {
    if(g == GroupGeneral && r == settings_group_count(g)) return ActionDisconnect;
    return ActionNone;
}

const char* settings_action_text(SettingsAction a, ActionText t) {
    if(a == ActionNone || (unsigned)a >= ActionCount || (unsigned)t >= ActionTextCount) return "";
    return action_texts[a][t];
}

/* The field of setting i, with an event row's key, label and description from events[]; false out
 * of range. */
static bool field_of(unsigned i, SettingField* out) {
    if(i < SettingEvent) {
        *out = fixed_fields[i];
        return true;
    }
    if(i >= SettingRemindEvery && i < SETTINGS_COUNT) {
        *out = remind_fields[i - SettingRemindEvery];
        return true;
    }
    if(i >= SETTINGS_COUNT) return false;
    const EventRow* e = &events[NOTIFY_EV_FIRST + (i - SettingEvent)];
    *out = (SettingField){
        e->key,
        e->label,
        e->desc,
        offsetof(BridgeSettings, level) + (i - SettingEvent),
        false,
        level_choices,
        LevelCount};
    return true;
}

void settings_defaults(BridgeSettings* s) {
    if(!s) return;
    memset(s, 0, sizeof(*s));
    settings_apply_profile(s, ProfileNormal); /* the masters and every event level */
    s->sort = SortNewest;
    s->link_lost = LinkLost30s;
    s->open_on = OpenFromHome;
    s->banner = BannerBuzz;
    s->nfc = false; /* the readers are off until the owner turns them on */
    s->ir_remote = false;
    s->night = false; /* sound as the profile says until the owner turns night mode on */
    s->silent = false; /* sound and buzz as the profile says until the owner turns Silence on */
    s->remind_every = Remind2m;
    s->remind_max = RemindMax3;
    s->remind_light = RemindLight5m;
    s->remind_led = NotifyLedYellow;
}

bool settings_equal(const BridgeSettings* a, const BridgeSettings* b) {
    if(!a || !b) return a == b;
    for(unsigned i = 0; i < SETTINGS_COUNT; i++) {
        if(settings_get(a, i) != settings_get(b, i)) return false;
    }
    return true;
}

const char* settings_key(unsigned i) {
    SettingField f;
    return field_of(i, &f) ? f.key : "";
}

const char* settings_label(unsigned i) {
    SettingField f;
    return field_of(i, &f) ? f.label : "";
}

const char* settings_desc(unsigned i) {
    SettingField f;
    return field_of(i, &f) ? f.desc : "";
}

unsigned settings_choices(unsigned i) {
    SettingField f;
    return field_of(i, &f) ? f.n_choices : 0;
}

unsigned settings_get(const BridgeSettings* s, unsigned i) {
    SettingField f;
    if(!s || !field_of(i, &f)) return 0;
    const char* at = (const char*)s + f.offset;
    unsigned v = f.toggle ? (*(const bool*)at ? 1u : 0u) : *(const uint8_t*)at;
    return v < f.n_choices ? v : 0; /* a stray byte reads as the first value */
}

void settings_set(BridgeSettings* s, unsigned i, unsigned value) {
    SettingField f;
    if(!s || !field_of(i, &f)) return;
    char* at = (char*)s + f.offset;
    if(f.toggle) {
        *(bool*)at = value != 0;
    } else if(value < f.n_choices) {
        *(uint8_t*)at = (uint8_t)value;
    }
}

void settings_next(BridgeSettings* s, unsigned i) {
    unsigned n = settings_choices(i);
    if(!s || n == 0) return;
    settings_set(s, i, (settings_get(s, i) + 1) % n);
}

const char* settings_value_word(unsigned i, unsigned v) {
    SettingField f;
    return field_of(i, &f) && v < f.n_choices ? f.choices[v].word : "";
}

const char* settings_value_label(unsigned i, unsigned v) {
    SettingField f;
    return field_of(i, &f) && v < f.n_choices ? f.choices[v].label : "";
}

SessionOrder settings_order(const BridgeSettings* s) {
    return s && settings_get(s, SettingSort) == SortActive ? OrderActive : OrderNewest;
}

unsigned settings_link_lost_seconds(const BridgeSettings* s) {
    BridgeSettings d;
    if(!s) {
        settings_defaults(&d);
        s = &d;
    }
    return link_lost_seconds[settings_get(s, SettingLinkLost)];
}

static const BridgeSettings* or_defaults(const BridgeSettings* s, BridgeSettings* d) {
    if(s) return s;
    settings_defaults(d);
    return d;
}

unsigned remind_every_seconds(const BridgeSettings* s) {
    BridgeSettings d;
    return remind_every_s[settings_get(or_defaults(s, &d), SettingRemindEvery)];
}

unsigned remind_max_count(const BridgeSettings* s) {
    BridgeSettings d;
    return remind_max_n[settings_get(or_defaults(s, &d), SettingRemindMax)];
}

uint32_t remind_light_seconds(const BridgeSettings* s) {
    BridgeSettings d;
    return remind_light_s[settings_get(or_defaults(s, &d), SettingRemindLight)];
}

NotifyLed remind_led(const BridgeSettings* s) {
    BridgeSettings d;
    NotifyLed led = (NotifyLed)settings_get(or_defaults(s, &d), SettingRemindLed);
    return led == NotifyLedNone ? NotifyLedYellow :
                                  led; /* "none" would be an invisible reminder */
}

bool settings_open_on(const BridgeSettings* s, bool on_home) {
    BridgeSettings d;
    switch(settings_get(or_defaults(s, &d), SettingOpenOn)) {
    case OpenAlways:
        return true;
    case OpenNever:
        return false;
    default:
        return on_home;
    }
}

bool settings_banner_shows(const BridgeSettings* s, bool loud) {
    BridgeSettings d;
    switch(settings_get(or_defaults(s, &d), SettingBanner)) {
    case BannerOff:
        return false;
    case BannerAll:
        return true;
    default:
        return loud;
    }
}

bool settings_nfc(const BridgeSettings* s) {
    return s && settings_get(s, SettingNfc) != 0;
}

bool settings_ir_remote(const BridgeSettings* s) {
    return s && settings_get(s, SettingIrRemote) != 0;
}

NotifyLevel settings_level(const BridgeSettings* s, NotifyEvent ev) {
    int i = settings_event_index(ev);
    if(!s || i < 0) return LevelOff;
    return (NotifyLevel)settings_get(s, (unsigned)i);
}

/* ---------- parse -------------------------------------------------------------------- */

static bool is_blank(char c) {
    return c == ' ' || c == '\t' || c == '\r';
}

static char lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

/* The n bytes at s spell word (lower case), ignoring case. */
static bool word_is(const char* s, size_t n, const char* word) {
    size_t wn = strlen(word);
    if(n != wn) return false;
    for(size_t i = 0; i < n; i++) {
        if(lower(s[i]) != word[i]) return false;
    }
    return true;
}

/* 1 for an on word, 0 for an off word, -1 for anything else. */
static int parse_bool(const char* v, size_t n) {
    static const char* const on[] = {"1", "on", "true", "yes"};
    static const char* const off[] = {"0", "off", "false", "no"};
    for(size_t i = 0; i < sizeof(on) / sizeof(on[0]); i++) {
        if(word_is(v, n, on[i])) return 1;
        if(word_is(v, n, off[i])) return 0;
    }
    return -1;
}

/* Shrink [*p, *p + *n) past blanks at both ends. */
static void trim(const char** p, size_t* n) {
    while(*n && is_blank(**p)) {
        (*p)++;
        (*n)--;
    }
    while(*n && is_blank((*p)[*n - 1]))
        (*n)--;
}

unsigned settings_parse(const char* text, size_t len, BridgeSettings* s) {
    if(!s) return 0;
    settings_defaults(s);
    if(!text) return 0;
    unsigned applied = 0;
    const char* p = text;
    const char* end = text + len;
    while(p < end) {
        const char* nl = memchr(p, '\n', (size_t)(end - p));
        const char* line = p;
        size_t n = nl ? (size_t)(nl - p) : (size_t)(end - p);
        p = nl ? nl + 1 : end;
        trim(&line, &n);
        if(n == 0 || line[0] == '#' || line[0] == ';') continue;
        const char* eq = memchr(line, '=', n);
        if(!eq) continue;
        const char* key = line;
        size_t klen = (size_t)(eq - line);
        const char* val = eq + 1;
        size_t vlen = n - klen - 1;
        trim(&key, &klen);
        trim(&val, &vlen);
        for(unsigned i = 0; i < SETTINGS_COUNT; i++) {
            SettingField f;
            if(!field_of(i, &f) || !word_is(key, klen, f.key)) continue;
            int value = -1;
            if(f.toggle) {
                value = parse_bool(val, vlen);
            } else {
                for(unsigned c = 0; c < f.n_choices; c++) {
                    if(word_is(val, vlen, f.choices[c].word)) value = (int)c;
                }
            }
            if(value >= 0) {
                settings_set(s, i, (unsigned)value);
                applied++;
            }
            break;
        }
    }
    return applied;
}

size_t settings_whole_lines(const char* text, size_t len) {
    if(!text) return 0;
    while(len && text[len - 1] != '\n')
        len--;
    return len;
}

/* ---------- format ------------------------------------------------------------------- */

/* snprintf at out + used; *ok goes false (and stays) once something does not fit. */
static size_t put(char* out, size_t cap, size_t used, bool* ok, const char* fmt, ...)
    __attribute__((format(printf, 5, 6)));
static size_t put(char* out, size_t cap, size_t used, bool* ok, const char* fmt, ...) {
    if(!*ok) return used;
    if(used >= cap) {
        *ok = false;
        return used;
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(out + used, cap - used, fmt, ap);
    va_end(ap);
    if(n < 0 || (size_t)n >= cap - used) {
        *ok = false;
        return used;
    }
    return used + (size_t)n;
}

size_t settings_format(const BridgeSettings* s, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = 0;
    if(!s) return 0;
    bool ok = true;
    size_t used = put(out, cap, 0, &ok, "%s\n", SETTINGS_HEADER);
    for(unsigned i = 0; i < SETTINGS_COUNT; i++) {
        used =
            put(out,
                cap,
                used,
                &ok,
                "%s=%s\n",
                settings_key(i),
                settings_value_word(i, settings_get(s, i)));
    }
    if(!ok) {
        out[0] = 0;
        return 0;
    }
    return used;
}

size_t settings_describe(const BridgeSettings* s, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = 0;
    if(!s) return 0;
    size_t used = 0;
    for(unsigned i = 0; i < SETTINGS_COUNT && used + 1 < cap; i++) {
        int n = snprintf(
            out + used,
            cap - used,
            "%s%s=%s",
            i ? " " : "",
            settings_key(i),
            settings_value_word(i, settings_get(s, i)));
        if(n < 0) break;
        used += (size_t)n;
        if(used >= cap) used = cap - 1; /* cut: snprintf kept the NUL at cap - 1 */
    }
    return used;
}

size_t settings_group_summary(const BridgeSettings* s, unsigned g, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = 0;
    if(!s) return 0;
    bool ok = true;
    size_t used = 0;
    switch(g) {
    case GroupGeneral: { /* the masters that are off */
        static const char* const names[SETTINGS_TOGGLES] = {"sound", "buzz", "LED", "wake"};
        unsigned off = 0;
        const char* which = "";
        for(unsigned i = 0; i < SETTINGS_TOGGLES; i++) {
            if(settings_get(s, i)) continue;
            off++;
            which = names[i];
        }
        if(off == 0) {
            used = put(out, cap, 0, &ok, "all on");
        } else if(off == 1) {
            used = put(out, cap, 0, &ok, "no %s", which);
        } else {
            used = put(out, cap, 0, &ok, "%u outputs off", off);
        }
        break;
    }
    case GroupAlerts:
        used = put(out, cap, 0, &ok, "%s", settings_profile_label(settings_alerts_profile(s)));
        break;
    case GroupReminder:
        if(settings_get(s, SettingRemindEvery) != RemindOff) {
            used =
                put(out,
                    cap,
                    0,
                    &ok,
                    "%s x%s",
                    settings_value_word(SettingRemindEvery, settings_get(s, SettingRemindEvery)),
                    settings_value_word(SettingRemindMax, settings_get(s, SettingRemindMax)));
        } else if(
            settings_get(s, SettingRemindLight) != RemindLightOff && settings_get(s, SettingLed)) {
            used = put(out, cap, 0, &ok, "blink only");
        } else {
            used = put(out, cap, 0, &ok, "off");
        }
        break;
    default:
        return 0;
    }
    if(!ok) {
        out[0] = 0;
        return 0;
    }
    return used;
}

/* ---------- notification policy ------------------------------------------------------ */

NotifyEvent notify_event_for(State state, bool quiet, bool asked, MsgEv kind) {
    if(asked) return NotifyEvQuestion;
    switch(kind) {
    case MsgEvTool:
        return NotifyEvTool;
    case MsgEvTask:
        return NotifyEvTask;
    case MsgEvSubagent:
        return NotifyEvSubagent;
    case MsgEvSubagentDone:
        return NotifyEvSubagentDone;
    case MsgEvSession:
        return NotifyEvSession;
    default:
        break;
    }
    if(quiet) return NotifyEvQuiet;
    switch(state) {
    case StateAsk:
        return NotifyEvQuestion;
    case StateDone:
        return NotifyEvDone;
    case StateFailed:
        return NotifyEvFailed;
    case StateRunning:
        return NotifyEvUpdate;
    default:
        return NotifyEvAttention;
    }
}

NotifyPlan notify_plan(NotifyEvent ev, const BridgeSettings* s) {
    NotifyPlan none = {NotifyLedNone, NotifyBlinkNone, NotifyVibroNone, NotifySoundNone, false};
    if((unsigned)ev >= NotifyEvCount) return none;
    BridgeSettings defaults;
    if(!s) {
        settings_defaults(&defaults);
        s = &defaults;
    }
    NotifyPlan p = events[ev].most;
    NotifyLevel level = settings_level(s, ev); /* LevelOff for the events nobody configures */
    bool light = level == LevelLight || level == LevelLightBuzz || level == LevelAll;
    bool buzz = level == LevelBuzz || level == LevelLightBuzz || level == LevelAll;
    bool all = level == LevelAll;
    if(!light || !s->led) {
        p.led = NotifyLedNone;
        p.blink = NotifyBlinkNone;
    }
    if(!buzz || !s->vibro || s->silent) p.vibro = NotifyVibroNone;
    if(!all || !s->sound || s->night || s->silent) p.sound = NotifySoundNone;
    if(!all || !s->wake) p.wake = false;
    return p;
}

bool notify_plan_empty(const NotifyPlan* p) {
    return !p || (p->led == NotifyLedNone && p->vibro == NotifyVibroNone &&
                  p->sound == NotifySoundNone && !p->wake);
}

const char* notify_event_name(NotifyEvent ev) {
    return (unsigned)ev < NotifyEvCount ? events[ev].name : "?";
}

const char* notify_event_label(NotifyEvent ev) {
    return (unsigned)ev < NotifyEvCount ? events[ev].label : "";
}

const char* notify_led_name(NotifyLed led) {
    static const char* const names[NotifyLedCount] = {
        "none", "magenta", "green", "red", "yellow", "blue", "cyan", "white"};
    return (unsigned)led < NotifyLedCount ? names[led] : "?";
}

const char* notify_blink_name(NotifyBlink blink) {
    static const char* const names[NotifyBlinkCount] = {"none", "short", "double", "long"};
    return (unsigned)blink < NotifyBlinkCount ? names[blink] : "?";
}

const char* notify_vibro_name(NotifyVibro vibro) {
    static const char* const names[NotifyVibroCount] = {"none", "single", "double", "long"};
    return (unsigned)vibro < NotifyVibroCount ? names[vibro] : "?";
}

const char* notify_sound_name(NotifySound sound) {
    static const char* const names[NotifySoundCount] = {
        "none",
        "success",
        "error",
        "chime",
        "warn",
        "tick",
        "blip-up",
        "blip-down",
        "note",
        "chirp"};
    return (unsigned)sound < NotifySoundCount ? names[sound] : "?";
}

const char* notify_level_name(NotifyLevel level) {
    return (unsigned)level < LevelCount ? level_choices[level].word : "?";
}

size_t notify_plan_summary(const NotifyPlan* p, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = 0;
    if(notify_plan_empty(p)) {
        int n = snprintf(out, cap, "nothing: it is off");
        return n < 0 ? 0 : (size_t)n < cap ? (size_t)n : cap - 1;
    }
    const char* parts[4];
    unsigned n_parts = 0;
    if(p->led != NotifyLedNone) parts[n_parts++] = notify_led_name(p->led);
    if(p->vibro != NotifyVibroNone) parts[n_parts++] = "buzz";
    if(p->sound != NotifySoundNone) parts[n_parts++] = "sound";
    if(p->wake) parts[n_parts++] = "wake";
    size_t used = 0;
    for(unsigned i = 0; i < n_parts && used + 1 < cap; i++) {
        int n = snprintf(out + used, cap - used, "%s%s", i ? ", " : "", parts[i]);
        if(n < 0) break;
        used += (size_t)n;
        if(used >= cap) used = cap - 1;
    }
    return used;
}

size_t notify_plan_describe(NotifyEvent ev, const NotifyPlan* p, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = 0;
    NotifyPlan none = {NotifyLedNone, NotifyBlinkNone, NotifyVibroNone, NotifySoundNone, false};
    if(!p) p = &none;
    int n = snprintf(
        out,
        cap,
        "ev=%s led=%s:%s vibro=%s sound=%s wake=%d",
        notify_event_name(ev),
        notify_led_name(p->led),
        notify_blink_name(p->blink),
        notify_vibro_name(p->vibro),
        notify_sound_name(p->sound),
        p->wake ? 1 : 0);
    if(n < 0) {
        out[0] = 0;
        return 0;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1;
}
