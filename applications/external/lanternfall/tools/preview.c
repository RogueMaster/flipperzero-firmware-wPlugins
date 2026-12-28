// Host preview: plays scripted scenes and writes raw framebuffers for tools/png.py.
// tools/preview.sh out_dir builds and runs it. With UIHOST the menus and dialogue are drawn too, by ui.c over
// a host copy of the Flipper's canvas (catalog/uihost, see NOTES.md); without it only render.c's frame.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../game.h"
#include "../render.h"
#include "../gi.h"
#ifdef UIHOST
#include "../ui.h"
#endif

static const char* dir = ".";
static void shot(Game* g, const char* name) {
    uint8_t fb[FB_SIZE];
    render(g, fb);
#ifdef UIHOST
    Canvas* c = host_canvas(fb);
    ui_draw(c, g);
    host_commit(c, fb);
#endif
    char p[512];
    snprintf(p, sizeof(p), "%s/%s.fb", dir, name);
    FILE* f = fopen(p, "wb");
    fwrite(fb, 1, FB_SIZE, f);
    fclose(f);
}
static void ticks(Game* g, int n) {
    for(int i = 0; i < n; i++)
        game_tick(g), g->sfx = 0;
}
static void walk(Game* g, int key, int steps) {
    for(int i = 0; i < steps; i++) {
        game_key(g, key, KT_PRESS);
        game_key(g, key, KT_RELEASE);
        ticks(g, 5);
    }
}

static FILE* tales;
static int read_tales(uint32_t off, void* buf, int n) {
    fseek(tales, off, SEEK_SET);
    return (int)fread(buf, 1, n, tales);
}
static void clear_ents(Game* g) {
    for(int i = 0; i < MAX_ENT; i++)
        g->ents[i].type = E_NONE;
}
static Ent* put(Game* g, int i, int type, int dx, int dy) {
    g->ents[i] = (Ent){
        .type = type,
        .lvl = 3,
        .hp = 20,
        .maxhp = 24,
        .x = g->pl.x + dx,
        .y = g->pl.y + dy,
        .timer = 90};
    return &g->ents[i];
}
static void put_hero(Game* g, int x, int y) {
    clear_ents(g);
    memset(g->foot, 0, sizeof(g->foot));
    g->dun = 0, g->boss = -1, g->ui = UI_PLAY, g->banner_t = g->toast_t = 0, g->inv = 0,
    g->idle = false;
    g->pl.x = x, g->pl.y = y, g->pl.mv = 0, g->pt.x = x - 1, g->pt.y = y, g->pt.mv = 0;
    g->region = region_at(g->seed, x, y);
    g->pl.hp = g->pl.maxhp;
}
// Open ground in a region with a good deal of some tile in view.
static void scene(Game* g, int reg, uint8_t t1, uint8_t t2) {
    int best = -1, bx = 0, by = 0;
    for(int y = 12; y < WORLD - 12; y += 3)
        for(int x = 16; x < WORLD - 16; x += 3) {
            if(region_at(g->seed, x, y) != reg || tile_blocks(world_tile(g->seed, x, y)) ||
               village_at(g->seed, x, y, NULL))
                continue;
            int a = 0, b = 0;
            for(int dy = -4; dy <= 4; dy++)
                for(int dx = -7; dx <= 7; dx++) {
                    uint8_t t = world_tile(g->seed, x + dx, y + dy);
                    a += t == t1, b += t == t2;
                }
            int s = (a > 14 ? 14 : a) + (b > 14 ? 14 : b);
            if(s > best) best = s, bx = x, by = y;
        }
    put_hero(g, bx, by);
}
static void meet(Game* g, int npc) {
    Village v;
    tale_village(g->seed, npc, &v);
    int s = (v.mirror & 2) ? -1 : 1;
    put_hero(g, v.x + 1, v.y + s);
    g->in_village = true;
    for(int i = 0; i < 9; i++)
        ticks(g, 20);
    clear_ents(g);
    put(g, 0, E_VILLAGER, 1, 0)->seed = NPC_SEED + npc;
    g->pl.face = F_RIGHT, g->banner_t = 0, g->swing = g->atk_cd = 0;
}
static void delve(Game* g, int d) {
    Door o = world_door(g->seed, d);
    put_hero(g, o.x, o.y + 1);
    g->stage[TL_MAREN] = g->stage[TL_MAREN] > 4 ? g->stage[TL_MAREN] : 4;
    g->queued = F_UP;
    ticks(g, 1);
    g->banner_t = 0;
}

