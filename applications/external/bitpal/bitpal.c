/**
 * BitPal — a 90s-style virtual pet for Flipper Zero.
 * Same rules, sprites and life cycle as the BitPal web version.
 *
 * Controls
 *   Arrows      pick an icon (left column / right column)
 *   OK          use the selected icon / confirm
 *   Back        cancel (with nothing selected: show the clock)
 *   Hold OK     settings (time mode, sound, new egg)
 *   Hold Back   save and exit
 */
#include <furi.h>
#include <furi_hal_rtc.h>
#include <furi_hal_random.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>

#include "sprites.h"

/* ---------------- constants ---------------- */
#define MIN_S           60u
#define HOUR_S          3600u
#define DAY_S           86400u
#define TICK_S          5u
#define CALL_TIMEOUT    (15u * MIN_S)
#define HATCH_TIME      60u
#define MAX_CATCHUP     (30u * DAY_S)
#define MISBEHAVE_EVERY (3u * HOUR_S)
#define SNACK_UNIT      (30u * MIN_S)
#define SAVE_EVERY      120u

#define SAVE_PATH   APP_DATA_PATH("pet.dat")
#define PET_MAGIC   0x31545042u /* "BPT1" */
#define PET_VERSION 1

#define W   32
#define H   16
#define MX  16 /* matrix origin on the 128x64 screen, 3px per dot */
#define MY  8
#define DOT 3

typedef enum {
    F_EGG,
    F_BABY,
    F_CHILD,
    F_TEENA,
    F_TEENB,
    F_ADA,
    F_ADB,
    F_ADC,
    F_ADD,
    F_COUNT
} Form;
typedef enum {
    ST_EGG,
    ST_BABY,
    ST_CHILD,
    ST_TEEN,
    ST_ADULT
} Stage;

typedef struct {
    Stage stage;
    const char* label;
    uint32_t hunger_every, happy_every, poop_every;
    uint16_t weight;
    int8_t bed, wake;
    uint32_t next;
    uint8_t life;
} FormInfo;

static const FormInfo FORMS[F_COUNT] = {
    [F_EGG] = {ST_EGG, "Egg", 0, 0, 0, 5, -1, -1, 0, 0},
    [F_BABY] = {ST_BABY, "Baby", 3 * MIN_S, 210, 4 * MIN_S, 5, -1, -1, 60 * MIN_S, 0},
    [F_CHILD] = {ST_CHILD, "Kid", 25 * MIN_S, 30 * MIN_S, 45 * MIN_S, 10, 20, 9, 24 * HOUR_S, 0},
    [F_TEENA] = {ST_TEEN, "Pipit", 45 * MIN_S, 50 * MIN_S, 60 * MIN_S, 20, 21, 9, 48 * HOUR_S, 0},
    [F_TEENB] = {ST_TEEN, "Grub", 35 * MIN_S, 40 * MIN_S, 50 * MIN_S, 20, 21, 9, 48 * HOUR_S, 0},
    [F_ADA] = {ST_ADULT, "Mochi", 75 * MIN_S, 80 * MIN_S, 90 * MIN_S, 25, 22, 9, 0, 16},
    [F_ADB] = {ST_ADULT, "Pompom", 60 * MIN_S, 60 * MIN_S, 75 * MIN_S, 30, 21, 8, 0, 13},
    [F_ADC] = {ST_ADULT, "Snaggle", 50 * MIN_S, 50 * MIN_S, 60 * MIN_S, 35, 23, 10, 0, 10},
    [F_ADD] = {ST_ADULT, "Blorp", 40 * MIN_S, 40 * MIN_S, 50 * MIN_S, 40, 21, 9, 0, 7},
};

enum {
    C_HUNGER,
    C_HAPPY,
    C_LIGHTS,
    C_MISBEHAVE,
    C_COUNT
};
enum {
    CALL_NONE = 0,
    CALL_ACTIVE = 1,
    CALL_EXPIRED = 2
};
enum {
    CAUSE_NONE,
    CAUSE_SICK,
    CAUSE_HUNGER,
    CAUSE_OLD
};
static const char* const CAUSES[] = {"", "sickness", "hunger", "old age"};

#define EV_CALL    (1u << 0)
#define EV_HATCH   (1u << 1)
#define EV_EVOLVE  (1u << 2)
#define EV_SLEEP   (1u << 3)
#define EV_DEATH   (1u << 4)
#define EV_SICK    (1u << 5)
#define EV_CATCHUP (1u << 31)

typedef struct {
    uint32_t start;
    uint8_t st;
} Call;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t paused_mode, sound; /* settings survive new eggs */
    uint16_t gen, best;
    uint8_t form, dead, cause;
    uint16_t age_at_death;
    uint32_t laid, hatched, stage_start, last_sim, dead_at;
    uint8_t hunger, happy, discipline;
    uint16_t weight;
    uint8_t cm, dm;
    uint16_t total_cm;
    uint8_t sick, doses;
    uint32_t sick_acc, starve_acc;
    uint8_t npoops;
    uint32_t poops[4];
    uint32_t poop_acc, poop_next, hunger_acc, happy_acc;
    uint8_t asleep, lights;
    uint32_t snack_load;
    Call calls[C_COUNT];
} Pet;

/* ---------------- random ---------------- */
static uint32_t rng_state = 0x1234567u;
static uint32_t rng(void) {
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return rng_state = x;
}
static float rndf(void) {
    return (float)(rng() >> 8) * (1.0f / 16777216.0f);
}
static uint32_t jitter(uint32_t v) {
    return (uint32_t)((float)v * (0.75f + rndf() * 0.5f));
}

/* ---------------- simulation ---------------- */
static void
    pet_new(Pet* p, uint32_t t, uint16_t gen, uint16_t best, uint8_t paused, uint8_t sound) {
    memset(p, 0, sizeof(*p));
    p->magic = PET_MAGIC;
    p->version = PET_VERSION;
    p->paused_mode = paused;
    p->sound = sound;
    p->gen = gen;
    p->best = best;
    p->form = F_EGG;
    p->laid = t;
    p->stage_start = t;
    p->last_sim = t;
    p->weight = 5;
    p->lights = 1;
}

