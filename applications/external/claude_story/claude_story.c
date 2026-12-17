// CLAUDE & LE DAUPHIN - jeu a zones + quiz pour Flipper Zero (SnowDiablo)
// Menu -> histoire a zones (Radio, NFC, GPIO, Infrarouge) avec mini-quiz.
// Haut/Bas = choisir, OK = valider / continuer, Retour = quitter.
// Progression sauvee sur la carte SD. Images 1 bit embarquees (dossier images/).

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include "claude_story_icons.h"

#define SAVE_DIR "/ext/apps_data/claude_story"
#define SAVE_PATH SAVE_DIR "/save.bin"
#define START_LIVES 3

typedef enum {
    S_TEXT,   // l1,l2 ; OK -> n1
    S_CHOICE, // o1->n1, o2->n2 (pas de score)
    S_QUIZ,   // l1 question ; o1,o2 ; correct=0/1 ; juste -> n1 (+score), faux -> -1 vie
    S_END,    // fin ; OK -> menu
} SType;

typedef struct {
    const Icon* img;
    SType type;
    const char* l1;
    const char* l2;
    const char* o1;
    const char* o2;
    uint8_t n1; // suivant (TEXT) / choix1 / bonne reponse (QUIZ)
    uint8_t n2; // choix2 (CHOICE)
    uint8_t correct; // QUIZ: 0 ou 1
} Scene;

#define GAMEOVER 22

static const Scene g_story[] = {
    /*0*/ {&I_scene_fall, S_TEXT, "Claude falls", "in the Flipper!", NULL, NULL, 1, 0, 0},
    /*1*/ {&I_scene_meet, S_TEXT, "A dolphin!", "Your guide.", NULL, NULL, 2, 0, 0},
    /*2*/ {&I_scene_meet, S_CHOICE, NULL, NULL, "Follow him", "Who are you?", 3, 3, 0},
    /*3*/ {&I_zone_radio, S_TEXT, "ZONE 1 RADIO", "Signals buzz", NULL, NULL, 4, 0, 0},
    /*4*/ {&I_zone_radio, S_QUIZ, "Sub-GHz reads?", NULL, "Radio remotes", "Wi-Fi", 5, 0, 0},
    /*5*/ {&I_zone_radio, S_TEXT, "Yes! Gate opens", "Nice one!", NULL, NULL, 6, 0, 0},
    /*6*/ {&I_zone_radio, S_QUIZ, "433MHz is a...", NULL, "Radio band", "Password", 7, 0, 0},
    /*7*/ {&I_scene_meet, S_TEXT, "Dolphin: yes!", "Next room!", NULL, NULL, 8, 0, 0},
    /*8*/ {&I_zone_nfc, S_TEXT, "ZONE 2 NFC", "Cards float", NULL, NULL, 9, 0, 0},
    /*9*/ {&I_zone_nfc, S_QUIZ, "NFC range is?", NULL, "A few cm", "One km", 10, 0, 0},
    /*10*/ {&I_zone_nfc, S_QUIZ, "A badge holds?", NULL, "An ID", "Water", 11, 0, 0},
    /*11*/ {&I_zone_nfc, S_TEXT, "Dolphin claps!", "Keep going!", NULL, NULL, 12, 0, 0},
    /*12*/ {&I_zone_gpio, S_TEXT, "ZONE 3 GPIO", "Pins & wires", NULL, NULL, 13, 0, 0},
    /*13*/ {&I_zone_gpio, S_QUIZ, "GPIO is for?", NULL, "Wiring gadgets", "Coffee", 14, 0, 0},
    /*14*/ {&I_zone_gpio, S_QUIZ, "GND means...", NULL, "Ground", "Gold", 15, 0, 0},
    /*15*/ {&I_zone_gpio, S_TEXT, "Sparks fly!", "Almost there!", NULL, NULL, 16, 0, 0},
    /*16*/ {&I_zone_ir, S_TEXT, "ZONE 4 IR", "Beams cross", NULL, NULL, 17, 0, 0},
    /*17*/ {&I_zone_ir, S_QUIZ, "IR controls?", NULL, "Your TV", "The moon", 18, 0, 0},
    /*18*/ {&I_zone_ir, S_QUIZ, "IR light is...", NULL, "Invisible", "Loud", 19, 0, 0},
    /*19*/ {&I_scene_meet, S_TEXT, "Exit ahead!", "Come on!", NULL, NULL, 20, 0, 0},
    /*20*/ {&I_scene_exit, S_CHOICE, NULL, NULL, "Leave, home!", "Replay zones", 21, 3, 0},
    /*21*/ {&I_scene_exit, S_END, "FREE AT LAST!", "OK = menu", NULL, NULL, 0, 0, 0},
    /*22*/ {&I_scene_alone, S_END, "No lives left", "OK = menu", NULL, NULL, 0, 0, 0},
};
#define N_SCENES (int)(sizeof(g_story) / sizeof(g_story[0]))

