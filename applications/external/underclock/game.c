#include "game.h"

#include <stdlib.h>
#include <string.h>

static const UcPos directions[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};

static bool same(UcPos a, UcPos b) {
    return a.x == b.x && a.y == b.y;
}

static UcPos offset(UcPos p, UcPos step) {
    return (UcPos){p.x + step.x, p.y + step.y};
}

static bool open_cell(const UcGame* g, UcPos p) {
    return p.x >= 0 && p.x < UC_W && p.y >= 0 && p.y < UC_H && !g->walls[p.y][p.x];
}

bool uc_cracked(const UcGame* g, UcPos p) {
    return p.x >= 0 && p.x < UC_W && p.y >= 0 && p.y < UC_H && g->walls[p.y][p.x] == UcCracked;
}

static bool bot_cell(const UcGame* g, UcPos p) {
    return open_cell(g, p) && !same(p, g->lift);
}

static int distance(UcPos a, UcPos b) {
    return abs(a.x - b.x) + abs(a.y - b.y);
}

static bool diagonal_neighbor(UcPos a, UcPos b) {
    return abs(a.x - b.x) == 1 && abs(a.y - b.y) == 1;
}

static bool artillery(const UcEnemy* e) {
    return e->type == UcMortar || e->type == UcHowitzer;
}

int uc_enemy_at(const UcGame* g, UcPos p) {
    for(int i = 0; i < g->enemy_count; ++i) {
        const UcEnemy* e = &g->enemies[i];
        if(e->hp <= 0) continue;
        if(same(e->pos, p)) return i;
        for(int j = 0; j < e->segment_count; ++j) {
            if(same(e->segments[j], p)) return i;
        }
    }
    return -1;
}

static bool boss(const UcEnemy* e) {
    return e->type == UcFurnace || e->type == UcSwitchboard || e->type == UcBreaker;
}

static int guard_index(const UcGame* g, const UcEnemy* e, uint16_t removed) {
    if(boss(e) || e->type == UcWarden) return -1;
    for(int i = 0; i < g->enemy_count; ++i) {
        const UcEnemy* warden = &g->enemies[i];
        if(removed & (1u << i)) continue;
        if(warden->hp <= 0 || warden->type != UcWarden || warden->guard_spent) continue;
        if(distance(warden->pos, e->pos) == 1) return i;
        if(e->segment_count && distance(warden->pos, e->segments[0]) == 1) return i;
    }
    return -1;
}

bool uc_warded(const UcGame* g, const UcEnemy* e) {
    return guard_index(g, e, 0) >= 0;
}

static void particle(UcGame* g, UcPos p, UcEffect kind) {
    UcEffects* fx = &g->effects;
    if(fx->count < (int)(sizeof(fx->particles) / sizeof(fx->particles[0]))) {
        fx->particles[fx->count++] = (UcParticle){.pos = p, .kind = kind};
    }
}

static void breach(UcGame* g, UcPos p) {
    g->walls[p.y][p.x] = UcFloorTile;
    particle(g, p, UcDebris);
    g->event = UcBreach;
    // Extend the wall-mounted beams for the next preview. Exposure for this
    // action was already captured before the player made the opening.
    for(int i = 0; i < g->laser_count; ++i) {
        UcLaser* laser = &g->lasers[i];
        UcPos end = laser->start;
        for(int n = 0; n < laser->length; ++n)
            end = offset(end, laser->step);
        if(!same(end, p)) continue;
        while(bot_cell(g, end)) {
            ++laser->length;
            end = offset(end, laser->step);
        }
    }
}

static bool live_boss(const UcGame* g) {
    for(int i = 0; i < g->enemy_count; ++i) {
        if(boss(&g->enemies[i]) && g->enemies[i].hp > 0) return true;
    }
    return false;
}

static bool security_locked(const UcGame* g) {
    if(g->floor >= uc_floor_count(g->difficulty)) return false;
    for(int i = 0; i < g->enemy_count; ++i) {
        if(g->enemies[i].key_carrier && g->enemies[i].hp > 0) return true;
    }
    return false;
}

bool uc_lift_locked(const UcGame* g) {
    return security_locked(g) || live_boss(g);
}

static bool tail_at(const UcEnemy* e, UcPos cell) {
    return e->segment_count > 0 && same(e->segments[e->segment_count - 1], cell);
}

static void apply_bot_damage(UcGame* g, UcEnemy* enemy, UcPos cell, int damage, UcEvent hit) {
    g->event = hit;
    enemy->hp -= damage;
    if(enemy->hp > 0) {
        particle(g, cell, UcImpact);
        return;
    }
    enemy->hp = 0;
    enemy->aiming = false;
    enemy->venting = false;
    enemy->sweep = UcSweepIdle;
    enemy->target = (UcPos){-1, -1};
    if(enemy->type == UcBreaker) enemy->aftershock_eta = 0;
    if(enemy->type == UcCourier) g->alarm_live = false;
    ++g->kills;
    ++g->effects.kills;
    g->effects.dead |= 1u << (enemy - g->enemies);
    particle(g, boss(enemy) ? enemy->pos : cell, boss(enemy) ? UcMeltdown : UcScrapped);
    if(!enemy->summoned) {
        g->score += boss(enemy) ? 150 : 10;
        if(hit == UcFriendlyFire) g->score += 20;
    }
    if(boss(enemy)) {
        g->scrap += 3;
        g->effects.core_down = true;
        g->quick_boss = g->turn - g->room_start <= 20;
        if(g->quick_boss) g->score += 75;
        for(int i = 0; i < enemy->segment_count; ++i) {
            particle(g, enemy->segments[i], UcMeltdown);
        }
        g->event = UcCoreDown;
    } else {
        if(!enemy->summoned) ++g->scrap;
        if(hit != UcFriendlyFire) g->event = UcSalvaged;
    }
}

bool uc_furnace_weak(const UcEnemy* e, UcPos cell) {
    return e->type == UcFurnace && e->recovery > 0 && same(cell, e->segments[e->belly ? 0 : 1]);
}

