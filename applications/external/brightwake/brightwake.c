// Brightwake for Flipper Zero: the device shell. Buttons, timing, sound and the save.
// The app thread makes each picture in the screen's own layout; the GUI thread only copies it across.
// Built with BW_DEBUG it logs timings, and BW_AUTOSTART lets the autopilot fly a tour of the heavy scenes.
#include <furi.h>
#include <furi_hal_cortex.h>
#include <furi_hal_random.h>
#include <furi_hal_rtc.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <string.h>
#include "flight.h"
#include "ui.h"
#include "view.h"

#define TAG       "Brightwake"
#define SAVE_PATH APP_DATA_PATH("save.bin")
#define SAVE_TMP  APP_DATA_PATH("save.tmp")
#define SAVE_BAD  APP_DATA_PATH("save.bad")
#define OPT_PATH  APP_DATA_PATH("settings.bin")
#ifndef BW_AUTOSTART
#define BW_AUTOSTART 0
#endif
#if BW_AUTOSTART
#include "bot.h"
#include <math.h>
#define BW_HEAVY 6 // a refinery: ring and tanks
#endif

_Static_assert(
    (int)K_UP == (int)InputKeyUp && (int)K_DOWN == (int)InputKeyDown &&
        (int)K_RIGHT == (int)InputKeyRight && (int)K_LEFT == (int)InputKeyLeft &&
        (int)K_OK == (int)InputKeyOk && (int)K_BACK == (int)InputKeyBack,
    "key ids");
_Static_assert(
    (int)KT_PRESS == (int)InputTypePress && (int)KT_RELEASE == (int)InputTypeRelease &&
        (int)KT_SHORT == (int)InputTypeShort && (int)KT_LONG == (int)InputTypeLong &&
        (int)KT_REPEAT == (int)InputTypeRepeat,
    "input types");

typedef struct {
    Game g; // the app thread's alone
    uint8_t fb[FB_SIZE], pages[FB_SIZE];
    Page page;
    // what the GUI thread draws, under the mutex
    FuriMutex* mutex;
    uint8_t front[FB_SIZE];
    Page list; // the words, for the pages drawn in the Flipper's fonts
    ViewPort* vp;
} App;

#ifdef BW_DEBUG
static volatile uint32_t draw_max, draw_sum, draws;
static uint32_t cycles(void) {
    return furi_hal_cortex_timer_get(0).start;
}
#endif

// ---------------------------------------------------------------- sound

#define SEQ(name, ...) static const NotificationSequence name = {__VA_ARGS__, NULL}
SEQ(seq_fire,
    &message_note_a6,
    &message_delay_10,
    &message_note_d6,
    &message_delay_10,
    &message_sound_off);
SEQ(seq_hit,
    &message_note_c4,
    &message_delay_10,
    &message_note_g3,
    &message_delay_10,
    &message_sound_off);
SEQ(seq_boom,
    &message_note_g2,
    &message_delay_50,
    &message_note_d2,
    &message_delay_50,
    &message_note_a1,
    &message_delay_50,
    &message_sound_off);
SEQ(seq_kill,
    &message_note_g2,
    &message_delay_50,
    &message_note_d2,
    &message_delay_50,
    &message_note_g5,
    &message_delay_50,
    &message_note_c6,
    &message_delay_50,
    &message_note_e6,
    &message_delay_100,
    &message_sound_off);
SEQ(seq_shield,
    &message_note_e5,
    &message_delay_10,
    &message_note_b4,
    &message_delay_25,
    &message_sound_off);
SEQ(seq_hull,
    &message_note_a2,
    &message_delay_50,
    &message_note_f2,
    &message_delay_50,
    &message_sound_off);
SEQ(seq_bump, &message_note_c2, &message_delay_50, &message_sound_off);
SEQ(seq_alert,
    &message_note_e5,
    &message_delay_100,
    &message_note_b5,
    &message_delay_100,
    &message_note_e5,
    &message_delay_100,
    &message_note_b5,
    &message_delay_100,
    &message_sound_off);
SEQ(seq_menu, &message_note_c6, &message_delay_10, &message_sound_off);
SEQ(seq_launch,
    &message_note_d4,
    &message_delay_50,
    &message_note_a4,
    &message_delay_50,
    &message_note_d5,
    &message_delay_100,
    &message_sound_off);
SEQ(seq_lost,
    &message_note_a4,
    &message_delay_100,
    &message_note_f4,
    &message_delay_100,
    &message_note_d4,
    &message_delay_100,
    &message_note_a3,
    &message_delay_250,
    &message_sound_off);
SEQ(seq_dock,
    &message_note_d5,
    &message_delay_50,
    &message_note_a4,
    &message_delay_50,
    &message_note_d4,
    &message_delay_100,
    &message_sound_off);
