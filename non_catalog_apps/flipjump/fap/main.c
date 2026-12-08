#include <furi.h>
#include <string.h>
#include <gui/gui.h>
#include <input/input.h>
#include <furi_hal.h>

#include "core/game.h"
#include "fap/draw.h"
#include "fap/save.h"
#include "fap/sfx.h"
#include "fap/snapshot.h"

#define MENU_ITEMS_COUNT 3

typedef struct {
    volatile uint8_t keys;
    volatile uint8_t events;
    Snapshot snap[2];
    volatile uint8_t snap_active;
} Shared;

static Shared shared;

static void pubsub_input_callback(const void* value, void* context) {
    UNUSED(context);
    if(value == NULL) {
        return;
    }
    const InputEvent* ev = value;

    uint8_t ev_bits = 0;
    if(ev->type == InputTypePress || ev->type == InputTypeRepeat) {
        if(ev->key == InputKeyDown) {
            FURI_CRITICAL_ENTER();
            shared.keys |= 1;
            FURI_CRITICAL_EXIT();
        } else if(ev->key == InputKeyUp) {
            FURI_CRITICAL_ENTER();
            shared.keys |= 2;
            FURI_CRITICAL_EXIT();
        } else if(ev->key == InputKeyLeft) {
            ev_bits |= 4;
        } else if(ev->key == InputKeyRight) {
            ev_bits |= 8;
        }
    } else if(ev->type == InputTypeRelease) {
        if(ev->key == InputKeyDown) {
            FURI_CRITICAL_ENTER();
            shared.keys &= (uint8_t)~1;
            FURI_CRITICAL_EXIT();
        } else if(ev->key == InputKeyUp) {
            FURI_CRITICAL_ENTER();
            shared.keys &= (uint8_t)~2;
            FURI_CRITICAL_EXIT();
        }
    } else if(ev->type == InputTypeShort) {
        if(ev->key == InputKeyBack) {
            ev_bits |= 2;
        } else if(ev->key == InputKeyOk) {
            ev_bits |= 1;
        }
    }
    if(ev_bits != 0) {
        FURI_CRITICAL_ENTER();
        shared.events |= ev_bits;
        FURI_CRITICAL_EXIT();
    }
}

static void draw_callback(Canvas* canvas, void* context) {
    UNUSED(context);
    uint8_t idx = shared.snap_active;
    draw_frame(canvas, &shared.snap[idx]);
}

static uint32_t next_seed(void) {
    static uint32_t counter = 0;
    counter++;
    return furi_get_tick() ^ (counter * 0x9E3779B9u);
}

static void snapshot_empty(Snapshot* s) {
    memset(s, 0, sizeof(*s));
    s->scene = SCENE_MENU;
    s->skin_owned = 1;
    s->sound_on = true;
    s->vibro_on = true;
}