// Shared with the aiming overlay. A direct hit can remove at most one
// boss bank, even if extra damage comes from a weak part or Counter.
static int hit_damage(const UcGame* g, const UcEnemy* e, UcPos cell, int damage, UcEvent* hit) {
    bool friendly = *hit == UcFriendlyFire;
    if(e->type == UcFurnace && !uc_furnace_weak(e, cell)) {
        *hit = UcTailOnly;
        return 0;
    }
    if(e->type == UcBreaker) {
        int dx = g->player.x - cell.x;
        int dy = g->player.y - cell.y;
        if(!e->recovery || !tail_at(e, cell) || friendly ||
           dx * e->facing.x + dy * e->facing.y >= 0) {
            *hit = UcRearOnly;
            return 0;
        }
    }
    if(e->type == UcSwitchboard && e->sweep != UcOpenFirst && e->sweep != UcOpenLast) {
        *hit = UcShielded;
        return 0;
    }
    if(!friendly && e->aiming) damage += g->counter;
    if(e->type == UcSwitchboard) {
        ++damage;
        if(!friendly) *hit = UcWeakHit;
    } else if(e->type == UcFurnace || tail_at(e, cell)) {
        damage += 2;
        if(!friendly) *hit = UcWeakHit;
    } else if(e->segment_count > 0) {
        if(damage > 1) --damage;
        if(!friendly) *hit = UcPlated;
    }
    if(boss(e)) {
        int bank = e->bank_size ? e->bank_size : (e->hp + 2) / 3;
        int remaining = (e->hp - 1) % bank + 1;
        if(damage > remaining) damage = remaining;
    }
    return damage;
}

static int bolt_damage(const UcGame* g, UcPos cell) {
    return g->power + (distance(g->player, cell) >= 3);
}

bool uc_bolt_passes(const UcGame* g, const UcEnemy* e, UcPos cell, uint16_t pierced) {
    if(!g->mod || guard_index(g, e, pierced) >= 0) return false;
    UcEvent hit = UcBoltHit;
    return hit_damage(g, e, cell, bolt_damage(g, cell), &hit) >= e->hp;
}

static void spend_guard(UcGame* g, int guard) {
    // Even a Warden trapped behind a stationary target can be bypassed.
    g->enemies[guard].guard_spent = true;
    particle(g, g->enemies[guard].pos, UcImpact);
    g->event = UcWard;
}

static void damage_bot(UcGame* g, UcEnemy* enemy, UcPos cell, int damage, UcEvent hit) {
    int guard = hit == UcFriendlyFire ? -1 : guard_index(g, enemy, 0);
    if(guard >= 0) {
        spend_guard(g, guard);
        return;
    }
    damage = hit_damage(g, enemy, cell, damage, &hit);
    if(!damage) {
        g->event = hit;
        return;
    }
    if(enemy->type == UcFurnace || enemy->type == UcBreaker) enemy->recovery = 0;
    if(enemy->type == UcSwitchboard) {
        enemy->sweep = UcRelocating;
        enemy->aiming = false;
    }
    apply_bot_damage(g, enemy, cell, damage, hit);
    // Keep the announced exhaust at the original location until it resolves.
    if(enemy->type == UcFurnace) enemy->shedding = enemy->hp > 0;
}

static void damage_player(UcGame* g, int damage) {
    g->hp -= damage;
    g->event = UcHurt;
    g->room_hit = true;
    g->effects.hurt = true;
    if(g->hp <= 0) {
        g->hp = 0;
        g->phase = UcDead;
    }
}

// Search outward from the attack positions. The cell from which we reach
// this bot is its first step along a shortest clear route.
static UcPos pursuit_step(const UcGame* g, const UcEnemy* e) {
    bool seen[UC_H][UC_W] = {0};
    UcPos queue[UC_H * UC_W];
    int head = 0;
    int tail = 0;
    seen[g->player.y][g->player.x] = true;
    if(e->type == UcPincer) {
        static const UcPos diagonals[] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
        for(int i = 0; i < 4; ++i) {
            UcPos p = offset(g->player, diagonals[i]);
            if(bot_cell(g, p) && uc_enemy_at(g, p) < 0) {
                queue[tail++] = p;
                seen[p.y][p.x] = true;
            }
        }
    } else if(e->type == UcCourier && g->alarm_live) {
        if(!bot_cell(g, g->alarm) || same(g->player, g->alarm) || uc_enemy_at(g, g->alarm) >= 0)
            return e->pos;
        queue[tail++] = g->alarm;
        seen[g->alarm.y][g->alarm.x] = true;
    } else {
        queue[tail++] = g->player;
    }

    while(head < tail) {
        UcPos here = queue[head++];
        for(int i = 0; i < 4; ++i) {
            UcPos next = offset(here, directions[i]);
            if(same(next, e->pos)) return here;
            if(!bot_cell(g, next) || seen[next.y][next.x]) continue;
            // The tail vacates its square on this move, so a coil can turn around.
            if(uc_enemy_at(g, next) >= 0 && !tail_at(e, next)) continue;
            seen[next.y][next.x] = true;
            queue[tail++] = next;
        }
    }
    return e->pos;
}

static int sign_of(int v) {
    return (v > 0) - (v < 0);
}

static UcPos direction_to(UcPos from, UcPos to) {
    return (UcPos){sign_of(to.x - from.x), sign_of(to.y - from.y)};
}

bool uc_blast_cell(const UcGame* g, UcPos cell) {
    if(same(g->player, cell) || (!open_cell(g, cell) && !uc_cracked(g, cell))) return false;
    int dx = abs(cell.x - g->player.x);
    int dy = abs(cell.y - g->player.y);
    if(dx <= 1 && dy <= 1) return true;
    if((dx && dy) || dx + dy > g->reach) return false;
    UcPos step = direction_to(g->player, cell);
    for(UcPos p = offset(g->player, step); !same(p, cell); p = offset(p, step)) {
        if(!open_cell(g, p)) return false;
    }
    return true;
}

static bool rush_tile(const UcGame* g, const UcEnemy* e, UcPos p) {
    if(bot_cell(g, p)) return true;
    return (e->type == UcRam || g->cycle >= 6) && uc_cracked(g, p);
}