int main(int argc, char** argv) {
    if(argc > 1) dir = argv[1];
    static Game g;
    uint32_t seed = argc > 2 ? (uint32_t)strtoul(argv[2], 0, 0) : 0xC0FFEE;
    tales = fopen("assets/tales.bin", "rb");
    tale_read = read_tales;
    game_new(&g, seed);
    ticks(&g, 30);
    shot(&g, "01_title");
    g.ui = UI_PLAY, g.in_village = true;
    ticks(&g, 90);
    shot(&g, "02_village");
    meet(&g, N_MAREN);
    ticks(&g, 6);
    shot(&g, "03_maren");
    game_key(&g, K_OK, KT_PRESS);
    ticks(&g, 6);
    shot(&g, "04_talk");
    g.ui = UI_CHOICE, g.cursor = 0;
    shot(&g, "05_choice");
    g.stage[TL_MAREN] = 2, g.stage[TL_LOOM] = 1, g.stage[TL_LETTER] = 1, g.relics = 5;
    static const struct {
        uint8_t r, a, b, m1, m2;
        const char* n;
    } R[] = {
        {R_VALE, T_ROAD, T_TREE, E_WOLF, E_SLIME, "06_vale"},
        {R_ELDER, T_TREE, T_MUSH, E_SPIDER, E_SPIDER, "07_elderwood"},
        {R_MIRE, T_REED, T_BOG, E_TOAD, E_WISP, "08_mirefen"},
        {R_FROST, T_SPINE, T_ICE, E_YETI, E_WISP, "09_frostfell"},
        {R_SUN, T_CACTUS, T_DUNE, E_SCORP, E_SCORP, "10_sunscar"},
    };
    g.clock = DAY_LEN * 25 / 100;
    for(int i = 0; i < 5; i++) {
        scene(&g, R[i].r, R[i].a, R[i].b);
        g.pet = 1 + i, g.rain = i == 3 || i == 4 ? 2 : 0, g.rain_t = 9999;
        put(&g, 0, R[i].m1, 3, -1), put(&g, 1, R[i].m2, -4, 1);
        ticks(&g, 3);
        shot(&g, R[i].n);
    }
    g.rain = 0;
    scene(&g, R_VALE, T_BRIDGE, T_WATER);
    ticks(&g, 2);
    shot(&g, "11_bridge");
    g.rod = 1, g.fish_st = 2, g.fish_t = 10, g.fish_x = g.pl.x + 3, g.fish_y = g.pl.y + 1;
    shot(&g, "12_fishing");
    g.fish_st = 0;
    Door o = world_door(g.seed, 0);
    put_hero(&g, o.x, o.y + 2);
    ticks(&g, 1);
    shot(&g, "13_door");
    g.clock = DAY_LEN * 78 / 100, g.flags = FL_ROADS;
    put(&g, 0, E_SHADE, 4, 0);
    ticks(&g, 2);
    shot(&g, "14_night_roads");
    g.flags = 0, g.clock = DAY_LEN * 25 / 100;
    static const char* const DN[6] = {
        "20_barrow", "21_nest", "22_sump", "23_rime", "24_tomb", "25_deep"};
    g.lvl = 9, g.pl.maxhp = g.pl.hp = 90, g.lamp = 2;
    for(int d = 0; d < 6; d++) {
        delve(&g, d);
        char n[24];
        if(d == 0) shot(&g, "19_stairs");
        const Room* r = &dun_room[dun_boss];
        g.pl.x = r->x0 + r->w / 2, g.pl.y = r->y0 + 6, g.pt.x = g.pl.x - 1, g.pt.y = g.pl.y;
        ticks(&g, 2);
        for(int i = 0; i < 400; i++) {
            g.pl.hp = g.pl.maxhp;
            ticks(&g, 1);
            if(g.tele.t && g.tele.t < 14 && g.tele.r) break;
        }
        g.tick |= 1, g.inv = 0;
        shot(&g, DN[d]);
        if(d == 1) {
            for(int i = 0; i < 400 && !g.shots[0].life; i++)
                g.pl.hp = g.pl.maxhp, ticks(&g, 1);
            ticks(&g, 6);
            g.inv = 0;
            shot(&g, "26_volley");
        }
        snprintf(n, sizeof(n), "3%d_room", d);
        for(int k = 1; k < dun_n; k++) { // a chest room, stocked
            r = &dun_room[k];
            if(k == dun_boss || dun_tile(r->x0 + r->w / 2, r->y0 + r->h / 2) != D_CHEST) continue;
            clear_ents(&g), g.boss = -1, g.tele.t = 0, g.rooms = 0xffff & ~(1 << k),
                            memset(g.shots, 0, sizeof(g.shots));
            g.pl.x = r->x0 + r->w / 2, g.pl.y = r->y0 + r->h - 1, g.pl.mv = 0;
            ticks(&g, 12);
            g.inv = 0;
            shot(&g, n);
            break;
        }
    }
    g.ui = UI_MAP, g.seen = 0x3f, g.dkey = 1;
    g.tick |= 4;
    shot(&g, "40_dunmap");
    g.dkey = 0;
    put_hero(&g, WORLD / 2, WORLD / 2 + 1);
    memset(g.explored, 0xff, sizeof(g.explored));
    g.ui = UI_MAP, g.tick = 12;
    ticks(&g, 1);
    shot(&g, "41_map");
    for(int i = 0; i < M_COUNT; i++)
        g.mat[i] = 3 + i * 4;
    g.fish[F_PERCH] = 2, g.best[F_PERCH] = 27, g.bread = 4, g.stew = 2, g.tonic = 1, g.stone = 1,
    g.hone = 2;
    static const struct {
        uint8_t ui, cur;
        const char* n;
    } M[] = {
        {UI_PAUSE, 4, "50_pause"},
        {UI_BAG, 1, "51_bag"},
        {UI_BAG, 19, "52_bag2"},
        {UI_HERO, 0, "53_hero"},
        {UI_HERO, 9, "54_hero2"},
        {UI_JOURNAL, 1, "55_journal"},
        {UI_BENCH, 3, "56_bench"},
        {UI_BENCH, 5, "57_bench2"},
        {UI_SHOP, 2, "58_shop"},
        {UI_BOARD, 0, "59_board"},
        {UI_SETTINGS, 9, "60_settings"}};
    g.vil_id = 1;
    for(int i = 0; i < COUNT(M); i++)
        g.ui = M[i].ui, g.cursor = M[i].cur, shot(&g, M[i].n);
    return 0;
}
