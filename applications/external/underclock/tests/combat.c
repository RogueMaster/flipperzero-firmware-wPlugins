#include "../game.h"

#include <assert.h>
#include <stdlib.h>

static UcGame room(void) {
    return (UcGame){
        .phase = UcPlaying,
        .floor = 1,
        .cycle = 1,
        .player = {2, 2},
        .lift = {7, 5},
        .hp = 6,
        .max_hp = 6,
        .power = 1,
        .reach = 2,
        .reload = 4};
}

static void bolts(void) {
    UcGame g = room();
    g.enemy_count = 2;
    g.enemies[0] = (UcEnemy){.type = UcScav, .pos = {4, 2}, .hp = 2};
    g.enemies[1] = (UcEnemy){.type = UcScav, .pos = {5, 2}, .hp = 2};
    g.shove = 1;
    assert(uc_fire(&g, 1, 0));
    assert(g.enemies[0].hp == 1 && g.enemies[1].hp == 2 && g.cooldown == 4);
    assert(!uc_fire(&g, 1, 0) && g.cooldown == 4 && g.turn == 1);
    g.walls[1][2] = true;
    uc_act(&g, 0, -1);
    assert(g.cooldown == 4 && g.turn == 1);
    g.enemy_count = 0;
    for(int i = 0; i < 4; ++i)
        uc_act(&g, 0, 0);
    assert(g.cooldown == 0 && g.turn == 5);
    g.enemy_count = 1;
    g.enemies[0].pos = (UcPos){2, 0};
    assert(uc_fire(&g, 0, -1));
    assert(g.enemies[0].hp == 1 && g.cooldown == 4 && g.event == UcBoltMiss);

    g = room();
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcMortar, .pos = {5, 2}, .hp = 2};
    assert(uc_fire(&g, 1, 0) && g.enemies[0].hp == 2);
    assert(!uc_fire(&g, 1, 1) && g.turn == 1);
}

static void artillery_timing(void) {
    UcGame g = room();
    g.player = (UcPos){1, 1};
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcMortar, .pos = {7, 4}, .hp = 2};
    UcEnemy* gun = &g.enemies[0];
    // Even behind a bulkhead and far across the room, the gun can predict
    // the one open escape, on the right.
    for(int y = 0; y < UC_H; ++y)
        g.walls[y][4] = true;
    g.walls[0][1] = g.walls[1][0] = g.walls[2][1] = true;
    UcPos escape = {2, 1};
    for(unsigned shot = 1; shot <= 3; ++shot) {
        uc_act(&g, 0, 0);
        UcPos target = shot == 3 ? g.player : escape;
        assert(gun->aiming && gun->pos.x == 7 && gun->pos.y == 4 && gun->volleys == shot);
        assert(uc_threat_eta(&g, target) == 2 && !uc_marked(&g, target));
        uc_act(&g, 0, -1);
        assert(g.event == UcWall && gun->fuse == 2);
        uc_act(&g, 0, 0);
        assert(uc_threat_eta(&g, target) == 1 && uc_marked(&g, target));
        UcGame hit = g;
        uc_act(&hit, shot == 3 ? 0 : 1, 0);
        assert(hit.hp == 4);
        uc_act(&g, 0, 0);
        assert(!gun->aiming && !gun->fuse && !uc_marked(&g, target));
        assert(gun->recovery == (shot % 2 == 0));
        if(gun->recovery) {
            uc_act(&g, 0, 0);
            assert(!gun->recovery && !gun->aiming);
        }
    }
    assert(g.hp == 4);
    g = room();
    g.player = (UcPos){1, 1};
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcHowitzer, .pos = {7, 4}, .hp = 4};
    for(int y = 0; y < UC_H; ++y)
        g.walls[y][4] = true;
    uc_act(&g, 0, 0);
    assert(uc_threat_eta(&g, (UcPos){1, 1}) == 2);
    assert(uc_threat_eta(&g, (UcPos){0, 1}) == 2 && uc_threat_eta(&g, (UcPos){1, 2}) == 2);
    assert(uc_threat_eta(&g, (UcPos){2, 2}) == 0);
    uc_act(&g, 0, 1);
    assert(g.hp == 6 && uc_marked(&g, g.player) && gun->target.y == 1);
    UcGame linger = g;
    uc_act(&linger, 0, 0);
    assert(linger.hp == 3);
    uc_act(&g, 1, 0);
    assert(g.hp == 6 && gun->recovery == 2 && !gun->aiming);
    for(int i = 0; i < 2; ++i)
        uc_act(&g, 0, 0);
    assert(!gun->recovery && !gun->aiming);
    for(int i = 0; i < 3; ++i)
        uc_act(&g, 0, 0);
    assert(g.hp == 3 && gun->recovery == 3 && gun->pos.x == 7 && gun->pos.y == 4);
}

static void artillery_impacts(void) {
    UcGame ram = room();
    ram.enemy_count = 2;
    ram.enemies[0] = (UcEnemy){.type = UcRam, .pos = {0, 2}, .hp = 3};
    ram.enemies[1] = (UcEnemy){.type = UcScav, .pos = {5, 2}, .hp = 2};
    uc_act(&ram, 0, 0);
    assert(ram.enemies[0].aiming && uc_marked(&ram, ram.player));
    uc_act(&ram, 0, 1);
    assert(ram.hp == 6 && ram.kills == 1 && ram.event == UcFriendlyFire);

    // Target the current tile on the third shell. The scav advances twice
    // during flight and follows onto the marked square just before impact.
    for(int mortar = 0; mortar < 2; ++mortar) {
        UcGame g = room();
        g.player = (UcPos){3, 2};
        g.enemy_count = 2;
        g.enemies[mortar] = (UcEnemy){.type = UcMortar, .pos = {3, 5}, .hp = 2, .volleys = 2};
        g.enemies[1 - mortar] = (UcEnemy){.type = UcScav, .pos = {0, 2}, .hp = 2};
        uc_act(&g, 0, 0);
        uc_act(&g, 0, 0);
        assert(uc_marked(&g, g.player) && uc_enemy_at(&g, (UcPos){2, 2}) == 1 - mortar);
        uc_act(&g, 1, 0);
        assert(g.hp == 6 && g.kills == 1 && g.scrap == 1 && g.event == UcFriendlyFire);
    }
    UcGame g = room();
    g.enemy_count = 2;
    g.enemies[0] = (UcEnemy){
        .type = UcHowitzer, .pos = {7, 4}, .hp = 4, .target = {3, 2}, .fuse = 1, .aiming = true};
    g.enemies[1] = (UcEnemy){
        .type = UcCoil,
        .pos = {4, 2},
        .hp = 8,
        .segment_count = 1,
        .segments = {{3, 2}},
        .aiming = true,
        .target = g.player};
    uc_act(&g, -1, 0);
    assert(g.enemies[1].hp == 3 && g.hp == 6); // Tail and head in one blast: one weak hit.

    g = room();
    g.shove = 1;
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){
        .type = UcMortar, .pos = {3, 2}, .hp = 2, .target = g.player, .fuse = 1, .aiming = true};
    UcGame counter = g;
    counter.counter = 1;
    uc_act(&counter, 1, 0);
    assert(counter.hp == 6 && counter.kills == 1 && uc_threat_eta(&counter, counter.player) == 0);
    uc_act(&g, 1, 0);
    assert(g.hp == 6 && !g.enemies[0].aiming && !g.enemies[0].fuse);
    assert(uc_enemy_at(&g, (UcPos){4, 2}) == 0 && g.event == UcPushed);

    g = room();
    g.enemy_count = 2;
    for(int i = 0; i < 2; ++i) {
        g.enemies[i] = (UcEnemy){
            .type = UcHowitzer, .pos = {7, i}, .hp = 3, .aiming = true, .target = g.player};
    }
    for(int urgent = 0; urgent < 2; ++urgent) {
        g.enemies[urgent].fuse = 1;
        g.enemies[1 - urgent].fuse = 2;
        assert(uc_threat_eta(&g, g.player) == 1);
    }
    g.enemies[1].hp = 0;
    assert(uc_threat_eta(&g, g.player) == 2);
}

static void pincers(void) {
    UcGame g = room();
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcPincer, .pos = {5, 2}, .hp = 2};
    UcEnemy* p = &g.enemies[0];
    for(int i = 0; i < 3; ++i) {
        UcPos from = p->pos;
        uc_act(&g, 0, 0);
        assert(abs(p->pos.x - from.x) + abs(p->pos.y - from.y) == 1);
        assert(p->pos.x != g.player.x || p->pos.y != g.player.y);
    }
    assert(p->aiming && abs(p->pos.x - 2) == 1 && abs(p->pos.y - 2) == 1);
    for(int dx = -1; dx <= 1; ++dx) {
        for(int dy = -1; dy <= 1; ++dy) {
            assert(uc_marked(&g, (UcPos){p->pos.x + dx, p->pos.y + dy}) == (dx && dy));
        }
    }
    UcGame stay = g;
    uc_act(&stay, 0, 0);
    assert(stay.hp == 4 && !stay.enemies[0].aiming);
    uc_act(&g, p->pos.x - g.player.x, 0);
    assert(g.hp == 6 && !p->aiming);

    // Losing every flank to walls leaves no valid route and no cardinal attack.
    g = room();
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcPincer, .pos = {3, 2}, .hp = 2, .summoned = true};
    for(int y = 1; y <= 3; y += 2) {
        for(int x = 1; x <= 3; x += 2)
            g.walls[y][x] = true;
    }
    uc_act(&g, 0, 0);
    assert(!p->aiming && p->pos.x == 3 && p->pos.y == 2 && g.hp == 6);
}