// Lock the lane to the bulkhead. If the player sidesteps, a bot farther down
// the lane can take the hit instead.
static bool aim_charge(const UcGame* g, UcEnemy* e) {
    if(e->pos.x != g->player.x && e->pos.y != g->player.y) return false;
    UcPos step = direction_to(e->pos, g->player);
    UcPos scan = offset(e->pos, step);
    while(!same(scan, g->player)) {
        if(!rush_tile(g, e, scan) || (uc_enemy_at(g, scan) >= 0 && !tail_at(e, scan)))
            return false;
        scan = offset(scan, step);
    }
    UcPos end = scan;
    while(rush_tile(g, e, offset(end, step)))
        end = offset(end, step);
    e->target = end;
    e->aiming = true;
    if(e->type == UcBreaker) e->facing = step;
    return true;
}

static bool in_charge_lane(const UcEnemy* e, UcPos cell) {
    // The two endpoints share a row or column, so the shortest path is unique.
    return !same(cell, e->pos) &&
           distance(e->pos, cell) + distance(cell, e->target) == distance(e->pos, e->target);
}

bool uc_breaker_spent_lane(const UcEnemy* enemy) {
    return enemy->type == UcBreaker && enemy->aiming &&
           (enemy->dent_direction.x || enemy->dent_direction.y) &&
           same(enemy->facing, enemy->dent_direction);
}

static UcSweep first_sweep(const UcEnemy* e) {
    return e->relay_jumps % 2 ? UcSweepColumn : UcSweepRow;
}

bool uc_sweep_echo(const UcEnemy* e) {
    return e->type == UcSwitchboard && e->relay_jumps > 0 &&
           (e->sweep == UcSweepRow || e->sweep == UcSweepColumn) && e->sweep != first_sweep(e);
}

static bool surge_at(const UcEnemy* e, UcPos cell) {
    return distance(cell, e->surge_cell) <= 1;
}

static bool threat_at(const UcEnemy* e, UcPos cell) {
    if(e->type == UcSwitchboard) {
        return (e->sweep == UcSweepRow && cell.y == e->target.y) ||
               (e->sweep == UcSweepColumn && cell.x == e->target.x) ||
               (uc_sweep_echo(e) && (e->sweep == UcSweepRow ? cell.x : cell.y) == e->echo_line) ||
               (e->surge_fuse == 1 && surge_at(e, cell));
    }
    if(e->type == UcFurnace) {
        return e->venting ? distance(e->pos, cell) == 1 : diagonal_neighbor(e->target, cell);
    }
    if(e->type == UcRam || e->type == UcBreaker) return in_charge_lane(e, cell);
    if(e->type == UcPincer) return diagonal_neighbor(e->pos, cell);
    if(e->type == UcHowitzer || (e->type == UcVolatile && e->venting)) {
        return distance(e->target, cell) <= 1;
    }
    return same(cell, e->target);
}

bool uc_laser_cell(const UcLaser* laser, UcPos cell) {
    UcPos p = laser->start;
    for(int n = 0; n < laser->length; ++n) {
        if(same(p, cell)) return true;
        p = offset(p, laser->step);
    }
    return false;
}

UcLaser uc_laser_path(const UcGame* g, const UcLaser* laser) {
    UcLaser path = *laser;
    UcPos p = laser->start;
    for(int n = 0; n < laser->length; ++n) {
        if(uc_enemy_at(g, p) >= 0) {
            path.length = n;
            break;
        }
        p = offset(p, laser->step);
    }
    return path;
}

int uc_laser_eta(const UcLaser* laser, UcPos cell) {
    if(!uc_laser_cell(laser, cell)) return 0;
    if(laser->phase == 3 || laser->phase == 4) return 1;
    return laser->phase == 2 ? 2 : 0;
}

static int beam_eta(const UcGame* g, UcPos cell) {
    int earliest = 0;
    for(int i = 0; i < g->laser_count; ++i) {
        UcLaser path = uc_laser_path(g, &g->lasers[i]);
        int eta = uc_laser_eta(&path, cell);
        if(eta == 1) return 1;
        if(eta == 2) earliest = 2;
    }
    return earliest;
}

int uc_enemy_threat_eta(const UcGame* g, UcPos cell) {
    bool crack = uc_cracked(g, cell);
    if(!open_cell(g, cell) && !crack) return 0;
    if(g->heat[cell.y][cell.x]) return 1;
    for(int i = 0; i < g->bomb_count; ++i) {
        if(distance(cell, g->bombs[i]) <= 1) return 1;
    }
    int earliest = 0;
    for(int i = 0; i < g->enemy_count; ++i) {
        const UcEnemy* e = &g->enemies[i];
        if(e->hp <= 0) continue;
        if(crack && e->type != UcRam && e->type != UcBreaker) continue;
        if(e->type == UcBreaker && e->aftershock_eta && same(cell, e->aftershock_cell)) {
            if(e->aftershock_eta == 1) return 1;
            earliest = 2;
        }
        if(e->type == UcSwitchboard && e->surge_fuse && surge_at(e, cell)) {
            if(e->surge_fuse == 1) return 1;
            earliest = 2;
        }
        if(!e->aiming || !threat_at(e, cell)) continue;
        if(!artillery(e) || e->fuse <= 1) return 1;
        earliest = 2;
    }
    return earliest;
}

int uc_threat_eta(const UcGame* g, UcPos cell) {
    if(!open_cell(g, cell)) return 0;
    int enemy = uc_enemy_threat_eta(g, cell);
    int beam = beam_eta(g, cell);
    if(!enemy || (beam && beam < enemy)) return beam;
    return enemy;
}

bool uc_marked(const UcGame* g, UcPos cell) {
    return uc_threat_eta(g, cell) == 1;
}

static bool tick_lasers(UcGame* g, bool exposed) {
    bool player_hit = g->hp > 0 && exposed;
    if(player_hit) {
        damage_player(g, g->cycle > UC_WIN_CYCLE ? 3 : 2);
        g->event = UcLaserHit;
    }
    for(int i = 0; i < g->laser_count; ++i) {
        g->lasers[i].phase = (g->lasers[i].phase + 1) % 6;
    }
    return player_hit;
}