typedef enum { ST_MENU, ST_PLAY } AppState;

typedef struct {
    AppState state;
    int cur;
    int sel;       // selection dans un choix/quiz
    int menu_sel;  // 0 = nouvelle, 1 = continuer
    int score;
    int lives;
    bool has_save;
    FuriMutex* mutex;
} App;

static void save_game(App* a) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(st, SAVE_DIR);
    File* f = storage_file_alloc(st);
    if(storage_file_open(f, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        uint8_t buf[4] = {0xC1, (uint8_t)a->cur, (uint8_t)a->score, (uint8_t)a->lives};
        storage_file_write(f, buf, 4);
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

static void delete_save(App* a) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    storage_simply_remove(st, SAVE_PATH);
    furi_record_close(RECORD_STORAGE);
    a->has_save = false;
}

static bool load_save(int* cur, int* score, int* lives) {
    bool ok = false;
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    if(storage_file_open(f, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint8_t buf[4];
        if(storage_file_read(f, buf, 4) == 4 && buf[0] == 0xC1 && buf[1] < N_SCENES) {
            *cur = buf[1];
            *score = buf[2];
            *lives = buf[3];
            ok = true;
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

static void bubble(Canvas* canvas, int y, int h) {
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rbox(canvas, 1, y, 126, h, 3);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 1, y, 126, h, 3);
}

static void draw_callback(Canvas* canvas, void* ctx) {
    App* a = ctx;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    if(a->state == ST_MENU) {
        canvas_draw_icon(canvas, 0, 0, &I_scene_meet);
        // titre
        bubble(canvas, 2, 14);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 6, 12, "CLAUDE & DOLPHIN");
        // options
        bubble(canvas, 40, 23);
        canvas_set_font(canvas, FontSecondary);
        char buf[24];
        snprintf(buf, sizeof(buf), "%cNew game", a->menu_sel == 0 ? '>' : ' ');
        canvas_draw_str(canvas, 5, 50, buf);
        if(a->has_save) {
            snprintf(buf, sizeof(buf), "%cContinue", a->menu_sel == 1 ? '>' : ' ');
        } else {
            snprintf(buf, sizeof(buf), " (no save yet)");
        }
        canvas_draw_str(canvas, 5, 60, buf);
        furi_mutex_release(a->mutex);
        return;
    }

    const Scene* s = &g_story[a->cur];
    canvas_draw_icon(canvas, 0, 0, s->img);

    if(s->type == S_QUIZ) {
        // petit bandeau score/vies en haut
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_rbox(canvas, 1, 1, 52, 11, 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontSecondary);
        char hud[16];
        snprintf(hud, sizeof(hud), "HP:%d SC:%d", a->lives, a->score);
        canvas_draw_str(canvas, 4, 10, hud);
        // bulle quiz (question + 2 reponses)
        bubble(canvas, 33, 30);
        if(s->l1) canvas_draw_str(canvas, 5, 43, s->l1);
        char buf[26];
        snprintf(buf, sizeof(buf), "%c%s", a->sel == 0 ? '>' : ' ', s->o1);
        canvas_draw_str(canvas, 5, 52, buf);
        snprintf(buf, sizeof(buf), "%c%s", a->sel == 1 ? '>' : ' ', s->o2);
        canvas_draw_str(canvas, 5, 61, buf);
        furi_mutex_release(a->mutex);
        return;
    }

    bubble(canvas, 42, 21);
    canvas_set_font(canvas, FontPrimary);
    if(s->type == S_TEXT || s->type == S_END) {
        if(s->l1) canvas_draw_str(canvas, 5, 51, s->l1);
        if(s->l2) canvas_draw_str(canvas, 5, 61, s->l2);
    } else { // S_CHOICE
        char buf[26];
        snprintf(buf, sizeof(buf), "%c%s", a->sel == 0 ? '>' : ' ', s->o1);
        canvas_draw_str(canvas, 5, 51, buf);
        snprintf(buf, sizeof(buf), "%c%s", a->sel == 1 ? '>' : ' ', s->o2);
        canvas_draw_str(canvas, 5, 61, buf);
    }
    furi_mutex_release(a->mutex);
}

static void input_callback(InputEvent* event, void* ctx) {
    FuriMessageQueue* queue = ctx;
    furi_message_queue_put(queue, event, FuriWaitForever);
}

static void goto_scene(App* a, int next) {
    a->cur = next;
    a->sel = 0;
    if(g_story[a->cur].type == S_END) {
        delete_save(a);
    } else {
        save_game(a);
    }
}

int32_t claude_story_app(void* p) {
    UNUSED(p);

    App* a = malloc(sizeof(App));
    a->state = ST_MENU;
    a->cur = 0;
    a->sel = 0;
    a->menu_sel = 0;
    a->score = 0;
    a->lives = START_LIVES;
    int sc, scr, lv;
    a->has_save = load_save(&sc, &scr, &lv);
    a->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    FuriMessageQueue* queue = furi_message_queue_alloc(8, sizeof(InputEvent));

    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw_callback, a);
    view_port_input_callback_set(vp, input_callback, queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    bool running = true;
    InputEvent event;

    while(running) {
        if(furi_message_queue_get(queue, &event, FuriWaitForever) != FuriStatusOk) continue;
        if(event.type != InputTypeShort && event.type != InputTypeRepeat) continue;

        furi_mutex_acquire(a->mutex, FuriWaitForever);

        if(event.key == InputKeyBack) {
            if(a->state == ST_PLAY) {
                a->state = ST_MENU; // retour au menu
                a->has_save = load_save(&sc, &scr, &lv);
            } else {
                running = false;
            }
            furi_mutex_release(a->mutex);
            view_port_update(vp);
            continue;
        }

        if(a->state == ST_MENU) {
            if(event.key == InputKeyUp || event.key == InputKeyDown) {
                if(a->has_save) a->menu_sel = a->menu_sel == 0 ? 1 : 0;
            } else if(event.key == InputKeyOk) {
                if(a->menu_sel == 1 && a->has_save) {
                    a->cur = sc;
                    a->score = scr;
                    a->lives = lv;
                } else {
                    a->cur = 0;
                    a->score = 0;
                    a->lives = START_LIVES;
                }
                a->sel = 0;
                a->state = ST_PLAY;
            }
            furi_mutex_release(a->mutex);
            view_port_update(vp);
            continue;
        }

        // ST_PLAY
        const Scene* s = &g_story[a->cur];
        switch(s->type) {
        case S_TEXT:
            if(event.key == InputKeyOk) goto_scene(a, s->n1);
            break;
        case S_END:
            if(event.key == InputKeyOk) {
                a->state = ST_MENU;
                a->menu_sel = 0;
                a->has_save = load_save(&sc, &scr, &lv);
            }
            break;
        case S_CHOICE:
            if(event.key == InputKeyUp || event.key == InputKeyDown) {
                a->sel = a->sel == 0 ? 1 : 0;
            } else if(event.key == InputKeyOk) {
                goto_scene(a, a->sel == 0 ? s->n1 : s->n2);
            }
            break;
        case S_QUIZ:
            if(event.key == InputKeyUp || event.key == InputKeyDown) {
                a->sel = a->sel == 0 ? 1 : 0;
            } else if(event.key == InputKeyOk) {
                if(a->sel == s->correct) {
                    a->score++;
                    goto_scene(a, s->n1);
                } else {
                    a->lives--;
                    if(a->lives <= 0) {
                        goto_scene(a, GAMEOVER);
                    }
                    // sinon on reste sur la question (reessaie)
                    a->sel = 0;
                }
            }
            break;
        }
        furi_mutex_release(a->mutex);
        view_port_update(vp);
    }

    gui_remove_view_port(gui, vp);
    furi_record_close(RECORD_GUI);
    view_port_free(vp);
    furi_message_queue_free(queue);
    furi_mutex_free(a->mutex);
    free(a);
    return 0;
}
