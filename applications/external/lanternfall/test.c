// Host checks for the game logic and the renderer: ./test.sh builds this with the sanitizers and runs its
// parts side by side. With no argument every part runs in turn.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "render.h"
#include "gi.h"

extern int idle_queue_most;
static FILE* tales;
static int read_tales(uint32_t off, void* buf, int n) {
    fseek(tales, off, SEEK_SET);
    return (int)fread(buf, 1, n, tales);
}

static void ticks(Game* g, int n) {
    for(int i = 0; i < n; i++)
        game_tick(g), g->sfx = 0;
}
static Ent* foe(Game* g, int i, int type, int lvl, int dx, int dy) {
    g->ents[i] = (Ent){
        .type = type, .lvl = lvl, .hp = 20, .maxhp = 20, .x = g->pl.x + dx, .y = g->pl.y + dy};
    return &g->ents[i];
}
static void reads(const Game* g, int i, const char* want) { // menu line i holds this text
    char line[64];
    game_menu(g, i, line, sizeof(line));
    if(!strstr(line, want)) printf("line %d is '%s', not '%s'\n", i, line, want), abort();
}
static void clear_ents(Game* g) {
    for(int i = 0; i < MAX_ENT; i++)
        g->ents[i].type = E_NONE;
}
static void play(Game* g) {
    game_key(g, K_OK, KT_PRESS); // title -> play
    assert(g->ui == UI_PLAY);
}
// Puts the hero in open country away from villages.
static void to_wilds(Game* g) {
    for(int y = 20; y < WORLD - 20; y++)
        for(int x = 20; x < WORLD - 20; x++) {
            bool ok = region_at(g->seed, x, y) == R_VALE;
            for(int dy = -3; dy <= 3 && ok; dy++)
                for(int dx = -6; dx <= 6 && ok; dx++)
                    if(tile_blocks(world_tile(g->seed, x + dx, y + dy)) ||
                       world_tile(g->seed, x + dx, y + dy) == T_BOG ||
                       village_at(g->seed, x + dx, y + dy, NULL))
                        ok = false;
            if(ok) {
                g->pl.x = x, g->pl.y = y, g->pl.mv = 0, g->ui = UI_PLAY;
                g->in_village = false;
                g->region = region_at(g->seed, x, y);
                g->calm = 0, g->slow = g->pois = 0;
                clear_ents(g);
                return;
            }
        }
    assert(!"no open ground");
}

static void test_world(uint32_t seed) {
    // determinism
    for(int i = 0; i < 2000; i++) {
        int x = (int)(lf_hash(seed, i, 0, 1) % WORLD), y = (int)(lf_hash(seed, i, 1, 1) % WORLD);
        assert(world_tile(seed, x, y) == world_tile(seed, x, y));
    }
    assert(world_tile(seed, -1, 5) == T_DEEP && world_tile(seed, WORLD, 5) == T_DEEP);
    int villages = 0;
    for(int cy = 0; cy * CELL < WORLD; cy++)
        for(int cx = 0; cx * CELL < WORLD; cx++) {
            Village v;
            village_in_cell(seed, cx, cy, &v);
            if(!v.ok) continue;
            villages++;
            // the whole layout sits inside its own cell
            assert((v.x - VIL_W / 2) / CELL == cx && (v.x + VIL_W / 2) / CELL == cx);
            assert((v.y - VIL_H / 2) / CELL == cy && (v.y + VIL_H / 2) / CELL == cy);
            assert(world_tile(seed, v.x, v.y) == T_WELL);
            int hy = v.y + ((v.mirror & 2) ? -1 : 1);
            assert(!tile_blocks(world_tile(seed, v.x, hy)));
            // every house is a whole 2x2 block
            int houses = 0;
            for(int y = v.y - VIL_H / 2; y <= v.y + VIL_H / 2; y++)
                for(int x = v.x - VIL_W / 2; x <= v.x + VIL_W / 2; x++) {
                    if(!house_anchor(seed, x, y)) continue;
                    houses++;
                    assert(
                        world_tile(seed, x + 1, y) == T_HOUSE &&
                        world_tile(seed, x, y + 1) == T_HOUSE &&
                        world_tile(seed, x + 1, y + 1) == T_HOUSE);
                    assert(
                        world_tile(seed, x + 2, y) != T_HOUSE &&
                        world_tile(seed, x, y + 2) != T_HOUSE);
                }
            assert(houses == 9);
            char name[24];
            village_name(&v, name, sizeof(name));
            assert(strlen(name) > 3);
        }
    assert(villages >= 2 && villages == world_villages(seed));
}

