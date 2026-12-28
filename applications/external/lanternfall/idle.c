// Duskwick for Flipper Zero: auto-attack, path finding, and idle, which plays by itself.
#include "gi.h"

// Auto-attack (Settings), and always while idle: when the weapon is ready, swing at a creature beside the
// hero, the one in front first. Turns the hero to face it.
bool auto_swing(Game* g) {
    if(g->pl.mv || g->swing || g->atk_cd) return false;
    for(int k = 0; k < 4; k++) {
        int f = (g->pl.face + k) & 3;
        if(!ent_foe(ent_at(g, g->pl.x + FDX[f], g->pl.y + FDY[f]))) continue;
        g->pl.face = f;
        g->fish_st = 0;
        swing(g);
        return true;
    }
    return false;
}

// Whether the hero can stand on a tile. Outdoors this is cached, because world_tile() is slow on the
// Flipper and a search asks about the same ground again and again: the 128x128 tiles round about, in 8x8
// blocks, each worked out when first wanted and dropped when one 128 tiles away needs its place.
static uint8_t walk[256][8];
static uint16_t walk_of[256]; // which block is held: 1 + its number on the island
static uint32_t walk_seed;
static bool solid(const Game* g, int x, int y) {
    if(g->dun) return tile_blocks(dun_tile(x, y));
    if(x < 0 || y < 0 || x >= WORLD || y >= WORLD) return true;
    if(g->seed != walk_seed) memset(walk_of, 0, sizeof(walk_of)), walk_seed = g->seed;
    int bx = x >> 3, by = y >> 3, i = (by & 15) * 16 + (bx & 15), id = by * (WORLD / 8) + bx + 1;
    if(walk_of[i] != id) {
        for(int k = 0; k < 64; k++) {
            if(!(k & 7)) walk[i][k >> 3] = 0;
            walk[i][k >> 3] |=
                tile_blocks(world_tile(g->seed, bx * 8 + (k & 7), by * 8 + (k >> 3))) << (k & 7);
        }
        walk_of[i] = id;
    }
    return walk[i][y & 7] >> (x & 7) & 1;
}

#define WMAX (2 * IDLE_WIDE + 1)
#define QN \
    512 // ring queue: a search's frontier stays smaller than this (test.c watches the most used)
static uint8_t
    bfs_from[(WMAX * WMAX + 1) / 2]; // 4 bits: 0 unseen, 1..4 by step F_* + 1, 5 start, 6 solid
static int from_get(int i) {
    return bfs_from[i >> 1] >> ((i & 1) * 4) & 15;
}
static void from_set(int i, int v) { // only ever set once, from 0
    bfs_from[i >> 1] |= v << ((i & 1) * 4);
}
static uint16_t bfs_q[QN];
int idle_queue_most;

// Breadth-first search towards (gx, gy) over the terrain within r tiles of the hero (creatures are ignored,
// they move). A goal out of the window or out of reach gets a path to the reachable tile closest to it, so
// each leg of a long trip ends strictly nearer. beside: the goal itself is solid (a creature, the well), so
// stop next to it. Fills g->path, returns how far from the goal it ends (0 = there), or -1 when no step
// gets any closer.
static int plan_r(Game* g, int gx, int gy, bool beside, int r) {
    int wn = 2 * r + 1, ox = g->pl.x - r, oy = g->pl.y - r, start = r * wn + r,
        want = beside ? 1 : 0;
    memset(bfs_from, 0, (wn * wn + 1) / 2);
    int qh = 0, qt = 0, best = start, bd = iabs(gx - g->pl.x) + iabs(gy - g->pl.y);
    from_set(start, 5);
    bfs_q[qt++ % QN] = start;
    while(qh < qt) {
        if(qt - qh > idle_queue_most) idle_queue_most = qt - qh;
        int c = bfs_q[qh++ % QN], cx = c % wn, cy = c / wn;
        int d = iabs(gx - ox - cx) + iabs(gy - oy - cy);
        if(d < bd) bd = d, best = c;
        if(d <= want) break;
        for(int f = 0; f < 4 && qt - qh < QN - 1; f++) {
            int nx = cx + FDX[f], ny = cy + FDY[f], n = ny * wn + nx;
            if(nx < 0 || ny < 0 || nx >= wn || ny >= wn || from_get(n)) continue;
            if(solid(g, ox + nx, oy + ny)) {
                from_set(n, 6);
                continue;
            }
            from_set(n, 1 + f);
            bfs_q[qt++ % QN] = n;
        }
    }
    g->path_n = g->path_i = 0;
    if(best == start) return bd <= want ? 0 : -1;
    int len = 0;
    for(int c = best; c != start; len++) {
        int f = from_get(c) - 1;
        c -= FDY[f] * wn + FDX[f];
    }
    // a longer path is cut short, and planned again from there
    g->path_n = len > IDLE_PATH ? IDLE_PATH : len;
    for(int c = best, i = len; c != start;) {
        int f = from_get(c) - 1;
        if(--i < IDLE_PATH) g->path[i] = f;
        c -= FDY[f] * wn + FDX[f];
    }
    return bd;
}

