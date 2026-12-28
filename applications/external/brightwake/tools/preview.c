// Host preview: sets up scenes and writes raw pictures for tools/png.py. See tools/preview.sh.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../bot.h"
#include "../ui.h"
#include "../view.h"

Canvas* host_canvas(uint8_t* fb);
void host_commit(Canvas* c, uint8_t* fb);
static const char* dir;
static Game g;
static int num;

static void put(const char* name) {
    uint8_t fb[FB_SIZE];
    view_render(&g, fb);
    if(!(g.opt & OPT_PAPER)) // png.py inks set bits, the dark sky inks clear ones
        for(int i = 0; i < FB_SIZE; i++)
            fb[i] = ~fb[i];
    if(ui_is_list(g.ui)) {
        Page page;
        ui_make(&page, &g);
        Canvas* c = host_canvas(fb);
        ui_draw(c, &page);
        host_commit(c, fb);
    }
    char p[512];
    snprintf(p, sizeof(p), "%s/%s.fb", dir, name);
    FILE* f = fopen(p, "wb");
    if(!f) exit(1);
    fwrite(fb, 1, FB_SIZE, f);
    fclose(f);
}
static void shot(const char* name) {
    char n[80];
    snprintf(n, sizeof(n), "%02d-%s", ++num, name);
    put(n);
}
static void ticks(int n) {
    while(n--)
        game_tick(&g);
}
static void look(V3 from, V3 at) {
    g.pos = from;
    basis_face(&g.b, norm(sub(at, from)));
    g.yaw = g.pitch = g.bank = 0, g.held = 0, g.msg_t = 0, g.flash = 0;
    g.vel = mul(g.b.f, g.thr * HULLS[g.p.ship].speed);
}
static void clear(void) {
    memset(g.npc, 0, sizeof(g.npc)), memset(g.bolts, 0, sizeof(g.bolts));
    g.raider_t = g.hauler_t = 1e9f;
}
static Npc* ship(int kind, float away, float side, float yaw) {
    clear();
    Npc* e = npc_add(&g, kind, add(g.pos, add(mul(g.b.f, away), mul(g.b.r, side))));
    basis_face(&e->b, norm(add(mul(g.b.f, -cosf(yaw)), mul(g.b.r, sinf(yaw)))));
    e->vel = mul(e->b.f, 60), e->shield *= 0.6f;
    g.target = T_NPC, g.target_i = 0;
    return e;
}
static void in_system(int s) {
    g.p.sys = s, launch(&g), clear();
}
static void page(int ui, int cursor, const char* name) {
    screen_open(&g, UI_STATION), screen_open(&g, ui), g.cursor = cursor, g.msg_t = 0;
    shot(name);
}

// Every line of every list, in every system over many days: do label and value clear each other and the edge?
static void fits(void) {
    static Pilot keep;
    uint8_t fb[FB_SIZE];
    Canvas* c = host_canvas(fb);
    int bad = 0, seen = 0, said[32] = {0};
    keep = g.p;
    for(int day = 0; day < 40; day++)
        for(int s = 0; s < SYSTEM_COUNT; s++) {
            g.p.sys = s, g.p.day = day, g.p.credits = 1234567, g.p.docked = true,
            g.p.dest = (s * 7 + day) % SYSTEM_COUNT;
            dock(&g), g.msg_t = 0;
            for(int i = 0; i < GOODS; i++)
                g.p.cargo[i] = day & 1 ? 99 : 0;
            for(int i = 0; i < JOBS; i++)
                g.p.jobs[i] = g.offers[i];
            for(int ui = UI_PAUSE; ui < UI_MAP; ui++) {
                if(!ui_is_list(ui)) continue;
                g.ui = ui;
                for(g.cursor = 0; g.cursor < screen_rows(&g); g.cursor++) {
                    Page q;
                    ui_make(&q, &g);
                    canvas_set_font(c, FontSecondary);
                    const Row* r = &q.row[q.sel - q.top];
                    int tab = strcspn(r->value, "\t"), w = canvas_string_width(c, r->label);
                    char first[24];
                    snprintf(first, sizeof(first), "%.*s", tab, r->value);
                    int room = (r->value[tab] ? 76 : 120) - 4 - canvas_string_width(c, first);
                    seen++;
                    if(w + 3 > room && (bad++, said[ui]++ < 3))
                        printf(
                            "tight: ui %d [%s] [%s] over by %d\n",
                            ui,
                            r->label,
                            first,
                            w + 3 - room);
                    for(int k = 0; k < q.feet; k++)
                        if(canvas_string_width(c, q.foot[k]) > 124 && (bad++, said[ui]++ < 3))
                            printf(
                                "long: ui %d [%s] %d\n",
                                ui,
                                q.foot[k],
                                (int)canvas_string_width(c, q.foot[k]));
                    int right = canvas_string_width(c, q.right);
                    canvas_set_font(c, FontPrimary);
                    if(!strchr(q.right, '\t') &&
                       3 + (int)canvas_string_width(c, q.title) + 3 >
                           (q.right[0] ? 120 - right : 128) &&
                       (bad++, said[ui]++ < 3))
                        printf("title: ui %d [%s] [%s]\n", ui, q.title, q.right);
                }
            }
        }
    printf("%d lines measured, %d do not fit\n", seen, bad);
    g.p = keep, dock(&g);
}