static void test_combat(void) {
    Game g;
    game_new(&g, 1234);
    play(&g);
    to_wilds(&g);
    g.pl.face = F_RIGHT;
    g.ents[0] = (Ent){
        .type = E_SLIME, .lvl = 1, .hp = 6, .maxhp = 6, .x = g.pl.x + 1, .y = g.pl.y, .timer = 200};
    int coins = g.coins, xp = g.xp;
    g.q_active = 1, g.q_type = E_SLIME, g.q_need = 1, g.q_have = 0;
    for(int k = 0; k < 10 && g.ents[0].type; k++) {
        game_key(&g, K_OK, KT_PRESS);
        ticks(&g, 12);
        if(g.ents[0].type)
            g.ents[0].x = g.pl.x + 1, g.ents[0].y = g.pl.y, g.ents[0].mv = 0; // undo knockback
    }
    assert(g.ents[0].type == E_NONE);
    assert(g.coins > coins && g.xp > xp && g.kills[E_SLIME] == 1);
    assert(g.q_have == 1);

    // a wolf winds up next to the hero and bites
    to_wilds(&g);
    int hp = g.pl.hp;
    g.ents[0] =
        (Ent){.type = E_WOLF, .lvl = 1, .hp = 10, .maxhp = 10, .x = g.pl.x - 1, .y = g.pl.y};
    ticks(&g, 30);
    assert(g.pl.hp < hp);

    // boars charge in a straight line and end up dazed
    to_wilds(&g);
    g.inv = 0;
    hp = g.pl.hp = g.pl.maxhp;
    g.ents[0] =
        (Ent){.type = E_BOAR, .lvl = 1, .hp = 16, .maxhp = 16, .x = g.pl.x + 4, .y = g.pl.y};
    bool charged = false, stunned = false;
    for(int i = 0; i < 80; i++) {
        ticks(&g, 1);
        charged |= g.ents[0].state == S_CHARGE;
        stunned |= g.ents[0].state == S_STUN;
    }
    assert(charged && stunned && g.pl.hp < hp);

    // dying sends the hero home with full health and a lighter purse
    to_wilds(&g);
    g.inv = 0;
    g.pl.hp = 1;
    g.coins = 100;
    g.ents[0] =
        (Ent){.type = E_WOLF, .lvl = 5, .hp = 10, .maxhp = 10, .x = g.pl.x + 1, .y = g.pl.y};
    ticks(&g, 30);
    assert(g.ui == UI_DEAD && g.coins == 80);
    game_key(&g, K_OK, KT_PRESS);
    assert(g.ui == UI_PLAY && g.pl.hp == g.pl.maxhp && g.pl.x == g.home_x && g.pl.y == g.home_y);
    assert(!tile_blocks(world_tile(g.seed, g.pl.x, g.pl.y)));
}

static void test_village_safe(void) {
    Game g;
    game_new(&g, 99);
    play(&g);
    ticks(&g, 5);
    assert(g.in_village && g.vil_id >= 0);
    int hp = g.pl.hp = g.pl.maxhp - 5;
    ticks(&g, 200);
    assert(g.pl.hp > hp); // resting in the square heals
    // monsters never step inside a village, even chasing
    clear_ents(&g);
    g.pl.x = WORLD / 2, g.pl.y = WORLD / 2 + VIL_H / 2; // bottom edge of the first village
    for(int i = 0; i < 4000; i++) {
        game_tick(&g);
        g.sfx = 0;
        for(int k = 0; k < MAX_ENT; k++) {
            Ent* e = &g.ents[k];
            if(e->type && e->type != E_VILLAGER) assert(!village_at(g.seed, e->x, e->y, NULL));
        }
    }
}

static void test_talk_shop_board(void) {
    Game g;
    game_new(&g, 7);
    play(&g);
    ticks(&g, 2);
    // walk up to the stall: it sits right of the board above the well (no mirror in the first village)
    g.pl.x = WORLD / 2 + 1, g.pl.y = WORLD / 2 - 2, g.pl.face = F_DOWN;
    assert(world_tile(g.seed, g.pl.x, g.pl.y + 1) == T_STALL);
    game_key(&g, K_OK, KT_PRESS);
    assert(g.ui == UI_SHOP);
    g.coins = 4;
    g.cursor = 0;
    game_key(&g, K_OK, KT_PRESS);
    assert(g.bread == 2 && (g.sfx & SFX_DENY)); // too poor
    g.coins = 50;
    game_key(&g, K_OK, KT_PRESS);
    assert(g.bread == 3 && g.coins == 45);
    game_key(&g, K_DOWN, KT_PRESS);
    game_key(&g, K_DOWN, KT_PRESS);
    game_key(&g, K_OK, KT_PRESS);
    assert(g.wpn == 1 && g.coins == 5);
    g.loot[L_PELT] = 2;
    g.cursor = 5;
    game_key(&g, K_OK, KT_PRESS);
    assert(g.coins == 15 && g.loot[L_PELT] == 0);
    game_key(&g, K_BACK, KT_PRESS);
    assert(g.ui == UI_PLAY);
    // the board offers a hunt, accepting it starts the quest
    g.pl.x = WORLD / 2 - 1;
    assert(world_tile(g.seed, g.pl.x, g.pl.y + 1) == T_BOARD);
    game_key(&g, K_OK, KT_PRESS);
    assert(g.ui == UI_BOARD);
    char line[48];
    game_menu(&g, 0, line, sizeof(line));
    assert(strstr(line, "Accept"));
    game_key(&g, K_OK, KT_PRESS);
    assert(g.q_active && g.ui == UI_PLAY);
    g.q_type = E_SLIME, g.q_have = g.q_need;
    int coins = g.coins;
    game_key(&g, K_OK, KT_PRESS);
    game_key(&g, K_OK, KT_PRESS);
    assert(!g.q_active && g.coins > coins);
    // menus wrap
    game_key(&g, K_BACK, KT_PRESS);
    assert(g.ui == UI_PAUSE && g.cursor == 0);
    game_key(&g, K_UP, KT_PRESS);
    assert(g.cursor == 7);
    // talking to a villager fills the dialogue
    clear_ents(&g);
    g.ui = UI_PLAY;
    g.pl.x = WORLD / 2 - 3, g.pl.y = WORLD / 2, g.pl.face = F_LEFT;
    g.ents[0] = (Ent){
        .type = E_VILLAGER,
        .x = g.pl.x - 1,
        .y = g.pl.y,
        .home_x = WORLD / 2,
        .home_y = WORLD / 2,
        .seed = 77};
    game_key(&g, K_OK, KT_PRESS);
    assert(g.ui == UI_TALK && strlen(g.dlg_text) > 20 && !strstr(g.dlg_text, "{v}"));
}