static void snakes(void) {
    UcGame g = room();
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){
        .type = UcCoil, .pos = {5, 2}, .segments = {{6, 2}}, .segment_count = 1, .hp = 6};
    uc_act(&g, 0, 0);
    assert(uc_enemy_at(&g, (UcPos){4, 2}) == 0);
    assert(uc_enemy_at(&g, (UcPos){5, 2}) == 0 && uc_enemy_at(&g, (UcPos){6, 2}) < 0);
    g.power = 3;
    assert(uc_fire(&g, 1, 0) && g.enemies[0].hp == 4 && g.event == UcPlated);
    g.power = 1;
    g.shove = 1;
    g.enemies[0].pos = (UcPos){3, 2};
    g.enemies[0].segments[0] = (UcPos){3, 3};
    uc_act(&g, 1, 0);
    assert(g.enemies[0].hp == 3 && g.event == UcPlated);
    assert(uc_enemy_at(&g, (UcPos){3, 2}) == 0 && g.enemies[0].aiming);
}

static UcGame furnace_room(void) {
    UcGame g = room();
    g.floor = UC_FLOORS;
    g.lift = (UcPos){1, 1};
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){
        .type = UcFurnace,
        .pos = {3, 2},
        .segments = {{3, 3}, {2, 3}},
        .segment_count = 2,
        .hp = 9,
        .bank_size = 3};
    return g;
}

static void furnace_vent(void) {
    UcGame g = furnace_room();
    UcGame sealed = g;
    sealed.power = 50;
    uc_act(&sealed, 1, 0);
    assert(sealed.enemies[0].hp == 9 && sealed.event == UcTailOnly);
    sealed = g;
    sealed.power = 50;
    uc_act(&sealed, 0, 1);
    assert(sealed.enemies[0].hp == 9 && sealed.event == UcTailOnly);
    sealed = g;
    sealed.player = (UcPos){4, 3};
    assert(uc_fire(&sealed, -1, 0));
    assert(sealed.enemies[0].hp == 9 && sealed.event == UcTailOnly);

    uc_act(&g, 0, 0);
    assert(g.enemies[0].venting && g.hp == 6);
    for(int x = 1; x <= 5; ++x) {
        for(int y = 0; y <= 4; ++y) {
            bool danger = abs(x - 3) + abs(y - 2) == 1;
            assert(uc_enemy_threat_eta(&g, (UcPos){x, y}) == (danger ? 1 : 0));
        }
    }
    UcGame linger = g;
    uc_act(&linger, 0, 0);
    assert(linger.hp == 4 && linger.enemies[0].aiming && !linger.enemies[0].venting);

    uc_act(&g, -1, 0);
    UcEnemy* e = &g.enemies[0];
    assert(g.hp == 6 && e->aiming && !e->venting && e->recovery == 3);
    assert(e->target.x == 2 && e->target.y == 3);
    for(int x = 0; x <= 4; ++x) {
        for(int y = 1; y <= 5; ++y) {
            bool danger = abs(x - 2) == 1 && abs(y - 3) == 1;
            assert(uc_enemy_threat_eta(&g, (UcPos){x, y}) == (danger ? 1 : 0));
        }
    }

    // A retreat cannot redirect the already announced diagonal
    // exhaust. Even an overpowered blast cannot defeat a fresh boss in one hit.
    UcGame blast = g;
    blast.tool = UcBlast;
    blast.power = 50;
    assert(uc_use_power(&blast, 0, 0));
    assert(blast.hp == 4 && blast.enemies[0].hp == 6 && !blast.enemies[0].recovery);
    assert(blast.enemies[0].belly && blast.bomb_count == 1);
    assert(blast.bombs[0].x == 2 && blast.bombs[0].y == 3);
    assert(!blast.enemies[0].aiming && uc_lift_locked(&blast));

    uc_act(&g, 0, 1); // Off the diagonal, onto the safe west side of the exhaust.
    assert(g.hp == 6 && !e->aiming && e->recovery == 2);
    UcGame missed = g;
    uc_act(&missed, 0, 0);
    uc_act(&missed, 0, 0);
    assert(missed.enemies[0].recovery == 0 && missed.hp == 6);
    uc_act(&missed, 1, 0);
    assert(missed.enemies[0].hp == 9 && missed.event == UcTailOnly);
    uc_act(&g, 1, 0); // Bump the tail with the starting weapon.
    assert(e->hp == 6 && !e->recovery && g.hp == 6);
    assert(!e->aiming && e->belly && g.bomb_count == 1);
    assert(uc_enemy_at(&g, g.bombs[0]) < 0 && uc_marked(&g, g.player));
    assert(abs(e->pos.x - 3) + abs(e->pos.y - 2) >= 2);
    UcGame linger_shell = g;
    uc_act(&linger_shell, 0, 0);
    assert(linger_shell.hp == 4 && !linger_shell.bomb_count);
    uc_act(&g, -1, 0);
    assert(g.hp == 6 && !g.bomb_count);
}

static void furnace_melee_clear(void) {
    UcGame g = furnace_room();
    // A no-damage route with starting melee, with a fresh pursuit after
    // each bank. The second opening is in the middle of the moving body.
    static const UcPos moves[] = {
        {0, 0},
        {0, -1},
        {0, 1},
        {0, 1},
        {1, 0},
        {0, 1},
        {1, 0},
        {1, 0},
        {0, -1},
        {-1, 0},
        {0, -1},
        {0, 0},
        {-1, 0},
        {0, -1},
        {0, -1},
        {-1, 0},
        {-1, 0}};
    int openings = 0;
    for(unsigned i = 0; i < sizeof(moves) / sizeof(moves[0]); ++i) {
        UcEnemy before = g.enemies[0];
        assert(uc_lift_locked(&g) == (before.hp > 0));
        uc_act(&g, moves[i].x, moves[i].y);
        if(g.enemies[0].hp < before.hp) {
            assert(before.recovery && before.belly == (openings == 1));
            assert(uc_furnace_weak(&before, before.segments[before.belly ? 0 : 1]));
            assert(!uc_furnace_weak(&before, before.segments[before.belly ? 1 : 0]));
            assert(before.hp == g.enemies[0].hp + 3);
            ++openings;
        }
        assert(g.hp == 6);
    }
    assert(openings == 3 && g.phase == UcWon && g.scrap == 3);
    assert(g.quick_boss && g.clean_rooms == 1 && g.score == 325);
}

static UcGame breaker_runway(UcDifficulty difficulty) {
    UcGame g = room();
    g.difficulty = difficulty;
    g.player = (UcPos){4, 2};
    g.walls[2][6] = true;
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){
        .type = UcBreaker,
        .pos = {1, 2},
        .segments = {{0, 2}},
        .segment_count = 1,
        .facing = {1, 0},
        .hp = 6,
        .bank_size = 3};
    return g;
}

static void breaker_charges(void) {
    UcGame g = breaker_runway(UcStandard);
    uc_act(&g, 0, 0);
    assert(g.enemies[0].aiming && g.enemies[0].facing.x == 1 && g.hp == 6);
    for(int x = 0; x < UC_W; ++x) {
        assert(uc_marked(&g, (UcPos){x, 2}) == (x >= 2 && x <= 5));
        assert(!uc_marked(&g, (UcPos){x, 3}));
    }
    UcGame hit = g;
    hit.cycle = 3;
    uc_act(&hit, 0, 0);
    assert(hit.hp == 2 && !hit.enemies[0].recovery && !hit.enemies[0].aiming);
    assert(!hit.enemies[0].aftershock_eta && hit.enemies[0].dent_direction.x == 0);
    assert(hit.enemies[0].pos.x == 3 && hit.enemies[0].segments[0].x == 2);
    uc_act(&hit, 0, 0);
    assert(hit.hp == 2 && hit.enemies[0].aiming);

    // A collision at the very end of a lane remains a bot hit. Killing that
    // bot on the bulkhead cannot also open the Breaker's plate.
    g.enemies[1] = (UcEnemy){.type = UcMortar, .pos = {5, 2}, .hp = 2};
    g.enemy_count = 2;
    uc_act(&g, 0, -1);
    assert(!g.enemies[0].recovery && g.enemies[1].hp == 0 && g.hp == 6);
    assert(!g.enemies[0].aftershock_eta && g.enemies[0].dent_direction.x == 0);
    assert(g.enemies[0].pos.x == 5 && g.enemies[0].segments[0].x == 4);

    // Reversing into its own vacating tail is valid. A bare board edge and
    // the closed lift each count as a bulkhead.
    g = breaker_runway(UcStandard);
    g.player = (UcPos){1, 2};
    g.enemies[0].pos = (UcPos){4, 2};
    g.enemies[0].segments[0] = (UcPos){3, 2};
    uc_act(&g, 0, 0);
    assert(g.enemies[0].facing.x == -1 && uc_marked(&g, (UcPos){0, 2}));
    uc_act(&g, 0, -1);
    assert(g.enemies[0].pos.x == 0 && g.enemies[0].segments[0].x == 1);
    assert(g.event == UcWallCrash && g.enemies[0].recovery == 5);
    g = breaker_runway(UcOverclock);
    g.player = (UcPos){3, 2};
    g.lift = (UcPos){5, 2};
    uc_act(&g, 0, 0);
    assert(uc_marked(&g, (UcPos){4, 2}) && !uc_marked(&g, g.lift));
    uc_act(&g, 0, -1);
    assert(g.enemies[0].pos.x == 4 && g.enemies[0].segments[0].x == 3);
    assert(g.event == UcWallCrash && g.enemies[0].recovery == 4);
}

