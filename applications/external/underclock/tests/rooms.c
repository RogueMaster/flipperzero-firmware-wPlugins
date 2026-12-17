// Independent generation checks. This executable is never linked into the FAP.
#include "../game.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static const UcPos steps[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0, 0}};

static bool same(UcPos a, UcPos b) {
    return a.x == b.x && a.y == b.y;
}

static bool inside(UcPos cell) {
    return cell.x >= 0 && cell.x < UC_W && cell.y >= 0 && cell.y < UC_H;
}

// Replay the impacts. Attacking, breaching and using a tool are all excluded.
static bool safe_start(const UcGame* g, int turns) {
    if(!turns || g->phase != UcPlaying) return true;
    for(int i = 0; i < 5; ++i) {
        UcGame next = *g;
        uc_act(&next, steps[i].x, steps[i].y);
        if(next.turn == g->turn || next.hp != g->hp) continue;
        if(i < 4 && same(next.player, g->player)) continue;
        if(safe_start(&next, turns - 1)) return true;
    }
    return false;
}

// Work backwards from the lift, using the real beam schedule. Ignore bots so
// the route has to work even if the player already scrapped every last one.
static void check_exit(const UcGame* g) {
    bool hot[UC_H][UC_W][6] = {0};
    bool beam[UC_H][UC_W] = {0};
    for(int i = 0; i < g->laser_count; ++i) {
        UcLaser laser = g->lasers[i];
        UcPos p = laser.start;
        int count = 0;
        while(inside(p) && !same(p, g->lift) && !g->walls[p.y][p.x]) {
            ++count;
            beam[p.y][p.x] = true;
            for(int t = 0; t < 6; ++t) {
                laser.phase = (g->lasers[i].phase + t) % 6;
                if(uc_laser_eta(&laser, laser.start) == 1) hot[p.y][p.x][t] = true;
            }
            p.x += laser.step.x;
            p.y += laser.step.y;
        }
        assert(count >= laser.length);
    }
    struct State {
        UcPos pos;
        int time;
    } queue[UC_W * UC_H * 6];
    bool seen[UC_H][UC_W][6] = {0};
    int end = 0;
    for(int t = 0; t < 6; ++t) {
        queue[end++] = (struct State){g->lift, t};
        seen[g->lift.y][g->lift.x][t] = true;
    }
    for(int i = 0; i < end; ++i) {
        UcPos p = queue[i].pos;
        int before = (queue[i].time + 5) % 6;
        if(hot[p.y][p.x][before]) continue;
        for(int j = 0; j < 5; ++j) {
            UcPos prev = {p.x + steps[j].x, p.y + steps[j].y};
            if(!inside(prev) || g->walls[prev.y][prev.x] || seen[prev.y][prev.x][before]) continue;
            seen[prev.y][prev.x][before] = true;
            queue[end++] = (struct State){prev, before};
        }
    }
    for(int y = 0; y < UC_H; ++y) {
        for(int x = 0; x < UC_W; ++x) {
            if(g->walls[y][x] || beam[y][x]) continue;
            for(int t = 0; t < 6; ++t)
                assert(seen[y][x][t]);
        }
    }
}

static int test_layout(UcGame* g) {
    assert(g->enemy_count > 0 && g->enemy_count <= UC_MAX_ENEMIES);
    assert(uc_enemy_at(g, g->player) < 0 && uc_enemy_at(g, g->lift) < 0);
    if(g->floor == uc_floor_count(g->difficulty)) {
        assert(g->enemies[0].type == uc_cycle_boss(g->cycle));
        assert(uc_lift_locked(g));
    }
    assert(safe_start(g, 3));
    UcPos cracks[4];
    int count = 0;
    for(int y = 0; y < UC_H; ++y) {
        for(int x = 0; x < UC_W; ++x) {
            if(!uc_cracked(g, (UcPos){x, y})) continue;
            assert(count < 4 && x && y && x + 1 < UC_W && y + 1 < UC_H);
            assert(
                (!g->walls[y][x - 1] && !g->walls[y][x + 1]) ||
                (!g->walls[y - 1][x] && !g->walls[y + 1][x]));
            cracks[count++] = (UcPos){x, y};
        }
    }
    for(int mask = 0; mask < (1 << count); ++mask) {
        UcGame layout = *g;
        for(int j = 0; j < count; ++j) {
            if(mask & (1 << j)) layout.walls[cracks[j].y][cracks[j].x] = UcFloorTile;
        }
        check_exit(&layout);
    }
    return 1 << count;
}

int main(int argc, char** argv) {
    int seeds = argc > 1 ? atoi(argv[1]) : 64;
    assert(seeds > 0);
    int rooms = 0, layouts = 0;
    for(int mode = 0; mode < UcDifficultyCount; ++mode) {
        for(int seed = 1; seed <= seeds; ++seed) {
            UcGame g;
            uc_new_run_mode(&g, seed, UcBolt, (UcDifficulty)mode);
            for(g.cycle = 1; g.cycle <= UC_WIN_CYCLE; ++g.cycle) {
                for(g.floor = 1; g.floor <= uc_floor_count(g.difficulty); ++g.floor) {
                    uc_generate(&g);
                    layouts += test_layout(&g);
                    ++rooms;
                }
            }
        }
    }
    printf("Checked %d room openings and %d layouts including breaches.\n", rooms, layouts);
    return 0;
}