/* Shift every stored timestamp (modular, so a "negative" delta works too). */
static void pet_shift(Pet* p, uint32_t delta) {
    p->laid += delta;
    if(p->hatched) p->hatched += delta;
    p->stage_start += delta;
    p->last_sim += delta;
    for(int i = 0; i < p->npoops; i++)
        p->poops[i] += delta;
    for(int k = 0; k < C_COUNT; k++)
        if(p->calls[k].st != CALL_NONE) p->calls[k].start += delta;
}

static bool any_active(const Pet* p) {
    for(int k = 0; k < C_COUNT; k++)
        if(p->calls[k].st == CALL_ACTIVE) return true;
    return false;
}

static void sync_calls(Pet* p) {
    if(p->hunger > 0) p->calls[C_HUNGER].st = CALL_NONE;
    if(p->happy > 0) p->calls[C_HAPPY].st = CALL_NONE;
    if(!(p->asleep && p->lights)) p->calls[C_LIGHTS].st = CALL_NONE;
}

static void update_call(Pet* p, int k, bool cond, uint32_t t, uint32_t* ev) {
    Call* c = &p->calls[k];
    if(!cond) {
        c->st = CALL_NONE;
        return;
    }
    if(c->st == CALL_NONE) {
        c->st = CALL_ACTIVE;
        c->start = t;
        *ev |= EV_CALL;
        return;
    }
    if(c->st == CALL_ACTIVE && t - c->start >= CALL_TIMEOUT) {
        c->st = CALL_EXPIRED;
        if(p->cm < 255) p->cm++;
        p->total_cm++;
    }
}

static void make_sick(Pet* p, uint32_t* ev) {
    if(p->sick) return;
    p->sick = 1;
    p->doses = rndf() < 0.5f ? 1 : 2;
    p->sick_acc = 0;
    *ev |= EV_SICK;
}

static void die(Pet* p, uint32_t t, uint8_t cause, uint32_t* ev) {
    p->dead = 1;
    p->dead_at = t;
    p->cause = cause;
    p->age_at_death = p->hatched ? (uint16_t)((t - p->hatched) / DAY_S) : 0;
    if(p->age_at_death > p->best) p->best = p->age_at_death;
    memset(p->calls, 0, sizeof(p->calls));
    p->asleep = 0;
    p->lights = 1;
    *ev |= EV_DEATH;
}

static void evolve(Pet* p, uint32_t t, uint32_t* ev) {
    uint8_t old = p->form, nf;
    switch(old) {
    case F_BABY:
        nf = F_CHILD;
        break;
    case F_CHILD:
        nf = p->cm <= 2 ? F_TEENA : F_TEENB;
        break;
    case F_TEENA:
        nf = p->cm <= 2 ? (p->dm <= 1 ? F_ADA : F_ADB) : F_ADC;
        break;
    case F_TEENB:
        nf = (p->cm <= 2 && p->dm <= 1) ? F_ADB : (p->cm <= 4 ? F_ADC : F_ADD);
        break;
    default:
        return;
    }
    uint16_t extra = p->weight > FORMS[old].weight ? p->weight - FORMS[old].weight : 0;
    p->form = nf;
    p->stage_start = t;
    p->cm = 0;
    p->dm = 0;
    p->weight = FORMS[nf].weight + extra;
    *ev |= EV_EVOLVE;
}

static void sim_step(Pet* p, uint32_t t, uint32_t* ev) {
    if(p->dead) return;
    if(p->form == F_EGG) {
        if(t - p->laid >= HATCH_TIME) {
            p->form = F_BABY;
            p->hatched = t;
            p->stage_start = t;
            p->hunger = 0;
            p->happy = 0;
            p->weight = FORMS[F_BABY].weight;
            p->poop_next = jitter(FORMS[F_BABY].poop_every);
            *ev |= EV_HATCH;
        }
        return;
    }
    const FormInfo* F = &FORMS[p->form];

    /* sleep schedule: the Flipper RTC holds local time */
    uint32_t hr = (t / HOUR_S) % 24;
    bool should_sleep = F->bed >= 0 && (hr >= (uint32_t)F->bed || hr < (uint32_t)F->wake);
    if(should_sleep && !p->asleep) {
        p->asleep = 1;
        p->calls[C_MISBEHAVE].st = CALL_NONE;
        *ev |= EV_SLEEP;
    } else if(!should_sleep && p->asleep) {
        p->asleep = 0;
        p->lights = 1;
    }

    if(!p->asleep) {
        p->hunger_acc += TICK_S;
        if(p->hunger_acc >= F->hunger_every) {
            p->hunger_acc = 0;
            if(p->hunger) p->hunger--;
        }
        p->happy_acc += TICK_S;
        if(p->happy_acc >= (p->sick ? F->happy_every / 2 : F->happy_every)) {
            p->happy_acc = 0;
            if(p->happy) p->happy--;
        }
        p->poop_acc += TICK_S;
        if(p->poop_acc >= p->poop_next) {
            p->poop_acc = 0;
            p->poop_next = jitter(F->poop_every);
            if(p->npoops < 4) p->poops[p->npoops++] = t;
        }
        p->snack_load = p->snack_load > TICK_S ? p->snack_load - TICK_S : 0;

        if(!p->sick) {
            float pr = 0;
            for(int i = 0; i < p->npoops; i++)
                if(t - p->poops[i] > 20 * MIN_S) pr += (float)TICK_S / (3 * HOUR_S);
            if(p->weight > F->weight + 15) pr += (float)TICK_S / (6 * HOUR_S);
            if(pr > 0 && rndf() < pr) make_sick(p, ev);
        } else {
            p->sick_acc += TICK_S;
            if(p->sick_acc >= 8 * HOUR_S) {
                die(p, t, CAUSE_SICK, ev);
                return;
            }
        }

        if(p->hunger == 0) {
            p->starve_acc += TICK_S;
            if(p->starve_acc >= 12 * HOUR_S) {
                die(p, t, CAUSE_HUNGER, ev);
                return;
            }
        } else {
            p->starve_acc = 0;
        }

        if(F->stage != ST_BABY && p->calls[C_MISBEHAVE].st == CALL_NONE && p->discipline < 100 &&
           !any_active(p) && rndf() < (float)TICK_S / MISBEHAVE_EVERY) {
            p->calls[C_MISBEHAVE].st = CALL_ACTIVE;
            p->calls[C_MISBEHAVE].start = t;
            *ev |= EV_CALL;
        }
    }

    update_call(p, C_HUNGER, p->hunger == 0 && !p->asleep, t, ev);
    update_call(p, C_HAPPY, p->happy == 0 && !p->asleep, t, ev);
    update_call(p, C_LIGHTS, p->asleep && p->lights, t, ev);
    Call* mb = &p->calls[C_MISBEHAVE];
    if(mb->st == CALL_ACTIVE && t - mb->start >= CALL_TIMEOUT) {
        if(p->dm < 255) p->dm++;
        mb->st = CALL_NONE;
    }

    if(!p->asleep && F->next && t - p->stage_start >= F->next) evolve(p, t, ev);

    const FormInfo* F2 = &FORMS[p->form];
    if(F2->life) {
        int life = (int)F2->life - (int)(p->total_cm / 3);
        if(life < 4) life = 4;
        if(t - p->hatched >= (uint32_t)life * DAY_S) die(p, t, CAUSE_OLD, ev);
    }
}