SEQ(seq_jump,
    &message_note_a5,
    &message_delay_25,
    &message_note_e5,
    &message_delay_25,
    &message_note_a4,
    &message_delay_25,
    &message_note_e4,
    &message_delay_50,
    &message_note_a3,
    &message_delay_100,
    &message_sound_off);
SEQ(seq_coin,
    &message_note_b5,
    &message_delay_25,
    &message_note_e6,
    &message_delay_50,
    &message_sound_off);
SEQ(seq_deny,
    &message_note_e3,
    &message_delay_50,
    &message_note_c3,
    &message_delay_50,
    &message_sound_off);
SEQ(seq_missile,
    &message_note_c4,
    &message_delay_25,
    &message_note_g4,
    &message_delay_25,
    &message_note_c5,
    &message_delay_25,
    &message_note_g5,
    &message_delay_25,
    &message_sound_off);
SEQ(seq_buzz, &message_vibro_on, &message_delay_50, &message_vibro_off);
SEQ(seq_buzz_long, &message_vibro_on, &message_delay_250, &message_vibro_off);

static void play(NotificationApp* n, uint16_t sfx, uint8_t opt) {
    if(opt & OPT_VIBRO) {
        if(sfx & (SFX_LOST | SFX_JUMP))
            notification_message(n, &seq_buzz_long);
        else if(sfx & (SFX_HULL | SFX_BUMP | SFX_KILL))
            notification_message(n, &seq_buzz);
    }
    if(!(opt & OPT_SOUND)) return;
    static const struct {
        uint16_t sfx;
        const NotificationSequence* seq;
    } ORDER[] = {// one at a time, what matters most first
                 {SFX_LOST, &seq_lost},
                 {SFX_JUMP, &seq_jump},
                 {SFX_KILL, &seq_kill},
                 {SFX_ALERT, &seq_alert},
                 {SFX_LAUNCH, &seq_launch},
                 {SFX_DOCK, &seq_dock},
                 {SFX_MISSILE, &seq_missile},
                 {SFX_HULL, &seq_hull},
                 {SFX_BUMP, &seq_bump},
                 {SFX_BOOM, &seq_boom},
                 {SFX_COIN, &seq_coin},
                 {SFX_DENY, &seq_deny},
                 {SFX_SHIELD, &seq_shield},
                 {SFX_HIT, &seq_hit},
                 {SFX_FIRE, &seq_fire},
                 {SFX_MENU, &seq_menu}};
    for(size_t i = 0; i < COUNT_OF(ORDER); i++)
        if(sfx & ORDER[i].sfx) {
            notification_message(n, ORDER[i].seq);
            return;
        }
}

// ---------------------------------------------------------------- files

static int file_get(Storage* s, const char* path, void* buf, int cap) {
    File* f = storage_file_alloc(s);
    int n = -1;
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING))
        n = (int)storage_file_read(f, buf, cap);
    storage_file_close(f);
    storage_file_free(f);
    return n;
}
static bool file_put(Storage* s, const char* path, const void* buf, int len) {
    File* f = storage_file_alloc(s);
    bool ok = storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              storage_file_write(f, buf, len) == (size_t)len;
    ok = storage_file_close(f) && ok;
    storage_file_free(f);
    return ok;
}
// The save goes to a second file and then takes the old one's place, so a flat battery part way through
// leaves the last good one.
static bool save_put(Storage* s, const Pilot* p) {
    uint8_t buf[SAVE_SIZE];
    int n = pilot_save(p, buf);
    return file_put(s, SAVE_TMP, buf, n) &&
           storage_common_rename(s, SAVE_TMP, SAVE_PATH) == FSE_OK;
}
static bool save_get(Storage* s, Pilot* p) {
    uint8_t buf[SAVE_SIZE + 1];
    int n = file_get(s, SAVE_PATH, buf, sizeof(buf));
    if(n < 0) return false;
    if(pilot_load(p, buf, n)) return true;
    storage_common_rename(
        s, SAVE_PATH, SAVE_BAD); // keep what could not be read, rather than write over it
    return false;
}

// ---------------------------------------------------------------- the GUI thread

static void draw_cb(Canvas* c, void* ctx) {
    App* a = ctx;
#ifdef BW_DEBUG
    uint32_t t0 = cycles();
#endif
    // The app thread holds this only to copy; never keep the GUI waiting on it.
    if(furi_mutex_acquire(a->mutex, 10) != FuriStatusOk) return;
    if(ui_is_list(a->list.ui))
        ui_draw(c, &a->list);
    else if(canvas_get_buffer_size(c) == FB_SIZE)
        memcpy(canvas_get_buffer(c), a->front, FB_SIZE);
    furi_mutex_release(a->mutex);
#ifdef BW_DEBUG
    uint32_t dt = (cycles() - t0) / 64;
    if(dt > draw_max) draw_max = dt;
    draw_sum += dt, draws++;
#endif
}