static void test_save(void) {
    Game a, b;
    game_new(&a, 4242);
    play(&a);
    a.coins = 321, a.lvl = 4, a.wpn = 2, a.q_active = 1, a.q_type = E_WOLF, a.q_need = 5,
    a.q_have = 2;
    a.explored[10] = 0x5a;
    uint8_t buf[SAVE_SIZE];
    int n = game_save(&a, buf);
    assert(n > 0 && n <= SAVE_SIZE);
    assert(game_load(&b, buf, n));
    assert(
        b.seed == a.seed && b.coins == 321 && b.lvl == 4 && b.wpn == 2 && b.q_have == 2 &&
        b.explored[10] == 0x5a);
    assert(b.pl.x == a.pl.x && b.pl.y == a.pl.y && b.has_save);
    buf[20] ^= 1;
    assert(!game_load(&b, buf, n)); // checksum catches corruption
    assert(!game_load(&b, buf, 3));
}

static int explored_count(const Game* g) {
    int n = 0;
    for(int i = 0; i < 1024; i++)
        n += (g->explored[i >> 3] >> (i & 7)) & 1;
    return n;
}

static void test_auto_attack(void) {
    Game g;
    game_new(&g, 1234);
    play(&g);
    to_wilds(&g);
    g.pl.face = F_UP;
    g.ents[0] = (Ent){
        .type = E_SLIME, .lvl = 1, .x = g.pl.x + 1, .y = g.pl.y, .hp = 3, .maxhp = 3, .timer = 200};
    ticks(&g, 40);
    assert(g.ents[0].type == E_SLIME); // off by default: nothing happens without a key
    g.opt |= OPT_AUTO;
    ticks(&g, 40);
    assert(g.ents[0].type == E_NONE && g.kills[E_SLIME] == 1 && g.pl.face == F_RIGHT);
    // never at villagers
    g.ents[1] = (Ent){
        .type = E_VILLAGER,
        .x = g.pl.x - 1,
        .y = g.pl.y,
        .home_x = g.pl.x,
        .home_y = g.pl.y,
        .hp = 1,
        .timer = 200};
    ticks(&g, 40);
    assert(g.ents[1].type == E_VILLAGER && !g.swing);
}

static void test_idle(void) {
    Game g;
    game_new(&g, 1234);
    play(&g);
    to_wilds(&g);
    g.lvl = 4, g.wpn = 2, g.arm = 2, g.pl.maxhp = g.pl.hp = 40, g.bread = 9;
    int sx = g.pl.x, sy = g.pl.y;
    game_set_idle(&g, true, NULL);
    assert(g.idle && g.idle_x == sx);
    int moved = 0, far = 0;
    for(int i = 0; i < 6000 && g.idle; i++) {
        int px = g.pl.x, py = g.pl.y;
        ticks(&g, 1);
        moved += px != g.pl.x || py != g.pl.y;
        int d = abs(g.pl.x - sx) + abs(g.pl.y - sy);
        if(d > far) far = d;
    }
    int kills = 0;
    for(int i = 1; i < E_COUNT; i++)
        kills += g.kills[i];
    printf("idle near: moved %d, kills %d, farthest %d, idle %d\n", moved, kills, far, g.idle);
    assert(g.idle && moved > 100 && kills > 0 && far <= 12 + 8 + 8 + 2);
    // a press of your own takes over
    game_key(&g, K_UP, KT_PRESS);
    assert(!g.idle);

    // badly hurt with no food: sits it out and mends, then carries on
    to_wilds(&g);
    g.bread = g.tonic = 0, g.pl.hp = 5;
    game_set_idle(&g, true, NULL);
    int i = 0, rested = 0;
    for(; i < 4000 && g.pl.hp * 100 <= g.pl.maxhp * 85 && g.idle; i++) {
        clear_ents(&g); // nothing to finish the hero off meanwhile
        ticks(&g, 1);
        rested += g.rest && !g.pl.mv;
    }
    printf("idle mend: %d ticks, hp %d/%d, %s\n", i, g.pl.hp, g.pl.maxhp, g.toast);
    assert(g.idle && rested > 800 && g.pl.hp * 100 > g.pl.maxhp * 85);
    ticks(&g, 20);
    assert(!g.rest);

    // roaming finds unseen country
    game_new(&g, 99);
    play(&g);
    g.lvl = 6, g.wpn = 3, g.arm = 3, g.pl.maxhp = g.pl.hp = 60, g.bread = 9, g.tonic = 9;
    g.opt |= OPT_ROAM;
    int before = explored_count(&g);
    game_set_idle(&g, true, NULL);
    for(i = 0; i < 20000 && g.idle; i++)
        ticks(&g, 1);
    int after = explored_count(&g);
    printf("idle roam: chunks seen %d -> %d, idle %d, lvl %d\n", before, after, g.idle, g.lvl);
    printf("idle search queue: %d at most\n", idle_queue_most);
    assert(after > before + 40 && idle_queue_most < 400);
}