// wide: a long trip, worth a search four times the size when the near one is boxed in by water
static int plan(Game* g, int gx, int gy, bool beside, bool wide) {
    if(g->dun) { // walls everywhere: go only where there is a way through
        if(plan_r(g, gx, gy, beside, IDLE_WIDE) <= (beside ? 1 : 0) &&
           (g->path_n || iabs(gx - g->pl.x) + iabs(gy - g->pl.y) <= (beside ? 1 : 0)))
            return 0;
        g->path_n = 0;
        return -1;
    }
    int d = plan_r(g, gx, gy, beside, IDLE_WIN);
    if(d < 0 && wide) d = plan_r(g, gx, gy, beside, IDLE_WIDE);
    return d;
}

static bool chunk_flag(const uint8_t* bits, int i) {
    return bits[i >> 3] & (1 << (i & 7));
}

// Roaming: the nearest chunk of the map not seen yet, on land, where the creatures are no more than a level
// above the hero's own. Sets the goal to a walkable tile in it.
static bool roam_pick(Game* g) {
    static const int8_t S[5][2] = {{4, 4}, {2, 2}, {5, 2}, {2, 5}, {5, 5}};
    int hx = g->pl.x / 8, hy = g->pl.y / 8;
    for(int r = 0; r < 32; r++)
        for(int cy = hy - r; cy <= hy + r; cy++)
            for(int cx = hx - r; cx <= hx + r;
                cx += (cy == hy - r || cy == hy + r || cx == hx + r) ? 1 : 2 * r) {
                if(cx < 0 || cy < 0 || cx >= 32 || cy >= 32) continue;
                int i = cy * 32 + cx;
                if(chunk_flag(g->explored, i) || chunk_flag(g->idle_skip, i)) continue;
                if(world_level(g->seed, cx * 8 + 4, cy * 8 + 4) > g->lvl + 1) continue;
                for(int k = 0; k < 5; k++) {
                    int x = cx * 8 + S[k][0], y = cy * 8 + S[k][1];
                    if(solid(g, x, y)) continue;
                    g->goal = G_ROAM, g->goal_x = x, g->goal_y = y, g->goal_d = 9999, g->stuck = 0;
                    return true;
                }
                g->idle_skip[i >> 3] |= 1 << (i & 7); // all water or rock
            }
    return false;
}

#define IDLE_R    12 // near: how far from where idle began the hero wanders
#define IDLE_HUNT 8 // how far the hero goes after a creature

static void idle_wander(Game* g) {
    if(iabs(g->pl.x - g->idle_x) + iabs(g->pl.y - g->idle_y) > IDLE_R + 8) {
        g->goal = G_BACK, g->goal_x = g->idle_x, g->goal_y = g->idle_y;
        if(plan(g, g->goal_x, g->goal_y, false, true) < 0)
            g->idle_x = g->pl.x, g->idle_y = g->pl.y; // can't get back: start here
        return;
    }
    for(int k = 0; k < 8; k++) {
        int x = g->idle_x + rndi(g, 2 * IDLE_R + 1) - IDLE_R,
            y = g->idle_y + rndi(g, 2 * IDLE_R + 1) - IDLE_R;
        if(solid(g, x, y) || (x == g->pl.x && y == g->pl.y)) continue;
        if(plan(g, x, y, false, false) < 0) continue;
        g->goal = G_WANDER, g->goal_x = x, g->goal_y = y;
        return;
    }
}

