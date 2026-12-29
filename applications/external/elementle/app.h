#pragma once

#include "game.h"

/* Screens and controls. Everything the Flipper itself has to do goes through
 * the platform_ functions at the bottom, so this part also runs on a PC. */

#define SAVE_MAGIC   0x4C4D4C45 /* "ELML" */
#define SAVE_VERSION 1

typedef enum {
    ScreenMenu,
    ScreenPicker,
    ScreenClues,
    ScreenHints,
    ScreenEnd,
    ScreenFact,
    ScreenCollection,
    ScreenStats,
    ScreenSettings,
    ScreenHelp,
    ScreenTimeZone, /* asked once, before the first Daily */
    ScreenBadges,
    ScreenNews, /* something was earned */
} Screen;

typedef enum {
    MenuDaily,
    MenuRandom,
    MenuCollection,
    MenuBadges,
    MenuStats,
    MenuSettings,
    MenuHelp,
    MenuCount,
} MenuItem;

typedef enum {
    SettingSound,
    SettingVibration,
    SettingRuledOut,
    SettingTimeZone,
    SettingCount,
} Setting;

#define HELP_PAGES 6

/* A freeze covers a missed Daily. Each week of a streak earns one. */
#define FREEZE_MAX  2
#define FREEZE_DAYS 7

/* one for each family, and the last one for the whole table */
#define BADGE_COUNT (FamilyCount + 1)
#define BADGE_ROWS  4 /* on the screen at once */

/* What a won round earned, shown one at a time. */
typedef enum {
    NewsSaved = 1, /* freezes kept the streak */
    NewsFreeze = 2,
    NewsBadge = 4,
    NewsTable = 8,
} News;

/* the zoomed table: cell size, gap above the f-block, visible height */
#define CELL_W     17
#define CELL_H     13
#define TABLE_GAP  4
#define TABLE_VIEW 50

typedef struct {
    uint32_t magic;
    uint8_t version;
    /* settings */
    uint8_t sound;
    uint8_t vibration;
    uint8_t ruled_out;
    int16_t utc_offset; /* minutes */
    uint8_t zone_set;
    uint8_t help_seen;
    /* rounds in progress */
    int32_t daily_day;
    Round daily;
    Round random;
    uint8_t freezes; /* an unused byte in 1.0, so its saves still work */
    /* stats */
    int32_t last_day; /* last Daily that was finished */
    uint16_t streak;
    uint16_t best;
    uint16_t played;
    uint16_t won;
    uint16_t solved_in[MAX_GUESSES];
    uint8_t collected[(ELEMENT_COUNT + 7) / 8];
    uint32_t checksum;
} SaveData;

typedef enum {
    SoundGuess,
    SoundClue,
    SoundClose,
    SoundExact,
    SoundWin,
    SoundLose,
    SoundHint,
    SoundNo,
} Sound;

typedef enum {
    KeyUp,
    KeyDown,
    KeyLeft,
    KeyRight,
    KeyOk,
    KeyBack,
} Key;

typedef enum {
    PressShort,
    PressLong,
    PressRepeat,
} Press;

typedef struct {
    SaveData save;
    Screen screen;
    Round* round; /* &save.daily or &save.random */
    uint8_t cursor; /* atomic number */
    bool overview;
    bool possible[ELEMENT_COUNT];
    float cam_x, cam_y;
    uint8_t clue_row; /* guess_count: nothing selected */
    uint8_t reveal; /* clues of the newest guess shown so far */
    uint8_t wait; /* ticks until the next animation step */
    uint8_t collected_now; /* the last win was a new element */
    uint8_t message; /* ticks left of the note in the picker */
    uint8_t menu, menu_top;
    uint8_t setting;
    uint8_t help_page;
    uint8_t badge_top;
    uint8_t news; /* still to show */
    uint8_t news_saved; /* freezes used */
    uint8_t fact; /* the element on the fact screen */
    Screen fact_back;
    bool running;
} App;

void app_init(App* app); /* app->save may hold loaded data */
void app_key(App* app, Key key, Press press);
/* Advances animations by one tick, false when nothing is moving. */
bool app_tick(App* app);
#define TICK_MS 33

bool save_valid(const SaveData* save);
void save_seal(SaveData* save);

/* today's puzzle number, going by the clock and the time zone setting */
int32_t app_today(const App* app);
uint16_t app_streak(const App* app);
bool app_is_daily(const App* app);
bool app_collected(const App* app, uint8_t z);
uint8_t app_collected_count(const App* app);
/* How many of a badge's elements are collected, and how many there are. */
uint8_t app_badge(const App* app, uint8_t badge, uint8_t* size);
uint8_t app_badge_count(const App* app);
/* The piece of news on the screen. */
News app_news(const App* app);

uint32_t platform_random(void);
uint32_t platform_local_time(void);
void platform_save(SaveData* save);
void platform_sound(const App* app, Sound sound);