static void describe_enemy(UcGame* g, UcEvent event) {
    if(g->event == UcMoved || g->event == UcWaited || g->event == UcMissed) {
        g->event = event;
    }
}

static int hostile_damage(const UcGame* g, int base) {
    int bonus = g->cycle > 1 ? (g->cycle - 1) / 2 : 0;
    return base + (bonus > 3 ? 3 : bonus);
}

// All enemy attacks resolve against the old marked cells. The player may have
// escaped, or a charged ram may have moved another target into the line of fire.
static bool strike_cell(UcGame* g, UcEnemy* attacker, UcPos cell, int damage, bool friendly) {
    damage = hostile_damage(g, damage);
    if(same(cell, g->player)) {
        damage_player(g, damage);
        return true;
    }
    if(friendly) {
        int hit = uc_enemy_at(g, cell);
        if(hit >= 0 && &g->enemies[hit] != attacker) {
            damage_bot(g, &g->enemies[hit], cell, damage, UcFriendlyFire);
            return true;
        }
    }
    return false;
}

static bool push_bot(UcGame* g, UcEnemy* e, UcPos step) {
    if(e->hp <= 0 || e->segment_count || boss(e)) return false;
    UcPos dest = offset(e->pos, step);
    if(!bot_cell(g, dest) || uc_enemy_at(g, dest) >= 0) return false;
    e->pos = dest;
    e->aiming = false;
    e->fuse = 0;
    e->target = (UcPos){-1, -1};
    e->shoved = true;
    return true;
}

static void blast_walls(UcGame* g, const UcEnemy* source) {
    // Collect the cracks before opening any, so a single pulse cannot
    // tunnel through multiple solid layers along a straight arm.
    UcPos cracks[UC_W + UC_H + 4];
    int count = 0;
    for(int y = 0; y < UC_H; ++y) {
        for(int x = 0; x < UC_W; ++x) {
            if(g->walls[y][x] != UcCracked) continue;
            UcPos p = {x, y};
            if(source ? threat_at(source, p) : uc_blast_cell(g, p)) cracks[count++] = p;
        }
    }
    for(int i = 0; i < count; ++i)
        breach(g, cracks[i]);
}

// A pulse, vent or sweep hits each actor once. Check the tail first so a
// segmented bot never absorbs a blast on its head when its weak spot was hit too.
static void strike_area(UcGame* g, const UcEnemy* source, int damage) {
    bool connected = false;
    bool core_down = false;
    bool bomb = source && source->type == UcVolatile;
    if(source) {
        damage = hostile_damage(g, damage);
        if(threat_at(source, g->player)) {
            damage_player(g, bomb ? 2 : damage);
            connected = true;
        }
    }
    // Resolve the pulse before its displacement or any shield changes.
    int8_t guards[UC_MAX_ENEMIES];
    if(!source) {
        for(int i = 0; i < g->enemy_count; ++i) {
            guards[i] = guard_index(g, &g->enemies[i], 0);
        }
    }
    uint16_t pushed = 0;
    for(int i = 0; i < g->enemy_count; ++i) {
        UcEnemy* e = &g->enemies[i];
        if(e->hp <= 0 || e == source) continue;
        for(int part = e->segment_count; part >= 0; --part) {
            UcPos cell = part ? e->segments[part - 1] : e->pos;
            if(e->type == UcFurnace && e->recovery && !uc_furnace_weak(e, cell)) continue;
            if(source ? threat_at(source, cell) : uc_blast_cell(g, cell)) {
                if(!source && guards[i] >= 0) {
                    spend_guard(g, guards[i]);
                } else {
                    damage_bot(g, e, cell, damage, source ? UcFriendlyFire : UcBlastFired);
                }
                if(!source && g->mod && e->hp > 0) pushed |= 1u << i;
                if(g->event == UcCoreDown) core_down = true;
                connected = true;
                break;
            }
        }
    }
    if(!source || bomb) blast_walls(g, source);
    // Push outside in, so a row of bots can slide as a unit.
    for(int range = g->reach + 1; pushed && range > 0; --range) {
        for(int i = 0; i < g->enemy_count; ++i) {
            UcEnemy* e = &g->enemies[i];
            if(!(pushed & (1u << i)) || distance(e->pos, g->player) != range) continue;
            push_bot(g, e, direction_to(g->player, e->pos));
            pushed &= ~(1u << i);
        }
    }
    if(core_down) g->event = UcCoreDown;
    if(source && !connected) describe_enemy(g, UcMissed);
}

static UcPos shell_target(const UcGame* g, const UcEnemy* gun) {
    if(gun->type == UcHowitzer || gun->volleys % 3 == 2) return g->player;
    UcPos escapes[4];
    int count = 0;
    for(int d = 0; d < 4; ++d) {
        UcPos p = offset(g->player, directions[d]);
        if(bot_cell(g, p) && uc_enemy_at(g, p) < 0) escapes[count++] = p;
    }
    if(!count) return g->player;
    // Rotate among legal exits without changing the floor-generation RNG.
    uint32_t choice = g->rng + (uint32_t)(gun->pos.y * UC_W + gun->pos.x) + gun->volleys;
    return escapes[choice % (uint32_t)count];
}

static void artillery_turn(UcGame* g, UcEnemy* gun) {
    if(gun->recovery > 0) {
        --gun->recovery;
    } else if(!gun->aiming) {
        gun->target = shell_target(g, gun);
        ++gun->volleys;
        gun->fuse = 2;
        gun->aiming = true;
        describe_enemy(g, UcWarning);
    } else if(gun->fuse > 1) {
        --gun->fuse;
    } else {
        bool heavy = gun->type == UcHowitzer;
        strike_area(g, gun, (heavy ? 3 : 2) + (gun->charged ? 2 : 0));
        gun->charged = false;
        gun->fuse = 0;
        gun->aiming = false;
        gun->target = (UcPos){-1, -1};
        gun->recovery = (heavy ? 2 : 0) + (gun->volleys % 2 == 0 ? 1 : 0);
    }
}