static void breaker_plate(void) {
    const UcDifficulty modes[] = {UcStandard, UcOverclock, UcGauntlet};
    for(unsigned mode = 0; mode < sizeof(modes) / sizeof(modes[0]); ++mode) {
        UcGame g = breaker_runway(modes[mode]);
        uc_act(&g, 0, 0);
        uc_act(&g, 0, -1);
        UcEnemy* e = &g.enemies[0];
        assert(g.event == UcWallCrash && e->recovery == (mode == 0 ? 5 : 4));
        assert(e->pos.x == 5 && e->segments[0].x == 4 && e->facing.x == 1);
        UcGame expire = g;
        for(int i = e->recovery; i > 0; --i) {
            uc_act(&expire, 0, 0);
            assert(expire.enemies[0].recovery == i - 1 && expire.enemies[0].pos.x == 5);
        }
        UcGame cold = expire;
        cold.player = (UcPos){2, 2};
        assert(uc_fire(&cold, 1, 0) && cold.enemies[0].hp == 6);

        // All three difficulties permit a fully playable route from the dodge
        // to a melee hit. An unjammed boss must telegraph anew before damage.
        uc_act(&g, -1, 0);
        uc_act(&g, 0, 0); // Let the aftershock cross the rear approach.
        uc_act(&g, 0, 1);
        uc_act(&g, 1, 0);
        assert(g.hp == 6 && e->hp == 3 && !e->recovery && e->aiming);
        assert(uc_marked(&g, g.player) && e->facing.x == -1);
    }

    UcGame base = breaker_runway(UcStandard);
    uc_act(&base, 0, 0);
    uc_act(&base, 0, -1);
    base.shove = 1;
    UcGame broadside = base;
    uc_act(&broadside, 0, 1);
    assert(broadside.event == UcRearOnly && broadside.enemies[0].hp == 6);
    assert(broadside.enemies[0].pos.x == 5 && broadside.enemies[0].recovery == 4);
    broadside = base;
    broadside.player = (UcPos){4, 0};
    assert(uc_fire(&broadside, 0, 1) && broadside.enemies[0].hp == 6);
    UcGame front = base;
    front.tool = UcBlast;
    front.player = (UcPos){5, 1};
    assert(uc_use_power(&front, 0, 0) && front.enemies[0].hp == 6);
    UcGame bolt = base;
    bolt.floor = UC_FLOORS;
    bolt.player = (UcPos){2, 2};
    bolt.enemies[0].hp = 3;
    assert(uc_lift_locked(&bolt));
    assert(uc_fire(&bolt, 1, 0) && bolt.enemies[0].hp == 0 && !uc_lift_locked(&bolt));
    assert(bolt.kills == 1 && bolt.scrap == 3 && bolt.event == UcCoreDown);
    UcGame blast = base;
    blast.tool = UcBlast;
    blast.player = (UcPos){3, 1};
    blast.power = 50;
    assert(uc_use_power(&blast, 0, 0) && blast.enemies[0].hp == 3);

    // Collateral fire cannot score the rear hit on the player's behalf.
    base.enemies[1] = (UcEnemy){
        .type = UcMortar,
        .pos = {1, 1},
        .hp = 2,
        .aiming = true,
        .target = base.enemies[0].segments[0],
        .fuse = 1};
    base.enemy_count = 2;
    base.player = (UcPos){2, 2};
    uc_act(&base, 0, 0);
    assert(base.enemies[0].hp == 6 && base.enemies[0].recovery == 4);
}

static void breaker_dents_and_aftershocks(void) {
    UcGame g = breaker_runway(UcGauntlet);
    uc_act(&g, 0, 0);
    assert(!uc_breaker_spent_lane(&g.enemies[0]));
    uc_act(&g, 0, -1);
    UcEnemy* e = &g.enemies[0];
    assert(e->dent_direction.x == 1 && e->dent_direction.y == 0);
    for(int y = 0; y < UC_H; y++) {
        for(int x = 0; x < UC_W; x++) {
            assert(uc_enemy_threat_eta(&g, (UcPos){x, y}) == (x == 3 && y == 2 ? 2 : 0));
        }
    }
    UcGame hit = g;
    uc_act(&hit, -1, 0);
    assert(hit.hp == 6 && uc_enemy_threat_eta(&hit, (UcPos){3, 2}) == 1);
    uc_act(&hit, 0, 1);
    assert(hit.hp == 4 && hit.enemies[0].aftershock_eta == 0);

    // A shot can free the boss before the pulse. The mark remains where the
    // crash happened and can kill an escort when both player and boss turn.
    UcGame freed = g;
    freed.player = (UcPos){2, 2};
    assert(uc_fire(&freed, 1, 0));
    assert(!freed.enemies[0].recovery && freed.enemies[0].facing.x == -1);
    assert(freed.enemies[0].aftershock_cell.x == 3 && freed.enemies[0].aftershock_eta == 1);
    freed.enemies[1] = (UcEnemy){.type = UcMortar, .hp = 2, .pos = {3, 2}};
    freed.enemy_count = 2;
    uc_act(&freed, 0, -1);
    assert(freed.enemies[1].hp == 0 && freed.kills == 1 && freed.hp == 6);

    UcGame repeat = breaker_runway(UcStandard);
    repeat.enemies[0].dent_direction = e->dent_direction;
    uc_act(&repeat, 0, 0);
    assert(uc_breaker_spent_lane(&repeat.enemies[0]) && uc_marked(&repeat, repeat.player));
    UcGame rammed = repeat;
    uc_act(&rammed, 0, 0);
    assert(rammed.hp == 3 && !rammed.enemies[0].aftershock_eta);
    uc_act(&repeat, 0, -1);
    assert(repeat.event == UcDentedWall && !repeat.enemies[0].recovery);
    assert(!repeat.enemies[0].aftershock_eta && repeat.enemies[0].dent_direction.x == 1);

    // Lure it north from the spent east face, then dodge west. The change of
    // direction gives a new opening and makes east available again.
    uc_act(&repeat, 1, 0);
    assert(repeat.enemies[0].aiming && !uc_breaker_spent_lane(&repeat.enemies[0]));
    uc_act(&repeat, -1, 0);
    assert(repeat.event == UcWallCrash && repeat.enemies[0].recovery == 5);
    assert(repeat.enemies[0].dent_direction.x == 0 && repeat.enemies[0].dent_direction.y == -1);
}

static void switchboard(void) {
    UcGame g = room();
    g.player = (UcPos){3, 2};
    g.shove = 1;
    g.reach = 3;
    g.floor = UC_FLOORS;
    g.lift = (UcPos){2, 2};
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcSwitchboard, .pos = {4, 2}, .hp = 8, .bank_size = 3};
    UcEnemy* boss = &g.enemies[0];
    uc_act(&g, -1, 0);
    assert(g.event == UcLocked && !g.turn && boss->sweep == UcSweepIdle);

    // An unmarked first action raises the shield's row warning.
    uc_act(&g, 1, 0);
    assert(g.hp == 6 && boss->hp == 8 && boss->pos.x == 4 && g.event == UcShielded);
    assert(boss->sweep == UcSweepRow && boss->aiming);
    for(int x = 0; x < UC_W; ++x)
        assert(uc_marked(&g, (UcPos){x, 2}));
    assert(!uc_marked(&g, (UcPos){3, 3}));
    UcGame linger = g;
    uc_act(&linger, 0, 0);
    assert(linger.hp == 3 && linger.enemies[0].sweep == UcSweepColumn);
    uc_act(&linger, 0, 0);
    assert(linger.phase == UcDead && linger.hp == 0);

    uc_act(&g, 0, 1);
    assert(g.hp == 6 && boss->sweep == UcSweepColumn && boss->target.x == 3);
    for(int y = 0; y < UC_H; ++y)
        assert(uc_marked(&g, (UcPos){3, y}));
    assert(!uc_marked(&g, (UcPos){4, 3}));
    uc_act(&g, 1, 0);
    assert(g.hp == 6 && boss->sweep == UcOpenFirst && !boss->aiming);
    assert(!uc_marked(&g, g.player));
    UcGame missed = g;
    uc_act(&missed, 0, 0);
    assert(missed.enemies[0].sweep == UcOpenLast);
    uc_act(&missed, 0, 0);
    assert(missed.enemies[0].sweep == UcSweepRow && missed.enemy_count == 1);

    // Even a fully upgraded bot must catch the core at three different sites.
    g.power = 50;
    uc_act(&g, 0, -1);
    assert(boss->sweep == UcSweepIdle && boss->hp == 6 && g.event == UcCoreShift);
    assert(uc_enemy_at(&g, (UcPos){6, 1}) == 0 && g.enemy_count == 2);
    assert(uc_enemy_at(&g, (UcPos){4, 2}) == 1 && g.enemies[1].type == UcPincer);
    assert(g.enemies[1].summoned && !g.enemies[1].aiming && uc_lift_locked(&g));
    assert(boss->relay_jumps == 1 && boss->surge_fuse == 2);
    assert(uc_enemy_threat_eta(&g, (UcPos){5, 3}) == 2);
    assert(uc_enemy_threat_eta(&g, (UcPos){5, 4}) == 0);

    // Waiting on the marked tile makes the surge and sweep meet. One pulse
    // deals damage once even where both patterns cover the same actor.
    UcGame overlap = g;
    overlap.enemy_count = 1;
    uc_act(&overlap, 0, 0);
    assert(uc_marked(&overlap, overlap.player));
    uc_act(&overlap, 0, 0);
    assert(overlap.hp == 3 && !overlap.enemies[0].surge_fuse);

    uc_act(&g, 1, 0);
    assert(boss->sweep == UcSweepColumn && boss->surge_fuse == 1);
    assert(uc_marked(&g, (UcPos){4, 4})); // surge at the old player tile
    uc_act(&g, 1, 0);
    assert(boss->sweep == UcSweepRow && boss->echo_line == 5 && uc_sweep_echo(boss));
    assert(uc_marked(&g, (UcPos){5, 0}) && uc_marked(&g, (UcPos){0, 3}));
    assert(!uc_marked(&g, (UcPos){6, 2}));
    uc_act(&g, 0, -1);
    assert(boss->sweep == UcOpenFirst && !uc_sweep_echo(boss));
    uc_act(&g, 0, -1);
    assert(boss->relay_jumps == 2 && boss->hp == 3 && uc_enemy_at(&g, (UcPos){6, 5}) == 0);
    assert(uc_enemy_at(&g, (UcPos){6, 1}) > 0);
    uc_act(&g, 1, 0);
    assert(boss->sweep == UcSweepRow);
    uc_act(&g, 0, 1);
    assert(boss->sweep == UcSweepColumn && boss->echo_line == 2 && uc_sweep_echo(boss));
    uc_act(&g, -1, 0);
    assert(uc_fire(&g, 0, 1));
    assert(!uc_lift_locked(&g) && g.scrap == 3 && g.event == UcCoreDown);
    assert(boss->hp == 0 && g.hp == 6);

    // Occupied pads are skipped. Two living guards exhaust the summon budget.
    g = room();
    g.player = (UcPos){3, 2};
    g.enemy_count = 3;
    g.enemies[0] = (UcEnemy){
        .type = UcSwitchboard, .pos = {3, 1}, .hp = 8, .bank_size = 3, .sweep = UcOpenFirst};
    g.enemies[1] =
        (UcEnemy){.type = UcPincer, .pos = {6, 1}, .summoned = true, .aiming = true, .hp = 2};
    g.enemies[2] =
        (UcEnemy){.type = UcPincer, .pos = {6, 5}, .summoned = true, .aiming = true, .hp = 2};
    uc_act(&g, 0, -1);
    assert(g.enemy_count == 3 && uc_enemy_at(&g, (UcPos){3, 5}) == 0);
    assert(uc_enemy_at(&g, (UcPos){3, 1}) < 0);
}