static void input_cb(InputEvent* e, void* ctx) {
    furi_message_queue_put(ctx, e, 0); // never stall the input service if we fall behind
}

// ---------------------------------------------------------------- timing builds

#if BW_AUTOSTART
static const char* const TOUR[] =
    {"title", "flight", "rocks", "fight", "station near", "ring", "map", "yard", "list"};
// Three seconds of each. Everything is set by the clock, so two builds can be compared.
static int tour(Game* g) {
#ifdef BW_SOAK // a lawless system with company every ten seconds: fights, bounties, loot and rocks for real
    static float next;
    if(g->ui != UI_FLY || !next) {
        g->p.sys = 0;
        while(SYSTEMS[g->p.sys].sec != 3 || !SYSTEMS[g->p.sys].belt)
            g->p.sys++;
        launch(g), next = 1;
    }
    if((next -= 1.0f / g->fps) < 0.1f) {
        next = 10;
        npc_add(g, N_RAIDER, mad(g->pos, g->b.f, 250));
    }
    bot_hunt(g);
    return 3;
#endif
    static int was = -1;
    static uint32_t t0;
    if(!t0) t0 = furi_get_tick();
    int at = (furi_get_tick() - t0) / 3000 % COUNT_OF(TOUR);
    bool first = at != was;
    was = at;
    if(first) {
        g->p.sys = 0; // a secure farm world: ring and arrays; 4 has the heaviest station
        if(at == 4 || at == 5) g->p.sys = BW_HEAVY;
        launch(g);
        g->raider_t = 1e9f;
        if(at == 0) g->ui = UI_TITLE, g->t = 0;
        if(at == 2) g->pos = v3(-260, 0, 330);
        if(at == 3)
            for(int i = 0; i < 3; i++) // all a pilot is ever likely to meet at once
                npc_add(
                    g,
                    i ? N_RAIDER : N_REAVER,
                    mad(add(g->pos, v3(i * 60 - 60, 0, 0)), g->b.f, 300));
        if(at >= 6) dock(g), screen_open(g, at == 6 ? UI_MAP : at == 7 ? UI_SHIPS : UI_MARKET);
    }
    if(at == 6 && (int)(g->t * 30) % 10 == 0) map_pick(g, (g->sel + 1) % SYSTEM_COUNT);
    if(at == 0 || at >= 6) return at;
    if(at <= 3) bot_hunt(g);
    g->hull = 100;
    if(at == 4 || at == 5) { // round the station, close in
        float a = g->t * 0.3f, r = at == 4 ? 230 : 150;
        g->pos = v3(sinf(a) * r, at == 4 ? 20 : 52, cosf(a) * r);
        g->vel = v3(0, 0, 0);
        basis_face(&g->b, norm(sub(v3(0, at == 4 ? 20 : 30, 0), g->pos)));
        g->yaw = g->pitch = 0;
    }
    return at;
}
#endif

// ---------------------------------------------------------------- main

int32_t brightwake_app(void* p) {
    UNUSED(p);
    App* a = malloc(sizeof(App));
    memset(a, 0, sizeof(App));
    a->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    a->vp = view_port_alloc();
    Game* g = &a->g;
    game_init(g, furi_hal_random_get());
#ifdef BW_FPS
    game_set_fps(g, BW_FPS);
#endif

    Storage* store = furi_record_open(RECORD_STORAGE);
    uint8_t opt[4]; // 'B', a version, the switches, pictures a second
    if(file_get(store, OPT_PATH, opt, sizeof(opt)) == 4 && opt[0] == 'B' && opt[1] == 1) {
        g->opt = opt[2] & OPT_ALL;
        for(int i = 0; i < 3; i++)
            if(FPS_CHOICE[i] == opt[3]) game_set_fps(g, opt[3]);
    }
    if(!BW_AUTOSTART) g->has_save = save_get(store, &g->p); // timing builds leave the save alone
    ship_ready(g);

    FuriMessageQueue* q = furi_message_queue_alloc(16, sizeof(InputEvent));
    view_port_draw_callback_set(a->vp, draw_cb, a);
    view_port_input_callback_set(a->vp, input_cb, q);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, a->vp, GuiLayerFullscreen);
    NotificationApp* notif = furi_record_open(RECORD_NOTIFICATION);
    bool lit = false;

#if BW_AUTOSTART
    uint32_t c0 = cycles(), sum = bot_sum(), c1 = cycles();
    uint8_t way[14];
    route(0, 44, 7, way, sizeof(way));
    uint32_t c2 = cycles();
#endif
    uint32_t next = furi_get_tick();
    InputEvent e;