static void test_settings(void) {
    Game g;
    game_new(&g, 77);
    play(&g);
    assert(g.opt == OPT_DEFAULT);
    game_key(&g, K_BACK, KT_PRESS);
    for(int i = 0; i < 6; i++)
        game_key(&g, K_DOWN, KT_PRESS);
    game_key(&g, K_OK, KT_PRESS);
    assert(g.ui == UI_SETTINGS && g.cursor == 0);
    char line[48];
    game_menu(&g, 0, line, sizeof(line));
    assert(!strcmp(line, "Auto-attack\tOff"));
    game_key(&g, K_OK, KT_PRESS);
    assert((g.opt & OPT_AUTO) && g.opt_dirty);
    game_key(&g, K_DOWN, KT_PRESS);
    game_key(&g, K_RIGHT, KT_PRESS);
    assert(g.opt & OPT_ROAM);
    game_key(&g, K_UP, KT_PRESS);
    game_key(&g, K_UP, KT_PRESS); // wraps to Controls
    game_key(&g, K_OK, KT_PRESS);
    assert(g.ui == UI_TALK && !strcmp(g.dlg_name, "Controls"));
    game_key(&g, K_BACK, KT_PRESS);
    assert(g.ui == UI_SETTINGS);
    game_key(&g, K_BACK, KT_PRESS);
    assert(g.ui == UI_PAUSE && g.cursor == 6);
    // Go idle from the pause menu, and the menu then offers to stop
    g.cursor = 1;
    game_key(&g, K_OK, KT_PRESS);
    assert(g.ui == UI_PLAY && g.idle);
    game_key(&g, K_BACK, KT_PRESS);
    game_menu(&g, 1, line, sizeof(line));
    assert(!strcmp(line, "Stop idle"));
    // a new journey keeps the settings
    uint16_t opt = g.opt;
    g.ui = UI_TITLE, g.cursor = 1, g.has_save = true;
    game_key(&g, K_OK, KT_PRESS);
    assert(g.opt == opt && !g.idle);
}

// Every road, door and village of an island joins up: a flood from the first village reaches them all.
static void test_reach(uint32_t seed) {
    static uint8_t seen[WORLD][WORLD];
    static int q[WORLD * WORLD];
    memset(seen, 0, sizeof(seen));
    int h = 0, n = 0;
    q[n++] = (WORLD / 2 + 1) * WORLD + WORLD / 2;
    seen[WORLD / 2 + 1][WORLD / 2] = 1;
    while(h < n) {
        int x = q[h] % WORLD, y = q[h] / WORLD;
        h++;
        for(int k = 0; k < 4; k++) {
            int nx = x + (k == 0) - (k == 1), ny = y + (k == 2) - (k == 3);
            if(nx < 0 || ny < 0 || nx >= WORLD || ny >= WORLD || seen[ny][nx]) continue;
            if(tile_blocks(world_tile(seed, nx, ny))) continue;
            seen[ny][nx] = 1, q[n++] = ny * WORLD + nx;
        }
    }
    for(int d = 0; d < N_DOOR; d++) {
        Door o = world_door(seed, d);
        assert(o.ok && world_tile(seed, o.x, o.y) == T_DOOR);
        if(!seen[o.y + 1][o.x])
            printf("seed %u door %d (%d,%d) cut off\n", seed, d, o.x, o.y), abort();
        assert(!village_at(seed, o.x, o.y, NULL));
    }
    int off = 0;
    for(int cy = 0; cy * CELL < WORLD; cy++)
        for(int cx = 0; cx * CELL < WORLD; cx++) {
            Village v;
            village_in_cell(seed, cx, cy, &v);
            if(v.ok) off += !seen[v.y + 1][v.x];
        }
    assert(!off);
    for(int i = 0; i < N_COUNT; i++) {
        Village v;
        assert(tale_village(seed, i, &v) && v.ok);
    }
}

// A dungeon has one way in, a chest or more, a gate that is the only way to the boss, and no dead rooms.
static void test_dungeon_maps(uint32_t seed) {
    for(int d = 0; d < N_DOOR; d++) {
        dun_build(seed, d);
        int stairs = 0, chests = 0, gates = 0;
        for(int y = 0; y < DUN_H; y++)
            for(int x = 0; x < DUN_W; x++) {
                uint8_t t = dun_tile(x, y);
                stairs += t == D_STAIRS, chests += t == D_CHEST, gates += t == D_GATE;
                if(!tile_blocks(t)) assert(x && y && x < DUN_W - 1 && y < DUN_H - 1);
            }
        if(stairs != 1 || gates != 1 || chests < 2)
            printf(
                "seed %u dungeon %d: %d stairs %d gates %d chests\n",
                seed,
                d,
                stairs,
                gates,
                chests),
                abort();
        for(int open = 0; open < 2; open++) { // shut, then with the gate open
            static uint8_t seen[DUN_H][DUN_W];
            static int q[DUN_H * DUN_W];
            memset(seen, 0, sizeof(seen));
            const Room* r = &dun_room[0];
            int h = 0, n = 0, sx = r->x0 + r->w - 1, sy = r->y0;
            assert(!tile_blocks(dun_tile(sx, sy)) && dun_tile(sx, sy - 1) == D_STAIRS);
            q[n++] = sy * DUN_W + sx, seen[sy][sx] = 1;
            int near = 0;
            while(h < n) {
                int x = q[h] % DUN_W, y = q[h] / DUN_W;
                h++;
                for(int k = 0; k < 4; k++) {
                    int nx = x + (k == 0) - (k == 1), ny = y + (k == 2) - (k == 3);
                    uint8_t t = dun_tile(nx, ny);
                    if(seen[ny][nx]) continue;
                    if(t == D_CHEST) near++, seen[ny][nx] = 1;
                    if(tile_blocks(t) && !(open && t == D_GATE)) continue;
                    seen[ny][nx] = 1, q[n++] = ny * DUN_W + nx;
                }
            }
            for(int i = 0; i < dun_n; i++) {
                bool in = false;
                for(int y = dun_room[i].y0; y < dun_room[i].y0 + dun_room[i].h; y++)
                    for(int x = dun_room[i].x0; x < dun_room[i].x0 + dun_room[i].w; x++)
                        in |= seen[y][x] && !tile_blocks(dun_tile(x, y));
                if(in != (open || i != dun_boss))
                    printf("seed %u dungeon %d room %d open %d\n", seed, d, i, open), abort();
            }
            assert(near == chests);
        }
    }
}