static void sweep_friendly_fire(void) {
    // A pursuing scav steps onto the old row before the sweep fires.
    for(int boss = 0; boss < 2; ++boss) {
        UcGame g = room();
        g.player = (UcPos){3, 2};
        g.enemy_count = 2;
        g.enemies[boss] = (UcEnemy){.type = UcSwitchboard, .pos = {6, 2}, .hp = 6};
        g.enemies[1 - boss] = (UcEnemy){.type = UcScav, .pos = {3, 0}, .hp = 2};
        uc_act(&g, 0, 0);
        assert(uc_enemy_at(&g, (UcPos){3, 1}) == 1 - boss);
        uc_act(&g, 0, 1);
        assert(g.hp == 6 && g.scrap == 1 && g.kills == 1);
        assert(g.enemies[1 - boss].hp == 0 && g.event == UcFriendlyFire);
    }
    UcGame g = room();
    g.enemy_count = 2;
    g.enemies[0] = (UcEnemy){
        .type = UcSwitchboard,
        .pos = {7, 3},
        .hp = 6,
        .sweep = UcSweepRow,
        .aiming = true,
        .target = g.player};
    g.enemies[1] = (UcEnemy){
        .type = UcCoil,
        .pos = {3, 2},
        .hp = 9,
        .segment_count = 1,
        .segments = {{4, 2}},
        .aiming = true,
        .target = g.player};
    uc_act(&g, 0, 1);
    assert(g.enemies[1].hp == 4); // Both segments were swept; one weak hit.
}

static void powers(void) {
    UcGame g;
    static const int reaches[UcToolCount] = {[UcBolt] = 3, [UcBlast] = 1, [UcBlink] = 3};
    for(int i = 0; i < UcToolCount; ++i) {
        uc_new_run(&g, 123, (UcTool)i);
        assert(g.hp == 6 && g.max_hp == 6 && g.reload == 4 && g.cooldown == 0);
        assert(g.tool == (UcTool)i && g.reach == reaches[i]);
    }

    g = room();
    g.tool = UcBlast;
    g.reach = 3;
    g.walls[2][1] = true;
    g.enemy_count = 4;
    g.enemies[0] = (UcEnemy){
        .type = UcCoil, .pos = {3, 2}, .hp = 6, .segments = {{3, 3}}, .segment_count = 1};
    g.enemies[1] = (UcEnemy){.type = UcRam, .pos = {5, 2}, .hp = 4};
    g.enemies[2] = (UcEnemy){.type = UcScav, .pos = {3, 1}, .hp = 2};
    g.enemies[3] = (UcEnemy){.type = UcMortar, .pos = {0, 2}, .hp = 2};
    assert(uc_blast_cell(&g, (UcPos){3, 1}) && uc_blast_cell(&g, (UcPos){5, 2}));
    assert(!uc_blast_cell(&g, (UcPos){4, 4}) && !uc_blast_cell(&g, (UcPos){0, 2}));
    assert(!uc_blast_cell(&g, g.player) && !uc_use_power(&g, 1, 0) && g.turn == 0);
    assert(uc_use_power(&g, 0, 0) && g.turn == 1 && g.cooldown == 4);
    assert(g.enemies[0].hp == 3 && g.enemies[1].hp == 3);
    assert(g.enemies[2].hp == 1 && g.enemies[3].hp == 2);
    assert(!uc_use_power(&g, 0, 0) && g.turn == 1 && g.event == UcCooling);

    g = room();
    g.tool = UcBlink;
    g.reach = 3;
    g.lift = (UcPos){5, 2};
    g.walls[2][3] = true;
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcScav, .pos = {4, 2}, .hp = 2};
    UcPos dest;
    assert(!uc_blink_dest(&g, 1, 1, &dest) && !uc_blink_dest(&g, 1, 0, &dest));
    assert(!uc_use_power(&g, 1, 0) && !g.cooldown && !g.turn && g.event == UcNoLanding);
    g.reach = 4;
    assert(uc_blink_dest(&g, 1, 0, &dest) && dest.x == 6 && dest.y == 2);
    assert(uc_use_power(&g, 1, 0) && g.player.x == 6 && g.player.y == 2);
    assert(g.turn == 1 && g.cooldown == 4 && g.event == UcBlinked && g.hp == 6);

    // Only the takeoff tile can pin Blink. A marked landing still takes damage.
    g = room();
    g.tool = UcBlink;
    g.reach = 3;
    g.walls[2][3] = true;
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){
        .type = UcSwitchboard,
        .pos = {6, 4},
        .hp = 6,
        .aiming = true,
        .sweep = UcSweepColumn,
        .target = {5, 2}};
    assert(uc_blink_dest(&g, 1, 0, &dest) && uc_marked(&g, dest));
    assert(uc_use_power(&g, 1, 0) && g.hp == 3);
}

static void blink_timing(void) {
    UcGame g = room();
    g.tool = UcBlink;
    g.reach = 3;
    UcPos dest;
    // Empty space, a lift and a scrapped bot cannot anchor a jump.
    assert(!uc_blink_dest(&g, 1, 0, &dest));
    g.lift = (UcPos){3, 2};
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcRam, .pos = {4, 2}, .hp = 0};
    assert(!uc_use_power(&g, 1, 0) && g.turn == 0 && g.cooldown == 0);
    g.lift = (UcPos){7, 5};
    g.enemies[0] = (UcEnemy){.type = UcHowitzer, .pos = {7, 4}, .hp = 4};
    g.walls[2][3] = true;
    uc_act(&g, 0, 0);
    assert(uc_enemy_threat_eta(&g, g.player) == 2 && !uc_blink_pinned(&g));
    assert(uc_blink_dest(&g, 1, 0, &dest) && dest.x == 5 && dest.y == 2);
    UcGame early = g;
    assert(uc_use_power(&early, 1, 0) && early.turn == 2 && early.cooldown == 4);
    uc_act(&early, 0, 0);
    assert(early.hp == 6 && early.enemies[0].recovery == 2);

    UcGame walk = g;
    uc_act(&walk, 0, 1);
    assert(uc_blink_pinned(&walk));
    uc_act(&walk, 1, 0);
    assert(walk.hp == 6 && !uc_blink_pinned(&walk));

    uc_act(&g, 0, 0);
    assert(uc_blink_pinned(&g) && !uc_blink_dest(&g, 1, 0, &dest));
    assert(!uc_use_power(&g, 1, 0) && g.player.x == 2 && !g.cooldown);
    assert(g.turn == 2 && g.enemies[0].fuse == 1 && g.hp == 6);
    uc_act(&g, 0, 0);
    assert(g.hp == 3 && !uc_blink_pinned(&g) && uc_blink_dest(&g, 1, 0, NULL));

    // An exposed laser tile is a legal launch. A live enemy gives cover
    // beyond the beam, even when it is only a tail in the jump path.
    g = room();
    g.tool = UcBlink;
    g.reach = 3;
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){
        .type = UcCoil, .pos = {3, 1}, .hp = 4, .segment_count = 1, .segments = {{3, 2}}};
    g.laser_count = 1;
    g.lasers[0] = (UcLaser){.start = {0, 2}, .step = {1, 0}, .length = 8, .phase = 3};
    assert(uc_marked(&g, g.player) && !uc_blink_pinned(&g));
    assert(uc_blink_dest(&g, 1, 0, &dest) && !uc_marked(&g, dest));
    assert(uc_use_power(&g, 1, 0) && g.player.x == 5 && g.hp == 6);
    assert(g.enemies[0].hp == 4 && g.cooldown == 4 && g.turn == 1);
}