// Out from under a boss's marked blow: the neighbouring tile nearest to safety.
static bool dodge(Game* g) {
    if(!g->tele.t || !tele_hits(&g->tele, g->pl.x, g->pl.y)) return false;
    int best = -1, bs = -99;
    for(int f = 0; f < 4; f++) {
        int x = g->pl.x + FDX[f], y = g->pl.y + FDY[f];
        if(solid(g, x, y) || occupied(g, x, y)) continue;
        int s = tele_hits(&g->tele, x, y) ? iabs(x - g->tele.x) + iabs(y - g->tele.y) : 99;
        if(s > bs) bs = s, best = f;
    }
    if(best < 0) return false;
    g->path[0] = best, g->path_n = 1, g->path_i = 0, g->goal = G_NONE;
    g->idle_think = 1;
    return true;
}

// Through a dungeon: open chests, the gate once the key is found, then rooms not seen yet, the boss if the
// hero is up to it, and when all that is done back out.
static void dun_decide(Game* g) {
    bool dare = g->lvl + 2 >= dun_level(g, g->dun - 1);
    if(dare && g->boss >= 0 && (g->seen >> dun_boss & 1)) { // the gate is open: finish it
        const Ent* e = &g->ents[g->boss];
        int dx, dy, d = ent_dist(g, e, &dx, &dy);
        if(d <= 1) return; // auto_swing has it
        if(plan(g, g->pl.x - dx, g->pl.y - dy, true, true) >= 0) {
            g->goal = G_HUNT, g->goal_x = g->pl.x - dx, g->goal_y = g->pl.y - dy;
            return;
        }
    }
    for(int pass = 0; pass < 2;
        pass++) { // things to walk into: first treasure, last of all the stairs
        int bd = 999, bx = 0, by = 0;
        if(pass) {
            for(int i = 1; i < dun_n; i++) {
                const Room* r = &dun_room[i];
                int x = r->x0 + r->w / 2, y = r->y0 + r->h - 2,
                    d = iabs(x - g->pl.x) + iabs(y - g->pl.y);
                if((g->seen >> i & 1) || (i == dun_boss && !dare) || solid(g, x, y) || d >= bd)
                    continue;
                if(plan(g, x, y, false, true) >= 0) bd = d, bx = x, by = y;
            }
            if(bd < 999) {
                plan(g, bx, by, false, true);
                g->goal = G_ROAM, g->goal_x = bx, g->goal_y = by;
                return;
            }
        }
        for(int y = 0; y < DUN_H; y++)
            for(int x = 0; x < DUN_W; x++) {
                uint8_t t = dun_tile(x, y);
                int d = iabs(x - g->pl.x) + iabs(y - g->pl.y);
                if(!(pass ? t == D_STAIRS : t == D_CHEST || (t == D_GATE && g->dkey && dare)) ||
                   d >= bd)
                    continue;
                if(plan(g, x, y, true, true) >= 0) bd = d, bx = x, by = y;
            }
        if(bd == 999) continue;
        if(bd == 1) {
            g->path[0] = face_to(bx - g->pl.x, by - g->pl.y), g->path_n = 1, g->path_i = 0;
            return;
        }
        plan(g, bx, by, true, true);
        g->goal = G_ROAM, g->goal_x = bx, g->goal_y = by;
        return;
    }
}