static void enter(Game* g, int d) {
    Door o = world_door(g->seed, d);
    clear_ents(g);
    g->dun = 0, g->swing = 0;
    g->pl.x = o.x, g->pl.y = o.y + 1, g->pl.mv = 0, g->ui = UI_PLAY;
    g->held = 0, g->queued = F_UP;
    ticks(g, 1);
}

// Idle plays a whole dungeon through: chests, key, gate, boss, and out by the stairs.
static void test_delve(uint32_t seed, int d) {
    static Game g;
    game_new(&g, seed);
    play(&g); // which begins on an island of its own choosing
    seed = g.seed;
    g.lvl = 14, g.wpn = 3, g.arm = 3, g.pl.maxhp = g.pl.hp = 150, g.tonic = 9, g.stew = 9,
    g.bread = 9;
    g.hone = g.lined = 3;
    g.stage[TL_MAREN] = 4;
    enter(&g, d);
    assert(g.dun == d + 1 && g.ui == UI_PLAY);
    uint8_t save[SAVE_SIZE];
    static Game back;
    assert(game_load(&back, save, game_save(&g, save)));
    assert(
        !back.dun && back.pl.x == g.out_x &&
        back.pl.y == g.out_y); // saved below, wakes at the door
    dun_build(seed, d); // loading made no map of its own, but be sure it is this one
    game_set_idle(&g, true, NULL);
    int i = 0, deaths = 0, fb_n = 0;
    uint8_t fb[FB_SIZE];
    for(; i < 24000 && g.dun; i++) {
        ticks(&g, 1);
        if(++fb_n % 50 == 0) render(&g, fb);
        if(g.ui == UI_TALK) assert(!strcmp(g.dlg_name, DUN_NAME[d]) && strlen(g.dlg_text) > 60);
        if(g.ui == UI_TALK || g.ui == UI_CHOICE) game_key(&g, K_OK, KT_PRESS);
        if(g.ui == UI_DEAD) deaths++, game_key(&g, K_OK, KT_PRESS);
        g.tonic = g.stew = 9;
        assert(!g.dun || !tile_blocks(dun_tile(g.pl.x, g.pl.y)));
    }
    printf(
        "delve seed %u %-15s %5d ticks, boss %s, deaths %d, chests %d, lvl %d\n",
        seed,
        DUN_NAME[d],
        i,
        g.kills[E_BOSS + d] ? "down" : "STANDING",
        deaths,
        g.chests,
        g.lvl);
    assert(g.kills[E_BOSS + d] && (g.relics >> d & 1) && !g.dun);
    if(world_tile(seed, g.pl.x, g.pl.y - 1) != T_DOOR)
        printf("came out at %d,%d, went in at %d,%d\n", g.pl.x, g.pl.y, g.out_x, g.out_y), abort();
}

static void test_deep_sealed(void) {
    Game g;
    game_new(&g, 1234);
    play(&g);
    enter(&g, DEEP);
    assert(!g.dun);
    // dying below puts the hero back by a well, above ground
    enter(&g, 0);
    assert(g.dun == 1);
    g.pl.hp = 1, g.inv = 0;
    foe(&g, 0, E_SKEL, 9, -1, 0);
    ticks(&g, 40);
    assert(g.ui == UI_DEAD);
    game_key(&g, K_OK, KT_PRESS);
    assert(!g.dun && g.pl.x == g.home_x && !tile_blocks(world_tile(g.seed, g.pl.x, g.pl.y)));
    // and a homestone does the same without the dying
    enter(&g, 0);
    assert(g.dun == 1);
    g.stone = 1, g.ui = UI_BAG, g.cursor = 3;
    game_key(&g, K_OK, KT_PRESS);
    assert(!g.dun && !g.stone && g.ui == UI_PLAY && g.pl.x == g.home_x);
}

// Finds a tile of this kind with open ground to its left, and stands the hero there facing it.
static bool stand_by(Game* g, uint8_t want) {
    for(int y = 8; y < WORLD - 8; y++)
        for(int x = 8; x < WORLD - 8; x++) {
            if(world_tile(g->seed, x, y) != want || tile_blocks(world_tile(g->seed, x - 1, y)) ||
               village_at(g->seed, x - 1, y, NULL))
                continue;
            clear_ents(g);
            g->pl.x = x - 1, g->pl.y = y, g->pl.mv = 0, g->pl.face = F_RIGHT,
            g->swing = g->atk_cd = 0;
            g->region = region_at(g->seed, x, y), g->ui = UI_PLAY;
            return true;
        }
    return false;
}
static void press_ok(Game* g, int n) {
    for(int i = 0; i < n; i++) {
        game_key(g, K_OK, KT_PRESS);
        for(int k = 0; k < 12; k++)
            clear_ents(g), ticks(g, 1);
    }
}

