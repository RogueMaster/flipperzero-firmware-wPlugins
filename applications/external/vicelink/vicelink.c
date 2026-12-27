#include <furi.h>
#include <gui/gui.h>
#include <cli/cli.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <toolbox/saved_struct.h>
#include <furi_hal_random.h>
#include <furi_hal_rtc.h>
#include <stdio.h>
#include "episodes.h"
#include "life.h"
#include <datetime.h>
#include "art.h"
#include "logo.h"
#include "radio.h"

#define SAVE_DIR   EXT_PATH("apps_data/vicelink")
#define SAVE_MAGIC 0x56
#define COMMAND    "vlink"
static const char* const pair_slots[] = {SAVE_DIR "/pair0.dat", SAVE_DIR "/pair1.dat"};
static const char* const slots[] = {SAVE_DIR "/story0.dat", SAVE_DIR "/story1.dat"};
_Static_assert(V2_BYTES == 96, "Unexpected profile layout");

#include "drive.h"

enum {
    Home,
    Vice,
    Stats,
    History,
    Dash,
    Journey,
    Settings,
    Tabs,
    Pick = Tabs,
    List,
    Prompt,
    Answer,
    Language,
    Preferences,
    Commands,
    Confirm,
    Outcome,
    Hub,
    Mail,
    Letter,
    LetterReply,
    Pledge,
    PromiseReview,
    Scenes,
    AfterDark,
    Album,
    Badges,
    Journal,
    Playback,
    Notice,
    DriveView
};
enum {
    MenuActions,
    MenuMail,
    MenuPledge,
    MenuScenes,
    MenuNight,
    MenuAlbum,
    MenuBadges,
    MenuJournal
};
enum {
    NoticeNone,
    SleepNotice,
    DarkNotice,
    LockedNotice,
    PromiseNotice,
    NoSleepNotice,
    StaleNotice,
    PromiseDone,
    NewBadge,
    NewItem,
    HealedNotice
};
enum {
    NoLanguage,
    Russian,
    English
};
typedef struct {
    uint8_t language, favorite;
} Options;
#define OPTIONS_FILE SAVE_DIR "/options.dat"
#define TR(ru, en)   (m->options.language == English ? (en) : (ru))
#define TX(line)     TR((line).ru, (line).en)
typedef struct {
    Profile profile, demo;
    Options options;
    uint8_t lang, setting, current, pending_cmd, cmd_result, topic, variant,
        variants[2][3][ActionCount];
    uint32_t confirm_at;
    uint8_t hub, cursor, origin, episode, previous_page, toast, seen[2][3];
    bool incoming, show_detail;
    uint32_t toast_at;
    Memory replay;
    bool options_dirty, options_error;
    Frame frame;
    Trip trip[2];
    uint8_t road_page, road_index;
    bool road_error;
    uint32_t received, feedback, now, opened;
    uint8_t guide;
    uint8_t page, role, selected, choice, result;
    bool ble, alert, dirty, failed, starting, radio_error;
    char name[10];
} Model;
typedef struct {
    InputKey key;
    bool held;
} Key;
typedef struct {
    Model model, render;
    Radio radio;
    FuriMutex* lock;
    FuriMessageQueue* keys;
} App;

static Profile load_profile(uint32_t now) {
    Profile best = {0};
    for(int version = 3; version >= 2 && !best.token; --version) {
        for(int i = 0; i < 2; ++i) {
            Profile candidate = {0};
            const char* path = version == 3 ? slots[i] : pair_slots[i];
            size_t bytes = version == 3 ? sizeof(Profile) : V2_BYTES;
            if(saved_struct_load(path, &candidate, bytes, SAVE_MAGIC, version) &&
               valid_profile(&candidate) &&
               (!best.token || (int32_t)(candidate.revision - best.revision) > 0))
                best = candidate;
        }
    }
    if(!best.token) {
        Legacy old;
        bool found = saved_struct_load(SAVE_DIR "/buddy.dat", &old, sizeof(old), SAVE_MAGIC, 1);
        best = initial_profile(now, furi_hal_random_get(), found ? &old : NULL);
    }
    seed_stories(&best, now);
    update_life(&best, now);
    return best;
}
static bool store_profile(Profile* p) {
    Profile check;
    uint32_t rev = p->revision + 1;
    const char* path = slots[rev % 2];
    p->revision = rev;
    if(saved_struct_save(path, p, sizeof(*p), SAVE_MAGIC, 3) &&
       saved_struct_load(path, &check, sizeof(check), SAVE_MAGIC, 3) &&
       memcmp(p, &check, sizeof(check)) == 0)
        return true;
    --p->revision;
    return false;
}
static bool playing(const Model* m) {
    return m->frame.mode == 'L' || m->frame.mode == 'D';
}
static Profile* current_profile(Model* m) {
    return m->frame.mode == 'D' ? &m->demo : &m->profile;
}
static Trip* trip(Model* m) {
    return &m->trip[m->frame.mode == 'D'];
}
static Buddy* buddy(Model* m) {
    return &current_profile(m)->buddy[m->role];
}

