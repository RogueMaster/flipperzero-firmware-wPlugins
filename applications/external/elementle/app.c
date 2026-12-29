#include "app.h"

#include <stddef.h>
#include <string.h>

#define REVEAL_TICKS 5
#define END_TICKS    22
#define NOTE_TICKS   45

static uint32_t save_checksum(const SaveData* save) {
    const uint8_t* bytes = (const uint8_t*)save;
    uint32_t hash = 2166136261u;
    for(size_t i = 0; i < offsetof(SaveData, checksum); i++) {
        hash = (hash ^ bytes[i]) * 16777619u;
    }
    return hash;
}

void save_seal(SaveData* save) {
    save->checksum = save_checksum(save);
}

bool save_valid(const SaveData* save) {
    return save->magic == SAVE_MAGIC && save->version == SAVE_VERSION &&
           save->checksum == save_checksum(save) && round_valid(&save->daily) &&
           round_valid(&save->random);
}

static void save_reset(SaveData* save) {
    memset(save, 0, sizeof(SaveData));
    save->magic = SAVE_MAGIC;
    save->version = SAVE_VERSION;
    save->sound = 1;
    save->vibration = 1;
    save->last_day = INT32_MIN / 2;
}

int32_t app_today(const App* app) {
    return day_number(platform_local_time() - app->save.utc_offset * 60);
}

/* Does the streak still count on a day? Freezes cover missed days, but only when
 * there are enough for all of them. The next win uses them up. */
static bool streak_alive(const SaveData* save, int32_t day) {
    return save->last_day >= day - 1 - save->freezes;
}

uint16_t app_streak(const App* app) {
    return streak_alive(&app->save, app_today(app)) ? app->save.streak : 0;
}

bool app_is_daily(const App* app) {
    return app->round == &app->save.daily;
}

bool app_collected(const App* app, uint8_t z) {
    return app->save.collected[(z - 1) / 8] >> ((z - 1) % 8) & 1;
}

uint8_t app_collected_count(const App* app) {
    uint8_t count = 0;
    for(uint8_t z = 1; z <= ELEMENT_COUNT; z++) {
        count += app_collected(app, z);
    }
    return count;
}

uint8_t app_badge(const App* app, uint8_t badge, uint8_t* size) {
    uint8_t count = 0;
    *size = 0;
    for(uint8_t z = 1; z <= ELEMENT_COUNT; z++) {
        if(badge < FamilyCount && element_get(z)->family != badge) continue;
        (*size)++;
        count += app_collected(app, z);
    }
    return count;
}

uint8_t app_badge_count(const App* app) {
    uint8_t count = 0, size;
    for(uint8_t badge = 0; badge < BADGE_COUNT; badge++) {
        count += app_badge(app, badge, &size) == size;
    }
    return count;
}

News app_news(const App* app) {
    return app->news & -app->news; /* the lowest bit */
}

/* ---- moving around the table ---- */

static uint8_t element_at(int col, int row) {
    for(uint8_t z = 1; z <= ELEMENT_COUNT; z++) {
        const Element* e = element_get(z);
        if(e->col == col && e->row == row) return z;
    }
    return 0;
}

/* Steps to the next element in a direction, over gaps and around the edges. */
static void move_cursor(App* app, Key key) {
    const Element* from = element_get(app->cursor);
    int col = from->col, row = from->row;
    uint8_t z = 0;
    while(!z) {
        if(key == KeyLeft) col = col == 1 ? 18 : col - 1;
        if(key == KeyRight) col = col == 18 ? 1 : col + 1;
        if(key == KeyUp) row = row == 1 ? 9 : row - 1;
        if(key == KeyDown) row = row == 9 ? 1 : row + 1;
        z = element_at(col, row);
    }
    app->cursor = z;
}

static void camera_target(const App* app, float* x, float* y) {
    const Element* e = element_get(app->cursor);
    float cx = (e->col - 1) * CELL_W + CELL_W / 2 - 64;
    float cy = (e->row - 1) * CELL_H + (e->row > 7 ? TABLE_GAP : 0) + CELL_H / 2 - TABLE_VIEW / 2;
    float max_x = 18 * CELL_W - 128, max_y = 9 * CELL_H + TABLE_GAP - TABLE_VIEW;
    *x = cx < -1 ? -1 : cx > max_x ? max_x : cx;
    *y = cy < -1 ? -1 : cy > max_y ? max_y : cy;
}

static void camera_snap(App* app) {
    camera_target(app, &app->cam_x, &app->cam_y);
}