static void test_work(void) {
    Game g;
    game_new(&g, 1234);
    play(&g);
    assert(stand_by(&g, T_TREE));
    press_ok(&g, 3);
    assert(g.mat[M_TIMBER] == 1 && tile_spent(&g, g.pl.x + 1, g.pl.y));
    press_ok(&g, 3);
    assert(g.mat[M_TIMBER] == 1); // only a stump now
    for(int i = 0; i < 241 * FPS; i++)
        clear_ents(&g), ticks(&g, 1);
    press_ok(&g, 3);
    assert(g.mat[M_TIMBER] == 2); // grown back
    assert(stand_by(&g, T_FLOWER));
    press_ok(&g, 1);
    assert(g.mat[M_HERB] == 1);
    assert(stand_by(&g, T_ROCK));
    press_ok(&g, 3);
    assert(g.mat[M_STONE] + g.mat[M_IRON] == 1);

    // the workbench: a rod, then stew from a fish
    g.ui = UI_BENCH, g.cursor = 2, g.mat[M_TIMBER] = 3;
    game_key(&g, K_OK, KT_PRESS);
    assert(!g.rod);
    g.mat[M_TIMBER] = 4;
    game_key(&g, K_OK, KT_PRESS);
    assert(g.rod && !g.mat[M_TIMBER]);
    int atk = game_atk(&g), def = game_def(&g);
    g.mat[M_IRON] = 20, g.loot[L_PELT] = 20;
    for(int i = 0; i < 5; i++)
        g.cursor = 4, game_key(&g, K_OK, KT_PRESS), g.cursor = 5, game_key(&g, K_OK, KT_PRESS);
    assert(game_atk(&g) > atk && game_def(&g) > def);

    // fishing: too soon loses it, on the bite lands it
    assert(stand_by(&g, T_WATER));
    game_key(&g, K_OK, KT_PRESS);
    assert(g.fish_st == 1);
    game_key(&g, K_OK, KT_PRESS);
    assert(!g.fish_st);
    int caught = 0;
    for(int k = 0; k < 6; k++) {
        g.swing = g.atk_cd = 0;
        game_key(&g, K_OK, KT_PRESS);
        for(int i = 0; i < 400 && g.fish_st == 1; i++)
            clear_ents(&g), ticks(&g, 1);
        assert(g.fish_st == 2);
        game_key(&g, K_OK, KT_PRESS);
    }
    for(int i = 0; i < F_COUNT; i++)
        caught += g.fish[i], assert(!g.fish[i] == !g.best[i]);
    assert(caught == 6);
    g.ui = UI_BENCH, g.cursor = 0, g.mat[M_HERB] = 1;
    game_key(&g, K_OK, KT_PRESS);
    assert(g.stew == 1 && !g.mat[M_HERB]);
    g.ui = UI_BAG, g.cursor = 1, g.pl.hp = 1;
    game_key(&g, K_OK, KT_PRESS);
    assert(!g.stew && g.pl.hp > 1);

    // a fish makes a friend, which then follows
    to_wilds(&g);
    g.pl.face = F_RIGHT;
    foe(&g, 0, E_CRITTER, 1, 1, 0)->seed = PET_HARE;
    g.swing = g.atk_cd = 0;
    assert(g.ents[0].mv == 0 && g.fish_st == 0 && caught == 6);
    for(int i = 0; i < F_COUNT; i++)
        game_key(&g, K_OK, KT_PRESS);
    assert(g.pet == PET_HARE && !g.ents[0].type);
    for(int i = 0; i < 4; i++) {
        g.queued = F_LEFT;
        for(int k = 0; k < 6; k++)
            clear_ents(&g), ticks(&g, 1);
    }
    assert(abs(g.pt.x - g.pl.x) + abs(g.pt.y - g.pl.y) == 1);
    // work on a board is counted from the bag
    g.q_active = 1, g.q_type = 32 + M_STONE, g.q_need = 3, g.mat[M_STONE] = 5, g.ui = UI_BOARD,
    g.cursor = 0;
    reads(&g, 0, "Claim");
    game_key(&g, K_OK, KT_PRESS);
    assert(!g.q_active && g.mat[M_STONE] == 2);
}

static void test_creatures(void) {
    Game g;
    game_new(&g, 1234);
    play(&g);
    static const uint8_t K[] = {E_BAT, E_SKEL, E_SPIDER, E_TOAD, E_SCORP, E_YETI, E_WISP};
    for(int k = 0; k < (int)sizeof(K); k++) {
        to_wilds(&g);
        g.inv = 0, g.pl.hp = g.pl.maxhp, g.clock = 100;
        foe(&g, 0, K[k], 1, 4, 0);
        int low = g.pl.hp, webbed = 0, poison = 0;
        for(int i = 0; i < 400 && g.ui == UI_PLAY; i++) {
            ticks(&g, 1);
            for(int m = 1; m < MAX_ENT; m++)
                g.ents[m].type = E_NONE;
            if(g.pl.hp < low) low = g.pl.hp;
            webbed |= g.slow, poison |= g.pois;
        }
        if(low == g.pl.maxhp) printf("%s never landed a blow\n", MON_NAME[K[k]]), abort();
        assert(!!webbed == (K[k] == E_SPIDER) && !!poison == (K[k] == E_SCORP));
        g.ui = UI_PLAY;
    }
}