#ifdef BW_DEBUG
    uint32_t tick_max = 0, view_max = 0, view_sum = 0, page_max = 0, frames = 0,
             log_at = next + 1000;
#endif
    while(!g->quit) {
        if(lit != !!(g->opt & OPT_LIGHT)) {
            lit = !lit;
            notification_message(
                notif,
                lit ? &sequence_display_backlight_enforce_on :
                      &sequence_display_backlight_enforce_auto);
        }
        const uint32_t period = furi_kernel_get_tick_frequency() / g->fps;
        int32_t wait = (int32_t)(next - furi_get_tick());
        if(wait < 1) wait = 1; // always yield, so a slow picture cannot starve the other threads
        if(furi_message_queue_get(q, &e, wait) == FuriStatusOk) {
            if(!BW_AUTOSTART)
                game_key(g, e.key, e.type);
            else if(e.key == InputKeyBack && e.type == InputTypeLong)
                break; // hold Back to leave a timing build
        }
        if((int32_t)(furi_get_tick() - next) < 0) continue;
        next += period;
        if((int32_t)(furi_get_tick() - next) > (int32_t)period * 4)
            next = furi_get_tick() + period;

#ifdef BW_DEBUG
        uint32_t t0 = cycles();
#endif
#if BW_AUTOSTART
        int at = tour(g);
#endif
        game_tick(g);
#ifdef BW_DEBUG
        uint32_t t1 = cycles();
#endif
        if(!ui_is_list(g->ui)) view_render(g, a->fb);
        ui_make(&a->page, g);
#ifdef BW_DEBUG
        uint32_t t2 = cycles();
#endif
        view_pages(
            a->fb,
            a->pages,
            !(g->opt & OPT_PAPER),
            furi_hal_rtc_is_flag_set(FuriHalRtcFlagHandOrient));
#ifdef BW_DEBUG
        uint32_t t3 = cycles();
        uint32_t tk = (t1 - t0) / 64, vw = (t2 - t1) / 64, pg = (t3 - t2) / 64;
        if(tk > tick_max) tick_max = tk;
        if(vw > view_max) view_max = vw;
        if(pg > page_max) page_max = pg;
        view_sum += vw, frames++;
        if((int32_t)(furi_get_tick() - log_at) >= 0) {
            log_at += 1000;
            FURI_LOG_I(
                TAG,
                "%s fps %u/%u tick_max %lu view avg %lu max %lu pages %lu draw avg %lu max %lu n %lu faces %d heap %u min %u stack %lu",
#if BW_AUTOSTART
                TOUR[at],
#else
                "play",
#endif
                (unsigned)frames,
                g->fps,
                (unsigned long)tick_max,
                (unsigned long)(view_sum / frames),
                (unsigned long)view_max,
                (unsigned long)page_max,
                (unsigned long)(draws ? draw_sum / draws : 0),
                (unsigned long)draw_max,
                (unsigned long)draws,
                view_faces,
                memmgr_get_free_heap(),
                memmgr_get_minimum_free_heap(),
                (unsigned long)furi_thread_get_stack_space(furi_thread_get_current_id()));
#if BW_AUTOSTART
            if(at == 8)
                FURI_LOG_I(
                    TAG,
                    "rules sum %08lx in %lu us, a route %lu us",
                    (unsigned long)sum,
                    (unsigned long)((c1 - c0) / 64),
                    (unsigned long)((c2 - c1) / 64));
#endif
#ifdef BW_SOAK
            FURI_LOG_I(
                TAG,
                "soak ui %d cr %ld kills %u hold %d ore %u hull %d",
                g->ui,
                (long)g->p.credits,
                g->p.kills,
                cargo_used(&g->p),
                g->p.cargo[ORE],
                (int)g->hull);
#endif
            tick_max = view_max = view_sum = page_max = frames = 0;
            draw_max = draw_sum = draws = 0;
        }
#endif
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        memcpy(a->front, a->pages, FB_SIZE);
        a->list = a->page;
        furi_mutex_release(a->mutex);
        view_port_update(a->vp);
        if(g->sfx && !BW_AUTOSTART) play(notif, g->sfx, g->opt); // the autopilot flies in silence
        g->sfx = 0;
        if(BW_AUTOSTART) continue;
        if(g->want_save) {
            g->want_save = false;
            if(!save_put(store, &g->p)) say(g, "Not saved: check the SD card");
        }
        if(g->want_opt) {
            g->want_opt = false;
            const uint8_t now[4] = {'B', 1, g->opt, g->fps};
            file_put(store, OPT_PATH, now, sizeof(now));
        }
    }

    if(lit) notification_message(notif, &sequence_display_backlight_enforce_auto);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    gui_remove_view_port(gui, a->vp);
    view_port_free(a->vp);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(q);
    furi_mutex_free(a->mutex);
    free(a);
    return 0;
}