/* ---------------- app ---------------- */
typedef enum {
    M_IDLE,
    M_HATCH,
    M_EVOLVE,
    M_HAPPY,
    M_REFUSE,
    M_SCOLD,
    M_EAT,
    M_MED,
    M_FLUSH,
    M_FOODMENU,
    M_LIGHTMENU,
    M_METER,
    M_GAME,
    M_CLOCK,
    M_DEAD,
    M_SETTINGS,
    M_SPLASH,
} Mode;

typedef enum {
    G_WAIT,
    G_MOVE,
    G_RESULT,
    G_FINAL
} GamePhase;

typedef struct {
    Pet pet;
    uint8_t fb[H][W];
    Mode mode;
    int8_t sel;
    uint32_t t0;
    int cur, page, n;
    const Spr* food;
    bool cured;
    GamePhase phase;
    int round, wins, guess, dir;
    bool win;
    uint32_t pt;
    bool armed;
    int pet_x, pet_dir;
    uint32_t pet_last;
    uint32_t last_now, last_save;
    bool loading;
    FuriMutex* mutex;
    FuriMessageQueue* queue;
    ViewPort* vp;
    Gui* gui;
    NotificationApp* notif;
} App;

/* ---------------- sound ---------------- */
static const NotificationSequence s_click =
    {&message_note_c7, &message_delay_25, &message_sound_off, NULL};
static const NotificationSequence s_ok = {
    &message_note_g6,
    &message_delay_50,
    &message_note_c7,
    &message_delay_50,
    &message_sound_off,
    NULL};
static const NotificationSequence s_no = {
    &message_note_c5,
    &message_delay_100,
    &message_sound_off,
    &message_delay_50,
    &message_note_g4,
    &message_delay_100,
    &message_delay_50,
    &message_sound_off,
    NULL};
static const NotificationSequence s_call = {
    &message_display_backlight_on,
    &message_vibro_on,
    &message_note_e7,
    &message_delay_100,
    &message_sound_off,
    &message_vibro_off,
    &message_delay_50,
    &message_note_e7,
    &message_delay_100,
    &message_sound_off,
    &message_delay_50,
    &message_note_e7,
    &message_delay_100,
    &message_sound_off,
    NULL};
static const NotificationSequence s_call_quiet = {
    &message_display_backlight_on,
    &message_vibro_on,
    &message_delay_250,
    &message_vibro_off,
    NULL};
static const NotificationSequence s_eat = {
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_delay_100,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_delay_100,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    NULL};
static const NotificationSequence s_happy = {
    &message_note_e6,
    &message_delay_50,
    &message_note_g6,
    &message_delay_50,
    &message_note_c7,
    &message_delay_100,
    &message_sound_off,
    NULL};
static const NotificationSequence s_win = {
    &message_note_g6,
    &message_delay_50,
    &message_note_c7,
    &message_delay_100,
    &message_sound_off,
    NULL};
static const NotificationSequence s_lose = {
    &message_note_g5,
    &message_delay_100,
    &message_note_c5,
    &message_delay_100,
    &message_delay_50,
    &message_sound_off,
    NULL};
static const NotificationSequence s_hatch = {
    &message_note_c6,
    &message_delay_100,
    &message_note_e6,
    &message_delay_100,
    &message_note_g6,
    &message_delay_100,
    &message_note_c7,
    &message_delay_250,
    &message_sound_off,
    NULL};
static const NotificationSequence s_evolve = {
    &message_note_c6,
    &message_delay_50,
    &message_note_e6,
    &message_delay_50,
    &message_note_g6,
    &message_delay_50,
    &message_note_c7,
    &message_delay_50,
    &message_note_g6,
    &message_delay_50,
    &message_note_c7,
    &message_delay_50,
    &message_note_e7,
    &message_delay_250,
    &message_sound_off,
    NULL};
static const NotificationSequence s_death = {
    &message_note_g6,
    &message_delay_250,
    &message_note_e6,
    &message_delay_250,
    &message_note_c6,
    &message_delay_250,
    &message_note_g5,
    &message_delay_500,
    &message_sound_off,
    NULL};
static const NotificationSequence s_med = {
    &message_note_a6,
    &message_delay_50,
    &message_sound_off,
    &message_delay_50,
    &message_note_a6,
    &message_delay_50,
    &message_sound_off,
    &message_delay_50,
    &message_note_d7,
    &message_delay_100,
    &message_sound_off,
    NULL};
static const NotificationSequence s_flush = {
    &message_note_a5,
    &message_delay_50,
    &message_note_b5,
    &message_delay_50,
    &message_note_c6,
    &message_delay_50,
    &message_note_d6,
    &message_delay_50,
    &message_note_f6,
    &message_delay_100,
    &message_sound_off,
    NULL};
static const NotificationSequence s_scold = {
    &message_note_a4,
    &message_delay_100,
    &message_sound_off,
    &message_delay_50,
    &message_note_a4,
    &message_delay_100,
    &message_delay_50,
    &message_sound_off,
    NULL};