// Stands the hero in front of a storyteller and talks.
static void meet(Game* g, int npc) {
    clear_ents(g);
    Village v;
    assert(tale_village(g->seed, npc, &v));
    g->dun = 0;
    int s = (v.mirror & 2) ? -1 : 1;
    g->pl.x = v.x, g->pl.y = v.y + s, g->pl.mv = 0, g->ui = UI_PLAY, g->swing = g->atk_cd = 0;
    foe(g, 0, E_VILLAGER, 1, 0, s)->seed = 0xff00 + npc;
    g->pl.face = s > 0 ? F_DOWN : F_UP;
    game_key(g, K_OK, KT_PRESS);
    if(g->ui != UI_TALK || strlen(g->dlg_text) <= 40)
        printf("storyteller %d: ui %d, %s: %s\n", npc, g->ui, g->dlg_name, g->dlg_text);
    assert(
        g->ui == UI_TALK && (!tale_read || strlen(g->dlg_name) > 3) && strlen(g->dlg_text) > 40);
    for(const char* p = g->dlg_text; *p; p++)
        assert(*p >= 32 && *p < 127);
}
// Answers until the talk is over: the listed choices first, then the first on offer.
static void answer(Game* g, const char* const* say) {
    for(int i = 0; i < 40 && g->ui != UI_PLAY; i++) {
        if(g->ui == UI_CHOICE) {
            g->cursor = 0;
            if(say && *say) {
                int n = game_menu(g, -1, NULL, 0), hit = -1;
                for(int k = 0; k < n; k++) {
                    char line[40];
                    game_menu(g, k, line, sizeof(line));
                    if(strstr(line, *say)) hit = k;
                }
                if(hit < 0) printf("no answer '%s' to: %s\n", *say, g->dlg_text), abort();
                g->cursor = hit, say++;
            }
        }
        game_key(g, K_OK, KT_PRESS);
    }
    assert(g->ui == UI_PLAY && !(say && *say));
}
#define SAY(...)            \
    (const char* const[]) { \
        __VA_ARGS__, NULL   \
    }

static void test_story(void) {
    static Game g;
    game_new(&g, 1234);
    play(&g);
    assert(tale_wants(&g, N_MAREN) && !tale_done(&g, TL_LOOM));
    meet(&g, N_MAREN);
    answer(&g, SAY("Things went down", "What must I do", "I will go"));
    assert(g.stage[TL_MAREN] == 1 && g.bread == 4);
    int x, y;
    Door o = world_door(g.seed, 0);
    assert(game_goal(&g, TL_MAREN, &x, &y) && x == o.x && y == o.y);
    g.relics |= 1, g.flags |= FL_REST;
    meet(&g, N_MAREN);
    answer(&g, SAY("I laid him straight", "Who should I ask"));
    assert(g.stage[TL_MAREN] == 2 && g.stone == 1);
    // each far country: ask, clear the lair, come back
    meet(&g, N_ISOLDE), answer(&g, SAY("I will follow"));
    g.relics |= 2;
    assert(tale_wants(&g, N_ISOLDE));
    meet(&g, N_ISOLDE), answer(&g, SAY("She is outside", "Nothing"));
    g.relics |= 4; // the Sump was cleared before Corin was ever asked
    meet(&g, N_CORIN), answer(&g, SAY("I have been in", "Eleven", "You could not", "Thank you"));
    assert((g.flags & FL_FERRY) && g.rod);
    meet(&g, N_MERRIN), answer(&g, SAY("Where did it go"));
    g.relics |= 8, g.flags |= FL_RANG;
    meet(&g, N_MERRIN), answer(&g, SAY("I rang it", "Good"));
    meet(&g, N_YARA), answer(&g, SAY("I will talk"));
    g.relics |= 16;
    meet(&g, N_YARA), answer(&g, SAY("Break it", "Good luck"));
    assert(g.flags & FL_SHARED);
    for(int t = TL_LOOM; t <= TL_WELL; t++)
        assert(tale_done(&g, t) == 2);
    // the letter
    meet(&g, N_TOBIN), answer(&g, SAY("Six years", "I will take it"));
    meet(&g, N_TOBIN), answer(&g, SAY("Read it"));
    meet(&g, N_VERITY), answer(&g, SAY("All of it"));
    assert(g.flags & FL_TRUTH);
    meet(&g, N_TOBIN), answer(&g, SAY("She is waiting"));
    assert(tale_done(&g, TL_LETTER) == 2);
    // the journal has a page for every tale
    g.ui = UI_JOURNAL;
    assert(game_menu(&g, -1, NULL, 0) == TL_COUNT);
    for(int i = 0; i < TL_COUNT; i++) {
        g.ui = UI_JOURNAL, g.cursor = i;
        game_key(&g, K_OK, KT_PRESS);
        assert(
            g.ui == UI_TALK && strlen(g.dlg_text) > 20 &&
            !strstr(g.dlg_text, "could not be read"));
    }
    // the end, three ways
    meet(&g, N_MAREN), answer(&g, SAY("Where is it"));
    assert(g.stage[TL_MAREN] == 4);
    g.relics |= 32;
    static const char* const WAY[3] = {"Hang it", "Share it", "Keep the"};
    for(int w = 0; w < 3; w++) {
        static Game e;
        e = g;
        int dark, atk = game_atk(&e);
        e.clock = DAY_LEN * 3 / 4, dark = game_darkness(&e);
        meet(&e, N_MAREN), answer(&e, SAY("Would they feel", "I know", WAY[w]));
        assert(tale_done(&e, TL_MAREN) == 2 && e.flags & (1u << w));
        assert((game_darkness(&e) < dark) == (w == 0) && (game_atk(&e) > atk + 1) == (w == 2));
        assert(!game_goal(&e, TL_MAREN, &x, &y));
        meet(&e, N_MAREN), answer(&e, NULL);
        // all of it survives a save
        uint8_t buf[SAVE_SIZE];
        static Game b;
        assert(game_load(&b, buf, game_save(&e, buf)));
        assert(
            b.flags == e.flags && b.relics == e.relics &&
            !memcmp(b.stage, e.stage, sizeof(b.stage)));
        assert(b.rod == e.rod && !memcmp(b.mat, e.mat, sizeof(b.mat)) && b.stone == e.stone);
    }
    // with no story file the game still answers, and still ends the talk
    int (*was)(uint32_t, void*, int) = tale_read;
    tale_read = NULL;
    meet(&g, N_MAREN), answer(&g, NULL);
    tale_read = was;
}