// Damage must always have been indicated on the square the player occupied
// after their action. A moving snake also has to keep every link connected.
static void seeded_turns(void) {
    static const UcPos moves[] = {{0, 0}, {0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    for(uint32_t seed = 1; seed <= 300; ++seed) {
        UcGame g;
        UcDifficulty mode = (UcDifficulty)((seed / UcToolCount) % UcDifficultyCount);
        uc_new_run_mode(&g, seed, (UcTool)(seed % UcToolCount), mode);
        g.floor = 1 + seed % uc_floor_count(mode);
        g.cycle = 1 + seed % 8;
        uc_generate(&g);
        assert(g.enemy_count > 0 && g.enemy_count <= UC_MAX_ENEMIES);
        assert(g.laser_count >= 0 && g.laser_count <= UC_MAX_LASERS);
        for(int i = 0; i < g.laser_count; ++i) {
            const UcLaser* laser = &g.lasers[i];
            assert(abs(laser->step.x) + abs(laser->step.y) == 1 && laser->length > 0);
            assert(!uc_laser_cell(laser, g.player) && !uc_laser_cell(laser, g.lift));
            UcPos cell = laser->start;
            for(int j = 0; j < laser->length; ++j) {
                assert(cell.x >= 0 && cell.x < UC_W && cell.y >= 0 && cell.y < UC_H);
                assert(!g.walls[cell.y][cell.x]);
                cell.x += laser->step.x;
                cell.y += laser->step.y;
            }
        }
        uint32_t random = seed;
        for(int t = 0; t < 100 && g.phase == UcPlaying; ++t) {
            UcGame before = g;
            random = random * 1664525u + 1013904223u;
            UcPos move = moves[(random >> 16) % 5];
            UcPos aim = g.tool == UcBlast ? (UcPos){0, 0} : move;
            if(random % 3 != 0 || !uc_use_power(&g, aim.x, aim.y)) uc_act(&g, move.x, move.y);
            if(g.hp < before.hp) assert(uc_marked(&before, g.player));
            assert(uc_enemy_at(&g, g.player) < 0 && uc_enemy_at(&g, g.lift) < 0);
            for(int i = 0; i < g.enemy_count; ++i) {
                const UcEnemy* e = &g.enemies[i];
                if(e->hp <= 0) continue;
                UcPos last = e->pos;
                assert(uc_enemy_at(&g, last) == i);
                for(int s = 0; s < e->segment_count; ++s) {
                    UcPos p = e->segments[s];
                    assert(!g.walls[p.y][p.x] && uc_enemy_at(&g, p) == i);
                    assert(abs(p.x - last.x) + abs(p.y - last.y) == 1);
                    assert(p.x != e->pos.x || p.y != e->pos.y);
                    last = p;
                }
            }
        }
    }
}

// Exercise the actual impacts independently of the generator's previews.
static bool can_walk_unhurt(const UcGame* g, int remaining) {
    if(!remaining) return true;
    static const UcPos steps[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0, 0}};
    for(int i = 0; i < 5; ++i) {
        UcPos p = {g->player.x + steps[i].x, g->player.y + steps[i].y};
        if(uc_cracked(g, p) || uc_enemy_at(g, p) >= 0) continue;
        UcGame next = *g;
        uc_act(&next, steps[i].x, steps[i].y);
        if(next.turn == g->turn || next.hp < g->hp) continue;
        if(can_walk_unhurt(&next, remaining - 1)) return true;
    }
    return false;
}

static void room_openings(void) {
    // These starts trapped a 1 HP player within the first three actions.
    static const struct {
        UcDifficulty mode;
        int cycle;
        int floor;
        uint32_t seed;
    } rooms[] = {
        {UcStandard, 1, 2, 75},
        {UcStandard, 6, 4, 16},
        {UcOverclock, 5, 2, 50},
        {UcGauntlet, 5, 1, 23},
    };
    for(size_t i = 0; i < sizeof(rooms) / sizeof(rooms[0]); ++i) {
        UcGame g = room();
        g.hp = 1;
        g.difficulty = rooms[i].mode;
        g.cycle = rooms[i].cycle;
        g.floor = rooms[i].floor;
        g.rng = rooms[i].seed;
        uc_generate(&g);
        assert(g.turn == 0 && g.hp == 1 && !g.kills && !g.scrap);
        assert(can_walk_unhurt(&g, 3));
    }
}

static void core_progression(void) {
    UcGame g;
    uc_new(&g, 42);
    g.phase = UcShop;
    g.scrap = 7;
    assert(uc_buy(&g, UcReach) && g.reach == 4 && g.scrap == 4);
    assert(uc_buy(&g, UcCoolant) && g.reload == 3 && g.scrap == 1);
    assert(!uc_buy(&g, UcCoolant) && g.scrap == 1);
    for(int i = 0; i < UcCoreCount; ++i) {
        g.floor = UC_FLOORS;
        g.phase = UcWon;
        g.hp = 1;
        uc_take_core(&g, (UcCore)i);
        assert(g.phase == UcPlaying && g.cycle == i + 2 && g.floor == 1);
        assert(g.scrap == 1 && g.reach == 4 && g.reload == 3 && g.cooldown == 0);
        assert(g.power == 2);
        if(i == UcPlating) assert(g.hp == 3 && g.max_hp == 7);
        if(i == UcCounter) assert(g.counter == 2);
        uc_take_core(&g, UcDrive);
        assert(g.power == 2 && g.cycle == i + 2);
    }

    // A full wallet must not let the player undo a floor's worth of hits.
    g.phase = UcShop;
    g.hp = 1;
    g.scrap = 100;
    assert(uc_buy(&g, UcRepair) && g.hp == 3 && g.scrap == 98);
    assert(!uc_buy(&g, UcRepair) && g.hp == 3 && g.scrap == 98);
    while(uc_buy(&g, UcHull))
        assert(g.hp == 3);
    assert(g.max_hp == UC_MAX_HP && !uc_buy(&g, UcHull));
    uc_descend(&g);
    assert(!g.repair_used);
    g.phase = UcShop;
    assert(uc_buy(&g, UcRepair) && g.hp == 5);
    g.phase = UcWon;
    uc_take_core(&g, UcPlating);
    assert(g.max_hp == UC_MAX_HP && g.hp == 7);
    g.phase = UcWon;
    g.hp = UC_MAX_HP;
    assert(!uc_can_take_core(&g, UcPlating));
    uc_take_core(&g, UcPlating);
    assert(g.phase == UcWon);
}

static void security_carrier(void) {
    UcGame g = room();
    g.difficulty = UcOverclock;
    g.lift = (UcPos){3, 2};
    g.enemy_count = 3;
    g.enemies[0] = (UcEnemy){.type = UcScav, .pos = {2, 1}, .hp = 1};
    g.enemies[1] = (UcEnemy){.type = UcMortar, .pos = {1, 2}, .hp = 1, .key_carrier = true};
    g.enemies[2] = (UcEnemy){.type = UcHowitzer, .pos = {7, 4}, .hp = 3};
    uc_act(&g, 1, 0);
    assert(g.event == UcSecurity && g.turn == 0);
    assert(uc_fire(&g, 0, -1));
    assert(g.kills == 1 && uc_lift_locked(&g));
    uc_act(&g, 1, 0);
    assert(g.event == UcSecurity && g.turn == 1 && g.cooldown == 4);
    uc_act(&g, -1, 0);
    assert(g.kills == 2 && g.enemies[2].hp > 0 && !uc_lift_locked(&g));
    uc_act(&g, 1, 0);
    assert(g.phase == UcShop);
    uc_descend(&g);
    assert(g.floor == 2 && g.cycle == 1 && g.phase == UcPlaying && uc_lift_locked(&g));
}

// Combat is covered above. Here, clear the generated floor and enter its real
// lift; the normal shop/core transitions choose the next floor and roster.
static void take_cleared_lift(UcGame* g) {
    static const UcPos steps[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for(int i = 0; i < g->enemy_count; ++i)
        g->enemies[i].hp = 0;
    assert(!uc_lift_locked(g));
    for(int i = 0; i < 4; ++i) {
        UcPos p = {g->lift.x - steps[i].x, g->lift.y - steps[i].y};
        if(p.x < 0 || p.x >= UC_W || p.y < 0 || p.y >= UC_H || g->walls[p.y][p.x]) continue;
        g->player = p;
        uc_act(g, steps[i].x, steps[i].y);
        return;
    }
    assert(0 && "Generated lift has no entrance");
}

static void mode_progression(void) {
    static const int floors[UcDifficultyCount] = {
        [UcStandard] = 5, [UcOverclock] = 3, [UcGauntlet] = 1};
    static const UcType bosses[] = {UcFurnace, UcSwitchboard, UcBreaker};
    for(int m = 0; m < UcDifficultyCount; ++m) {
        UcDifficulty mode = (UcDifficulty)m;
        UcGame g;
        uc_new_run_mode(&g, 123, UcBlink, mode);
        assert(uc_floor_count(mode) == floors[m]);
        int healing = mode == UcStandard ? 2 : 1;
        for(int cycle = 1; cycle <= UC_WIN_CYCLE + 1; ++cycle) {
            for(int floor = 1; floor <= floors[m]; ++floor) {
                assert(g.floor == floor && g.cycle == cycle && g.phase == UcPlaying);
                assert(g.difficulty == mode && g.tool == UcBlink && !g.cycle_service);
                int keys = 0;
                int boss_count = 0;
                for(int i = 0; i < g.enemy_count; ++i) {
                    const UcEnemy* e = &g.enemies[i];
                    if(e->key_carrier) ++keys;
                    if(e->type == UcFurnace || e->type == UcSwitchboard || e->type == UcBreaker) {
                        ++boss_count;
                        assert(e->type == bosses[(cycle - 1) % 3]);
                    }
                }
                bool final_floor = floor == floors[m];
                assert(boss_count == (final_floor ? 1 : 0));
                bool keyed = (mode == UcOverclock && !final_floor) ||
                             (mode == UcStandard && floor == 4);
                assert(keys == (keyed ? 1 : 0));
                assert(uc_lift_locked(&g) == (keys != 0 || final_floor));
                take_cleared_lift(&g);
                if(!final_floor) {
                    assert(g.phase == UcShop && !g.cycle_service);
                    g.hp = 1;
                    g.scrap = 10;
                    assert(uc_buy(&g, UcRepair) && g.hp == 1 + healing);
                    assert(!uc_buy(&g, UcRepair));
                    uc_descend(&g);
                }
            }
            assert(g.phase == UcWon);
            g.hp = 1;
            g.scrap = 10;
            uc_take_core(&g, UcPlating);
            assert(g.hp == 1 + healing);
            if(mode == UcGauntlet) {
                assert(g.cycle_service && g.cycle == cycle && g.floor == 1 && g.phase == UcShop);
                assert(uc_buy(&g, UcRepair) && g.hp == 1 + 2 * healing);
                assert(!uc_buy(&g, UcRepair) && !uc_can_take_core(&g, UcDrive));
                uc_descend(&g);
            }
            assert(g.phase == UcPlaying && g.cycle == cycle + 1 && g.floor == 1 && !g.repair_used);
        }
    }
}

static void laser_timing(void) {
    UcGame g = room();
    g.laser_count = 2;
    g.lasers[0] = (UcLaser){.start = {5, 2}, .step = {-1, 0}, .length = 4};
    g.lasers[1] = (UcLaser){.start = {2, 3}, .step = {0, -1}, .length = 3};
    assert(uc_laser_cell(&g.lasers[0], (UcPos){5, 2}));
    assert(!uc_laser_cell(&g.lasers[0], (UcPos){1, 2}));
    assert(!uc_laser_cell(&g.lasers[1], (UcPos){2, 4}));
    assert(!uc_laser_cell(&g.lasers[1], (UcPos){1, 2}));
    const int countdown[] = {0, 0, 2, 1, 1, 0};
    for(int phase = 0; phase < 6; ++phase) {
        int old_hp = g.hp;
        assert(uc_laser_eta(&g.lasers[1], g.player) == countdown[phase]);
        assert(uc_threat_eta(&g, g.player) == countdown[phase]);
        assert(uc_enemy_threat_eta(&g, g.player) == 0);
        assert(uc_marked(&g, g.player) == (countdown[phase] == 1));
        uc_act(&g, 0, 0);
        assert(g.lasers[0].phase == (phase + 1) % 6 && g.lasers[1].phase == g.lasers[0].phase);
        assert(g.hp == old_hp - (countdown[phase] == 1 ? 2 : 0));
        if(countdown[phase] == 1) assert(g.event == UcLaserHit);
    }
    // Unpaid inputs freeze the field. Each successful power spends one tick.
    g.walls[2][3] = true;
    uc_act(&g, 1, 0);
    assert(g.lasers[0].phase == 0 && g.turn == 6);
    assert(uc_fire(&g, 1, 0) && !uc_fire(&g, 1, 0) && g.lasers[0].phase == 1);
    g.tool = UcBlast;
    g.cooldown = 0;
    assert(uc_use_power(&g, 0, 0) && g.lasers[0].phase == 2);
    g.tool = UcBlink;
    g.cooldown = 0;
    g.reach = 3;
    g.lasers[0].phase = g.lasers[1].phase = 3;
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcScav, .pos = {2, 1}, .hp = 2};
    g.walls[4][2] = true;
    g.walls[5][2] = true;
    assert(!uc_use_power(&g, 0, 1) && g.lasers[0].phase == 3);
    assert(uc_use_power(&g, 0, -1)); // Lands beyond the hot column's endpoint.
    assert(g.hp == 2 && g.player.y == 0 && g.lasers[0].phase == 4);
    g.lift = (UcPos){3, 0};
    uc_act(&g, 1, 0);
    assert(g.phase == UcShop && g.lasers[0].phase == 5);
}

static void laser_targets(void) {
    UcGame g = room();
    g.player = (UcPos){0, 5};
    g.cycle = 7;
    g.laser_count = 2;
    g.lasers[0] = (UcLaser){.start = {0, 2}, .step = {1, 0}, .length = 7, .phase = 3};
    g.lasers[1] = (UcLaser){.start = {2, 0}, .step = {0, 1}, .length = 5, .phase = 4};
    g.enemy_count = 4;
    g.enemies[0] = (UcEnemy){
        .type = UcCoil,
        .hp = 6,
        .pos = {2, 2},
        .segment_count = 1,
        .segments = {{3, 2}},
        .aiming = true,
        .target = {2, 1}};
    g.enemies[1] = (UcEnemy){
        .type = UcFurnace,
        .hp = 8,
        .pos = {4, 2},
        .segment_count = 2,
        .segments = {{5, 2}, {6, 2}},
        .recovery = 2};
    g.enemies[2] = (UcEnemy){
        .type = UcMortar, .hp = 2, .pos = {1, 2}, .aiming = true, .target = {2, 3}, .fuse = 2};
    g.enemies[3] = (UcEnemy){
        .type = UcPincer,
        .hp = 2,
        .summoned = true,
        .pos = {2, 0},
        .aiming = true,
        .target = g.player};
    assert(uc_enemy_threat_eta(&g, (UcPos){2, 3}) == 2);
    assert(uc_threat_eta(&g, (UcPos){2, 3}) == 2);
    assert(uc_laser_path(&g, &g.lasers[0]).length == 1);
    assert(uc_laser_path(&g, &g.lasers[1]).length == 0);
    assert(uc_marked(&g, (UcPos){0, 2}));
    uc_act(&g, 0, 0);
    assert(g.enemies[0].hp == 6 && g.enemies[1].hp == 8);
    assert(g.enemies[2].hp == 2 && g.enemies[3].hp == 2 && !g.kills && !g.scrap);

    // The nearest live segment stops the beam, even on a warning turn.
    g.enemies[2].hp = 0;
    g.lasers[0].phase = 2;
    assert(uc_laser_path(&g, &g.lasers[0]).length == 2);
    assert(uc_threat_eta(&g, (UcPos){1, 2}) == 2);
    assert(uc_threat_eta(&g, (UcPos){3, 2}) == 0);
    g.enemies[0].hp = 0;
    g.lasers[0].start = (UcPos){7, 2};
    g.lasers[0].step = (UcPos){-1, 0};
    assert(uc_laser_path(&g, &g.lasers[0]).length == 1);
    assert(uc_threat_eta(&g, (UcPos){2, 2}) == 0);
}

static void laser_cover(void) {
    UcGame g = room();
    g.laser_count = 1;
    g.lasers[0] = (UcLaser){.start = {0, 2}, .step = {1, 0}, .length = 8, .phase = 3};
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcScav, .hp = 1, .pos = {1, 2}};
    // Breaking cover with a bump, bolt or blast is safe for this action.
    for(int action = 0; action < 3; ++action) {
        UcGame hit = g;
        assert(!uc_marked(&hit, hit.player));
        if(action == 0) uc_act(&hit, -1, 0);
        if(action == 1) assert(uc_fire(&hit, -1, 0));
        if(action == 2) {
            hit.tool = UcBlast;
            assert(uc_use_power(&hit, 0, 0));
        }
        assert(hit.hp == 6 && hit.kills == 1 && hit.scrap == 1);
        assert(uc_marked(&hit, hit.player) && hit.lasers[0].length == 8);
        uc_act(&hit, 0, 0);
        assert(hit.hp == 4 && hit.event == UcLaserHit);
    }

    // Moving behind a bot protects only against the blocked lane.
    g.player = (UcPos){2, 3};
    g.laser_count = 2;
    g.lasers[1] = (UcLaser){.start = {2, 5}, .step = {0, -1}, .length = 6, .phase = 3};
    g.cycle = UC_WIN_CYCLE + 1;
    uc_act(&g, 0, -1);
    assert(g.hp == 3 && g.event == UcLaserHit && g.enemies[0].hp == 1);

    // A Pincer slips off the beam to flank the player. Cover follows the
    // visible line this turn, then the next preview shows the full beam.
    g = room();
    g.laser_count = 1;
    g.lasers[0] = (UcLaser){.start = {0, 2}, .step = {1, 0}, .length = 8, .phase = 3};
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcPincer, .hp = 2, .pos = {1, 2}};
    assert(!uc_marked(&g, g.player));
    uc_act(&g, 0, 0);
    assert(g.hp == 6 && g.enemies[0].pos.y != 2);
    assert(uc_laser_path(&g, &g.lasers[0]).length == 8 && uc_marked(&g, g.player));
}