static void play(App* a, const NotificationSequence* s) {
    if(s == (const NotificationSequence*)&s_call) {
        notification_message(
            a->notif,
            a->pet.sound ? (const NotificationSequence*)&s_call :
                           (const NotificationSequence*)&s_call_quiet);
        return;
    }
    if(a->pet.sound) notification_message(a->notif, s);
}

/* ---------------- persistence ---------------- */
static void pet_save(App* a) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    if(storage_file_open(f, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(f, &a->pet, sizeof(Pet));
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    a->last_save = furi_hal_rtc_get_timestamp();
}

static bool pet_load(App* a) {
    bool ok = false;
    Pet tmp;
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    if(storage_file_open(f, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        if(storage_file_read(f, &tmp, sizeof(Pet)) == sizeof(Pet) && tmp.magic == PET_MAGIC &&
           tmp.version == PET_VERSION && tmp.form < F_COUNT && tmp.npoops <= 4) {
            a->pet = tmp;
            ok = true;
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

/* ---------------- frame buffer ---------------- */
static void clr(App* a) {
    memset(a->fb, 0, sizeof(a->fb));
}
static void fill_all(App* a) {
    memset(a->fb, 1, sizeof(a->fb));
}
static void px(App* a, int x, int y, uint8_t v) {
    if(x >= 0 && x < W && y >= 0 && y < H) a->fb[y][x] = v;
}
static void
    draw_spr(App* a, const Spr* s, int x, int y, bool flip, uint8_t val, bool sleep, int cut) {
    for(int j = 0; j < s->h; j++) {
        for(int i = 0; i < s->w; i++) {
            char c = s->d[j * s->w + i];
            if(c == '.' || i >= cut) continue;
            if(c == 'e' && sleep) {
                char below = j + 1 < s->h ? s->d[(j + 1) * s->w + i] : '.';
                char above = j > 0 ? s->d[(j - 1) * s->w + i] : '.';
                if(below == 'e' || above != 'e') continue;
            }
            px(a, flip ? x + s->w - 1 - i : x + i, y + j, val);
        }
    }
}
#define SPR(a, s, x, y) draw_spr(a, s, x, y, false, 1, false, 99)

static const Glyph* glyph(char c) {
    if(c >= 'a' && c <= 'z') c -= 32;
    const Glyph* q = NULL;
    for(size_t i = 0; i < FONT_COUNT; i++) {
        if(FONT[i].c == c) return &FONT[i];
        if(FONT[i].c == '?') q = &FONT[i];
    }
    return q;
}
static int text_w(const char* s) {
    int w = 0;
    for(; *s; s++)
        w += glyph(*s)->w + 1;
    return w ? w - 1 : 0;
}
static void text(App* a, const char* s, int x, int y, uint8_t v) {
    for(; *s; s++) {
        const Glyph* g = glyph(*s);
        for(int j = 0; j < 5; j++)
            for(int i = 0; i < g->w; i++)
                if(g->d[j * g->w + i] == '#') px(a, x + i, y + j, v);
        x += g->w + 1;
    }
}
static void ctext(App* a, const char* s, int y) {
    text(a, s, (W - text_w(s)) / 2, y, 1);
}
static void rtext(App* a, const char* s, int y) {
    text(a, s, W - text_w(s), y, 1);
}

/* ---------------- UI helpers ---------------- */
static void set_mode(App* a, Mode m) {
    a->mode = m;
    a->t0 = furi_get_tick();
}
static bool misbehaving(const Pet* p) {
    return p->calls[C_MISBEHAVE].st == CALL_ACTIVE;
}
static bool attention(const Pet* p) {
    return !p->dead && any_active(p);
}
static const Spr* frame_of(const Pet* p, int fr) {
    int idx = p->form == F_EGG ? 0 : p->form - F_BABY;
    return PET_FRAMES[idx][fr & 1];
}
static int cx(const Spr* s) {
    return (W - s->w) / 2;
}
static uint32_t now_s(void) {
    return furi_hal_rtc_get_timestamp();
}

static void refuse(App* a) {
    play(a, &s_no);
    set_mode(a, M_REFUSE);
}

static void new_egg(App* a) {
    Pet* p = &a->pet;
    pet_new(p, now_s(), p->gen + 1, p->best, p->paused_mode, p->sound);
    a->sel = -1;
    set_mode(a, M_IDLE);
    pet_save(a);
    play(a, &s_ok);
}

static void activate(App* a, int i) {
    Pet* p = &a->pet;
    if(p->asleep && i != 1 && i != 5) {
        play(a, &s_no);
        return;
    }
    switch(i) {
    case 0:
        play(a, &s_ok);
        a->cur = 0;
        set_mode(a, M_FOODMENU);
        break;
    case 1:
        play(a, &s_ok);
        a->cur = p->lights ? 0 : 1;
        set_mode(a, M_LIGHTMENU);
        break;
    case 2:
        if(misbehaving(p) || p->sick) {
            refuse(a);
            break;
        }
        play(a, &s_ok);
        a->round = 0;
        a->wins = 0;
        a->phase = G_WAIT;
        a->pt = furi_get_tick();
        set_mode(a, M_GAME);
        break;
    case 3:
        if(!p->sick) {
            refuse(a);
            break;
        }
        if(p->doses) p->doses--;
        a->cured = p->doses == 0;
        if(a->cured) {
            p->sick = 0;
            p->sick_acc = 0;
        }
        play(a, &s_med);
        set_mode(a, M_MED);
        break;
    case 4:
        a->n = p->npoops;
        p->npoops = 0;
        play(a, &s_flush);
        set_mode(a, M_FLUSH);
        break;
    case 5:
        play(a, &s_ok);
        a->page = 0;
        set_mode(a, M_METER);
        break;
    case 6:
        if(!misbehaving(p)) {
            refuse(a);
            break;
        }
        p->discipline = p->discipline + 25 > 100 ? 100 : p->discipline + 25;
        p->calls[C_MISBEHAVE].st = CALL_NONE;
        play(a, &s_scold);
        set_mode(a, M_SCOLD);
        break;
    }
}

static void choose_food(App* a, int cur) {
    Pet* p = &a->pet;
    if(misbehaving(p)) {
        refuse(a);
        return;
    }
    if(cur == 0) {
        if(p->hunger >= 4) {
            refuse(a);
            return;
        }
        p->hunger++;
        p->weight += 1;
        p->starve_acc = 0;
        a->food = &SPR_MEAL;
    } else {
        if(p->happy < 4) p->happy++;
        p->weight += 2;
        p->snack_load += SNACK_UNIT;
        uint32_t ev = 0;
        if(p->snack_load > 3 * SNACK_UNIT && rndf() < 0.3f) make_sick(p, &ev);
        a->food = &SPR_SNACK;
    }
    sync_calls(p);
    play(a, &s_eat);
    set_mode(a, M_EAT);
}

/* icon grid: left column 0..3, right column 4..7 (7 = attention, not selectable) */
static void nav(App* a, InputKey k) {
    int s = a->sel;
    if(s < 0) {
        s = k == InputKeyRight ? 4 : (k == InputKeyUp ? 3 : 0);
    } else {
        int col = s / 4, row = s % 4;
        if(k == InputKeyUp)
            row = (row + 3) % 4;
        else if(k == InputKeyDown)
            row = (row + 1) % 4;
        else
            col ^= 1;
        s = col * 4 + row;
        if(s == 7) s = k == InputKeyDown ? 4 : 6;
    }
    a->sel = s;
    play(a, &s_click);
}

/* returns false to exit the app */
static bool handle_input(App* a, InputEvent* e) {
    Pet* p = &a->pet;
    if(e->type == InputTypeLong && e->key == InputKeyBack) return false;
    if(a->mode == M_SPLASH) {
        if(e->type == InputTypeShort) set_mode(a, p->dead ? M_DEAD : M_IDLE);
        return true;
    }
    if(e->type == InputTypeLong && e->key == InputKeyOk && a->mode != M_SETTINGS) {
        a->cur = 0;
        a->armed = false;
        play(a, &s_ok);
        set_mode(a, M_SETTINGS);
        return true;
    }
    if(e->type != InputTypeShort) return true;
    InputKey k = e->key;

    if(a->mode == M_SETTINGS) {
        if(k == InputKeyBack) {
            a->armed = false;
            play(a, &s_click);
            set_mode(a, p->dead ? M_DEAD : M_IDLE);
        } else if(k == InputKeyUp || k == InputKeyDown) {
            a->cur = (a->cur + (k == InputKeyUp ? 2 : 1)) % 3;
            a->armed = false;
            play(a, &s_click);
        } else if(k == InputKeyOk || k == InputKeyLeft || k == InputKeyRight) {
            if(a->cur == 0) {
                p->paused_mode ^= 1;
                play(a, &s_ok);
            } else if(a->cur == 1) {
                p->sound ^= 1;
                play(a, &s_ok);
            } else if(k == InputKeyOk) {
                if(a->armed) {
                    a->armed = false;
                    new_egg(a);
                } else {
                    a->armed = true;
                    play(a, &s_click);
                }
            }
            pet_save(a);
        }
        return true;
    }

    if(p->dead) {
        if(k == InputKeyOk)
            new_egg(a);
        else
            play(a, &s_click);
        return true;
    }

    switch(a->mode) {
    case M_IDLE:
        if(p->form == F_EGG) {
            play(a, &s_click);
            if(k == InputKeyBack) set_mode(a, M_CLOCK);
            break;
        }
        if(k == InputKeyOk) {
            if(a->sel >= 0)
                activate(a, a->sel);
            else
                play(a, &s_click);
        } else if(k == InputKeyBack) {
            play(a, &s_click);
            if(a->sel >= 0)
                a->sel = -1;
            else
                set_mode(a, M_CLOCK);
        } else {
            nav(a, k);
        }
        break;
    case M_FOODMENU:
    case M_LIGHTMENU:
        if(k == InputKeyUp || k == InputKeyDown) {
            a->cur ^= 1;
            play(a, &s_click);
        } else if(k == InputKeyOk) {
            if(a->mode == M_FOODMENU) {
                choose_food(a, a->cur);
            } else {
                p->lights = a->cur == 0;
                sync_calls(p);
                play(a, &s_ok);
                set_mode(a, M_IDLE);
            }
        } else if(k == InputKeyBack) {
            play(a, &s_click);
            set_mode(a, M_IDLE);
        }
        break;
    case M_METER:
        play(a, &s_click);
        if(k == InputKeyBack)
            set_mode(a, M_IDLE);
        else if(k == InputKeyUp || k == InputKeyLeft)
            a->page = (a->page + 3) % 4;
        else
            a->page = (a->page + 1) % 4;
        break;
    case M_GAME:
        if(k == InputKeyBack) {
            play(a, &s_click);
            set_mode(a, M_IDLE);
        } else if(a->phase == G_WAIT && (k == InputKeyLeft || k == InputKeyRight)) {
            play(a, &s_click);
            a->guess = k == InputKeyLeft ? 0 : 1;
            a->dir = rndf() < 0.5f ? 0 : 1;
            a->phase = G_MOVE;
            a->pt = furi_get_tick();
        }
        break;
    case M_CLOCK:
        play(a, &s_click);
        set_mode(a, M_IDLE);
        break;
    default:
        break; /* animations ignore input */
    }
    return true;
}

/* ---------------- scenes ---------------- */
static const int POOP_POS[4][2] = {{25, 10}, {25, 2}, {18, 10}, {18, 2}};
static void draw_poops(App* a, int n, int fr) {
    for(int k = 0; k < n; k++)
        SPR(a, fr ? &SPR_POOP_1 : &SPR_POOP_0, POOP_POS[k][0], POOP_POS[k][1]);
}
static int poop_cols(int n) {
    return n == 0 ? 0 : (n <= 2 ? 1 : 2);
}

static void sparkles(App* a, uint32_t ms) {
    if((ms / 200) % 2) {
        SPR(a, &SPR_SPARK, 0, 1);
        SPR(a, &SPR_SPARK, 27, 1);
    } else {
        SPR(a, &SPR_SPARK, 1, 8);
        SPR(a, &SPR_SPARK, 26, 8);
    }
}

static void step_pet(App* a, uint32_t ms, const Spr* s) {
    if(ms - a->pet_last < 500) return;
    a->pet_last = ms;
    if(rndf() < 0.2f) a->pet_dir = -a->pet_dir;
    if(rndf() < 0.7f) a->pet_x += a->pet_dir * (rndf() < 0.3f ? 2 : 1);
    int min_x = a->pet.sick ? 8 : 0;
    int max_x = W - s->w - poop_cols(a->pet.npoops) * 7;
    if(max_x < min_x) max_x = min_x;
    if(a->pet_x <= min_x) {
        a->pet_x = min_x;
        a->pet_dir = 1;
    }
    if(a->pet_x >= max_x) {
        a->pet_x = max_x;
        a->pet_dir = -1;
    }
}

static void draw_idle(App* a, uint32_t ms, int fr) {
    Pet* p = &a->pet;
    if(p->form == F_EGG) {
        int wob = (ms / 350) % 6 == 0 ? (fr ? 1 : -1) : 0;
        SPR(a, &SPR_EGG, 10 + wob, 1);
        return;
    }
    const Spr* s = frame_of(p, fr);
    if(p->asleep) {
        bool dark = !p->lights;
        uint8_t v = dark ? 0 : 1;
        if(dark) fill_all(a);
        const Spr* s0 = frame_of(p, 0);
        int x = cx(s0) - 3;
        draw_spr(a, s0, x, H - s0->h, false, v, true, 99);
        int z = (ms / 600) % 3;
        text(a, "Z", x + s0->w + 1, 9 - z * 4, v);
        return;
    }
    if(!p->lights) {
        fill_all(a);
        return;
    }
    step_pet(a, ms, s);
    draw_spr(a, s, a->pet_x, H - s->h, a->pet_dir < 0, 1, false, 99);
    draw_poops(a, p->npoops, fr);
    if(p->sick && (ms / 400) % 2) SPR(a, &SPR_SKULL, 0, 0);
}

static void render(App* a, uint32_t ms) {
    Pet* p = &a->pet;
    uint32_t el = ms - a->t0;
    int fr = (ms / 500) % 2;
    char buf[16];
    clr(a);
    if(p->dead && a->mode != M_DEAD && a->mode != M_SETTINGS && a->mode != M_SPLASH)
        set_mode(a, M_DEAD);
    const Spr* s0 = frame_of(p, 0);
    const Spr* s1 = frame_of(p, fr);

    switch(a->mode) {
    case M_IDLE:
        draw_idle(a, ms, fr);
        break;

    case M_HATCH:
        if(el < 1800)
            SPR(a, &SPR_EGG, 10 + ((el / 110) % 2 ? 1 : -1), 1);
        else if(el < 2500) {
            SPR(a, &SPR_EGG_BOT, 10, 8);
            int up = (int)((el - 1800) / 110);
            if(up > 4) up = 4;
            SPR(a, &SPR_EGG_TOP, 10 + (el > 2200 ? -1 : 0), 1 - up);
        } else {
            SPR(a, s1, cx(s1), H - s1->h);
            sparkles(a, ms);
        }
        if(el > 3600) set_mode(a, M_IDLE);
        break;

    case M_EVOLVE:
        if((el / 140) % 2) {
            fill_all(a);
            draw_spr(a, s0, cx(s0), H - s0->h, false, 0, false, 99);
        } else {
            SPR(a, s0, cx(s0), H - s0->h);
        }
        if(el > 2000) {
            play(a, &s_happy);
            set_mode(a, M_HAPPY);
        }
        break;

    case M_HAPPY: {
        int j = (el / 220) % 2;
        SPR(a, s0, cx(s0), H - s0->h - j * 2 + (s0->h >= 15 ? 1 : 0) * j);
        sparkles(a, ms);
        if(el > 1600) set_mode(a, M_IDLE);
        break;
    }

    case M_REFUSE:
        SPR(a, s0, cx(s0) + ((el / 140) % 2 ? 1 : -1), H - s0->h);
        if(el > 1400) set_mode(a, M_IDLE);
        break;

    case M_SCOLD:
        SPR(a, s0, 4 + (int)((el / 120) % 2), H - s0->h);
        if((el / 250) % 2) SPR(a, &SPR_BANG, 26, 3);
        if(el > 1800) set_mode(a, M_IDLE);
        break;

    case M_EAT: {
        const Spr* f = a->food;
        int px0 = W - s0->w - 1;
        int fy = -f->h + (int)(el / 25);
        if(fy > H - f->h - 1) fy = H - f->h - 1;
        int bites = el < 500 ? 0 : (int)(1 + (el - 500) / 600);
        if(bites > 3) bites = 3;
        static const int cuts[4] = {99, 5, 2, -1};
        if(cuts[bites] > 0) draw_spr(a, f, 2, fy, false, 1, false, cuts[bites]);
        bool open = el > 500 && (el / 300) % 2;
        SPR(a, open ? frame_of(p, 1) : s0, px0, H - s0->h);
        if(el > 2600) set_mode(a, M_IDLE);
        break;
    }

    case M_MED: {
        int px0 = W - s0->w - 1;
        int tx = px0 - SPR_SYRINGE.w + 2;
        int x = el < 1000 ? (int)(-SPR_SYRINGE.w + (tx + SPR_SYRINGE.w) * (int)el / 1000) : tx;
        SPR(a, s0, px0 + (el > 1000 && (el / 120) % 2 ? 1 : 0), H - s0->h);
        if(el < 1600) SPR(a, &SPR_SYRINGE, x, 6);
        if(el > 2000) {
            if(a->cured) {
                play(a, &s_happy);
                set_mode(a, M_HAPPY);
            } else {
                set_mode(a, M_IDLE);
            }
        }
        break;
    }

    case M_FLUSH: {
        int wx = W - (int)(el * (W + 6) / 1500);
        draw_poops(a, a->n, fr);
        for(int x = wx + 3 < 0 ? 0 : wx + 3; x < W; x++)
            for(int y = 0; y < H; y++)
                px(a, x, y, 0);
        SPR(a, s1, cx(s1), H - s1->h);
        static const int wave[4] = {0, 1, 2, 1};
        for(int y = 0; y < H; y++) {
            int o = wave[(y + el / 70) % 4];
            px(a, wx + o, y, 1);
            px(a, wx + o + 4, y, 1);
        }
        if(el > 1700) {
            play(a, &s_happy);
            set_mode(a, M_HAPPY);
        }
        break;
    }

    case M_FOODMENU:
    case M_LIGHTMENU:
        text(a, a->mode == M_FOODMENU ? "MEAL" : "ON", 8, 2, 1);
        text(a, a->mode == M_FOODMENU ? "SNACK" : "OFF", 8, 9, 1);
        text(a, ">", 2, a->cur ? 9 : 2, 1);
        break;

    case M_METER:
        if(a->page == 0) {
            uint32_t age = p->hatched ? (now_s() - p->hatched) / DAY_S : 0;
            text(a, "AGE", 0, 1, 1);
            snprintf(buf, sizeof(buf), "%luY", (unsigned long)age);
            rtext(a, buf, 1);
            text(a, "WT", 0, 9, 1);
            snprintf(buf, sizeof(buf), "%uOZ", (unsigned)p->weight);
            rtext(a, buf, 9);
        } else if(a->page == 1) {
            ctext(a, "MANNERS", 1);
            for(int x = 0; x <= 30; x++) {
                px(a, x, 9, 1);
                px(a, x, 15, 1);
            }
            for(int y = 9; y <= 15; y++) {
                px(a, 0, y, 1);
                px(a, 30, y, 1);
            }
            int segs = (p->discipline + 12) / 25;
            for(int k = 0; k < segs; k++)
                for(int x = 2 + k * 7; x < 8 + k * 7; x++)
                    for(int y = 11; y <= 13; y++)
                        px(a, x, y, 1);
        } else {
            int val = a->page == 2 ? p->hunger : p->happy;
            ctext(a, a->page == 2 ? "HUNGRY" : "HAPPY", 1);
            for(int k = 0; k < 4; k++)
                SPR(a, k < val ? &SPR_HEART : &SPR_HEART_E, k * 8, 9);
        }
        break;

    case M_GAME: {
        int c = cx(s0);
        int target = a->dir ? W - s0->w : 0;
        uint32_t pe = ms - a->pt;
        if(a->phase == G_WAIT) {
            SPR(a, s1, cx(s1), H - s1->h);
            if(fr) {
                text(a, "<", 0, 6, 1);
                text(a, ">", 29, 6, 1);
            }
        } else if(a->phase == G_MOVE) {
            int prog = pe > 400 ? 400 : (int)pe;
            SPR(a, s0, c + (target - c) * prog / 400, H - s0->h);
            if(pe > 550) {
                a->win = a->guess == a->dir;
                if(a->win) a->wins++;
                play(
                    a,
                    a->win ? (const NotificationSequence*)&s_win :
                             (const NotificationSequence*)&s_lose);
                a->phase = G_RESULT;
                a->pt = ms;
            }
        } else if(a->phase == G_RESULT) {
            if(a->win) {
                SPR(a, s0, target, H - s0->h - (int)((pe / 200) % 2));
                if((pe / 200) % 2) SPR(a, &SPR_SPARK, a->dir ? 0 : 27, 1);
            } else {
                SPR(a, s0, target + ((pe / 130) % 2 ? (a->dir ? -1 : 1) : 0), H - s0->h);
            }
            if(pe > 950) {
                a->round++;
                if(a->round >= 5) {
                    a->phase = G_FINAL;
                    a->pt = ms;
                    uint16_t base = FORMS[p->form].weight;
                    if(p->weight > base) p->weight--;
                    if(a->wins >= 3) {
                        if(p->happy < 4) p->happy++;
                        sync_calls(p);
                        play(a, &s_happy);
                    }
                } else {
                    a->phase = G_WAIT;
                    a->pt = ms;
                }
            }
        } else {
            snprintf(buf, sizeof(buf), "%d/5", a->wins);
            ctext(a, buf, 2);
            ctext(a, a->wins >= 3 ? "NICE!" : "OOPS", 9);
            if(pe > 2000) set_mode(a, a->wins >= 3 ? M_HAPPY : M_IDLE);
        }
        break;
    }

    case M_CLOCK: {
        DateTime dt;
        furi_hal_rtc_get_datetime(&dt);
        int h = dt.hour % 12;
        if(h == 0) h = 12;
        snprintf(buf, sizeof(buf), "%d%c%02d", h, fr ? ':' : ' ', dt.minute);
        ctext(a, buf, 2);
        ctext(a, dt.hour >= 12 ? "PM" : "AM", 9);
        if(el > 3500) set_mode(a, M_IDLE);
        break;
    }

    case M_DEAD: {
        uint32_t cyc = el % 6000;
        if(cyc < 3600) {
            SPR(a, &SPR_GHOST, 10, 1 + (int)((el / 600) % 2));
        } else {
            ctext(a, "R.I.P.", 2);
            snprintf(buf, sizeof(buf), "AGE %u", (unsigned)p->age_at_death);
            ctext(a, buf, 9);
        }
        break;
    }

    default:
        break;
    }
}

/* ---------------- drawing ---------------- */
static void draw_icon(Canvas* c, const Spr* ic, int x, int y, bool on) {
    for(int j = 0; j < ic->h; j++)
        for(int i = 0; i < ic->w; i++)
            if(ic->d[j * ic->w + i] == '#' && (on || ((i + j) & 1) == 0))
                canvas_draw_dot(c, x + i, y + j);
}

static void draw_settings(Canvas* c, App* a) {
    Pet* p = &a->pet;
    char line[40];
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 10, "BitPal settings");
    canvas_set_font(c, FontSecondary);
    const char* rows[3];
    rows[0] = p->paused_mode ? "Time: Paused when closed" : "Time: Real time";
    rows[1] = p->sound ? "Sound: On" : "Sound: Off (vibrate)";
    rows[2] = a->armed ? "New egg: OK again!" : "New egg";
    for(int i = 0; i < 3; i++) {
        int y = 23 + i * 11;
        if(i == a->cur) {
            canvas_draw_box(c, 0, y - 9, 128, 11);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 4, y, rows[i]);
        canvas_set_color(c, ColorBlack);
    }
    if(p->dead)
        snprintf(line, sizeof(line), "Gen %u  died of %s", (unsigned)p->gen, CAUSES[p->cause]);
    else
        snprintf(
            line,
            sizeof(line),
            "Gen %u  %s  best %ud",
            (unsigned)p->gen,
            FORMS[p->form].label,
            (unsigned)p->best);
    canvas_draw_str(c, 2, 62, line);
}

static void draw_splash(Canvas* c) {
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 2, AlignCenter, AlignTop, "BitPal");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 22, "Arrows: pick an icon");
    canvas_draw_str(c, 2, 32, "OK: use it   Back: cancel");
    canvas_draw_str(c, 2, 42, "Hold OK: settings");
    canvas_draw_str(c, 2, 52, "Hold Back: save & exit");
    canvas_draw_str_aligned(c, 64, 63, AlignCenter, AlignBottom, "press any key");
}

static void draw_cb(Canvas* c, void* ctx) {
    App* a = ctx;
    if(furi_mutex_acquire(a->mutex, 25) != FuriStatusOk) return;
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    if(a->loading) {
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 32, AlignCenter, AlignCenter, "Catching up...");
    } else if(a->mode == M_SETTINGS) {
        draw_settings(c, a);
    } else if(a->mode == M_SPLASH) {
        draw_splash(c);
    } else {
        for(int y = 0; y < H; y++)
            for(int x = 0; x < W; x++)
                if(a->fb[y][x]) canvas_draw_box(c, MX + x * DOT, MY + y * DOT, DOT, DOT);
        Pet* p = &a->pet;
        bool blank = p->form == F_EGG || p->dead;
        bool att = attention(p);
        for(int k = 0; k < 8; k++) {
            bool on = !blank && (k == 7 ? att : k == a->sel);
            draw_icon(c, ICONS[k], k < 4 ? 1 : 114, 1 + (k % 4) * 16, on);
        }
    }
    furi_mutex_release(a->mutex);
}

static void input_cb(InputEvent* e, void* ctx) {
    App* a = ctx;
    furi_message_queue_put(a->queue, e, 0);
}

/* ---------------- main ---------------- */
static uint32_t advance(App* a) {
    Pet* p = &a->pet;
    uint32_t t = now_s();
    uint32_t ev = 0, steps = 0;
    if(t < p->last_sim)
        pet_shift(p, t - p->last_sim); /* clock went backwards: move everything with it */
    if(t - p->last_sim > MAX_CATCHUP) p->last_sim = t - MAX_CATCHUP;
    while(p->last_sim + TICK_S <= t) {
        p->last_sim += TICK_S;
        sim_step(p, p->last_sim, &ev);
        steps++;
    }
    if(steps > 3) ev |= EV_CATCHUP;
    return ev;
}

static void handle_events(App* a, uint32_t ev) {
    Pet* p = &a->pet;
    bool live = !(ev & EV_CATCHUP);
    bool busy = a->mode == M_SETTINGS || a->mode == M_SPLASH;
    if(p->dead) {
        if(ev & EV_DEATH) {
            if(live) play(a, &s_death);
            a->sel = -1;
            if(!busy) set_mode(a, M_DEAD);
            pet_save(a);
        }
        return;
    }
    if(live) {
        if(ev & EV_CALL) play(a, &s_call);
        if(ev & EV_HATCH) {
            play(a, &s_hatch);
            if(!busy) set_mode(a, M_HATCH);
        }
        if(ev & EV_EVOLVE) {
            play(a, &s_evolve);
            if(!busy) set_mode(a, M_EVOLVE);
            pet_save(a);
        }
        if(ev & EV_SLEEP) {
            a->sel = -1;
            if(!busy) set_mode(a, M_IDLE);
        }
    } else if((ev & (EV_SLEEP | EV_EVOLVE)) && !busy && a->mode != M_IDLE) {
        set_mode(a, M_IDLE);
    }
}

int32_t bitpal_app(void* arg) {
    UNUSED(arg);
    App* a = malloc(sizeof(App));
    memset(a, 0, sizeof(App));
    a->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    a->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    a->notif = furi_record_open(RECORD_NOTIFICATION);
    a->sel = -1;
    a->pet_x = 8;
    a->pet_dir = 1;
    a->loading = true;
    rng_state = furi_hal_random_get() | 1u;

    a->vp = view_port_alloc();
    view_port_draw_callback_set(a->vp, draw_cb, a);
    view_port_input_callback_set(a->vp, input_cb, a);
    a->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(a->gui, a->vp, GuiLayerFullscreen);
    view_port_update(a->vp);

    furi_mutex_acquire(a->mutex, FuriWaitForever);
    bool first_run = !pet_load(a);
    if(first_run) pet_new(&a->pet, now_s(), 1, 0, 0, 1);
    Pet* p = &a->pet;
    uint32_t t = now_s();
    if(p->paused_mode && !p->dead && t > p->last_sim) pet_shift(p, t - p->last_sim);
    furi_mutex_release(a->mutex);

    furi_mutex_acquire(a->mutex, FuriWaitForever);
    advance(a); /* catch up silently on whatever happened while closed */
    a->last_now = now_s();
    a->loading = false;
    set_mode(a, first_run ? M_SPLASH : (p->dead ? M_DEAD : M_IDLE));
    pet_save(a);
    furi_mutex_release(a->mutex);

    bool running = true;
    InputEvent e;
    while(running) {
        bool got = furi_message_queue_get(a->queue, &e, 40) == FuriStatusOk;
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        if(got) running = handle_input(a, &e);
        uint32_t n = now_s();
        if(n != a->last_now) {
            a->last_now = n;
            handle_events(a, advance(a));
            if(n - a->last_save >= SAVE_EVERY) pet_save(a);
        }
        render(a, furi_get_tick());
        furi_mutex_release(a->mutex);
        view_port_update(a->vp);
    }

    furi_mutex_acquire(a->mutex, FuriWaitForever);
    pet_save(a);
    furi_mutex_release(a->mutex);

    view_port_enabled_set(a->vp, false);
    gui_remove_view_port(a->gui, a->vp);
    view_port_free(a->vp);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(a->queue);
    furi_mutex_free(a->mutex);
    free(a);
    return 0;
}