static void test_old_save(void) {
    static const uint8_t OLD[] = {
        // written by 1.0 itself: seed 1234, level 5, a wolf hunt under way
        0x4c, 0x4e, 0x46, 0x31, 0xd2, 0x04, 0x00, 0x00, 0xe0, 0x01, 0x00, 0x00, 0x00, 0x00,
        0x80, 0x00, 0x82, 0x00, 0x00, 0x14, 0x00, 0x14, 0x00, 0x05, 0x02, 0x01, 0x00, 0x02,
        0x00, 0x00, 0x00, 0x41, 0x01, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00, 0x80, 0x00, 0x82, 0x00, 0x01, 0x02, 0x05,
        0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xe8, 0x03, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x5a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0xc0, 0x01, 0x00, 0x00, 0xc0, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x71, 0x1e,
    };
    Game g;
    assert(game_load(&g, OLD, sizeof(OLD)));
    assert(
        g.seed == 1234 && g.coins == 321 && g.lvl == 5 && g.wpn == 2 && g.arm == 1 && g.has_save);
    assert(g.loot[L_EMBER] == 7 && g.kills[E_SHADE] == 9 && g.explored[10] == 0x5a);
    assert(g.q_active && g.q_type == E_WOLF && g.q_need == 5 && g.q_have == 2);
    assert(!g.stage[0] && !g.relics && !g.pet && !g.mat[0]);
    uint8_t buf[SAVE_SIZE];
    int n = game_save(&g, buf);
    for(int cut = 0; cut < n; cut++)
        assert(!game_load(&g, buf, cut)); // a file cut short is refused, and nothing reads past it
    // standing where 1.1 has put a tree: home to the well instead
    assert(game_load(&g, buf, n));
    assert(stand_by(&g, T_TREE));
    g.pl.x++;
    n = game_save(&g, buf);
    assert(game_load(&g, buf, n) && !tile_blocks(world_tile(g.seed, g.pl.x, g.pl.y)));
}

static void test_fuzz(uint32_t seed) {
    static Game g;
    game_new(&g, seed);
    play(&g);
    uint8_t fb[FB_SIZE];
    uint32_t r = seed | 1;
    for(int i = 0; i < 30000; i++) {
        r ^= r << 13, r ^= r >> 17, r ^= r << 5;
        if(r % 7 == 0) {
            uint8_t key = (r >> 8) % 6, type = (r >> 12) % 5;
            if(key == K_BACK && type == KT_LONG) type = KT_PRESS;
            game_key(&g, key, type);
            g.quit = false;
        }
        if(g.ui != UI_PLAY && r % 31 == 0) g.ui = UI_PLAY; // keep exploring
        if(i % 3000 == 0)
            g.opt = (uint16_t)(r >> 3) & OPT_ALL, game_set_idle(&g, (r >> 20) & 1, NULL);
        game_tick(&g);
        g.sfx = 0;
        if(i % 97 == 0) render(&g, fb);
        if(i % 5000 == 4000 && g.ui == UI_PLAY) { // drop into each dungeon in turn
            g.stage[TL_MAREN] = 4, g.pl.hp = g.pl.maxhp = 200;
            enter(&g, i / 5000 % N_DOOR);
        }
        assert(g.pl.hp <= g.pl.maxhp && g.pl.hp >= 0);
        assert(!tile_blocks(game_tile(&g, g.pl.x, g.pl.y)));
        for(int k = 0; k < MAX_ENT; k++) {
            Ent* e = &g.ents[k];
            if(!e->type) continue;
            int big = ent_big(e);
            for(int q = 0; q < (big ? 4 : 1); q++) {
                int x = e->x + (q & 1), y = e->y + (q >> 1);
                assert(!(x == g.pl.x && y == g.pl.y));
                for(int m = k + 1; m < MAX_ENT; m++)
                    assert(!(g.ents[m].type && g.ents[m].x == x && g.ents[m].y == y));
                uint8_t t = game_tile(&g, x, y);
                if(e->type != E_SHADE)
                    assert(!tile_blocks(t));
                else
                    assert(t != T_WATER && t != T_DEEP && t != T_HOUSE && t != D_WALL);
            }
        }
    }
}

static bool want(const char* arg, const char* part) {
    return !arg || !strcmp(arg, part);
}

int main(int argc, char** argv) {
    const char* p = argc > 1 ? argv[1] : NULL;
    int k = argc > 2 ? atoi(argv[2]) : 0,
        of = argc > 3 ? atoi(argv[3]) : 1; // a share of a long part
    tales = fopen("assets/tales.bin", "rb");
    assert(tales);
    tale_read = read_tales;
    setvbuf(stdout, NULL, _IONBF, 0);
    if(want(p, "world"))
        for(uint32_t s = 1 + k; s < 40; s += of) {
            test_world(s * 7919);
            test_reach(s * 7919);
            for(int m = 0; m < 25; m++)
                test_dungeon_maps(s * 7919 + m);
        }
    if(want(p, "play")) {
        test_combat();
        test_village_safe();
        test_talk_shop_board();
        test_save();
        test_old_save();
        test_auto_attack();
        test_settings();
        test_work();
        test_creatures();
        test_deep_sealed();
        test_story();
    }
    if(want(p, "idle")) test_idle();
    if(want(p, "delve"))
        for(int i = k; i < N_DOOR * 3; i += of)
            test_delve(1234 + i / N_DOOR * 777, i % N_DOOR);
    if(want(p, "fuzz"))
        for(uint32_t s = 1 + k; s < 5; s += of)
            test_fuzz(s * 31337);
    printf("ok %s %d\n", p ? p : "all", k);
    return 0;
}