static void alarm_courier(void) {
    UcGame g = room();
    g.floor = 4;
    g.player = (UcPos){3, 2};
    g.lift = (UcPos){7, 2};
    for(int y = 0; y < UC_H; ++y) {
        for(int x = 0; x < UC_W; ++x)
            g.walls[y][x] = y != 2;
    }
    g.walls[1][3] = g.walls[1][4] = false;
    g.alarm = (UcPos){4, 2};
    g.alarm_live = true;
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcCourier, .hp = 3, .pos = {2, 2}, .key_carrier = true};
    UcGame killed = g;
    killed.power = 3;
    uc_act(&killed, -1, 0);
    assert(!killed.alarm_live && !uc_lift_locked(&killed) && killed.enemy_count == 1);
    uc_act(&g, 0, 0);
    assert(g.enemies[0].pos.x == 2 && !g.enemies[0].aiming && g.alarm_live);
    uc_act(&g, 0, -1);
    assert(g.enemies[0].pos.x == 3 && g.alarm_live && g.enemy_count == 1);
    UcGame trap = g;
    trap.alarm.x = 6;
    trap.laser_count = 1;
    trap.lasers[0] = (UcLaser){.start = {4, 2}, .step = {1, 0}, .length = 1, .phase = 3};
    trap.enemies[0].hp = 2;
    uc_act(&trap, 0, 0);
    assert(trap.enemies[0].pos.x == 4 && trap.enemies[0].hp == 2 && trap.alarm_live);
    assert(uc_lift_locked(&trap) && !trap.kills && !trap.scrap);
    uc_act(&g, 0, 0);
    assert(!g.alarm_live && g.event == UcAlarm && g.hp == 6);
    assert(g.enemies[0].pos.x == 4 && g.enemy_count == 2 && uc_lift_locked(&g));
    assert(g.enemies[1].type == UcPincer && g.enemies[1].summoned && !g.enemies[1].aiming);
    assert(uc_enemy_at(&g, g.player) < 0 && uc_enemy_at(&g, g.alarm) == 0);
    g.power = 3;
    assert(uc_fire(&g, 1, 0));
    assert(g.enemy_count == 2 && g.scrap == 0); // Killed the helper to the right.
    uc_act(&g, 0, 0);
    assert(g.enemies[0].aiming); // The courier now fights like a scav.
    uc_act(&g, 1, 0);
    assert(!uc_lift_locked(&g) && g.scrap == 1 && g.kills == 2);
}

