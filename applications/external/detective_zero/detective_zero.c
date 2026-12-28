#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <string.h>
#include <stdio.h>

#define SUSPECTS 4
#define TRAITS   3

typedef enum {
    ScreenTitle,
    ScreenMenu,
    ScreenScene,
    ScreenPickSuspect, // interrogate
    ScreenSuspect,
    ScreenPickAccuse,
    ScreenResult,
    ScreenHelp,
} Screen;

typedef struct {
    const char* name;
    const char* job;
    uint8_t trait[TRAITS]; // 0/1
} Suspect;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    Screen screen;
    uint8_t menu_sel;
    uint8_t pick_sel;
    uint8_t current; // suspect being viewed
    bool won;
    bool running;
    // case
    Suspect suspects[SUSPECTS];
    uint8_t culprit;
    uint8_t evidence[TRAITS];
    const char* victim;
    const char* place;
    const char* weapon;
    uint32_t case_no;
} App;

static const char* NAMES[] = {"Ada", "Bruno", "Clara", "Dario", "Elsa", "Fabio", "Greta", "Hugo"};
static const char* JOBS[] =
    {"cook", "driver", "painter", "clerk", "gardener", "singer", "baker", "porter"};
static const char* VICTIMS[] = {"Mr. Vane", "Ms. Orlo", "Dr. Pelt", "Mrs. Quill", "Mr. Sorn"};
static const char* PLACES[] =
    {"the library", "the station", "the theatre", "the bakery", "the observatory"};
static const char* WEAPONS[] =
    {"a brass key", "a silk cord", "a heavy vase", "a letter opener", "a candlestick"};
// trait labels: [trait][value]
static const char* TRAIT_NAME[TRAITS] = {"Gloves", "Boots", "Coat"};
static const char* TRAIT_VAL[TRAITS][2] = {
    {"no gloves", "black gloves"},
    {"clean shoes", "muddy boots"},
    {"light coat", "dark coat"},
};
static const char* CLUE_TEXT[TRAITS][2] = {
    {"No glove fibers found", "Black glove fibers found"},
    {"No mud at the scene", "Muddy boot prints found"},
    {"Light coat fibers found", "Dark coat fibers found"},
};

static uint32_t rnd(void) {
    return furi_hal_random_get();
}
static uint8_t rnd_below(uint8_t n) {
    return (uint8_t)(rnd() % n);
}

static void new_case(App* app) {
    // pick 4 distinct suspects
    uint8_t idx[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    for(int i = 7; i > 0; i--) {
        uint8_t j = rnd_below((uint8_t)(i + 1));
        uint8_t t = idx[i];
        idx[i] = idx[j];
        idx[j] = t;
    }
    app->culprit = rnd_below(SUSPECTS);
    for(int t = 0; t < TRAITS; t++)
        app->evidence[t] = rnd_below(2);
    for(int s = 0; s < SUSPECTS; s++) {
        app->suspects[s].name = NAMES[idx[s]];
        app->suspects[s].job = JOBS[idx[s]];
        for(int t = 0; t < TRAITS; t++)
            app->suspects[s].trait[t] = rnd_below(2);
        if(s == app->culprit) {
            for(int t = 0; t < TRAITS; t++)
                app->suspects[s].trait[t] = app->evidence[t];
        } else {
            // ensure innocent differs from evidence in at least one trait
            bool same = true;
            for(int t = 0; t < TRAITS; t++)
                if(app->suspects[s].trait[t] != app->evidence[t]) same = false;
            if(same) {
                uint8_t t = rnd_below(TRAITS);
                app->suspects[s].trait[t] ^= 1;
            }
        }
    }
    app->victim = VICTIMS[rnd_below(5)];
    app->place = PLACES[rnd_below(5)];
    app->weapon = WEAPONS[rnd_below(5)];
    app->case_no = 100 + (rnd() % 900);
}

static void draw_header(Canvas* canvas, const char* title) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, title);
    canvas_draw_line(canvas, 0, 13, 127, 13);
}

static void
    draw_menu(Canvas* canvas, const char* const* items, uint8_t count, uint8_t sel, uint8_t y0) {
    canvas_set_font(canvas, FontSecondary);
    for(uint8_t i = 0; i < count; i++) {
        uint8_t y = y0 + i * 11;
        if(i == sel) {
            canvas_draw_box(canvas, 2, y - 8, 124, 11);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 8, y, items[i]);
        canvas_set_color(canvas, ColorBlack);
    }
}