static void switchboard_turn(UcGame* g, UcEnemy* e) {
    switch(e->sweep) {
    case UcRelocating:
        // Finish the whole action before placing the next core and its guard.
        return;
    case UcSweepIdle:
    case UcOpenLast:
        e->sweep = first_sweep(e);
        break;
    case UcSweepRow:
    case UcSweepColumn:
        strike_area(g, e, 3);
        if(e->sweep == first_sweep(e)) {
            e->echo_line = e->sweep == UcSweepRow ? e->target.y : e->target.x;
            e->sweep = e->sweep == UcSweepRow ? UcSweepColumn : UcSweepRow;
        } else {
            e->sweep = UcOpenFirst;
        }
        break;
    case UcOpenFirst:
        e->sweep = UcOpenLast;
        break;
    }
    if(e->surge_fuse > 0) --e->surge_fuse;
    e->aiming = e->sweep == UcSweepRow || e->sweep == UcSweepColumn;
    e->target = e->aiming ? g->player : (UcPos){-1, -1};
    if(e->aiming) describe_enemy(g, UcWarning);
}

static void move_bot(UcEnemy* e, UcPos next) {
    if(same(e->pos, next)) return;
    if(e->type == UcBreaker) e->facing = direction_to(e->pos, next);
    for(int i = e->segment_count - 1; i > 0; --i) {
        e->segments[i] = e->segments[i - 1];
    }
    if(e->segment_count > 0) e->segments[0] = e->pos;
    e->pos = next;
}

// A three-link body can seal its own head in a corner against the lift.
// In that case the free end takes over pursuit, without moving through a bot.
static void turn_furnace(UcEnemy* e) {
    UcPos head = e->pos;
    e->pos = e->segments[1];
    e->segments[1] = head;
}

static void resolve_attack(UcGame* g, UcEnemy* e) {
    e->aiming = false;
    e->guard_spent = false;
    int boost = e->charged ? 2 : 0;
    e->charged = false;
    if(e->type == UcFurnace) {
        strike_area(g, e, 2);
        if(e->venting) {
            e->venting = false;
            e->recovery = 3;
            e->target = e->segments[e->belly ? 0 : 1];
            e->aiming = true;
        } else {
            e->target = (UcPos){-1, -1};
            if(e->recovery > 0) --e->recovery;
        }
        return;
    }
    if(e->type == UcPincer) {
        strike_area(g, e, 2 + boost);
        return;
    }
    bool breaker = e->type == UcBreaker;
    if(e->type != UcRam && !breaker) {
        if(!strike_cell(g, e, e->target, 1 + boost, false)) describe_enemy(g, UcMissed);
        return;
    }

    UcPos step = direction_to(e->pos, e->target);
    while(!same(e->pos, e->target)) {
        UcPos next = offset(e->pos, step);
        if(uc_cracked(g, next)) breach(g, next);
        if(strike_cell(g, e, next, breaker ? 3 : 2 + boost, true)) {
            if(!same(next, g->player) && uc_enemy_at(g, next) < 0) move_bot(e, next);
            return;
        }
        move_bot(e, next);
    }
    if(breaker) {
        if(same(e->dent_direction, e->facing)) {
            g->event = UcDentedWall;
            return;
        }
        e->dent_direction = e->facing;
        // These are absolute coordinates: freeing the boss early cannot move
        // an announced aftershock under a different tile.
        UcPos rear = e->segments[0];
        e->aftershock_cell = (UcPos){rear.x - step.x, rear.y - step.y};
        e->aftershock_eta = bot_cell(g, e->aftershock_cell) ? 2 : 0;
        e->recovery = g->difficulty == UcStandard ? 5 : 4;
        g->event = UcWallCrash;
    } else {
        // Let the player leave a lane after a dodge. Two Rams on parallel
        // tracks could otherwise lock the player into alternating forever.
        e->recovery = 1;
        describe_enemy(g, UcMissed);
    }
}

static bool prepare_attack(const UcGame* g, UcEnemy* e) {
    if(e->type == UcRam || e->type == UcBreaker) return aim_charge(g, e);
    if(e->type == UcPincer) {
        if(!diagonal_neighbor(e->pos, g->player)) return false;
    } else if(distance(e->pos, g->player) > 1) {
        return false;
    }
    e->aiming = true;
    e->venting = e->type == UcFurnace;
    e->target = g->player;
    return true;
}

static bool trip_alarm(UcGame* g, const UcEnemy* e) {
    if(e->type != UcCourier || !g->alarm_live || !same(e->pos, g->alarm)) return false;
    g->alarm_live = false;
    return true;
}