/* ---- rounds ---- */

static void update_possible(App* app) {
    for(uint8_t z = 1; z <= ELEMENT_COUNT; z++) {
        app->possible[z - 1] = round_possible(app->round, z);
    }
}

static void open_picker(App* app) {
    app->screen = ScreenPicker;
    app->overview = false;
    app->message = 0;
    camera_snap(app);
}

static void open_clues(App* app) {
    app->screen = ScreenClues;
    app->clue_row = app->round->guess_count;
    app->reveal = ClueCount;
    app->wait = 0;
}

static void open_round(App* app, Round* round) {
    app->round = round;
    app->collected_now = false;
    app->news = 0;
    update_possible(app);
    if(round->status != RoundPlaying) {
        app->screen = ScreenEnd;
    } else if(round->guess_count) {
        app->cursor = round->guesses[round->guess_count - 1];
        open_clues(app);
    } else {
        app->cursor = 26;
        open_picker(app);
    }
}

static void open_daily(App* app) {
    int32_t today = app_today(app);
    if(!app->save.daily.target || app->save.daily_day != today) {
        app->save.daily_day = today;
        round_start(&app->save.daily, daily_element(today));
    }
    open_round(app, &app->save.daily);
}

static void open_random(App* app, bool fresh) {
    Round* round = &app->save.random;
    if(fresh || !round->target || round->status != RoundPlaying) {
        uint8_t last = round->target, z;
        do {
            z = platform_random() % ELEMENT_COUNT + 1;
        } while(z == last);
        round_start(round, z);
    }
    open_round(app, round);
}

static void finish_round(App* app) {
    SaveData* save = &app->save;
    const Round* round = app->round;
    bool won = round->status == RoundWon;

    if(app_is_daily(app)) {
        /* turning the clock back doesn't count a second time */
        if(save->daily_day <= save->last_day) return;
        if(!won) {
            save->streak = 0;
        } else if(!save->streak || !streak_alive(save, save->daily_day)) {
            save->streak = 1;
        } else {
            app->news_saved = save->daily_day - save->last_day - 1;
            save->freezes -= app->news_saved;
            if(app->news_saved) app->news |= NewsSaved;
            save->streak++;
        }
        if(won && save->streak % FREEZE_DAYS == 0 && save->freezes < FREEZE_MAX) {
            save->freezes++;
            app->news |= NewsFreeze;
        }
        if(save->streak > save->best) save->best = save->streak;
        save->last_day = save->daily_day;
    }
    save->played++;
    if(won) {
        save->won++;
        save->solved_in[round->guess_count - 1]++;
        app->collected_now = !app_collected(app, round->target);
        save->collected[(round->target - 1) / 8] |= 1 << ((round->target - 1) % 8);
        if(app->collected_now) {
            uint8_t size;
            uint8_t family = element_get(round->target)->family;
            if(app_badge(app, family, &size) == size) app->news |= NewsBadge;
            if(app_collected_count(app) == ELEMENT_COUNT) app->news |= NewsTable;
        }
    }
}

static void guess(App* app) {
    if(!round_guess(app->round, app->cursor)) {
        platform_sound(app, SoundNo);
        app->message = NOTE_TICKS;
        return;
    }
    if(app->round->status != RoundPlaying) finish_round(app);
    platform_save(&app->save);
    update_possible(app);
    platform_sound(app, SoundGuess);
    open_clues(app);
    app->reveal = 0;
    app->wait = REVEAL_TICKS;
}

/* ---- keys ---- */

static void leave_to_menu(App* app) {
    app->screen = ScreenMenu;
}

static void open_end(App* app) {
    app->screen = app->news ? ScreenNews : ScreenEnd;
}

static void open_fact(App* app, uint8_t z) {
    app->fact = z;
    app->fact_back = app->screen;
    app->screen = ScreenFact;
}

static void change_time_zone(App* app, int step) {
    int offset = app->save.utc_offset + step * 30;
    if(offset < -12 * 60 || offset > 14 * 60) return;
    app->save.utc_offset = offset;
}

static void open_help(App* app) {
    app->help_page = 0;
    app->screen = ScreenHelp;
}