static void overtime_recharge(void) {
    for(int t = 0; t < UcToolCount; ++t) {
        UcGame g = room();
        g.tool = (UcTool)t;
        if(g.tool == UcBlink) g.walls[2][3] = true;
        g.reload = 1;
        for(int cycle = UC_WIN_CYCLE; cycle <= UC_WIN_CYCLE + 1; ++cycle) {
            g.cycle = cycle;
            g.player = (UcPos){2, 2};
            int dx = g.tool == UcBlast ? 0 : 1;
            assert(uc_use_power(&g, dx, 0));
            int recharge = cycle == UC_WIN_CYCLE ? 1 : 3;
            assert(g.cooldown == recharge);
            for(int i = 0; i < recharge; ++i) {
                assert(!uc_use_power(&g, dx, 0));
                uc_act(&g, 0, 0);
            }
        }
    }
}

static void breakable_cover(void) {
    UcGame g = room();
    g.walls[2][1] = UcCracked;
    g.laser_count = 1;
    g.lasers[0] = (UcLaser){.start = {0, 2}, .step = {1, 0}, .length = 1, .phase = 3};
    assert(!uc_marked(&g, g.player) && uc_blink_dest(&g, -1, 0, NULL));
    uc_act(&g, -1, 0);
    assert(g.turn == 1 && g.player.x == 2 && !g.walls[2][1] && g.event == UcBreach);
    assert(g.effects.count == 1 && g.effects.particles[0].kind == UcDebris);
    assert(g.hp == 6 && g.lasers[0].length == UC_W && uc_marked(&g, g.player));
    assert(!uc_blink_dest(&g, -1, 0, NULL));
    uc_act(&g, 0, 0);
    assert(g.hp == 4 && g.effects.hurt && g.room_hit);

    g = room();
    g.walls[2][3] = g.walls[2][4] = g.walls[3][3] = UcCracked;
    UcGame bolt = g;
    assert(uc_fire(&bolt, 1, 0) && !bolt.walls[2][3] && bolt.walls[2][4]);
    g.tool = UcBlast;
    g.reach = 3;
    assert(uc_blast_cell(&g, (UcPos){3, 2}) && !uc_blast_cell(&g, (UcPos){4, 2}));
    assert(uc_use_power(&g, 0, 0));
    assert(!g.walls[2][3] && g.walls[2][4] && !g.walls[3][3]);

    for(int i = 0; i < 2; ++i) {
        g = breaker_runway(UcStandard);
        g.cycle = i ? 6 : 1;
        if(!i) {
            g.enemies[0].type = UcRam;
            g.enemies[0].segment_count = 0;
        }
        g.walls[2][3] = UcCracked;
        uc_act(&g, 0, 0);
        assert(g.enemies[0].aiming && uc_marked(&g, g.player));
        assert(uc_enemy_threat_eta(&g, (UcPos){3, 2}) == 1);
        uc_act(&g, 0, -1);
        assert(!g.walls[2][3] && g.hp == 6 && g.enemies[0].pos.x == 5);
        if(!i) {
            assert(g.enemies[0].recovery == 1);
            uc_act(&g, 1, 0);
            assert(!g.enemies[0].recovery && !g.enemies[0].aiming);
            uc_act(&g, 0, 0);
            assert(g.enemies[0].aiming && uc_marked(&g, g.player));
        }
    }
}

static void chain_reactions(void) {
    UcGame g = room();
    g.enemy_count = 3;
    g.enemies[0] = (UcEnemy){.type = UcVolatile, .pos = {3, 2}, .hp = 1};
    g.enemies[1] =
        (UcEnemy){.type = UcVolatile, .pos = {4, 2}, .hp = 1, .aiming = true, .target = {4, 1}};
    g.enemies[2] = (UcEnemy){.type = UcMortar, .pos = {5, 2}, .hp = 3};
    g.walls[2][1] = UcSolid;
    g.walls[1][3] = UcCracked;
    uc_act(&g, 1, 0);
    assert(g.hp == 6 && g.bomb_count == 1 && g.kills == 1 && g.score == 10);
    assert(uc_marked(&g, g.player) && uc_blink_pinned(&g));
    assert(!uc_marked(&g, (UcPos){2, 1}) && uc_marked(&g, (UcPos){3, 3}));
    uc_act(&g, -1, 0);
    assert(g.turn == 1 && g.bomb_count == 1 && g.effects.kills == 1);
    UcGame linger = g;
    uc_act(&linger, 0, 0);
    assert(linger.hp == 4 && linger.room_hit && linger.effects.hurt);
    uc_act(&g, 0, -1);
    assert(g.hp == 6 && !g.walls[1][3] && g.bomb_count == 1 && g.bombs[0].x == 4);
    assert(g.enemies[2].hp == 3 && g.chain == 2 && g.score == 70);
    uc_act(&g, 0, 0);
    assert(g.hp == 6 && !g.bomb_count && g.chain == 3 && g.effects.chain_reaction);
    assert(g.scrap == 3 && g.kills == 3 && g.score == 130);
    uc_act(&g, 0, 0);
    assert(!g.chain && g.best_chain == 3 && !g.effects.kills);
}

static void support_bots(void) {
    UcGame g = room();
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){.type = UcSplitter, .pos = {3, 2}, .hp = 1, .key_carrier = true};
    uc_act(&g, 1, 0);
    assert(!uc_lift_locked(&g) && g.enemy_count == 2 && g.scrap == 1);
    for(int i = 0; i < g.enemy_count; ++i) {
        assert(g.enemies[i].type == UcSpark && g.enemies[i].summoned && !g.enemies[i].aiming);
    }
    uc_act(&g, 0, 0);
    assert(g.hp == 6 && uc_marked(&g, g.player));
    g.tool = UcBlast;
    assert(uc_use_power(&g, 0, 0));
    assert(g.effects.kills == 2 && g.scrap == 1 && g.score == 40);

    g = room();
    g.enemy_count = 3;
    g.enemies[0] = (UcEnemy){.type = UcCapacitor, .pos = {3, 2}, .hp = 1};
    g.enemies[1] = (UcEnemy){.type = UcScav, .pos = {2, 1}, .hp = 3};
    g.enemies[2] = (UcEnemy){.type = UcMortar, .pos = {8, 2}, .hp = 3};
    uc_act(&g, 1, 0);
    assert(g.enemies[1].charged && !g.enemies[2].charged && uc_marked(&g, g.player));
    uc_act(&g, 0, 0);
    assert(!g.enemies[1].charged && g.hp == 3);

    // A stationary key bot can box its protector into a dead end.
    g = room();
    g.enemy_count = 2;
    g.enemies[0] = (UcEnemy){.type = UcMortar, .pos = {3, 2}, .hp = 1, .key_carrier = true};
    g.enemies[1] = (UcEnemy){.type = UcWarden, .pos = {4, 2}, .hp = 2};
    g.walls[2][5] = g.walls[1][4] = g.walls[3][4] = UcSolid;
    assert(uc_warded(&g, &g.enemies[0]));
    uc_act(&g, 1, 0);
    assert(g.event == UcWard && g.enemies[0].hp == 1 && !uc_warded(&g, &g.enemies[0]));
    uc_act(&g, 1, 0);
    assert(!uc_lift_locked(&g) && g.scrap == 1);
    uc_act(&g, 0, 0);
    uc_act(&g, 0, -1);
    assert(!g.enemies[1].guard_spent && g.hp == 6);

    // All targets in a single pulse see the same shield, even if its
    // Warden dies first. Killing it does not depend on array order.
    for(int i = 0; i < 2; ++i) {
        g = room();
        g.enemy_count = 2;
        g.enemies[i] = (UcEnemy){.type = UcWarden, .pos = {3, 1}, .hp = 1};
        g.enemies[1 - i] = (UcEnemy){.type = UcScav, .pos = {3, 2}, .hp = 1};
        g.tool = UcBlast;
        assert(uc_use_power(&g, 0, 0));
        assert(!g.enemies[i].hp && g.enemies[1 - i].hp == 1);
    }
}