static void take_enemy_turn(UcGame* g, bool* alarm_sounded) {
    bool acted[UC_MAX_ENEMIES] = {0};
    // A shoved bot spends this turn recovering. Otherwise a scav could step
    // straight back into its old cell before the player ever saw the shove.
    for(int i = 0; i < g->enemy_count; ++i) {
        UcEnemy* e = &g->enemies[i];
        if(!e->shoved) continue;
        e->shoved = false;
        acted[i] = true;
        if(e->hp > 0 && trip_alarm(g, e)) *alarm_sounded = true;
    }
    // Resolve previously announced impacts before scheduling this turn's crash.
    for(int i = 0; i < g->enemy_count; ++i) {
        UcEnemy* e = &g->enemies[i];
        if(e->type == UcBreaker && e->hp > 0 && e->aftershock_eta > 0) {
            if(--e->aftershock_eta == 0) {
                strike_cell(g, e, e->aftershock_cell, 2, true);
                if(g->phase == UcDead) return;
            }
        }
    }
    for(int i = 0; i < g->enemy_count; ++i) {
        UcEnemy* e = &g->enemies[i];
        if(e->hp <= 0 || e->type == UcSwitchboard || artillery(e) || !e->aiming) continue;
        acted[i] = true;
        resolve_attack(g, e);
        if(g->phase == UcDead) return;
    }
    for(int i = 0; i < g->enemy_count; ++i) {
        UcEnemy* e = &g->enemies[i];
        if(e->hp <= 0 || e->type == UcSwitchboard || artillery(e) || acted[i] || e->shedding)
            continue;
        if(e->type == UcCourier && g->alarm_live) {
            move_bot(e, pursuit_step(g, e));
            if(trip_alarm(g, e)) *alarm_sounded = true;
            continue;
        }
        if((e->type == UcRam || e->type == UcFurnace || e->type == UcBreaker) && e->recovery > 0) {
            --e->recovery;
            continue;
        }
        if(prepare_attack(g, e)) {
            describe_enemy(g, UcWarning);
        } else {
            UcPos next = pursuit_step(g, e);
            if(e->type == UcFurnace && same(next, e->pos)) {
                turn_furnace(e);
                if(prepare_attack(g, e)) {
                    describe_enemy(g, UcWarning);
                    continue;
                }
                next = pursuit_step(g, e);
                if(same(next, e->pos)) {
                    turn_furnace(e);
                    continue;
                }
            }
            UcPos tail = e->segments[1];
            move_bot(e, next);
            if(e->type == UcFurnace && g->cycle >= 4 && !same(tail, e->segments[1])) {
                g->heat[tail.y][tail.x] = 2;
            }
            // Fast bots can mark on arrival. Impacts always wait one action.
            if((e->type == UcPincer || e->type == UcSpark) && prepare_attack(g, e)) {
                describe_enemy(g, UcWarning);
            }
        }
    }
    // Sweeps and mortar shells land after pursuit moves, so stepping off a
    // marked tile can bait another bot into it.
    for(int i = 0; i < g->enemy_count; ++i) {
        UcEnemy* e = &g->enemies[i];
        if(e->hp <= 0) continue;
        if(e->type == UcSwitchboard) {
            switchboard_turn(g, e);
        } else if(artillery(e) && !acted[i]) {
            artillery_turn(g, e);
        }
        if(g->phase == UcDead) return;
    }
}

void uc_new(UcGame* g, uint32_t seed) {
    uc_new_run(g, seed, UcBolt);
}

void uc_new_run(UcGame* g, uint32_t seed, UcTool tool) {
    uc_new_run_mode(g, seed, tool, UcStandard);
}

void uc_new_run_mode(UcGame* g, uint32_t seed, UcTool tool, UcDifficulty difficulty) {
    memset(g, 0, sizeof(*g));
    g->rng = seed ? seed : 1;
    g->floor = 1;
    g->cycle = 1;
    g->difficulty = (unsigned)difficulty < UcDifficultyCount ? difficulty : UcStandard;
    g->hp = 6;
    g->max_hp = g->hp;
    g->power = 1;
    g->tool = (unsigned)tool < UcToolCount ? tool : UcBolt;
    static const int initial_reach[UcToolCount] = {[UcBolt] = 3, [UcBlast] = 1, [UcBlink] = 3};
    g->reach = initial_reach[g->tool];
    g->reload = 4;
    g->phase = UcPlaying;
    uc_generate(g);
    g->event = UcReady;
}

static void bump(UcGame* g, UcEnemy* enemy, UcPos cell, UcPos step) {
    UcEvent hit = UcStrike;
    int spare = g->overkill ? hit_damage(g, enemy, cell, g->power, &hit) - enemy->hp : 0;
    damage_bot(g, enemy, cell, g->power, UcStrike);
    if(spare > 0 && enemy->hp <= 0) {
        UcPos behind = offset(cell, step);
        int other = uc_enemy_at(g, behind);
        if(other >= 0) damage_bot(g, &g->enemies[other], behind, spare, UcStrike);
        if(uc_cracked(g, behind)) breach(g, behind);
    } else if(g->shove && push_bot(g, enemy, step)) {
        g->event = UcPushed;
    }
}

static const UcPos relay_pads[] = {{3, 1}, {6, 1}, {6, 5}, {3, 5}};

bool uc_relay_pad(UcPos pos) {
    for(int i = 0; i < 4; ++i) {
        if(same(pos, relay_pads[i])) return true;
    }
    return false;
}

static bool vacant_floor(const UcGame* g, UcPos p) {
    return bot_cell(g, p) && !same(p, g->player) && uc_enemy_at(g, p) < 0;
}

static UcPos next_relay(const UcGame* g, UcPos from) {
    int current = from.x < UC_W / 2 ? 0 : 1;
    if(from.y >= UC_H / 2) current = 3 - current;
    for(int offset = 1; offset <= 4; ++offset) {
        UcPos pad = relay_pads[(current + offset) % 4];
        if(vacant_floor(g, pad)) return pad;
    }
    // Two guards and the player can occupy all three remaining relays.
    for(int y = 1; y < UC_H - 1; ++y) {
        for(int x = 1; x < UC_W - 1; ++x) {
            UcPos p = {x, y};
            if(vacant_floor(g, p)) return p;
        }
    }
    return from;
}

static void spawn_bot(UcGame* g, UcPos p, UcType type) {
    if(!vacant_floor(g, p)) return;
    int slot = 0;
    while(slot < g->enemy_count && g->enemies[slot].hp > 0)
        ++slot;
    if(slot >= UC_MAX_ENEMIES) return;
    if(slot == g->enemy_count) ++g->enemy_count;
    g->enemies[slot] =
        (UcEnemy){.type = type, .pos = p, .hp = type == UcSpark ? 1 : 2, .summoned = true};
}

static void spawn_guard(UcGame* g, UcPos p, int guard_limit) {
    int guards = 0;
    for(int i = 0; i < g->enemy_count; ++i) {
        const UcEnemy* e = &g->enemies[i];
        if(e->hp > 0 && e->summoned && e->type == UcPincer) ++guards;
    }
    if(guards < guard_limit) spawn_bot(g, p, UcPincer);
}