int32_t flipjump_app(void* p) {
    UNUSED(p);

    shared.keys = 0;
    shared.events = 0;
    snapshot_empty(&shared.snap[0]);
    snapshot_empty(&shared.snap[1]);
    shared.snap_active = 0;

    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, draw_callback, NULL);
    view_port_set_orientation(view_port, ViewPortOrientationVertical);

    FuriPubSub* input_pubsub = furi_record_open(RECORD_INPUT_EVENTS);
    FuriPubSubSubscription* input_sub =
        furi_pubsub_subscribe(input_pubsub, pubsub_input_callback, NULL);

    Sfx sfx;
    sfx_init(&sfx);
    SaveData data;
    save_load(&data);

    uint8_t scene = SCENE_MENU;
    uint8_t menu_cursor = 0;
    int32_t shop_scroll = 0;
    Game game;
    game_init(&game, next_seed());
    bool new_record = false;
    const float dt = 1.0f / 60.0f;
    uint32_t beat = 0;

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    bool running = true;
    while(running) {
        beat++;

        FURI_CRITICAL_ENTER();
        uint8_t keys = shared.keys;
        uint8_t events = shared.events;
        shared.events = 0;
        FURI_CRITICAL_EXIT();
        bool ok = (events & 1) != 0;
        bool back = (events & 2) != 0;
        bool nav_up = (events & 4) != 0;
        bool nav_down = (events & 8) != 0;

        if(scene == SCENE_MENU) {
            if(nav_up && menu_cursor > 0) {
                menu_cursor--;
                sfx_beep(&sfx, 700.0f, 20);
            }
            if(nav_down && menu_cursor < MENU_ITEMS_COUNT - 1) {
                menu_cursor++;
                sfx_beep(&sfx, 700.0f, 20);
            }
            if(ok) {
                sfx_beep(&sfx, 1000.0f, 40);
                if(menu_cursor == 0) {
                    game_init(&game, next_seed());
                    new_record = false;
                    scene = SCENE_PLAYING;
                } else if(menu_cursor == 1) {
                    menu_cursor = 0;
                    shop_scroll = 0;
                    scene = SCENE_SHOP;
                } else {
                    menu_cursor = 0;
                    scene = SCENE_SETTINGS;
                }
            }
            if(back) {
                break;
            }
        } else if(scene == SCENE_PLAYING) {
            if(back) {
                menu_cursor = 0;
                scene = SCENE_PAUSE;
            }
            if(ok) {
                game_fire(&game);
            }
            Input input = {(keys & 1) != 0, (keys & 2) != 0};
            game_step(&game, input, dt);

            uint8_t ev = game.events;
            if(ev & EV_BOUNCE) {
                sfx_beep(&sfx, 500.0f, 25);
            }
            if(ev & EV_SPRING) {
                sfx_beep(&sfx, 800.0f, 60);
            }
            if(ev & EV_COIN) {
                sfx_beep(&sfx, 1300.0f, 40);
            }
            if(ev & EV_STOMP) {
                sfx_beep(&sfx, 250.0f, 50);
            }
            if(ev & EV_SHOT) {
                sfx_beep(&sfx, 1600.0f, 25);
            }
            if(ev & EV_KILL) {
                sfx_beep(&sfx, 350.0f, 70);
            }
            if(ev & EV_DEATH) {
                if(data.vibro_on) {
                    sfx_vibro(&sfx, 200);
                }
                if(data.sound_on) {
                    sfx_beep(&sfx, 180.0f, 150);
                }
                data.coins += game.run_coins;
                if(game.score > data.high) {
                    data.high = game.score;
                    new_record = true;
                }
                save_write(&data);
                scene = SCENE_GAME_OVER;
            }
        } else if(scene == SCENE_PAUSE) {
            if(nav_up && menu_cursor > 0) {
                menu_cursor--;
                sfx_beep(&sfx, 700.0f, 20);
            }
            if(nav_down && menu_cursor < 2) {
                menu_cursor++;
                sfx_beep(&sfx, 700.0f, 20);
            }
            int32_t choice = -1;
            if(ok) {
                choice = menu_cursor;
            } else if(back) {
                choice = 0;
            }
            if(choice == 0) {
                scene = SCENE_PLAYING;
            } else if(choice == 1) {
                data.coins += game.run_coins;
                if(game.score > data.high) {
                    data.high = game.score;
                }
                save_write(&data);
                scene = SCENE_MENU;
                menu_cursor = 0;
            } else if(choice == 2) {
                data.coins += game.run_coins;
                if(game.score > data.high) {
                    data.high = game.score;
                }
                save_write(&data);
                break;
            }
        } else if(scene == SCENE_GAME_OVER) {
            if(ok) {
                sfx_beep(&sfx, 1000.0f, 40);
                game_init(&game, next_seed());
                new_record = false;
                scene = SCENE_PLAYING;
            }
            if(back) {
                scene = SCENE_MENU;
                menu_cursor = 0;
            }
        } else if(scene == SCENE_SHOP) {
            if(nav_up && menu_cursor > 0) {
                menu_cursor--;
                sfx_beep(&sfx, 700.0f, 20);
            }
            if(nav_down && menu_cursor < SKIN_COUNT - 1) {
                menu_cursor++;
                sfx_beep(&sfx, 700.0f, 20);
            }
            if((int32_t)menu_cursor < shop_scroll) {
                shop_scroll = menu_cursor;
            }
            if((int32_t)menu_cursor >= shop_scroll + SHOP_VISIBLE) {
                shop_scroll = (int32_t)menu_cursor - SHOP_VISIBLE + 1;
            }
            if(ok) {
                uint8_t i = menu_cursor;
                bool owned = (data.owned & (1u << i)) != 0;
                if(data.skin == i) {
                } else if(owned) {
                    data.skin = i;
                    sfx_beep(&sfx, 1000.0f, 40);
                    save_write(&data);
                } else if(data.coins >= SKIN_PRICES[i]) {
                    data.coins -= SKIN_PRICES[i];
                    data.owned |= 1u << i;
                    data.skin = i;
                    sfx_beep(&sfx, 1400.0f, 60);
                    save_write(&data);
                } else {
                    sfx_beep(&sfx, 150.0f, 80);
                }
            }
            if(back) {
                scene = SCENE_MENU;
                menu_cursor = 1;
            }
        } else {
            if(nav_up && menu_cursor > 0) {
                menu_cursor--;
                sfx_beep(&sfx, 700.0f, 20);
            }
            if(nav_down && menu_cursor < 1) {
                menu_cursor++;
                sfx_beep(&sfx, 700.0f, 20);
            }
            if(ok) {
                if(menu_cursor == 0) {
                    data.sound_on = !data.sound_on;
                    if(data.sound_on) {
                        sfx_beep(&sfx, 900.0f, 40);
                    }
                } else {
                    data.vibro_on = !data.vibro_on;
                    if(data.vibro_on) {
                        sfx_vibro(&sfx, 120);
                    }
                }
                save_write(&data);
            }
            if(back) {
                scene = SCENE_MENU;
                menu_cursor = 2;
            }
        }

        Snapshot snap;
        snapshot_empty(&snap);
        snap.scene = scene;
        snap.player_x = game.player.x;
        snap.player_y = game.player.y - game.camera_y;
        snap.score = game.score;
        snap.high_score = data.high;
        snap.run_coins = game.run_coins;
        snap.coins_total = data.coins;
        snap.skin_owned = data.owned;
        snap.skin_selected = data.skin;
        snap.sound_on = data.sound_on;
        snap.vibro_on = data.vibro_on;
        snap.new_record = new_record;
        snap.menu_cursor = menu_cursor;
        snap.shop_scroll = shop_scroll;
        snap.anim = beat;
        int count = 0;
        for(int i = 0; i < MAX_PLATFORMS && count < MAX_PLATFORMS; i++) {
            Platform* pl = &game.platforms[i];
            if(!pl->active) {
                continue;
            }
            uint8_t kind = 0;
            if(pl->kind.tag == PlatformKindMoving) {
                kind = 1;
            } else if(pl->kind.tag == PlatformKindBreakable && !pl->kind.broken) {
                kind = 2;
            } else if(pl->kind.tag == PlatformKindBreakable && pl->kind.broken) {
                kind = 3;
            }
            snap.platforms[count].x = pl->x;
            snap.platforms[count].y = pl->y - game.camera_y;
            snap.platforms[count].kind = kind;
            snap.platforms[count].has_spring = pl->has_spring;
            snap.platforms[count].has_coin = platform_has_coin(pl);
            count++;
        }
        snap.platform_count = count;
        int ecount = 0;
        for(int i = 0; i < MAX_ENEMIES && ecount < MAX_ENEMIES; i++) {
            Enemy* e = &game.enemies[i];
            if(e->alive) {
                snap.enemies[ecount].x = e->x;
                snap.enemies[ecount].y = e->y - game.camera_y;
                snap.enemies[ecount].armored = enemy_armored(e);
                ecount++;
            }
        }
        snap.enemy_count = ecount;
        int bcount = 0;
        for(int i = 0; i < MAX_BULLETS && bcount < MAX_BULLETS; i++) {
            Bullet* b = &game.bullets[i];
            if(b->active) {
                snap.bullets[bcount].x = b->x;
                snap.bullets[bcount].y = b->y - game.camera_y;
                bcount++;
            }
        }
        snap.bullet_count = bcount;

        uint8_t inactive = 1 - shared.snap_active;
        shared.snap[inactive] = snap;
        shared.snap_active = inactive;

        sfx.enabled = data.sound_on;
        sfx_tick(&sfx);

        if(beat % 2 == 0) {
            view_port_update(view_port);
        }
        furi_delay_ms(16);
    }

    save_write(&data);
    furi_pubsub_unsubscribe(input_pubsub, input_sub);
    furi_record_close(RECORD_INPUT_EVENTS);
    view_port_enabled_set(view_port, false);
    gui_remove_view_port(gui, view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(view_port);
    sfx_release(&sfx);
    return 0;
}