static void switch_role(Model* m, uint8_t hero) {
    m->role = hero;
    m->toast = 0;
    m->hub = m->cursor = 0;
    m->show_detail = false;
    bool selecting = m->page == Language;
    m->page = selecting || !m->options.language ? Language : hero || playing(m) ? Home : Pick;
    m->pending_cmd = m->cmd_result = 0;
    m->choice = m->selected = 0;
    m->feedback = 0;
}
static void receive(Model* m, Frame f, uint32_t now) {
    Frame old = m->frame;
    bool was_playing = playing(m);
    if(old.mode != f.mode || !f.hero) halt_trip(trip(m));
    m->frame = f;
    m->received = now;
    if(!playing(m)) {
        if(was_playing) {
            switch_role(m, 0);
            m->choice = m->profile.last_hero - 1;
        }
        return;
    }
    uint8_t hero = f.partner && f.partner == f.hero ? 0 : f.hero;
    bool changed = f.mode != old.mode || hero != m->role;
    if(changed) switch_role(m, hero);
    if(!hero) return;
    if((m->page == Confirm || m->pending_cmd) &&
       (f.new_context || f.driving != old.driving || f.menu || !can_run(&f, m->current))) {
        m->page = Outcome;
        m->pending_cmd = 0;
        m->cmd_result = Blocked;
    }
    if(m->page == Outcome && m->cmd_result == Waiting && !m->pending_cmd && f.result)
        m->cmd_result = f.result;
    if(f.mode == 'L' && f.receipt && acknowledge(&m->profile, f.receipt, f.amount))
        m->dirty = true;
    Trip* t = trip(m);
    int drivingMood = drive(t, &f, now, m->now);
    if(!changed && drivingMood) m->alert = true;
    if(changed) return;
    Buddy* b = buddy(m);
    int delta = drivingMood;
    if(!old.stars && f.stars > 0 && f.stars <= 6) {
        delta -= 6;
    } else if(old.stars > 0 && old.stars <= 6 && !f.stars)
        delta += 4;
    if(old.hp >= 25 && old.hp <= 100 && f.hp < 25) delta -= 8;
    if(delta) {
        b->stat[Mood] = bounded(b->stat[Mood] + delta);
        if(f.mode == 'L') m->dirty = true;
        m->alert |= delta < 0;
    }
}
static bool exchange(App* app, bool ble, uint8_t* data) {
    Frame f;
    if(!decode_frame(data, &f)) return false;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    Model* m = &app->model;
    bool ok = m->ble == ble && !m->starting;
    if(ok) {
        receive(m, f, furi_get_tick());
        Profile* p = current_profile(m);
        memset(data, 0, WIRE_SIZE);
        data[0] = 4;
        data[1] = f.sequence;
        data[2] = m->role;
        // New local views are subpages of History on the unchanged v4 wire.
        data[3] = m->page >= Hub ? History : m->page;
        if(m->pending_cmd) {
            if(can_run(&f, m->pending_cmd) && m->page == Outcome && m->role == f.hero &&
               furi_get_tick() - m->confirm_at < furi_ms_to_ticks(800))
                data[3] = 0x80 | m->pending_cmd;
            else
                m->cmd_result = Blocked;
            m->pending_cmd = 0;
        }
        if(m->role) memcpy(data + 4, buddy(m)->stat, StatCount);
        if(f.mode != 'D' && !m->dirty && !m->failed) {
            memcpy(data + 10, &p->pending, 2);
            memcpy(data + 12, &p->token, 4);
        }
        data[16] = (uint8_t)closeness(p);
        data[17] = m->failed;
        data[18] = (uint8_t)f.mode;
        data[19] = checksum(data);
    }
    furi_mutex_release(app->lock);
    return ok;
}
static void link_command(PipeSide* pipe, FuriString* args, void* context) {
    UNUSED(pipe);
    uint8_t data[WIRE_SIZE];
    if(!unhex(furi_string_get_cstr(args), data) || !exchange(context, false, data)) {
        printf("VL4/ERR\r\n");
        return;
    }
    char text[WIRE_TEXT + 1];
    hex_reply(data, text);
    printf("VL4/%s\r\n", text);
}

static void input(InputEvent* event, void* context) {
    App* app = context;
    if(event->type == InputTypeShort || event->type == InputTypeLong) {
        Key key = {event->key, event->type == InputTypeLong};
        furi_message_queue_put(app->keys, &key, 0);
    }
}

static void right(Canvas* c, int x, int y, const char* s) {
    canvas_draw_str_aligned(c, x, y, AlignRight, AlignBottom, s);
}

static void center(Canvas* c, int x, int y, const char* s) {
    canvas_draw_str_aligned(c, x, y, AlignCenter, AlignBottom, s);
}

static void meter(Canvas* c, int x, int y, int width, uint8_t value) {
    canvas_draw_rframe(c, x, y, width, 7, 2);
    if(value <= 100) {
        int fill = (width - 4) * value / 100;
        if(fill) canvas_draw_box(c, x + 2, y + 2, fill, 3);
    }
}

static void dash(Canvas* c, Model* m) {
    Frame f = m->frame;
    char buf[24];
    if(f.speed < 1023) {
        canvas_set_font(c, FontBigNumbers);
        snprintf(buf, sizeof(buf), "%u", (unsigned)f.speed);
        center(c, 30, 38, buf);
    } else {
        center(c, 30, 34, "N/A");
    }
    canvas_set_font(c, FontSecondary);
    label(c, 18, 49, TR("КМ/Ч", "KM/H"));
    canvas_draw_line(c, 60, 16, 60, 49);
    label(c, 65, 24, TR("ХП", "HP"));
    meter(c, 85, 17, 40, f.hp);
    label(c, 65, 36, f.driving ? TR("ДВС", "ENG") : TR("ПЕШКОМ", "ON FOOT"));
    if(f.driving) meter(c, 85, 29, 40, f.engine);
    label(c, 65, 48, TR("ПД", "PD"));
    if(f.stars == 7)
        right(c, 125, 48, "?");
    else
        for(unsigned i = 0; i < 6; i++) {
            if(i < f.stars)
                canvas_draw_box(c, 85 + 7 * i, 42, 5, 6);
            else
                canvas_draw_frame(c, 85 + 7 * i, 42, 5, 6);
        }
}

static void statistics(Canvas* c, Model* m) {
    char buf[32];
    Trip* t = trip(m);
    label(c, 4, 24, TR("ПИК КМ/Ч", "TOP KM/H"));
    snprintf(buf, sizeof(buf), "%u", (unsigned)t->peak);
    right(c, 124, 24, buf);
    label(c, 4, 36, TR("ПОГОНИ", "CHASES"));
    snprintf(buf, sizeof(buf), "%u", (unsigned)t->chases);
    right(c, 124, 36, buf);
    label(c, 4, 48, TR("В ИГРЕ", "IN GAME"));
    snprintf(
        buf,
        sizeof(buf),
        "%lu:%02lu",
        (unsigned long)(t->seconds / 60),
        (unsigned long)(t->seconds % 60));
    right(c, 124, 48, buf);
}