static void tool_upgrades(void) {
    UcGame g = room();
    g.phase = UcShop;
    g.scrap = 20;
    assert(uc_buy(&g, UcMod) && !uc_buy(&g, UcMod));
    assert(uc_buy(&g, UcOverkill) && !uc_buy(&g, UcOverkill));
    assert(uc_buy(&g, UcReactor) && !uc_buy(&g, UcReactor) && g.scrap == 11);
    assert(uc_buy(&g, UcPower) && !uc_buy(&g, UcPower) && g.power == 2);
    g.phase = UcWon;
    assert(!uc_can_take_core(&g, UcDrive));
    g.difficulty = UcGauntlet;
    g.cycle = 2;
    uc_take_core(&g, UcPlating);
    assert(uc_workshop_cycle(&g) == 3 && uc_buy(&g, UcPower));
    uc_descend(&g);
    assert(g.cycle == 3 && g.power == 3 && g.mod && g.reactor && g.overkill);

    g = room();
    g.reach = 5;
    g.mod = g.reactor = true;
    g.enemy_count = 2;
    g.enemies[0] = (UcEnemy){.type = UcMortar, .pos = {4, 2}, .hp = 1};
    g.enemies[1] = (UcEnemy){.type = UcMortar, .pos = {5, 2}, .hp = 2};
    g.walls[2][6] = UcCracked;
    assert(uc_bolt_passes(&g, &g.enemies[0], g.enemies[0].pos, 0));
    assert(uc_bolt_passes(&g, &g.enemies[1], g.enemies[1].pos, 1));
    UcGame pierce = g;
    pierce.enemies[0].type = UcWarden;
    assert(!uc_bolt_passes(&pierce, &pierce.enemies[1], pierce.enemies[1].pos, 0));
    assert(uc_bolt_passes(&pierce, &pierce.enemies[1], pierce.enemies[1].pos, 1));
    assert(uc_fire(&pierce, 1, 0) && !pierce.walls[2][6] && pierce.kills == 2);
    UcGame stopped = g;
    stopped.enemies[0].hp = 2;
    assert(!uc_bolt_passes(&stopped, &stopped.enemies[0], stopped.enemies[0].pos, 0));
    assert(uc_fire(&stopped, 1, 0));
    assert(stopped.enemies[0].hp == 1 && stopped.enemies[1].hp == 2);
    assert(uc_fire(&g, 1, 0));
    assert(!g.walls[2][6] && g.kills == 2 && g.score == 50 && !g.cooldown && g.turn == 1);

    g = room();
    g.mod = true;
    g.tool = UcBlast;
    g.enemy_count = 2;
    g.enemies[0] =
        (UcEnemy){.type = UcScav, .pos = {3, 2}, .hp = 2, .aiming = true, .target = {2, 2}};
    g.enemies[1] = (UcEnemy){.type = UcMortar, .pos = {4, 2}, .hp = 3};
    assert(uc_use_power(&g, 0, 0));
    assert(g.hp == 6 && g.enemies[0].pos.x == 4 && g.enemies[1].pos.x == 5);
    assert(!g.enemies[0].aiming && !g.enemies[1].aiming);

    g = room();
    g.mod = true;
    g.tool = UcBlink;
    g.reach = 5;
    g.enemy_count = 2;
    g.enemies[0] = (UcEnemy){.type = UcScav, .pos = {3, 2}, .hp = 2};
    g.enemies[1] = (UcEnemy){
        .type = UcCoil, .pos = {5, 2}, .hp = 6, .segments = {{4, 2}}, .segment_count = 1};
    UcGame reverse = g;
    reverse.enemies[1].pos.x = 4;
    reverse.enemies[1].segments[0].x = 5;
    assert(uc_use_power(&reverse, 1, 0) && reverse.enemies[1].hp == 2);
    assert(uc_use_power(&g, 1, 0));
    assert(g.player.x == 7 && g.kills == 1 && g.enemies[1].hp == 2);

    g = room();
    g.overkill = true;
    g.counter = 2;
    g.enemy_count = 2;
    g.enemies[0] =
        (UcEnemy){.type = UcScav, .pos = {3, 2}, .hp = 1, .aiming = true, .target = g.player};
    g.enemies[1] = (UcEnemy){.type = UcScav, .pos = {4, 2}, .hp = 2};
    uc_act(&g, 1, 0);
    assert(g.hp == 6 && g.chain == 2 && g.scrap == 2);
}

static void rematches(void) {
    UcGame g = furnace_room();
    g.cycle = 4;
    g.player = (UcPos){1, 3};
    g.enemies[0].recovery = 2;
    g.enemies[0].hp = 12;
    g.enemies[0].bank_size = 4;
    g.power = 99;
    uc_act(&g, 1, 0);
    assert(g.enemies[0].hp == 8 && g.enemies[0].belly && g.bomb_count == 1);
    assert(g.heat[3][2] == 2 && g.heat[3][3] == 2 && g.heat[2][3] == 2);
    assert(uc_marked(&g, (UcPos){2, 3}) && uc_marked(&g, (UcPos){3, 2}));
    uc_act(&g, 1, 0);
    assert(g.hp == 4 && !g.bomb_count && g.heat[3][2] == 1);
    uc_act(&g, -1, 0);
    assert(!g.heat[3][2] && g.hp == 4);

    g = room();
    g.cycle = 5;
    g.floor = UC_FLOORS;
    g.enemy_count = 1;
    g.enemies[0] = (UcEnemy){
        .type = UcSwitchboard, .pos = {3, 2}, .hp = 3, .bank_size = 1, .sweep = UcOpenFirst};
    uc_act(&g, 1, 0);
    assert(g.heat[2][3] == UC_LIVE_PAD && uc_marked(&g, (UcPos){3, 2}));
    g.enemies[0].sweep = UcOpenLast;
    g.enemies[0].surge_fuse = 0;
    g.player = (UcPos){5, 1};
    uc_act(&g, 1, 0);
    assert(!g.heat[2][3] && g.heat[1][6] == UC_LIVE_PAD);
    g.enemies[0].sweep = UcOpenFirst;
    g.enemies[0].surge_fuse = 0;
    g.player = (UcPos){5, 5};
    uc_act(&g, 1, 0);
    assert(!g.heat[1][6] && g.effects.core_down && !uc_lift_locked(&g));
}

static void cornered_furnace(void) {
    // The lift and a solid wall seal off the old head after a retreat.
    UcGame g = furnace_room();
    g.lift = (UcPos){0, 0};
    g.player = (UcPos){0, 1};
    g.walls[1][1] = g.walls[1][2] = UcSolid;
    g.enemies[0].pos = (UcPos){1, 0};
    g.enemies[0].segments[0] = (UcPos){2, 0};
    g.enemies[0].segments[1] = (UcPos){3, 0};
    uc_act(&g, 0, 0);
    assert(g.enemies[0].pos.x == 3 && g.enemies[0].pos.y == 1);
    assert(g.enemies[0].segments[0].x == 3 && g.enemies[0].segments[1].x == 2);
    assert(g.hp == 6 && !g.enemies[0].aiming);
}

static void report_scores(void) {
    for(int mode = 0; mode < UcDifficultyCount; mode++) {
        UcGame g = room();
        g.difficulty = mode;
        assert(*uc_rank(&g) == 'D');
        g.lift = (UcPos){2, 1};
        g.cycle = UC_WIN_CYCLE + 1;
        uc_act(&g, 0, -1);
        assert(g.clean_rooms == 1 && g.score == 150);
        g.score = (uint32_t[]){6000, 4600, 2000}[mode];
        assert(*uc_rank(&g) == 'S');
        --g.score;
        assert(*uc_rank(&g) == 'A');
    }
}

// Reproduce the captioned playtest from an unmodified Gauntlet start.
// The breach on turn 6 makes the vent dodge and first flank possible.
static void furnace_playtest(void) {
    UcGame g;
    uc_new_run_mode(&g, 544, UcBolt, UcGauntlet);
    static const UcPos keys[256] = {
        ['R'] = {1, 0}, ['L'] = {-1, 0}, ['U'] = {0, -1}, ['D'] = {0, 1}};
    const char* replay = "RDRLURRRDURRURDLURDRURRRRDD";
    for(int i = 0; replay[i]; ++i) {
        UcPos step = keys[(unsigned char)replay[i]];
        if(i == 5) assert(uc_cracked(&g, (UcPos){2, 4}));
        uc_act(&g, step.x, step.y);
        assert(g.turn == i + 1 && g.hp == 6);
        if(g.turn == 6) assert(!g.walls[4][2] && g.enemies[0].venting);
        if(g.turn == 9) assert(g.enemies[0].hp == 6 && g.bomb_count == 1);
        if(g.turn == 16) assert(uc_furnace_weak(&g.enemies[0], (UcPos){4, 1}));
        if(g.turn == 17) assert(g.enemies[0].hp == 3 && g.bomb_count == 1);
        if(g.turn == 19) assert(g.enemies[1].hp == 0 && g.kills == 1);
        if(g.turn == 23) assert(g.effects.core_down && !uc_lift_locked(&g));
    }
    assert(g.phase == UcWon && g.turn == 27 && g.clean_rooms == 1 && g.score == 260);
}

int main(void) {
    furnace_playtest();
    tool_upgrades();
    rematches();
    cornered_furnace();
    report_scores();
    breakable_cover();
    chain_reactions();
    support_bots();
    overtime_recharge();
    bolts();
    artillery_timing();
    artillery_impacts();
    pincers();
    snakes();
    furnace_vent();
    furnace_melee_clear();
    breaker_charges();
    breaker_plate();
    breaker_dents_and_aftershocks();
    switchboard();
    sweep_friendly_fire();
    powers();
    blink_timing();
    seeded_turns();
    room_openings();
    core_progression();
    security_carrier();
    mode_progression();
    laser_timing();
    laser_targets();
    laser_cover();
    alarm_courier();
    return 0;
}
