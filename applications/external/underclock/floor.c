#include "game.h"

#include <string.h>

static const UcPos directions[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

static int roll(UcGame* game, int limit) {
    uint32_t value = game->rng ? game->rng : 0x9E3779B9u;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    game->rng = value;
    return (int)(value % (uint32_t)limit);
}

static bool open_tile(const UcGame* game, int x, int y) {
    return x >= 0 && x < UC_W && y >= 0 && y < UC_H && !game->walls[y][x];
}

static UcPos mirrored(int x, int y, int mirror) {
    return (UcPos){(mirror & 1) ? UC_W - 1 - x : x, (mirror & 2) ? UC_H - 1 - y : y};
}

static void copy_walls(UcGame* game, const char map[UC_H][UC_W + 1], int mirror) {
    for(int y = 0; y < UC_H; y++) {
        for(int x = 0; x < UC_W; x++) {
            UcPos p = mirrored(x, y, mirror);
            game->walls[p.y][p.x] = map[y][x] == '#';
        }
    }
}

static int measure_paths(const UcGame* game, UcPos start, int8_t distance[UC_H][UC_W]) {
    uint8_t queue[UC_W * UC_H];
    int count = 1;
    queue[0] = (uint8_t)(start.y * UC_W + start.x);
    memset(distance, -1, UC_W * UC_H * sizeof(distance[0][0]));
    distance[start.y][start.x] = 0;
    for(int next = 0; next < count; next++) {
        int x = queue[next] % UC_W;
        int y = queue[next] / UC_W;
        for(int d = 0; d < 4; d++) {
            int nx = x + directions[d].x;
            int ny = y + directions[d].y;
            if(open_tile(game, nx, ny) && distance[ny][nx] < 0) {
                distance[ny][nx] = distance[y][x] + 1;
                queue[count++] = (uint8_t)(ny * UC_W + nx);
            }
        }
    }
    return count;
}

static void
    build_walls(UcGame* game, int8_t distance[UC_H][UC_W], UcType first, bool heavy_artillery) {
    static const int lengths[] = {5, 4, 3, 3, 2};
    int open_count = UC_W * UC_H;
    memset(game->walls, 0, sizeof(game->walls));
    if(first == UcSwitchboard) return;
    if(first == UcBreaker) {
        // Rotationally symmetric crash piers. A horizontal approach has three
        // or four clear cells; two full-width lanes separate the piers.
        int x = UC_W / 2 - 1 + roll(game, 2);
        game->walls[1][x] = true;
        game->walls[UC_H - 2][UC_W - 1 - x] = true;
        if(game->cycle >= 6) {
            game->walls[2][x] = UcCracked;
            game->walls[UC_H - 3][UC_W - 1 - x] = UcCracked;
            game->walls[3][2] = game->walls[3][UC_W - 3] = UcCracked;
        }
        return;
    }
    if(first == UcFurnace || heavy_artillery) {
        // Staggered baffles leave the perimeter and a central escape lane open.
        for(int i = 0; i < 2; i++) {
            int x = (i ? UC_W - 4 : 2) + roll(game, 2);
            int y = 1 + roll(game, UC_H - 4);
            for(int k = 0; k < 3; ++k)
                game->walls[y + k][x] = UcSolid;
            if(roll(game, 2)) game->walls[y + 2 * i][x + (i ? 1 : -1)] = UcSolid;
        }
        return;
    }
    if(roll(game, 3) == 0) {
        static const char galleries[][UC_H][UC_W + 1] = {
            {"..........",
             ".###..###.",
             "...#..#...",
             "...#..#...",
             ".#......#.",
             ".###..###.",
             ".........."},
            {"..........",
             ".#.####.#.",
             ".#......#.",
             "...####...",
             ".#......#.",
             ".#.####.#.",
             ".........."},
            {"...#......",
             "##.#.####.",
             "...#......",
             ".####.###.",
             "......#...",
             ".####.#.##",
             "......#..."},
        };
        int layout = roll(game, 3);
        copy_walls(game, galleries[layout], roll(game, 4));
        return;
    }
    for(unsigned piece = 0; piece < sizeof(lengths) / sizeof(lengths[0]); piece++) {
        int length = lengths[piece];
        for(int attempt = 0; attempt < 20; attempt++) {
            bool horizontal = roll(game, 2) == 0;
            int dx = horizontal ? 1 : 0;
            int dy = horizontal ? 0 : 1;
            int x = horizontal ? roll(game, UC_W - length + 1) : 1 + roll(game, UC_W - 2);
            int y = horizontal ? 1 + roll(game, UC_H - 2) : roll(game, UC_H - length + 1);
            int free_run = 0;
            while(free_run < length && !game->walls[y + dy * free_run][x + dx * free_run]) {
                free_run++;
            }
            if(free_run < length) continue;
            for(int i = 0; i < length; i++)
                game->walls[y + dy * i][x + dx * i] = true;

            // Bulkheads can touch the rim, but their orientation always leaves corners open.
            if(measure_paths(game, (UcPos){0, 0}, distance) == open_count - length) {
                open_count -= length;
                break;
            }
            for(int i = 0; i < length; i++)
                game->walls[y + dy * i][x + dx * i] = false;
        }
    }
}

static UcPos choose_entry(UcGame* game) {
    UcPos entry = {0, 0};
    int choices = 0;
    for(int y = 0; y < UC_H; y++) {
        for(int x = 0; x < UC_W; x++) {
            bool edge = x == 0 || x == UC_W - 1 || y == 0 || y == UC_H - 1;
            if(!edge || game->walls[y][x]) continue;
            int exits = 0;
            for(int d = 0; d < 4; d++) {
                exits += open_tile(game, x + directions[d].x, y + directions[d].y);
            }
            if(exits >= 2 && roll(game, ++choices) == 0) entry = (UcPos){x, y};
        }
    }
    return entry;
}

static bool has_runway(const UcGame* game, int x, int y) {
    for(int d = 0; d < 4; d++) {
        int step = 1;
        for(; step <= 3; step++) {
            if(!open_tile(game, x + directions[d].x * step, y + directions[d].y * step)) break;
        }
        if(step > 3) return true;
    }
    return false;
}

static int spawn_hp(const UcGame* game, UcType type) {
    int cycle = game->cycle > 1000 ? 1000 : game->cycle;
    if(type == UcFurnace) {
        return 9 + cycle - 1;
    }
    if(type == UcSwitchboard) return 6 + 2 * (cycle - 1);
    if(type == UcBreaker) return 9 + 2 * (cycle - 3);
    if(type == UcCourier) return cycle >= 4 ? 3 : 2;
    if(type == UcVolatile) return 1 + (cycle - 1) / 2;
    if(type == UcSplitter || type == UcCapacitor) return 2 + (cycle - 1) / 2;
    int base = type == UcRam || type == UcCoil || type == UcHowitzer ? 3 : 2;
    return base + cycle / 2 + (cycle > UC_WIN_CYCLE ? 4 : 0);
}

static bool breaker_runway(const UcGame* game, int x, int y, UcPos facing) {
    // Two open cells in front, and an open approach behind the rear.
    for(int step = -2; step <= 2; step++) {
        int rx = x + step * facing.x;
        int ry = y + step * facing.y;
        if(!open_tile(game, rx, ry) || (rx == game->lift.x && ry == game->lift.y)) return false;
    }
    return true;
}

static void place_enemy(UcGame* game, int8_t distance[UC_H][UC_W], UcType type) {
    int segments = type == UcFurnace ? 2 : (type == UcCoil || type == UcBreaker) ? 1 : 0;
    UcEnemy best = {.type = type, .segment_count = segments, .hp = spawn_hp(game, type)};
    if(game->cycle > UC_WIN_CYCLE && (type == UcHowitzer || type == UcMortar)) {
        for(int i = 0; i < game->enemy_count; i++) {
            UcType earlier = game->enemies[i].type;
            if(earlier == UcHowitzer || earlier == UcMortar) ++best.recovery;
        }
    }
    if(type == UcSwitchboard || type == UcBreaker || type == UcFurnace) {
        best.bank_size = (best.hp + 2) / 3;
    }
    int minimum_distance = type == UcHowitzer ? 5 : type == UcBreaker ? 4 : 3;
    int best_score = -1;
    for(int y = 0; y < UC_H; y++) {
        for(int x = 0; x < UC_W; x++) {
            if(distance[y][x] < minimum_distance) continue;
            if(type == UcSwitchboard &&
               (x < UC_W / 2 - 1 || x > UC_W / 2 || y < UC_H / 2 - 1 || y > UC_H / 2)) {
                continue;
            }
            for(int d = 0; d < (segments ? 4 : 1); d++) {
                UcPos facing = {-directions[d].x, -directions[d].y};
                if(type == UcBreaker && !breaker_runway(game, x, y, facing)) continue;
                UcPos tail[2] = {{0}};
                int placed = 0;
                int open_sides = 0;
                for(int s = 0; s < segments; s++) {
                    int tx = x + directions[d].x * (s + 1);
                    int ty = y + directions[d].y * (s + 1);
                    if(!open_tile(game, tx, ty) || distance[ty][tx] < 3) break;
                    tail[placed++] = (UcPos){tx, ty};
                    for(int side = 0; side < 4; side++) {
                        UcPos step = directions[side];
                        open_sides += open_tile(game, tx + step.x, ty + step.y);
                    }
                }
                if(placed != segments) continue;
                int score = roll(game, 32) + open_sides * 8;
                if(type == UcRam && has_runway(game, x, y)) score += 32;
                if(type == UcBreaker &&
                   (game->player.x - x) * facing.x + (game->player.y - y) * facing.y > 0) {
                    score += 16;
                }
                if(score > best_score) {
                    best_score = score;
                    best.pos = (UcPos){x, y};
                    memcpy(best.segments, tail, sizeof(tail));
                    if(type == UcBreaker) best.facing = facing;
                }
            }
        }
    }
    if(best_score < 0) return;
    game->enemies[game->enemy_count++] = best;
    distance[best.pos.y][best.pos.x] = -1;
    for(int s = 0; s < segments; s++)
        distance[best.segments[s].y][best.segments[s].x] = -1;
}

static int choose_roster(UcGame* game, UcType roster[UC_MAX_ENEMIES]) {
    if(game->floor == uc_floor_count(game->difficulty)) {
        roster[0] = uc_cycle_boss(game->cycle);
        if(game->cycle == 2) return 1;
        if(game->cycle == 1 || game->cycle == 3) {
            roster[1] = UcHowitzer;
            if(game->cycle == 1 || game->difficulty == UcStandard) return 2;
            roster[2] = UcPincer;
            return 3;
        }
        static const UcType patrol[] = {UcVolatile, UcHowitzer, UcRam, UcWarden};
        static const UcType overtime[] = {
            UcHowitzer,
            UcRam,
            UcMortar,
            UcVolatile,
            UcHowitzer,
            UcSplitter,
            UcWarden,
        };
        int count = game->cycle > UC_WIN_CYCLE ? 8 : game->cycle - 1;
        memcpy(
            roster + 1,
            game->cycle > UC_WIN_CYCLE ? overtime : patrol,
            (count - 1) * sizeof(*roster));
        return count;
    }
    if((game->difficulty == UcOverclock && game->floor == 1) ||
       (game->difficulty == UcStandard && game->floor == 4)) {
        roster[0] = UcCourier;
        roster[1] = UcRam;
        roster[2] = UcScav;
        return 3;
    }
    if(game->difficulty == UcOverclock) {
        static const UcType crews[3][4] = {
            {UcHowitzer, UcCoil, UcPincer, UcVolatile},
            {UcRam, UcMortar, UcVolatile, UcSplitter},
            {UcCoil, UcPincer, UcRam, UcCapacitor},
        };
        memcpy(roster, crews[roll(game, 3)], sizeof(crews[0]));
        return 4;
    }

    // The first two slots introduce a single new threat. Later cycles use the
    // third slot and vary the pairing. Floor two always gives artillery a break.
    static const UcType rooms[3][3][3] = {
        {{UcMortar, UcVolatile, UcPincer},
         {UcRam, UcScav, UcVolatile},
         {UcMortar, UcCoil, UcSplitter}},
        {{UcPincer, UcCoil, UcWarden}, {UcPincer, UcRam, UcVolatile}, {UcSplitter, UcCoil, UcRam}},
        {{UcHowitzer, UcScav, UcCapacitor},
         {UcMortar, UcCoil, UcVolatile},
         {UcHowitzer, UcRam, UcSplitter}},
    };
    bool learning = game->cycle == 1 && game->floor <= 3;
    int variant = learning ? (game->floor == 2 ? roll(game, 2) : 0) : roll(game, 3);
    int count = learning ? 2 : 3;
    memcpy(roster, rooms[game->floor - 1][variant], count * sizeof(*roster));
    return count;
}

static int fill_crew(UcGame* game, UcType roster[UC_MAX_ENEMIES]) {
    int count = choose_roster(game, roster);
    if(game->floor == uc_floor_count(game->difficulty)) return count;
    static const int standard[] = {2, 3, 4, 4, 5, 6, 7};
    static const int overclock[] = {3, 4, 5, 5, 6, 7, 8};
    int tier = game->cycle < 7 ? game->cycle - 1 : 6;
    int goal = game->difficulty == UcStandard ? standard[tier] : overclock[tier] + game->floor - 1;
    static const UcType support[] = {
        UcPincer, UcVolatile, UcRam, UcCapacitor, UcCoil, UcWarden, UcSplitter};
    int first = count < goal ? roll(game, 7) : 0;
    for(int i = 0; count < goal; i++) {
        // The courier's upper passage stays passable even with a large crew.
        UcType type = support[(first + i) % 7];
        roster[count++] = roster[0] == UcCourier && type == UcCoil ? UcScav : type;
    }
    return count;
}

static void give_lift_key(UcGame* game, int8_t distance[UC_H][UC_W]) {
    int index = roll(game, game->enemy_count);
    UcEnemy* carrier = &game->enemies[index];
    if(carrier->type == UcMortar || carrier->type == UcHowitzer) {
        // A stationary gun can carry the key if there is a route around it.
        UcPos gun = carrier->pos;
        game->walls[gun.y][gun.x] = game->walls[game->lift.y][game->lift.x] = true;
        measure_paths(game, game->player, distance);
        for(int d = 0; d < 4; d++) {
            int x = gun.x + directions[d].x;
            int y = gun.y + directions[d].y;
            if(open_tile(game, x, y) && distance[y][x] < 0) {
                index = (index + 1 + roll(game, game->enemy_count - 1)) % game->enemy_count;
                break;
            }
        }
        game->walls[gun.y][gun.x] = game->walls[game->lift.y][game->lift.x] = false;
    }
    game->enemies[index].key_carrier = true;
}

static void
    courier_room(UcGame* game, const UcType* roster, int count, int mirror, bool crosscut) {
    // '+' holds the approaches clear of extra patrols. In the second room
    // the Ram runs vertically, and a bulkhead cuts off a straight pursuit.
    static const char layouts[][UC_H][UC_W + 1] = {
        {".....##C..",
         "....++++..",
         "..##++###.",
         "...@+!++R.",
         ".....##...",
         "..##...S>.",
         ".........."},
        {".....R....",
         ".C++++##..",
         "..###!....",
         "....+++...",
         "..##.@##..",
         ".>...+..S.",
         "......##.."},
    };
    const char(*map)[UC_W + 1] = layouts[crosscut];
    copy_walls(game, map, mirror);
    game->alarm_live = true;
    for(int i = 0; i < 3; i++) {
        game->enemies[i] = (UcEnemy){
            .type = roster[i],
            .hp = spawn_hp(game, roster[i]),
            .key_carrier = i == 0,
        };
    }
    game->enemy_count = 3;
    for(int y = 0; y < UC_H; y++) {
        for(int x = 0; x < UC_W; x++) {
            UcPos p = mirrored(x, y, mirror);
            switch(map[y][x]) {
            case '@':
                game->player = p;
                break;
            case '>':
                game->lift = p;
                break;
            case '!':
                game->alarm = p;
                break;
            case 'C':
                game->enemies[0].pos = p;
                break;
            case 'R':
                game->enemies[1].pos = p;
                break;
            case 'S':
                game->enemies[2].pos = p;
                break;
            }
        }
    }
    int8_t distance[UC_H][UC_W];
    measure_paths(game, game->player, distance);
    for(int y = 0; y < UC_H; y++) {
        for(int x = 0; x < UC_W; x++) {
            if(map[y][x] != '.') {
                UcPos p = mirrored(x, y, mirror);
                distance[p.y][p.x] = -1;
            }
        }
    }
    for(int i = 3; i < count; i++)
        place_enemy(game, distance, roster[i]);
}

// A bit is a safe arrival time in the six-turn beam cycle. Waiting on a
// resting tile makes every departure time available. Run the clock both ways
// so a route into a pocket also has a viable return trip.
static bool timed_routes(const UcGame* g, uint8_t safe[UC_H][UC_W], int remaining, bool reverse) {
    uint8_t times[UC_H + 2][UC_W + 2] = {0};
    times[g->player.y + 1][g->player.x + 1] = safe[g->player.y][g->player.x];
    if(!times[g->player.y + 1][g->player.x + 1]) return false;
    --remaining;
    bool changed;
    do {
        changed = false;
        for(int y = 1; y <= UC_H; ++y) {
            for(int x = 1; x <= UC_W; ++x) {
                int allowed = safe[y - 1][x - 1];
                int here = times[y][x];
                if(here == allowed) continue;
                int from = here | times[y - 1][x] | times[y + 1][x] | times[y][x - 1] |
                           times[y][x + 1];
                if(!from) continue;
                int next = reverse ? (from >> 1) | (from << 5) : (from << 1) | (from >> 5);
                int arrival = allowed == 63 ? 63 : (next & allowed);
                if(!(arrival & ~here)) continue;
                if(!here) --remaining;
                times[y][x] |= arrival;
                changed = true;
            }
        }
    } while(remaining && changed);
    return remaining == 0;
}

static bool laser_routes(const UcGame* g) {
    uint8_t safe[UC_H][UC_W];
    int count = 0;
    for(int y = 0; y < UC_H; ++y) {
        for(int x = 0; x < UC_W; ++x) {
            bool floor = !g->walls[y][x] && (x != g->lift.x || y != g->lift.y);
            safe[y][x] = floor ? 63 : 0;
            count += floor;
        }
    }
    for(int i = 0; i < g->laser_count; ++i) {
        const UcLaser* beam = &g->lasers[i];
        int hot = (1 << ((9 - beam->phase) % 6)) | (1 << ((10 - beam->phase) % 6));
        UcPos p = beam->start;
        // Test the longest possible beam, without needing a single breach
        // or a living bot for cover. The locked lift can't be a shortcut.
        while(open_tile(g, p.x, p.y) || uc_cracked(g, p)) {
            if(p.x == g->lift.x && p.y == g->lift.y) break;
            if(p.x == g->player.x && p.y == g->player.y) return false;
            safe[p.y][p.x] &= ~hot;
            p.x += beam->step.x;
            p.y += beam->step.y;
        }
    }
    return timed_routes(g, safe, count, false) && timed_routes(g, safe, count, true);
}

// Trace from a real bulkhead or map edge to the next one. Prefer a line that
// crosses a short route to the lift, with side exits where a patrol can dodge.
static void place_laser(
    UcGame* game,
    int8_t from_entry[UC_H][UC_W],
    int8_t from_lift[UC_H][UC_W],
    int phase) {
    UcLaser best = {0};
    int best_score = -1;
    for(int y = 0; y < UC_H; y++) {
        for(int x = 0; x < UC_W; x++) {
            for(int d = 0; d < 4; d++) {
                UcPos step = directions[d];
                if(!open_tile(game, x, y) || open_tile(game, x - step.x, y - step.y)) continue;
                if(uc_cracked(game, (UcPos){x - step.x, y - step.y})) continue;
                if(game->laser_count && step.x == 0 && game->lasers[0].step.x == 0) continue;
                if(game->laser_count && step.y == 0 && game->lasers[0].step.y == 0) continue;
                int crossed = 0, exits = 0, length = 0;
                for(int tx = x, ty = y; open_tile(game, tx, ty); tx += step.x, ty += step.y) {
                    if((tx == game->player.x && ty == game->player.y) ||
                       (tx == game->lift.x && ty == game->lift.y)) {
                        length = 0;
                        break;
                    }
                    ++length;
                    if(from_entry[ty][tx] + from_lift[ty][tx] ==
                       from_entry[game->lift.y][game->lift.x])
                        ++crossed;
                    if(open_tile(game, tx + step.y, ty + step.x) ||
                       open_tile(game, tx - step.y, ty - step.x))
                        ++exits;
                }
                if(length < 3 || exits < 2) continue;
                int score = roll(game, 32) + 14 * crossed + exits;
                if(score > best_score) {
                    UcLaser candidate = {
                        .start = {x, y}, .step = step, .length = length, .phase = phase};
                    game->lasers[game->laser_count++] = candidate;
                    bool connected = laser_routes(game);
                    --game->laser_count;
                    if(!connected) continue;
                    best_score = score;
                    best = candidate;
                }
            }
        }
    }
    if(best_score >= 0) game->lasers[game->laser_count++] = best;
}

static void add_lasers(UcGame* game, bool courier, int mirror, bool crosscut) {
    bool boss_room = game->floor == uc_floor_count(game->difficulty);
    if(boss_room && game->difficulty == UcStandard && game->cycle <= 2) return;
    if(!boss_room && game->difficulty == UcStandard && game->cycle == 1 && game->floor == 1)
        return;
    int8_t from_entry[UC_H][UC_W], from_lift[UC_H][UC_W];
    measure_paths(game, game->player, from_entry);
    measure_paths(game, game->lift, from_lift);
    if(courier) {
        // Each courier layout has an emitter crossing the intercept route.
        UcPos start = crosscut ? mirrored(0, 3, mirror) : mirrored(4, 0, mirror);
        UcPos step = crosscut ? (UcPos){(mirror & 1) ? -1 : 1, 0} :
                                (UcPos){0, (mirror & 2) ? -1 : 1};
        game->lasers[game->laser_count++] = (UcLaser){
            .start = start,
            .step = step,
            .length = crosscut ? UC_W : UC_H,
            .phase = 0,
        };
    } else {
        int phase = game->cycle >= 3 ? roll(game, 3) : 0;
        place_laser(game, from_entry, from_lift, phase);
    }
    if(game->cycle >= (boss_room ? 6 : 5) && game->laser_count) {
        int phase = game->lasers[0].phase == 2 ? 0 : 2;
        place_laser(game, from_entry, from_lift, phase);
    }
}

static bool laser_mount(const UcGame* g, int x, int y) {
    for(int i = 0; i < g->laser_count; ++i) {
        const UcLaser* l = &g->lasers[i];
        if(x == l->start.x - l->step.x && y == l->start.y - l->step.y) return true;
    }
    return false;
}

// Prefer a breach that cuts a real detour. A second, separated opening
// can be used to flank a patrol or extend a laser into the next passage.
static void place_cracks(UcGame* g) {
    int8_t entry[UC_H][UC_W], exit[UC_H][UC_W];
    measure_paths(g, g->player, entry);
    measure_paths(g, g->lift, exit);
    int original = entry[g->lift.y][g->lift.x];
    UcPos previous = {-1, -1};
    for(int pass = 0; pass < 2; ++pass) {
        int best_score = -1;
        UcPos best = {0};
        for(int y = 1; y < UC_H - 1; ++y) {
            for(int x = 1; x < UC_W - 1; ++x) {
                if(g->walls[y][x] != UcSolid || laser_mount(g, x, y)) continue;
                int dx = x - previous.x, dy = y - previous.y;
                if(pass && dx * dx + dy * dy < 9) continue;
                for(int d = 0; d < 4; ++d) {
                    UcPos step = directions[d];
                    int from = entry[y - step.y][x - step.x];
                    int to = exit[y + step.y][x + step.x];
                    if(from < 0 || to < 0) continue;
                    int saved = original - (from + 2 + to);
                    int score = roll(g, 8) + (saved > 0 ? 16 * saved : 0);
                    bool extends_beam = false;
                    for(int i = 0; i < g->laser_count; ++i) {
                        const UcLaser* l = &g->lasers[i];
                        if(x == l->start.x + l->step.x * l->length &&
                           y == l->start.y + l->step.y * l->length)
                            extends_beam = true;
                    }
                    if(extends_beam) score += 10;
                    if(score > best_score && g->laser_count) {
                        g->walls[y][x] = UcCracked;
                        bool connected = laser_routes(g);
                        g->walls[y][x] = UcSolid;
                        if(!connected) continue;
                    }
                    if(score > best_score) {
                        best = (UcPos){x, y};
                        best_score = score;
                    }
                }
            }
        }
        if(best_score < 0) return;
        g->walls[best.y][best.x] = UcCracked;
        previous = best;
    }
}

static void build_floor(UcGame* game) {
    game->enemy_count = 0;
    game->laser_count = 0;
    game->alarm_live = false;
    game->alarm = (UcPos){-1, -1};
    game->bomb_count = 0;
    memset(game->heat, 0, sizeof(game->heat));
    UcType roster[UC_MAX_ENEMIES];
    int count = fill_crew(game, roster);
    if(roster[0] == UcCourier) {
        int mirror = roll(game, 4);
        bool crosscut = game->cycle == 2 || (game->cycle > 2 && roll(game, 2));
        courier_room(game, roster, count, mirror, crosscut);
        add_lasers(game, true, mirror, crosscut);
        return;
    }
    bool heavy_artillery = false;
    for(int i = 0; i < count; i++) {
        if(roster[i] == UcHowitzer) heavy_artillery = true;
    }
    int8_t distance[UC_H][UC_W];
    build_walls(game, distance, roster[0], heavy_artillery);
    game->player = choose_entry(game);
    measure_paths(game, game->player, distance);

    // A random tie-break keeps symmetric layouts from always exiting on the same side.
    int best_score = -1;
    for(int y = 0; y < UC_H; y++) {
        for(int x = 0; x < UC_W; x++) {
            int score = distance[y][x] * 32 + roll(game, 32);
            if(score > best_score) {
                best_score = score;
                game->lift = (UcPos){x, y};
            }
        }
    }

    distance[game->lift.y][game->lift.x] = -1;
    for(int i = 0; i < count; i++) {
        place_enemy(game, distance, roster[i]);
        if(i == 0 && roster[0] == UcSwitchboard) {
            for(int y = 0; y < UC_H; y++) {
                for(int x = 0; x < UC_W; x++) {
                    if(uc_relay_pad((UcPos){x, y})) distance[y][x] = -1;
                }
            }
        }
    }
    if(game->difficulty == UcOverclock && game->floor < uc_floor_count(game->difficulty)) {
        give_lift_key(game, distance);
    }
    add_lasers(game, false, 0, false);
}

static bool safe_step(const UcGame* game, UcPos step) {
    UcPos p = {game->player.x + step.x, game->player.y + step.y};
    if(!open_tile(game, p.x, p.y) || uc_enemy_at(game, p) >= 0) return false;
    if(p.x == game->lift.x && p.y == game->lift.y && uc_lift_locked(game)) return false;
    return !uc_marked(game, p);
}

// A Howitzer locks on after the first action and hits on the third. Try
// two steps or waits, then look for a safe tile on that first impact.
// Replay each pair in one scratch board to keep the Flipper stack small.
static bool has_opening(const UcGame* game) {
    static const UcPos moves[] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for(int first = 0; first < 5; ++first) {
        if(!safe_step(game, moves[first])) continue;
        for(int second = 0; second < 5; ++second) {
            UcGame trial = *game;
            uc_act(&trial, moves[first].x, moves[first].y);
            if(!safe_step(&trial, moves[second])) continue;
            uc_act(&trial, moves[second].x, moves[second].y);
            for(int third = 0; third < 5; ++third) {
                if(safe_step(&trial, moves[third])) return true;
            }
        }
    }
    return false;
}

static void populate(UcGame* game) {
    build_floor(game);
    bool boss = game->floor == uc_floor_count(game->difficulty);
    if(!boss || uc_cycle_boss(game->cycle) == UcFurnace) place_cracks(game);
    if(game->cycle >= 4) {
        int first = boss || game->alarm_live ? 1 : 0;
        if(first < game->enemy_count) {
            game->enemies[first + roll(game, game->enemy_count - first)].charged = true;
        }
    }
}

void uc_generate(UcGame* game) {
    game->room_start = game->turn;
    game->room_hit = false;
    game->quick_boss = false;
    game->chain = 0;
    game->effects = (UcEffects){0};
    populate(game);
    if(game->cycle > UC_WIN_CYCLE) return;
    for(int retry = 0; retry < 5 && !has_opening(game); ++retry)
        populate(game);
}