static unsigned cells(const char* s) {
    unsigned n = 0;
    while(*s) {
        if(((uint8_t)*s & 0xc0) != 0x80) ++n;
        ++s;
    }
    return n;
}
static void middle(Canvas* c, int y, const char* s) {
    label(c, 64 - 3 * (int)cells(s), y, s);
}
static void end_label(Canvas* c, int y, const char* s) {
    label(c, 126 - 6 * (int)cells(s), y, s);
}
static void two_lines(Canvas* c, int top, const char* text) {
    if(cells(text) <= 20) {
        middle(c, top + 5, text);
        return;
    }
    const char* wrap = NULL;
    const char* ch = text;
    for(int i = 0; i <= 20 && *ch; i++) {
        if(*ch == ' ') wrap = ch;
        ch += ((uint8_t)*ch == 0xd0) ? 2 : 1;
    }
    if(!wrap) {
        label(c, 4, top, text);
        return;
    }
    char first[44];
    size_t n = (size_t)(wrap - text);
    memcpy(first, text, n);
    first[n] = 0;
    middle(c, top, first);
    middle(c, top + 10, wrap + 1);
}
static const char* name(Model* m, unsigned role) {
    if(role == 1) return TR("ДЖЕЙСОН", "JASON");
    if(role == 2) return TR("ЛУСИЯ", "LUCIA");
    return "VICE LINK";
}
static void strip(Canvas* c, int y, const char* left, const char* hint) {
    canvas_draw_box(c, 0, y, 128, 11);
    canvas_set_color(c, ColorWhite);
    label(c, 3, y + 9, left);
    end_label(c, y + 9, hint);
    canvas_set_color(c, ColorBlack);
}
static void row(Canvas* c, int y, bool selected, const char* s) {
    if(selected) {
        canvas_draw_rbox(c, 0, y - 9, 128, 11, 2);
        canvas_set_color(c, ColorWhite);
    }
    label(c, 4, y, s);
    canvas_set_color(c, ColorBlack);
}
static void draw_pick(Canvas* c, Model* m, uint32_t t) {
    middle(c, 10, TR("ОТ ЧЬЕГО ЛИЦА?", "PLAY AS"));
    for(int i = 0; i < 2; ++i) {
        portrait(c, 15 + 63 * i, 15, i == 1, m->choice == i, false, false, t);
        if(m->choice == i) {
            canvas_draw_rframe(c, 2 + 63 * i, 12, 61, 38, 4);
            canvas_draw_rbox(c, 2 + 63 * i, 51, 61, 12, 3);
            canvas_set_color(c, ColorWhite);
        }
        const char* text = name(m, i + 1);
        label(c, 32 + 63 * i - 3 * (int)cells(text), 60, text);
        canvas_set_color(c, ColorBlack);
    }
}
static void draw_home(Canvas* c, Model* m, uint32_t t) {
    if(!m->role) {
        middle(c, 32, TR("ЖДУ ВЫБОРА В ИГРЕ", "WAITING FOR HERO"));
        return;
    }
    Buddy* b = buddy(m);
    Frame f = m->frame;
    Story* s = story(current_profile(m), m->role);
    bool sad = s->grudge || b->stat[Mood] < 35 ||
               (playing(m) && ((f.stars && f.stars <= 6) || f.hp < 25));
    bool asleep = b->sleep_until > m->now;
    bool recent = s->contact && m->now >= s->contact && m->now - s->contact < 20;
    portrait(
        c, 2, 16, m->role == 1, recent && b->outcome <= Bold && !sad && !asleep, sad, asleep, t);
    flourish(c, stage(current_profile(m)), s->grudge, asleep, t);
    char text[24];
    if(playing(m)) {
        const char* temp[] = {"?", TR("НИЗК.", "LOW"), TR("СРЕД.", "MED"), TR("ВЫС.", "HIGH")};
        label(c, 41, 23, TR("ТЕМП.", "TEMP"));
        end_label(c, 23, temp[f.temper]);
        label(c, 41, 35, TR("ИГРА", "GAME"));
        meter(c, 74, 28, 26, f.bond);
        if(f.bond <= 100)
            snprintf(text, sizeof(text), "%u", (unsigned)f.bond);
        else
            strcpy(text, "?");
        right(c, 125, 35, text);
        label(
            c,
            41,
            47,
            f.group == 2 ? TR("ВМЕСТЕ", "TOGETHER") :
            f.group == 1 ? TR("ПОРОЗНЬ", "APART") :
                           "?");
        if(f.metres != 65535) {
            snprintf(text, sizeof(text), "%um", (unsigned)f.metres);
            right(c, 125, 47, text);
        }
    } else {
        label(c, 41, 23, TR("НАСТР", "MOOD"));
        meter(c, 75, 16, 50, b->stat[Mood]);
        label(c, 41, 35, TR("СИЛЫ", "POWER"));
        meter(c, 75, 28, 50, b->stat[Energy]);
        label(
            c,
            41,
            48,
            asleep         ? TR("ТИШЕ, Я СПЛЮ", "ASLEEP...") :
            s->grudge == 2 ? TR("Я РЕВНУЮ...", "JEALOUS...") :
            s->grudge      ? TR("МНЕ ОБИДНО", "STILL HURT") :
            s->unread      ? TR("ЕСТЬ ПИСЬМО", "CHECK MAIL") :
            sad            ? TR("ОБНИМЕШЬ?", "HUG ME?") :
            recent         ? TR("Я РЯДОМ!", "I'M HERE!") :
            s->contact && m->now > s->contact && m->now - s->contact > 12 * 3600 ?
                     TR("Я СКУЧАЮ...", "I MISS YOU") :
            evening(m->now) ? TR("ЕЩЕ НЕ СПИШЬ?", "STILL UP?") :
            m->role == 1    ? TR("НУ ЧТО, ЕДЕМ?", "WANNA RIDE?") :
                              TR("ТЫ КАК ТАМ?", "HOW ARE YOU?"));
    }
}
static void draw_stats(Canvas* c, Model* m) {
    Buddy* b = buddy(m);
    const char* names[] = {
        TR("НАСТР.", "MOOD"),
        TR("ДОВЕР.", "TRUST"),
        TR("ЛЮБОВЬ", "LOVE"),
        TR("ТЯГА", "SPARK"),
        TR("ИГРА", "PLAY"),
        TR("СИЛЫ", "ENERGY")};
    for(unsigned i = 0; i < StatCount; ++i) {
        int x = 2 + 64 * (i / 3), y = 22 + 13 * (i % 3);
        char value[8];
        snprintf(value, sizeof(value), "%u", (unsigned)b->stat[i]);
        label(c, x, y, names[i]);
        right(c, x + 59, y, value);
        canvas_draw_line(c, x, y + 2, x + 58, y + 2);
        if(b->stat[i]) canvas_draw_box(c, x, y + 1, (59 * b->stat[i] + 99) / 100, 3);
    }
    unsigned level = closeness(current_profile(m));
    label(
        c,
        3,
        62,
        level < 20 ? TR("ХОЛОДНЫЕ", "COLD") :
        level < 40 ? TR("НАПРЯЖЕННЫЕ", "TENSE") :
        level < 60 ? TR("НОРМАЛЬНЫЕ", "STEADY") :
        level < 80 ? TR("БЛИЗКИЕ", "CLOSE") :
        level < 95 ? TR("ВЛЮБЛЕННЫЕ", "IN LOVE") :
                     TR("НЕРАЗЛУЧНЫ", "INSEPARABLE"));
    char val[12];
    snprintf(val, sizeof(val), "%u/100", level);
    right(c, 125, 62, val);
}
static void draw_conversation(Canvas* c, Model* m) {
    unsigned a = m->selected;
    const Scene* scene = &chats[m->role - 1][m->topic];
    unsigned v = a == Dare ? m->choice : a == Chat ? 0 : m->variant;
    const Turn* turn = &turns[m->role - 1][3 * (a > Chat ? a - 1 : a) + v];
    const char* you = name(m, m->role);
    const char* partner = name(m, 3 - m->role);
    const char* your_line = a == Chat ? TX(scene->options[m->choice]) : TX(turn->you);
    if(m->page == Prompt) {
        strip(c, 0, partner, TR("ПИШЕТ", "SAYS"));
        unsigned w = buddy(m)->wish;
        const char* prompt = a == Chat ? TX(scene->question) :
                             a == Dare ? TR("ПРАВДА ИЛИ ДЕЙСТВИЕ?", "TRUTH OR DARE?") :
                             w < 4 ? TX(wishes[w]) :
                                     TR("ОБНИМИ МЕНЯ", "HOLD ME");
        two_lines(c, 20, prompt);
        char title[32];
        snprintf(title, sizeof(title), "%s %s", TR("ВЫ", "YOU"), you);
        char choice[16];
        snprintf(choice, sizeof(choice), "^ %d/3 v", m->choice + 1);
        strip(c, 32, title, a == Wish ? "OK" : choice);
        two_lines(c, 52, a == Wish ? TR("OK - ИСПОЛНИТЬ", "OK - GRANT WISH") : your_line);
    } else if(m->result >= TooSoon) {
        strip(c, 0, "VICE LINK", "OK");
        two_lines(c, 30, TX(setbacks[m->role - 1][m->result - Cool]));
    } else {
        strip(c, 0, you, TR("ВЫ", "YOU"));
        two_lines(c, 20, your_line);
        strip(
            c,
            32,
            partner,
            m->page == Playback ? TR("АРХИВ", "REPLAY") : TR("ОТВЕТ  OK >", "REPLY  OK >"));
        const char* reply = a == Chat                        ? TX(scene->replies[m->choice]) :
                            (a == Dare && m->result == Cool) ? TX(turn->partner) :
                            m->result >= Cool ? TX(setbacks[m->role - 1][m->result - Cool]) :
                                                TX(turn->partner);
        two_lines(c, 52, reply);
    }
}