// What to do next, as the web game's idle does: when badly hurt eat, or with no food sit it out until mended
// (fighting back only), fight the nearest creature the hero can take, and otherwise wander near where idle
// began, or roam off to country not seen yet.
static void idle_decide(Game* g) {
    Ent* pl = &g->pl;
    if(pl->hp * 100 < pl->maxhp * 35) {
        if(g->stew)
            eat(g, EAT_STEW);
        else if(g->tonic && (pl->hp * 100 < pl->maxhp * 20 || !g->bread))
            eat(g, EAT_TONIC);
        else if(g->bread)
            eat(g, EAT_BREAD);
        else if(!g->rest)
            g->rest = true, toast(g, "IDLE: RESTING");
    }
    if(g->rest) {
        if(pl->hp * 100 > pl->maxhp * 85) g->rest = false;
        g->path_n = 0;
        return;
    }
    if(dodge(g)) return;
    // the nearest creature in reach that is no more than a level above the hero
    Ent* best = NULL;
    int bd = IDLE_HUNT + 1, bx = 0, by = 0;
    for(int i = 0; i < MAX_ENT; i++) {
        Ent* e = &g->ents[i];
        if(!ent_foe(e) || e->lvl > g->lvl + 1 || (g->no_hunt_t && i == g->no_hunt_i)) continue;
        if(!g->dun && !(g->opt & OPT_ROAM) &&
           iabs(e->x - g->idle_x) + iabs(e->y - g->idle_y) > IDLE_R + 4)
            continue;
        int dx, dy, d = ent_dist(g, e, &dx, &dy);
        if(d < bd) bd = d, best = e, bx = pl->x - dx, by = pl->y - dy;
    }
    if(best) {
        if(bd == 1) return; // auto_swing has it
        if(g->goal != G_HUNT || g->goal_x != bx || g->goal_y != by || g->path_i >= g->path_n) {
            g->goal = G_HUNT, g->goal_x = bx, g->goal_y = by;
            if(plan(g, bx, by, true, false) >= 0) return;
            g->goal = G_NONE; // across water: leave it be for a while
            g->no_hunt_i = (uint8_t)(best - g->ents), g->no_hunt_t = 100;
        } else
            return;
    }
    if(g->goal == G_HUNT) g->goal = G_NONE, g->path_n = 0;
    if(g->path_i < g->path_n) return; // still on the way
    if(g->dun) {
        dun_decide(g);
        return;
    }
    if(g->opt & OPT_ROAM) {
        if(g->goal == G_ROAM) {
            int ci = (g->goal_y / 8) * 32 + g->goal_x / 8;
            if(chunk_flag(g->explored, ci))
                g->goal = G_NONE;
            else {
                int d = plan(g, g->goal_x, g->goal_y, false, true);
                if(d >= 0 && d < g->goal_d)
                    g->goal_d = d, g->stuck = 0;
                else if(d < 0 || ++g->stuck > 3) { // no nearer: a lake or a cliff in the way
                    g->idle_skip[ci >> 3] |= 1 << (ci & 7);
                    g->goal = G_NONE;
                }
                return;
            }
        }
        if(g->idle_wait) return;
        if(roam_pick(g)) {
            g->idle_x = g->goal_x, g->idle_y = g->goal_y;
            return;
        }
        g->idle_x = pl->x, g->idle_y = pl->y; // everything in reach is seen: potter about here
    }
    if(g->goal == G_WANDER || g->goal == G_BACK) { // arrived: look round a moment
        g->goal = G_NONE;
        g->idle_wait = 20 + rndi(g, 40);
        return;
    }
    if(!g->idle_wait) idle_wander(g);
}

void idle_tick(Game* g) {
    if(!g->idle) return;
    if(g->idle_wait) g->idle_wait--;
    if(g->no_hunt_t) g->no_hunt_t--;
    if(auto_swing(g) || g->pl.mv || g->swing) return;
    if(g->idle_think) g->idle_think--;
    if(!g->idle_think || g->path_i >= g->path_n) {
        g->idle_think = 8;
        idle_decide(g);
        if(!g->idle) return;
    }
    if(g->path_i >= g->path_n) return;
    int f = g->path[g->path_i], nx = g->pl.x + FDX[f], ny = g->pl.y + FDY[f];
    if(g->dun && dun_tile(nx, ny) == D_SPIKE && spike_up(g, nx, ny))
        return; // wait for them to drop
    if(ent_at(g, nx, ny)) { // a creature (auto_swing will see to it) or a villager in the way
        if(++g->stuck > 12) g->path_n = 0, g->stuck = 0;
        return;
    }
    g->queued = f; // hero_update() takes the step this tick
    g->path_i++;
}

void game_set_idle(Game* g, bool on, const char* why) {
    if(on == g->idle) return;
    g->idle = on;
    g->goal = G_NONE, g->path_n = g->path_i = 0, g->idle_think = 0, g->idle_wait = 0, g->stuck = 0;
    g->idle_x = g->pl.x, g->idle_y = g->pl.y;
    g->rest = false;
    memset(g->idle_skip, 0, sizeof(g->idle_skip));
    toast(g, why ? why : on ? "IDLE: MOVE TO TAKE OVER" : "IDLE OFF");
}