static void call_reinforcement(UcGame* g) {
    int closest = UC_W + UC_H;
    UcPos arrival = g->alarm;
    for(int y = 0; y < UC_H; ++y) {
        for(int x = 0; x < UC_W; ++x) {
            UcPos p = {x, y};
            int gap = distance(p, g->alarm);
            if(gap < closest && vacant_floor(g, p)) {
                closest = gap;
                arrival = p;
            }
        }
    }
    if(closest < UC_W + UC_H) spawn_guard(g, arrival, UC_MAX_ENEMIES);
}

static void arm_bomb(UcGame* g, UcPos p) {
    for(int i = 0; i < g->bomb_count; ++i) {
        if(same(g->bombs[i], p)) return;
    }
    if(g->bomb_count < UC_MAX_ENEMIES + 1) g->bombs[g->bomb_count++] = p;
}

// Retreat along a clear bend, leaving the broken shell where it was struck.
// Prefer exits with room to flank the next weak link.
static void shed_shell(UcGame* g, UcEnemy* e) {
    UcPos shell = e->segments[e->belly ? 0 : 1];
    e->shedding = false;
    e->belly = !e->belly;
    bool turned = false;
    for(int step = 0; step < 3; ++step) {
        UcPos chosen = e->pos;
        int best = -1;
        for(int i = 0; i < 4; ++i) {
            UcPos p = offset(e->pos, directions[i]);
            if(!vacant_floor(g, p) || same(p, shell)) continue;
            int score = distance(p, g->player);
            for(int j = 0; j < 4; ++j) {
                if(vacant_floor(g, offset(p, directions[j]))) score += 3;
            }
            if(score > best) {
                best = score;
                chosen = p;
            }
        }
        if(same(e->pos, chosen)) {
            if(step || turned) break;
            turn_furnace(e);
            turned = true;
            --step;
            continue;
        }
        UcPos tail = e->segments[1];
        move_bot(e, chosen);
        if(g->cycle >= 4) g->heat[tail.y][tail.x] = 2;
    }
    arm_bomb(g, shell);
}

static void charge_nearest(UcGame* g, UcPos origin) {
    UcEnemy* chosen = NULL;
    int nearest = UC_W + UC_H;
    for(int i = 0; i < g->enemy_count; ++i) {
        UcEnemy* e = &g->enemies[i];
        if(e->hp <= 0 || e->charged || boss(e)) continue;
        int gap = distance(origin, e->pos);
        if(gap < nearest) {
            chosen = e;
            nearest = gap;
        }
    }
    if(chosen) chosen->charged = true;
}

static void resolve_deaths(UcGame* g) {
    UcPos splitters[UC_MAX_ENEMIES];
    int count = 0;
    // Read all deaths before a spark or guard can reuse a dead slot.
    for(int i = 0; i < g->enemy_count; ++i) {
        if(!(g->effects.dead & (1u << i))) continue;
        const UcEnemy* e = &g->enemies[i];
        if(e->type == UcVolatile) arm_bomb(g, e->pos);
        if(e->type == UcCapacitor) charge_nearest(g, e->pos);
        if(e->type == UcSplitter) splitters[count++] = e->pos;
    }
    for(int i = 0; i < count; ++i) {
        int remaining = 2;
        for(int d = 0; d < 4 && remaining; ++d) {
            UcPos p = offset(splitters[i], directions[d]);
            if(!vacant_floor(g, p)) continue;
            spawn_bot(g, p, UcSpark);
            --remaining;
        }
        if(remaining) spawn_bot(g, splitters[i], UcSpark);
    }
}

static void tick_hazards(UcGame* g) {
    // The same shell can land on its own hot trail. Don't charge twice for
    // standing on a single marked tile of that blast.
    bool hot = g->heat[g->player.y][g->player.x] != 0;
    for(int y = 0; y < UC_H; ++y) {
        for(int x = 0; x < UC_W; ++x) {
            uint8_t* heat = &g->heat[y][x];
            if(*heat && *heat != UC_LIVE_PAD) --*heat;
        }
    }
    for(int i = 0; i < g->bomb_count; ++i) {
        UcEnemy burst = {.type = UcVolatile, .target = g->bombs[i], .venting = true};
        if(threat_at(&burst, g->player)) hot = false;
        particle(g, burst.target, UcDetonation);
        int before = g->kills;
        strike_area(g, &burst, 3);
        if(g->kills > before) g->effects.chain_reaction = true;
    }
    if(hot) damage_player(g, 2);
    g->bomb_count = 0;
}

static void clear_relay(UcGame* g) {
    for(int y = 0; y < UC_H; ++y) {
        for(int x = 0; x < UC_W; ++x) {
            if(g->heat[y][x] == UC_LIVE_PAD) g->heat[y][x] = 0;
        }
    }
}

static void resolve_boss_moves(UcGame* g) {
    if(g->effects.core_down) clear_relay(g);
    for(int i = 0; i < g->enemy_count; ++i) {
        UcEnemy* e = &g->enemies[i];
        if(e->hp <= 0) continue;
        if(e->shedding) shed_shell(g, e);
        if(e->sweep != UcRelocating) continue;
        UcPos old = e->pos;
        e->pos = next_relay(g, old);
        e->sweep = UcSweepIdle;
        e->target = (UcPos){-1, -1};
        if(!same(e->pos, old)) {
            ++e->relay_jumps;
            e->surge_cell = g->player;
            e->surge_fuse = 2;
            if(g->cycle >= 5) {
                clear_relay(g);
                g->heat[old.y][old.x] = UC_LIVE_PAD;
            }
            spawn_guard(g, old, 2);
        }
        g->event = UcCoreShift;
    }
}

static void finish_turn(UcGame* g, bool exposed) {
    bool alarm_sounded = false;
    tick_hazards(g);
    if(g->phase != UcDead) take_enemy_turn(g, &alarm_sounded);
    bool beam_hit = tick_lasers(g, exposed);
    if(!g->effects.chain_reaction) g->chain = 0;
    int bonus = g->effects.kills - (g->chain == 0);
    g->chain += g->effects.kills;
    if(g->chain > g->best_chain) g->best_chain = g->chain;
    if(bonus > 0) g->score += 30 * bonus;
    if(g->reactor && g->effects.kills >= 2) g->cooldown = 0;
    if(g->phase == UcDead) {
        g->event = beam_hit ? UcLaserHit : UcHurt;
        return;
    }
    resolve_deaths(g);
    resolve_boss_moves(g);
    if(alarm_sounded) {
        call_reinforcement(g);
        g->event = UcAlarm;
    }
    if(g->effects.hurt) g->event = UcHurt;
    if(g->effects.core_down) g->event = UcCoreDown;
    if(beam_hit) g->event = UcLaserHit;
}