#include "local_ui.h"
#include "drive_ui.h"

static const Line cheats[CommandCount] = {
    {"", ""},
    {"ЛЕЧЕНИЕ", "RESTORE HEALTH"},
    {"ПОПОЛНИТЬ БРОНЮ", "REFILL ARMOUR"},
    {"СНЯТЬ РОЗЫСК", "CLEAR WANTED"},
    {"РЕМОНТ МАШИНЫ", "REPAIR CAR"},
    {"ЗАПРАВИТЬ", "REFUEL"},
    {"НЕУЯЗВИМОСТЬ ВКЛ", "INVINCIBLE ON"},
    {"НЕУЯЗВИМОСТЬ ВЫКЛ", "INVINCIBLE OFF"},
    {"ПОЛДЕНЬ", "NOON"},
    {"ПОЛНОЧЬ", "MIDNIGHT"},
    {"ЯСНО", "CLEAR SKY"},
    {"ДОЖДЬ", "RAIN"},
    {"РАССВЕТ", "SUNRISE"},
    {"К МЕТКЕ", "TO WAYPOINT"},
    {"ЛЮБИМАЯ МАШИНА", "TOP FAVORITE CAR"}};
static void draw_commands(Canvas* c, Model* m) {
    if(m->page == Commands) {
        char counter[14];
        snprintf(counter, sizeof(counter), "%u/14", (unsigned)m->current);
        strip(c, 0, "VICE MENU", counter);
        for(unsigned i = 0; i < 3; i++) {
            unsigned id = 1 + 3 * ((m->current - 1) / 3) + i;
            if(id >= CommandCount) break;
            int y = 22 + i * 12;
            row(c, y, m->current == id, TX(cheats[id]));
            if(m->current == id) canvas_set_color(c, ColorWhite);
            if(m->options.favorite == id) heart(c, 106, y - 7);
            if(!can_run(&m->frame, id)) label(c, 118, y, "-");
            canvas_set_color(c, ColorBlack);
        }
        middle(c, 62, TR("OK X2  ДОЛГО ИЗБР.", "OK X2  HOLD TO PIN"));
    } else {
        strip(
            c,
            0,
            "VICE MENU",
            m->frame.mode == 'L' ? "LIVE" :
            m->frame.mode == 'D' ? "DEMO" :
                                   "OFFLINE");
        middle(c, 25, TX(cheats[m->current]));
        if(m->page == Confirm) {
            middle(
                c,
                41,
                m->current == Waypoint    ? TR("К МЕТКЕ НА КАРТЕ?", "TO MAP PIN?") :
                m->current == FavoriteCar ? TR("ПЕРВАЯ ИЗ ИЗБР.?", "FIRST FAVORITE?") :
                                            TR("ПРИМЕНИТЬ В ИГРЕ?", "APPLY IN GAME?"));
            middle(c, 61, TR("OK ДА   НАЗАД НЕТ", "OK YES   BACK NO"));
        } else {
            const char* status[] = {
                "",
                TR("ПРОВЕРЕНО", "VERIFIED"),
                TR("ВЫЗОВ ПЕРЕДАН", "SENT TO VISE"),
                TR("ОТМЕНЕНО", "CANCELLED"),
                TR("НЕТ ПОДТВЕРЖДЕНИЯ", "NOT VERIFIED"),
                TR("НАДЕНЬТЕ БРОНЮ", "EQUIP ARMOUR FIRST"),
                TR("НЕТ ОПОРЫ", "UNSAFE GROUND"),
                TR("ПОСТАВЬТЕ МЕТКУ", "SET A WAYPOINT"),
                TR("ОЖИДАНИЕ...", "WAITING..."),
                TR("НУЖНА ИГРА", "LIVE ONLY"),
                TR("НУЖНА МАШИНА", "GET IN A VEHICLE"),
                TR("НЕДОСТУПНО", "UNAVAILABLE")};
            middle(c, 42, status[m->cmd_result]);
            if(m->cmd_result != Waiting) middle(c, 61, TR("OK - К СПИСКУ", "OK - BACK TO LIST"));
        }
    }
}
static void draw(Canvas* c, void* context) {
    App* app = context;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    app->render = app->model;
    furi_mutex_release(app->lock);
    Model* m = &app->render;
    uint32_t now = furi_get_tick();
    Frame f = m->frame;
    canvas_clear(c);
    canvas_set_font(c, FontSecondary);
    if(m->opened && now - m->opened < furi_ms_to_ticks(1050)) {
        canvas_draw_xbm(c, 44, 3, 40, 44, vice_link_logo);
        uint32_t phase = (now - m->opened) / furi_ms_to_ticks(180);
        star(c, 33, 18, phase % 3 + 1);
        star(c, 94, 29, 3 - phase % 3);
        canvas_draw_line(c, 6, 56, 19, 56);
        canvas_draw_line(c, 108, 56, 121, 56);
        middle(c, 60, "VICE LINK 1.0");
        return;
    }
    if(m->guide) {
        char number[8];
        snprintf(number, sizeof(number), "%u/3", (unsigned)m->guide);
        strip(c, 0, TR("КАК ИГРАТЬ", "QUICK GUIDE"), number);
        if(m->guide == 1) {
            middle(c, 22, TR("ВЫБЕРИТЕ СВОЮ РОЛЬ", "PICK YOUR ROLE"));
            middle(c, 34, TR("НА ЭКРАНЕ НАПАРНИК", "SEE YOUR PARTNER"));
            middle(c, 46, TR("OK МЕНЮ  v СМЕНА", "OK MENU  v SWITCH"));
        } else if(m->guide == 2) {
            middle(c, 22, TR("< > ЛИСТАТЬ ЭКРАНЫ", "< > CHANGE TABS"));
            middle(c, 34, TR("OK ЧАТ И ПОЧТА", "OK CHAT AND MAIL"));
            middle(c, 46, TR("ДОЛГО НАЗАД - ВЫХОД", "HOLD BACK TO EXIT"));
        } else {
            middle(c, 22, TR("БЕЗ ПК МОЖНО ИГРАТЬ", "PLAY OFFLINE ANYTIME"));
            middle(c, 34, TR("ИГРА НА ПК + VISE", "LIVE NEEDS PC + VISE"));
            middle(c, 46, TR("ПЕРЕНОС БАЛЛОВ НА ПК", "SYNC POINTS FROM PC"));
        }
        canvas_draw_line(c, 0, 52, 127, 52);
        middle(c, 62, m->guide == 3 ? TR("OK ГОТОВО", "OK DONE") : TR("OK ДАЛЬШЕ", "OK NEXT"));
        return;
    }
    if(m->page == Language) {
        strip(c, 0, "LANGUAGE", "ЯЗЫК");
        row(c, 28, m->lang, "ENGLISH");
        row(c, 43, !m->lang, "РУССКИЙ");
        middle(c, 61, m->lang ? "OK - SELECT" : "OK - ВЫБРАТЬ");
        return;
    }
    if(m->page == Pick) {
        draw_pick(c, m, now);
        return;
    }
    if(m->page == Prompt || m->page == Answer) {
        draw_conversation(c, m);
        return;
    }
    if(m->page == DriveView) {
        draw_trip(c, m);
        return;
    }
    if(m->page >= Hub) {
        draw_local(c, m);
        return;
    }
    if(m->page >= Commands) {
        draw_commands(c, m);
        return;
    }
    const char* titles[] = {
        name(m, 3 - m->role),
        "VICE MENU",
        TR("НА ФЛИП.", "LOCAL"),
        TR("ДНЕВНИК", "JOURNAL"),
        TR("ПРИБОРЫ", "DASH"),
        TR("ПОЕЗДКА", "TRIP"),
        TR("НАСТРОЙКИ", "SETTINGS")};
    const char* state = m->failed || m->options_error || m->road_error ? "SD ERR" :
                        f.mode == 'D'                                  ? "DEMO" :
                        f.mode == 'L' ? (f.menu ? "MENU" : "LIVE") :
                        f.mode == 'W' ? (m->ble ? "BLE" : "USB") :
                        m->ble        ? "BLE ?" :
                                        "OFFLINE";
    const char* help = TR("OK ДИАЛОГ", "OK TALK");
    if(m->page == Preferences) {
        strip(c, 0, TR("НАСТРОЙКИ", "SETTINGS"), state);
        row(c, 20, m->setting == 0, TR("ЯЗЫК / LANGUAGE", "LANGUAGE / ЯЗЫК"));
        row(c,
            31,
            m->setting == 1,
            m->ble ? TR("СВЯЗЬ - BLE", "LINK - BLE") : TR("СВЯЗЬ - USB", "LINK - USB"));
        row(c,
            42,
            m->setting == 2,
            m->profile.mute ? TR("СИГНАЛЫ ВЫКЛ", "ALERTS OFF") : TR("СИГНАЛЫ ВКЛ", "ALERTS ON"));
        row(c, 53, m->setting == 3, TR("КАК ИГРАТЬ", "QUICK GUIDE"));
        middle(
            c,
            64,
            m->starting    ? "..." :
            m->radio_error ? "BLE ERR" :
            m->ble         ? m->name :
                             TR("OK ИЗМЕНИТЬ", "OK CHANGE"));
        return;
    }
    if(m->page == List) {
        strip(c, 0, name(m, m->role), TR("ВЫ", "YOU"));
        for(unsigned i = 0; i < 4; i++) {
            unsigned id = 4 * (m->selected / 4) + i;
            row(c, 21 + i * 11, id == m->selected, TX(actions[id]));
        }
        middle(c, 64, m->selected < 4 ? "< 1/2   OK >" : "< 2/2   OK >");
        return;
    }
    strip(c, 0, titles[m->page], state);
    canvas_set_color(c, ColorWhite);
    for(int i = 0; i < Tabs; ++i) {
        if(i == m->page)
            canvas_draw_box(c, 61 + i * 3, 3, 2, 5);
        else
            canvas_draw_box(c, 61 + i * 3, 5, 2, 1);
    }
    canvas_set_color(c, ColorBlack);
    if(m->page == Home) {
        draw_home(c, m, now);
        if(!m->role)
            help = TR("ЖДЕМ ГЕРОЯ", "WAIT FOR HERO");
        else if(personal(m)->unread && !buddy(m)->sleep_until) {
            if((now / 600) % 2) envelope(c, 101, 54);
            help = TR("OK ПОЧТА", "OK MAIL");
        } else if(personal(m)->goal) {
            char until[16];
            remaining(m, until, sizeof(until));
            middle(c, 62, TR("ОБЕЩАНИЕ", "PROMISE"));
            right(c, 125, 62, until);
            canvas_draw_line(c, 0, 52, 127, 52);
            return;
        } else
            help = playing(m) ? TR("OK МЕНЮ", "OK MENU") :
                                TR("OK МЕНЮ  v РОЛЬ", "OK MENU  v ROLE");
    } else if(m->page == Vice) {
        middle(
            c,
            23,
            f.mode != 'L' ? TR("ТОЛЬКО В ИГРЕ", "LIVE GAME ONLY") :
            f.menu        ? TR("ЗАКРОЙТЕ МЕНЮ", "CLOSE VISE MENU") :
            !f.commands   ? TR("НЕТ КОМАНД", "NO COMMANDS") :
                            TR("БЫСТРЫЕ КОМАНДЫ", "QUICK ACTIONS"));
        if(m->options.favorite) {
            heart(c, 6, 33);
            label(c, 18, 40, TX(cheats[m->options.favorite]));
        } else
            middle(c, 41, TR("ВЫБЕРИТЕ ИЗБРАННОЕ", "PICK A FAVORITE"));
        help = m->options.favorite ? TR("OK ИЛИ УДЕРЖАТЬ", "OK OR HOLD OK") :
                                     TR("OK СПИСОК", "OK BROWSE");
    } else if(m->page == Stats) {
        draw_stats(c, m);
        return;
    } else if(m->page == History) {
        Story* s = personal(m);
        char count[16];
        snprintf(count, sizeof(count), "%u/%u", (unsigned)s->entries, MemoryCount);
        label(c, 3, 23, name(m, 3 - m->role));
        end_label(c, 23, count);
        if(s->grudge) {
            middle(
                c,
                36,
                s->grudge == 2 ? TR("Я РЕВНУЮ...", "JEALOUS...") : TR("МНЕ ОБИДНО", "STILL HURT"));
            middle(c, 48, TR("ОБНИМЕШЬ?", "HUG ME?"));
        } else {
            middle(c, 36, TR("МНЕ НРАВИТСЯ", "I LIKE"));
            middle(c, 48, TX(actions[favorite(s, m->role)]));
        }
        help = TR("OK ОТКРЫТЬ", "OK OPEN");
    } else if(m->page == Settings) {
        label(c, 3, 23, TR("СВЯЗЬ", "LINK"));
        end_label(c, 23, m->ble ? m->name : "USB");
        label(c, 3, 36, TR("К ПЕРЕНОСУ", "TO SYNC"));
        int d = current_profile(m)->pending;
        char text[24];
        snprintf(text, sizeof(text), "%c%d.%d", d < 0 ? '-' : '+', abs(d) / 2, abs(d) % 2 ? 5 : 0);
        right(c, 125, 36, text);
        label(c, 3, 48, TR("НА ФЛИППЕРЕ", "LOCAL BOND"));
        snprintf(text, sizeof(text), "%u/100", (unsigned)closeness(current_profile(m)));
        right(c, 125, 48, text);
        help = TR("OK НАСТРОИТЬ", "OK SETTINGS");
    } else {
        if(m->page == Journey)
            statistics(c, m);
        else if(playing(m))
            dash(c, m);
        else
            middle(c, 34, TR("ИГРА НЕ ЗАПУЩЕНА", "NO GAME"));
        help = m->page == Journey ? TR("OK ЗАЕЗДЫ", "OK RUNS") : TR("OK ДОМОЙ", "OK HOME");
    }
    if(m->feedback && now - m->feedback < furi_ms_to_ticks(1800))
        help = m->profile.mute ? TR("СИГНАЛЫ ВЫКЛ", "ALERTS OFF") : TR("СИГНАЛЫ ВКЛ", "ALERTS ON");
    canvas_draw_line(c, 0, 52, 127, 52);
    label(c, 3, 62, "<");
    end_label(c, 62, ">");
    middle(c, 62, help);
}
static void check_command(Model* m, uint32_t now, bool confirmed) {
    m->page = Outcome;
    if(m->frame.mode != 'L' || !m->role)
        m->cmd_result = NeedLive;
    else if(!m->frame.driving && (m->current == Repair || m->current == Refuel))
        m->cmd_result = NeedCar;
    else if(m->current == Waypoint && !m->frame.menu && !can_run(&m->frame, Waypoint))
        m->cmd_result = LostPin;
    else if(!can_run(&m->frame, m->current) || now - m->received > furi_ms_to_ticks(900))
        m->cmd_result = Unavailable;
    else if(!confirmed) {
        m->page = Confirm;
        m->confirm_at = now;
    } else if(now - m->confirm_at > furi_ms_to_ticks(6500))
        m->cmd_result = Blocked;
    else {
        m->cmd_result = Waiting;
        m->pending_cmd = m->current;
        m->confirm_at = now;
    }
}
static bool handle_key(Model* m, Key press, uint32_t t) {
    InputKey key = press.key;
    bool ok = key == InputKeyOk, back = key == InputKeyBack;
    bool up = key == InputKeyUp, down = key == InputKeyDown;
    bool left = key == InputKeyLeft, right_key = key == InputKeyRight;
    m->feedback = 0;
    m->opened = 0;
    if(m->guide) {
        if(press.held) return back;
        if(back)
            m->guide = 0;
        else if(left || up) {
            if(m->guide > 1) --m->guide;
        } else if(ok || right_key || down)
            m->guide = (m->guide + 1) % 4;
        return false;
    }
    if(press.held) {
        if(ok && m->page == Commands) {
            m->options.favorite = m->options.favorite == m->current ? 0 : m->current;
            m->options_dirty = true;
        } else if(ok && (m->page == Vice || m->page == Home) && m->options.favorite) {
            m->current = m->options.favorite;
            check_command(m, t, false);
        }
        return back;
    }
    if(m->page == DriveView) {
        if(back)
            m->page = Journey;
        else if(left || right_key || ok) {
            m->road_page = cycle_index(m->road_page, 3, left);
            m->road_index = 0;
        } else if(m->road_page == 2 && (up || down)) {
            m->road_index = cycle_index(m->road_index, trip(m)->book.count, up);
        }
        return false;
    }
    if(m->page >= Hub) {
        local_key(m, key);
        return false;
    }
    if(m->page == Language) {
        if(left || right_key || up || down) m->lang ^= 1;
        if(ok || back) {
            bool first = !m->options.language;
            if(back && first) return true;
            if(ok) {
                m->options.language = m->lang ? English : Russian;
                m->options_dirty = true;
            }
            if(first) m->guide = 1;
            m->page = first ? (playing(m) ? Home : Pick) : Preferences;
            m->choice = m->profile.last_hero - 1;
        }
    } else if(m->page == Preferences) {
        if(back) m->page = !playing(m) && !m->role ? Pick : Settings;
        if(up || down) m->setting = cycle_index(m->setting, 4, up);
        if(ok) {
            if(m->setting == 0) {
                m->lang = m->options.language == English;
                m->page = Language;
            } else if(m->setting == 1)
                m->starting = true;
            else if(m->setting == 2) {
                m->profile.mute ^= 1;
                m->dirty = true;
            } else
                m->guide = 1;
        }
    } else if(m->page == Commands) {
        if(back) m->page = Vice;
        if(up || down || left || right_key) {
            if(up || down)
                m->current = 1 + cycle_index(m->current - 1, CommandCount - 1, up);
            else {
                unsigned group = cycle_index((m->current - 1) / 3, 5, left);
                unsigned entry = group * 3 + (m->current - 1) % 3 + 1;
                m->current = entry < CommandCount ? entry : CommandCount - 1;
            }
        }
        if(ok) check_command(m, t, false);
    } else if(m->page == Confirm) {
        if(back) m->page = Commands;
        if(ok) check_command(m, t, true);
    } else if(m->page == Outcome) {
        if((back || ok) && m->cmd_result != Waiting) m->page = Commands;
    } else if(m->page == Pick) {
        if(back) return true;
        if(left || right_key || up || down) m->choice ^= 1;
        if(ok) {
            m->profile.last_hero = m->choice + 1;
            m->dirty = true;
            switch_role(m, m->profile.last_hero);
        }
    } else if(m->page == List) {
        if(back) {
            m->hub = MenuActions;
            go_local(m, Hub);
        }
        if(up || down) m->selected = (m->selected + (up ? 7 : 1)) % 8;
        if(left || right_key) m->selected = (m->selected + 4) % 8;
        if(ok) begin_action(m, m->selected);
        return false;
    } else if(m->page == Answer) {
        if(ok || back) {
            if(m->toast) m->toast_at = t;
            m->page = (back || m->toast || m->hub == MenuPledge) ? Hub : List;
        }
    } else if(m->page != Prompt) {
        if(back) {
            if(m->page == Home) return true;
            m->page = Home;
        }
        if(left || right_key) {
            do {
                m->page = (m->page + (left ? Tabs - 1 : 1)) % Tabs;
            } while(!m->role && (m->page == Stats || m->page == History));
        }
        if(up) {
            m->profile.mute ^= 1;
            m->dirty = true;
            m->feedback = t;
        }
        if(down && !playing(m)) {
            m->page = Pick;
            m->choice = m->profile.last_hero - 1;
            m->role = 0;
        }
        if(ok) {
            if(m->page == Settings) {
                m->page = Preferences;
                m->setting = 0;
            } else if(m->page == Vice) {
                m->page = Commands;
                m->current = 1;
            } else if(m->page == Journey) {
                m->page = DriveView;
                m->road_page = m->road_index = 0;
            } else if(m->page == Dash)
                m->page = Home;
            else if(m->role) {
                if(m->page == History) {
                    m->hub = MenuJournal;
                    go_local(m, Journal);
                } else if(m->page == Stats) {
                    m->hub = MenuScenes;
                    go_local(m, Scenes);
                    m->cursor = (uint8_t)stage(current_profile(m));
                } else {
                    m->hub = personal(m)->unread && !buddy(m)->sleep_until ? MenuMail :
                             personal(m)->goal                             ? MenuPledge :
                                                                             MenuActions;
                    go_local(m, Hub);
                }
            }
        }
        return false;
    }
    if(m->page == Prompt) {
        if(back) m->page = m->hub == MenuPledge ? Pledge : List;
        if(up || down) m->choice = (m->choice + (up ? 2 : 1)) % 3;
        if(ok) finish_action(m);
    }
    return false;
}
int32_t vicelink_app(void* args) {
    UNUSED(args);
    App* app = calloc(1, sizeof(App));
    app->lock = furi_mutex_alloc(FuriMutexTypeNormal);
    app->keys = furi_message_queue_alloc(8, sizeof(Key));
    Model* m = &app->model;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, SAVE_DIR);
    m->now = furi_hal_rtc_get_timestamp();
    load_road(&m->trip[0]);
    m->profile = load_profile(m->now);
    m->demo = initial_profile(m->now, 1, NULL);
    seed_stories(&m->demo, m->now);
    m->dirty = true;
    Options saved;
    if(saved_struct_load(OPTIONS_FILE, &saved, sizeof(saved), 0x57, 1) &&
       saved.language >= Russian && saved.language <= English && saved.favorite < CommandCount)
        m->options = saved;
    m->lang = m->options.language != Russian;
    for(int i = 1; i <= 2; ++i)
        for(int a = 0; a < ActionCount; ++a)
            m->variants[0][i][a] = (m->profile.buddy[i].last + a) % 3;
    switch_role(m, 0);
    m->choice = m->profile.last_hero - 1;
    m->opened = furi_get_tick();
    Gui* gui = furi_record_open(RECORD_GUI);
    NotificationApp* notifications = furi_record_open(RECORD_NOTIFICATION);
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw, app);
    view_port_input_callback_set(vp, input, app);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);
    CliRegistry* cli = furi_record_open(RECORD_CLI);
    cli_registry_add_command(
        cli, COMMAND, CliCommandFlagParallelSafe | CliCommandFlagUseShellThread, link_command, app);
    uint32_t second = furi_get_tick(), retry = second, road_retry = second;
    bool lit = false, quit = false;
    while(!quit) {
        Key key;
        bool pressed = furi_message_queue_get(
                           app->keys, &key, furi_ms_to_ticks(app->radio.ready ? 35 : 100)) ==
                       FuriStatusOk;
        uint8_t packet[WIRE_SIZE];
        if(app->radio.ready &&
           furi_message_queue_get(app->radio.inbox, packet, 0) == FuriStatusOk &&
           exchange(app, true, packet))
            ble_gatt_characteristic_update(app->radio.service, &app->radio.output, packet);
        uint32_t now = furi_get_tick();
        furi_mutex_acquire(app->lock, FuriWaitForever);
        if(m->frame.mode && now - m->received > furi_ms_to_ticks(3000))
            receive(m, (Frame){0}, now);
        bool tick = now - second >= furi_ms_to_ticks(1000);
        if(tick || pressed) {
            if(tick) {
                if(playing(m)) trip(m)->seconds++;
                second = now;
            }
            m->now = furi_hal_rtc_get_timestamp();
            if(m->frame.mode == 'D')
                update_life(&m->demo, m->now);
            else if(update_life(&m->profile, m->now))
                m->dirty = true;
        }
        if(m->page == Confirm && now - m->confirm_at > furi_ms_to_ticks(6500)) {
            m->page = Outcome;
            m->cmd_result = Blocked;
        }
        if(m->cmd_result == Waiting &&
           now - m->confirm_at > furi_ms_to_ticks(m->current >= Waypoint ? 10500 : 3000)) {
            m->pending_cmd = 0;
            m->cmd_result = Unknown;
        }
        if(m->page == Hub && m->toast && now - m->toast_at > furi_ms_to_ticks(3000)) m->toast = 0;
        if(pressed) quit = handle_key(m, key, now);
        if(m->role) {
            Story* live = story(current_profile(m), m->role);
            uint8_t* seen = &m->seen[m->frame.mode == 'D'][m->role];
            if(live->unread && *seen != live->unread && !buddy(m)->sleep_until) m->alert = true;
            *seen = live->unread;
        }
        if(m->trip[0].save &&
           (!m->road_error || now - road_retry > furi_ms_to_ticks(5000) || quit)) {
            m->road_error = !store_road(&m->trip[0]);
            road_retry = now;
        }
        if(m->options_dirty) {
            m->options_error =
                !saved_struct_save(OPTIONS_FILE, &m->options, sizeof(Options), 0x57, 1);
            m->options_dirty = false;
        }
        bool alert = m->alert && !m->profile.mute;
        bool lucia = m->role == 1;
        bool active = playing(m), starting = m->starting;
        m->alert = false;
        if(m->dirty && (!m->failed || now - retry > furi_ms_to_ticks(5000) || quit)) {
            m->failed = !store_profile(&m->profile);
            m->dirty = m->failed;
            retry = now;
        }
        furi_mutex_release(app->lock);
        if(starting) {
            view_port_update(vp);
            bool opening = !app->radio.bt;
            if(opening)
                radio_open(&app->radio);
            else
                radio_close(&app->radio);
            furi_mutex_acquire(app->lock, FuriWaitForever);
            m->ble = app->radio.ready;
            m->radio_error = opening && !m->ble;
            memcpy(m->name, app->radio.name, sizeof(m->name));
            m->starting = false;
            bool live = playing(m);
            receive(m, (Frame){0}, furi_get_tick());
            if(live) {
                m->page = Preferences;
                m->role = 0;
            }
            furi_mutex_release(app->lock);
        }
        if(lit != active) {
            lit = active;
            notification_message(
                notifications,
                lit ? &sequence_display_backlight_enforce_on :
                      &sequence_display_backlight_enforce_auto);
        }
        if(alert) {
            notification_message(notifications, &sequence_single_vibro);
            notification_message(
                notifications, lucia ? &sequence_blink_magenta_100 : &sequence_blink_cyan_100);
        }
        view_port_update(vp);
    }
    cli_registry_delete_command(cli, COMMAND);
    if(lit) notification_message(notifications, &sequence_display_backlight_enforce_auto);
    radio_close(&app->radio);
    furi_delay_ms(80);
    furi_record_close(RECORD_CLI);
    view_port_enabled_set(vp, false);
    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    store_profile(&m->profile);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_message_queue_free(app->keys);
    furi_mutex_free(app->lock);
    free(app);
    return 0;
}