int main(int argc, char** argv) {
    dir = argc > 1 ? argv[1] : ".";
    game_init(&g, 7);
    ticks(60), shot("title");
    bot_tap(&g, K_OK), shot("help");
    for(int i = 1; i < HELP_PAGES; i++)
        bot_tap(&g, K_RIGHT), shot("help");
    bot_tap(&g, K_BACK), shot("station");
    g.cursor = 6, g.p.hull = 61, g.p.fuel = 83, shot("station-more"), g.cursor = 12,
    shot("station-end");
    g.p.credits = 25230;
    page(UI_MARKET, 0, "market");
    g.p.dest = 28, g.cursor = 0;
    for(int i = 0; i < 4; i++)
        bot_tap(&g, K_RIGHT);
    shot("market-bought"), g.cursor = 9, g.p.dest = NONE, bot_tap(&g, K_LEFT),
                           shot("market-refused");
    page(UI_OFFERS, 1, "contracts"), bot_tap(&g, K_OK), shot("contract-taken");
    g.cursor = 3, bot_tap(&g, K_OK), g.cursor = 0, bot_tap(&g, K_OK), g.cursor = 2, g.msg_t = 0,
    shot("contracts-more");
    page(UI_JOBS, 0, "my-contracts");
    page(UI_OUTFIT, 0, "outfitting"), page(UI_OUTFIT, 4, "outfitting-computer");
    for(int i = 0; i < 3; i++)
        g.t = i * 2.1f + 0.5f, page(UI_SHIPS, i, "shipyard");
    page(UI_NEWS, 1, "news"), page(UI_PILOT, 0, "pilot"), page(UI_PILOT, 9, "pilot-more"),
        page(UI_SETTINGS, 1, "settings");
    page(UI_MAP, 0, "map"), map_pick(&g, 28), shot("map-far"), map_pick(&g, 14), shot("map-near");
    g.p.up[UP_DRIVE] = 2, map_pick(&g, 44), shot("map-drive2"), g.p.up[UP_DRIVE] = 1;

    screen_open(&g, UI_STATION), g.cursor = 0, bot_tap(&g, K_OK), clear();
    ticks(8), shot("launch");
    g.thr = 0.5f;
    static const uint8_t SYS[5] = {0, 5, 6, 14, 4};
    for(int i = 0; i < 5; i++) {
        in_system(SYS[i]);
        look(v3(150, 90, 330), v3(0, 25, 0)), ticks(2), shot(ECON_NAME[SYSTEMS[SYS[i]].econ]);
    }
    in_system(6), look(v3(8, -4, 175), v3(0, -10, 80)), ticks(3), shot("bay");
    look(v3(0, -10, 100), v3(0, -10, 0)), g.vel = v3(0, 0, -30), ticks(3), shot("docking"),
                                          ticks(10), shot("doors");
    in_system(0), look(v3(150, 60, 60), v3(0, 34, 40)), ticks(2), shot("past-the-ring");
    for(int i = 0, n = 0; i < SYSTEM_COUNT && n < 6;
        i += 11, n++) { // skies: the world, then the sun
        in_system(i), look(v3(0, 60, 900), v3(0, 60, 2000));
        for(float a = 0; a < 6.28f; a += 0.05f) { // look round for the world
            uint32_t h = hash3(2, i, 77, 0);
            float b = (h & 255) * (6.2832f / 256) +
                      (h >> 8 & 1 ? 1 : -1) * (0.8f + (h >> 9 & 127) * (1.4f / 128));
            basis_face(&g.b, norm(v3(sinf(b), -0.1f, cosf(b))));
        }
        shot("sky");
    }
    in_system(5);
    const Rock* k = &g.rocks[0];
    for(int i = 0; i < MAX_ROCK; i++)
        if(g.rocks[i].r > k->r) k = &g.rocks[i];
    g.target = T_ROCK, g.target_i = k - g.rocks, g.rocks[g.target_i].rich = true;
    look(add(k->pos, v3(60, 20, -110)), k->pos), ticks(3), shot("rocks");
    game_key(&g, K_OK, KT_PRESS), ticks(9), shot("mining"), game_key(&g, K_OK, KT_RELEASE);
    look(v3(420, 40, 900), v3(900, 60, 1500)), memset(g.rocks, 0, sizeof(g.rocks));
    for(int i = 0; i < 4; i++)
        pod_add(
            &g, mad(add(g.pos, v3(i * 9 - 12, i * 5 - 9, 0)), g.b.f, 45 + i * 8), g.vel, i * 3);
    g.target = T_POD, g.target_i = 1, ticks(2), shot("cargo");
    memset(g.pods, 0, sizeof(g.pods));
    static const char* const WHO[] = {"", "raider", "reaver", "hauler", "warden"};
    for(int i = 1; i < 5; i++)
        ship(i, 80, 12, 0.8f), shot(WHO[i]), ship(i, 60, -8, 2.6f), shot(WHO[i]);
    ship(N_RAIDER, 150, 30, 0.2f), g.p.up[UP_LASER] = 2, g.power = 100;
    game_key(&g, K_OK, KT_PRESS), ticks(12), shot("fight"), game_key(&g, K_OK, KT_RELEASE);
    ship(N_REAVER, 200, 5, 0.4f), game_key(&g, K_BACK, KT_PRESS), bot_tap(&g, K_RIGHT),
        game_key(&g, K_BACK, KT_RELEASE);
    ticks(12), shot("missile");
    ship(N_RAIDER, 70, 4, 1.2f), npc_hit(&g, 0, 500, g.npc[0].pos, AT_PILOT), ticks(1),
        shot("kill"), ticks(6), shot("kill-after");
    ship(N_WARDEN, 160, -40, 0.4f), npc_hit(&g, 0, 5, g.npc[0].pos, AT_PILOT),
        g.t = 0.6f, ticks(1), shot("wanted");
    g.wanted = false, clear(), look(v3(0, 60, 900), v3(400, 60, 2000)), g.p.dest = 14, g.p.sys = 0,
    g.charge = 0;
    g.p.fuel = 200, jump_start(&g), ticks(20), shot("jump"), ticks(55), shot("jump-late"),
    ticks(18), shot("arrival"), ticks(20), shot("arrived");
    g.shield = 20, g.hull = 20, g.hull_t = 0.4f,
    g.hit_from = norm(mad(mul(g.b.r, -1), g.b.f, 0.2f)), shot("hit");
    in_system(0), look(v3(150, 90, 330), v3(0, 25, 0)), g.opt |= OPT_PAPER, ticks(3),
        shot("light-sky");
    page(UI_MAP, 0, "light-map"), g.opt &= ~OPT_PAPER;
    launch(&g), bot_tap(&g, K_BACK), g.msg_t = 0, shot("pause"), g.cursor = 3, bot_tap(&g, K_OK),
                                     shot("pause-refused");
    g.ui = UI_FLY, g.msg_t = 0, hurt(&g, 999, v3(0, 0, 0), false), ticks(50), shot("lost");
    game_init(&g, 7), fits();
    if(argc > 2) { // the autopilot's career, one picture a tick
        game_init(&g, 11), g.has_save = true;
        ticks(40), bot_tap(&g, K_OK);
        Pilot start = g.p;
        start.dest = 14, g.p = start, launch(&g);
        num = 0;
        for(int i = 0; i < atoi(argv[2]); i++) {
            char n[32];
            if(g.ui == UI_FLY) {
                if(i == 260) jump_start(&g);
                if(i < 390)
                    bot_hunt(&g);
                else
                    bot_dock(&g);
            }
            game_tick(&g);
            snprintf(n, sizeof(n), "film/%04d", i);
            put(n);
        }
    }
    return 0;
}