static bool cardinal_step(int dx, int dy) {
    return (dx == 0 && (dy == 1 || dy == -1)) || (dy == 0 && (dx == 1 || dx == -1));
}

void uc_act(UcGame* g, int dx, int dy) {
    if(g->phase != UcPlaying || ((dx || dy) && !cardinal_step(dx, dy))) return;
    UcPos step = {dx, dy};
    UcPos dest = offset(g->player, step);
    bool crack = uc_cracked(g, dest);
    if(!open_cell(g, dest) && !crack) {
        g->event = UcWall;
        return;
    }
    bool enter_lift = same(dest, g->lift);
    if(enter_lift && uc_lift_locked(g)) {
        g->event = security_locked(g) ? UcSecurity : UcLocked;
        return;
    }
    ++g->turn;
    g->effects = (UcEffects){0};
    if(g->cooldown > 0) --g->cooldown;
    g->event = (dx || dy) ? UcMoved : UcWaited;
    int occupant = uc_enemy_at(g, dest);
    // The visible beam is committed for this action. A bot that moves or
    // dies during combat changes cover only when the board redraws.
    bool exposed = beam_eta(g, occupant >= 0 || crack ? g->player : dest) == 1;
    if(enter_lift) {
        g->player = dest;
        tick_lasers(g, exposed);
        if(g->phase == UcDead) return;
        g->score += 50;
        if(g->cycle > UC_WIN_CYCLE) g->score += 50;
        if(!g->room_hit) {
            g->score += 50;
            ++g->clean_rooms;
        }
        g->phase = g->floor == uc_floor_count(g->difficulty) ? UcWon : UcShop;
        return;
    }
    if(crack) {
        breach(g, dest);
    } else if(occupant >= 0) {
        bump(g, &g->enemies[occupant], dest, step);
    } else {
        g->player = dest;
    }
    finish_turn(g, exposed);
}

bool uc_blink_pinned(const UcGame* g) {
    // Only the brackets on the launch tile pin Blink. A laser can still
    // be escaped by jumping over a bot into its shadow.
    return uc_enemy_threat_eta(g, g->player) == 1;
}

bool uc_blink_dest(const UcGame* g, int dx, int dy, UcPos* out) {
    if(!cardinal_step(dx, dy) || uc_blink_pinned(g)) return false;
    bool crossed = false;
    bool found = false;
    UcPos p = g->player;
    for(int n = 1; n <= g->reach; ++n) {
        p = offset(p, (UcPos){dx, dy});
        if(p.x < 0 || p.x >= UC_W || p.y < 0 || p.y >= UC_H) break;
        if(!open_cell(g, p) || uc_enemy_at(g, p) >= 0) {
            crossed = true;
        } else if(crossed && !same(p, g->lift)) {
            if(out) *out = p;
            found = true;
        }
    }
    return found;
}

static void fire_bolt(UcGame* g, UcPos step) {
    UcPos cell = g->player;
    g->event = UcBoltMiss;
    for(int range = 0; range < g->reach; ++range) {
        cell = offset(cell, step);
        if(uc_cracked(g, cell)) {
            breach(g, cell);
            break;
        }
        if(!open_cell(g, cell)) break;
        int target = uc_enemy_at(g, cell);
        if(target >= 0) {
            damage_bot(g, &g->enemies[target], cell, bolt_damage(g, cell), UcBoltHit);
            if(!g->mod || g->enemies[target].hp > 0) break;
        }
    }
}

static void phase_burn(UcGame* g, UcPos dest, UcPos step) {
    uint16_t hit = 0;
    for(UcPos p = offset(g->player, step); !same(p, dest); p = offset(p, step)) {
        int i = uc_enemy_at(g, p);
        if(i < 0 || (hit & (1u << i))) continue;
        hit |= 1u << i;
        UcEnemy* e = &g->enemies[i];
        UcPos cell = p;
        if(e->segment_count) {
            // Like Blast, prefer the weak link when the jump crosses two parts.
            int part = e->type == UcFurnace && e->belly ? 0 : e->segment_count - 1;
            UcPos weak = e->segments[part];
            if(distance(g->player, weak) + distance(weak, dest) == distance(g->player, dest)) {
                cell = weak;
            }
        }
        damage_bot(g, e, cell, 2, UcBlinked);
    }
}

bool uc_use_power(UcGame* g, int dx, int dy) {
    if(g->phase != UcPlaying || (unsigned)g->tool >= UcToolCount) return false;
    if(g->tool == UcBlast ? (dx || dy) : !cardinal_step(dx, dy)) return false;
    if(g->cooldown > 0) {
        g->event = UcCooling;
        return false;
    }
    UcPos dest = g->player;
    if(g->tool == UcBlink && !uc_blink_dest(g, dx, dy, &dest)) {
        g->event = UcNoLanding;
        return false;
    }
    bool exposed = beam_eta(g, dest) == 1;
    g->effects = (UcEffects){0};
    ++g->turn;
    switch(g->tool) {
    case UcBolt:
        fire_bolt(g, (UcPos){dx, dy});
        break;
    case UcBlast:
        g->event = UcBlastFired;
        strike_area(g, NULL, g->power);
        break;
    case UcBlink:
        if(g->mod) phase_burn(g, dest, (UcPos){dx, dy});
        g->player = dest;
        if(!g->effects.kills) g->event = UcBlinked;
        break;
    default:
        return false;
    }
    g->cooldown = uc_reload_turns(g);
    finish_turn(g, exposed);
    return true;
}

bool uc_fire(UcGame* g, int dx, int dy) {
    return g->tool == UcBolt && uc_use_power(g, dx, dy);
}