static void draw_callback(Canvas* canvas, void* ctx) {
    App* app = ctx;
    canvas_clear(canvas);
    char buf[64];
    switch(app->screen) {
    case ScreenTitle:
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 8, AlignCenter, AlignTop, "DETECTIVE ZERO");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignTop, "A new case awaits.");
        canvas_draw_str_aligned(canvas, 64, 40, AlignCenter, AlignTop, "OK: start   Back: exit");
        break;
    case ScreenMenu: {
        snprintf(buf, sizeof(buf), "Case #%lu", (unsigned long)app->case_no);
        draw_header(canvas, buf);
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "%s, at %s.", app->victim, app->place);
        canvas_draw_str(canvas, 4, 23, buf);
        static const char* items[] = {"Examine scene", "Interrogate", "Accuse", "How to play"};
        draw_menu(canvas, items, 4, app->menu_sel, 36);
        break;
    }
    case ScreenScene:
        draw_header(canvas, "Crime scene");
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "Weapon: %s", app->weapon);
        canvas_draw_str(canvas, 4, 23, buf);
        for(int t = 0; t < TRAITS; t++)
            canvas_draw_str(canvas, 4, 34 + t * 10, CLUE_TEXT[t][app->evidence[t]]);
        canvas_draw_str(canvas, 4, 62, "Back: menu");
        break;
    case ScreenPickSuspect:
    case ScreenPickAccuse: {
        draw_header(canvas, app->screen == ScreenPickSuspect ? "Interrogate" : "Accuse who?");
        const char* items[SUSPECTS];
        char lines[SUSPECTS][32];
        for(int s = 0; s < SUSPECTS; s++) {
            snprintf(
                lines[s],
                sizeof(lines[s]),
                "%s, the %s",
                app->suspects[s].name,
                app->suspects[s].job);
            items[s] = lines[s];
        }
        draw_menu(canvas, items, SUSPECTS, app->pick_sel, 26);
        break;
    }
    case ScreenSuspect: {
        Suspect* su = &app->suspects[app->current];
        snprintf(buf, sizeof(buf), "%s, the %s", su->name, su->job);
        draw_header(canvas, buf);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 23, "\"I was there that night.\"");
        for(int t = 0; t < TRAITS; t++) {
            snprintf(buf, sizeof(buf), "%s: %s", TRAIT_NAME[t], TRAIT_VAL[t][su->trait[t]]);
            canvas_draw_str(canvas, 4, 34 + t * 10, buf);
        }
        canvas_draw_str(canvas, 4, 62, "Back: suspects");
        break;
    }
    case ScreenResult:
        draw_header(canvas, app->won ? "Case solved!" : "Wrong suspect!");
        canvas_set_font(canvas, FontSecondary);
        if(app->won) {
            snprintf(buf, sizeof(buf), "%s did it. Well done,", app->suspects[app->culprit].name);
            canvas_draw_str(canvas, 4, 26, buf);
            canvas_draw_str(canvas, 4, 37, "detective!");
        } else {
            snprintf(
                buf,
                sizeof(buf),
                "It was %s, the %s.",
                app->suspects[app->culprit].name,
                app->suspects[app->culprit].job);
            canvas_draw_str(canvas, 4, 26, buf);
            canvas_draw_str(canvas, 4, 37, "Check every clue next time.");
        }
        canvas_draw_str(canvas, 4, 56, "OK: new case  Back: exit");
        break;
    case ScreenHelp:
        draw_header(canvas, "How to play");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 23, "Examine the scene for");
        canvas_draw_str(canvas, 4, 33, "3 clues. Interrogate the");
        canvas_draw_str(canvas, 4, 43, "4 suspects: only one");
        canvas_draw_str(canvas, 4, 53, "matches ALL the clues.");
        canvas_draw_str(canvas, 4, 62, "Back: menu");
        break;
    }
}

static void input_callback(InputEvent* event, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

static void handle_input(App* app, InputEvent* e) {
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return;
    switch(app->screen) {
    case ScreenTitle:
        if(e->key == InputKeyOk) {
            new_case(app);
            app->menu_sel = 0;
            app->screen = ScreenMenu;
        } else if(e->key == InputKeyBack)
            app->running = false;
        break;
    case ScreenMenu:
        if(e->key == InputKeyUp && app->menu_sel > 0) app->menu_sel--;
        if(e->key == InputKeyDown && app->menu_sel < 3) app->menu_sel++;
        if(e->key == InputKeyBack) app->screen = ScreenTitle;
        if(e->key == InputKeyOk) {
            app->pick_sel = 0;
            if(app->menu_sel == 0) app->screen = ScreenScene;
            if(app->menu_sel == 1) app->screen = ScreenPickSuspect;
            if(app->menu_sel == 2) app->screen = ScreenPickAccuse;
            if(app->menu_sel == 3) app->screen = ScreenHelp;
        }
        break;
    case ScreenScene:
    case ScreenHelp:
        if(e->key == InputKeyBack || e->key == InputKeyOk) app->screen = ScreenMenu;
        break;
    case ScreenPickSuspect:
    case ScreenPickAccuse:
        if(e->key == InputKeyUp && app->pick_sel > 0) app->pick_sel--;
        if(e->key == InputKeyDown && app->pick_sel < SUSPECTS - 1) app->pick_sel++;
        if(e->key == InputKeyBack) app->screen = ScreenMenu;
        if(e->key == InputKeyOk) {
            if(app->screen == ScreenPickSuspect) {
                app->current = app->pick_sel;
                app->screen = ScreenSuspect;
            } else {
                app->won = (app->pick_sel == app->culprit);
                app->screen = ScreenResult;
            }
        }
        break;
    case ScreenSuspect:
        if(e->key == InputKeyBack || e->key == InputKeyOk) app->screen = ScreenPickSuspect;
        break;
    case ScreenResult:
        if(e->key == InputKeyOk) {
            new_case(app);
            app->menu_sel = 0;
            app->screen = ScreenMenu;
        } else if(e->key == InputKeyBack)
            app->running = false;
        break;
    }
}

int32_t detective_zero_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->screen = ScreenTitle;
    app->running = true;
    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    while(app->running) {
        if(furi_message_queue_get(app->queue, &event, 100) == FuriStatusOk) {
            handle_input(app, &event);
            view_port_update(app->view_port);
        }
    }

    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