static void key_menu(App* app, Key key, Press press) {
    if(key == KeyUp) app->menu = (app->menu + MenuCount - 1) % MenuCount;
    if(key == KeyDown) app->menu = (app->menu + 1) % MenuCount;
    if(app->menu < app->menu_top) app->menu_top = app->menu;
    if(app->menu > app->menu_top + 3) app->menu_top = app->menu - 3;
    if(press == PressRepeat) return;
    if(key == KeyBack) app->running = false;
    if(key != KeyOk) return;
    switch(app->menu) {
    case MenuDaily:
        if(app->save.zone_set) {
            open_daily(app);
        } else {
            app->screen = ScreenTimeZone;
        }
        break;
    case MenuRandom:
        open_random(app, false);
        break;
    case MenuCollection:
        app->screen = ScreenCollection;
        break;
    case MenuBadges:
        app->badge_top = 0;
        app->screen = ScreenBadges;
        break;
    case MenuStats:
        app->screen = ScreenStats;
        break;
    case MenuSettings:
        app->setting = 0;
        app->screen = ScreenSettings;
        break;
    default:
        open_help(app);
        break;
    }
}

static void key_picker(App* app, Key key, Press press) {
    if(key == KeyOk) {
        if(press == PressLong) {
            app->overview = !app->overview;
            app->message = 0;
        } else if(press == PressShort) {
            if(app->overview) {
                app->overview = false;
                camera_snap(app);
            } else {
                guess(app);
            }
        }
    } else if(key == KeyBack) {
        if(press == PressRepeat) return;
        if(press == PressLong) {
            leave_to_menu(app);
        } else if(app->overview) {
            app->overview = false;
            camera_snap(app);
        } else if(app->round->guess_count) {
            open_clues(app);
        } else {
            leave_to_menu(app);
        }
    } else if(press != PressLong) {
        app->message = 0;
        move_cursor(app, key);
    }
}

static void key_clues(App* app, Key key, Press press) {
    const Round* round = app->round;
    /* any key skips the rest of the reveal */
    if(app->reveal < ClueCount) {
        app->reveal = ClueCount;
        app->wait = round->status == RoundPlaying ? 0 : END_TICKS;
        return;
    }
    if(app->wait) { /* the round just ended */
        app->wait = 1;
        return;
    }
    bool over = round->status != RoundPlaying;
    if(key == KeyUp && app->clue_row > 0) app->clue_row--;
    if(key == KeyDown && app->clue_row < round->guess_count) app->clue_row++;
    if(press != PressShort) return;
    if(key == KeyOk) {
        if(over) {
            open_end(app);
        } else {
            open_picker(app);
        }
    }
    if(key == KeyRight && !over) app->screen = ScreenHints;
    if(key == KeyBack) {
        if(over) {
            open_end(app);
        } else {
            leave_to_menu(app);
        }
    }
}

static void key_hints(App* app, Key key) {
    if(key == KeyOk) {
        if(round_add_hint(app->round, platform_random())) {
            platform_sound(app, SoundHint);
            platform_save(&app->save);
        } else {
            platform_sound(app, SoundNo);
        }
    }
    if(key == KeyBack || key == KeyLeft) {
        app->screen = ScreenClues;
    }
}

static void key_end(App* app, Key key) {
    if(key == KeyLeft) open_clues(app);
    if(key == KeyRight) open_fact(app, app->round->target);
    if(key == KeyOk) open_random(app, !app_is_daily(app));
    if(key == KeyBack) leave_to_menu(app);
}

static void key_settings(App* app, Key key, Press press) {
    SaveData* save = &app->save;
    if(key == KeyUp) app->setting = (app->setting + SettingCount - 1) % SettingCount;
    if(key == KeyDown) app->setting = (app->setting + 1) % SettingCount;
    if(app->setting == SettingTimeZone) {
        if(key == KeyLeft) change_time_zone(app, -1);
        if(key == KeyRight) change_time_zone(app, 1);
        if(key == KeyLeft || key == KeyRight) save->zone_set = true;
    } else if((key == KeyLeft || key == KeyRight || key == KeyOk) && press == PressShort) {
        if(app->setting == SettingSound) save->sound = !save->sound;
        if(app->setting == SettingVibration) save->vibration = !save->vibration;
        if(app->setting == SettingRuledOut) save->ruled_out = !save->ruled_out;
        platform_sound(app, SoundGuess);
    }
    if(key == KeyBack && press == PressShort) {
        platform_save(save);
        leave_to_menu(app);
    }
}

static void key_help(App* app, Key key) {
    if(key == KeyBack || (key == KeyOk && app->help_page == HELP_PAGES - 1)) {
        if(!app->save.help_seen) {
            app->save.help_seen = true;
            platform_save(&app->save);
        }
        leave_to_menu(app);
    } else if((key == KeyRight || key == KeyOk || key == KeyDown)) {
        if(app->help_page < HELP_PAGES - 1) app->help_page++;
    } else if(app->help_page > 0) {
        app->help_page--;
    }
}

static void key_time_zone(App* app, Key key, Press press) {
    if(key == KeyLeft || key == KeyDown) change_time_zone(app, -1);
    if(key == KeyRight || key == KeyUp) change_time_zone(app, 1);
    if(press != PressShort) return;
    if(key == KeyBack) leave_to_menu(app);
    if(key == KeyOk) {
        app->save.zone_set = true;
        platform_save(&app->save);
        open_daily(app);
    }
}

void app_key(App* app, Key key, Press press) {
    /* holding only means something where a screen says so */
    bool arrow = key != KeyOk && key != KeyBack;
    if(!arrow && press != PressShort && app->screen != ScreenPicker) return;
    if(arrow && press == PressLong) return;

    switch(app->screen) {
    case ScreenMenu:
        key_menu(app, key, press);
        break;
    case ScreenPicker:
        key_picker(app, key, press);
        break;
    case ScreenClues:
        key_clues(app, key, press);
        break;
    case ScreenSettings:
        key_settings(app, key, press);
        break;
    case ScreenTimeZone:
        key_time_zone(app, key, press);
        break;
    case ScreenCollection:
        if(arrow) {
            move_cursor(app, key);
        } else if(key == KeyBack) {
            leave_to_menu(app);
        } else if(app_collected(app, app->cursor)) {
            open_fact(app, app->cursor);
        }
        break;
    case ScreenBadges:
        if(key == KeyUp && app->badge_top > 0) app->badge_top--;
        if(key == KeyDown && app->badge_top < BADGE_COUNT - BADGE_ROWS) app->badge_top++;
        if(!arrow) leave_to_menu(app);
        break;
    default:
        if(press != PressShort) break;
        if(app->screen == ScreenHints) {
            key_hints(app, key);
        } else if(app->screen == ScreenEnd) {
            key_end(app, key);
        } else if(app->screen == ScreenFact) {
            app->screen = app->fact_back;
        } else if(app->screen == ScreenNews) {
            app->news &= app->news - 1; /* the next one */
            open_end(app);
        } else if(app->screen == ScreenHelp) {
            key_help(app, key);
        } else if(key == KeyBack || key == KeyOk) {
            leave_to_menu(app); /* stats */
        }
        break;
    }
}

/* ---- animation ---- */

static bool tick_picker(App* app) {
    float x, y;
    camera_target(app, &x, &y);
    float dx = x - app->cam_x, dy = y - app->cam_y;
    bool moving = dx * dx + dy * dy > 0.5f;
    if(moving) {
        app->cam_x += dx * 0.45f;
        app->cam_y += dy * 0.45f;
    } else {
        app->cam_x = x;
        app->cam_y = y;
    }
    if(app->message) {
        app->message--;
        return true;
    }
    return moving;
}

static bool tick_clues(App* app) {
    if(!app->wait) return false;
    if(--app->wait) return true;
    const Round* round = app->round;
    if(app->reveal < ClueCount) {
        uint8_t newest = round->guesses[round->guess_count - 1];
        Clue clue = clue_get(app->reveal++, newest, round->target);
        platform_sound(
            app,
            clue.match == MatchExact ? SoundExact :
            clue.match == MatchClose ? SoundClose :
                                       SoundClue);
        if(app->reveal < ClueCount) {
            app->wait = REVEAL_TICKS;
        } else if(round->status != RoundPlaying) {
            app->wait = END_TICKS;
        }
        return app->wait != 0;
    }
    open_end(app);
    platform_sound(app, round->status == RoundWon ? SoundWin : SoundLose);
    return false;
}

bool app_tick(App* app) {
    if(app->screen == ScreenPicker) return tick_picker(app);
    if(app->screen == ScreenClues) return tick_clues(app);
    return false;
}

void app_init(App* app) {
    SaveData save = app->save;
    memset(app, 0, sizeof(App));
    if(save_valid(&save)) {
        app->save = save;
        if(app->save.freezes > FREEZE_MAX) app->save.freezes = 0;
    } else {
        save_reset(&app->save);
    }
    app->round = &app->save.daily;
    app->cursor = 26;
    app->running = true;
    app->screen = ScreenMenu;
    if(!app->save.help_seen) open_help(app);
}
