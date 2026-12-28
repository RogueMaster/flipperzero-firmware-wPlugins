// Host tests: ./test.sh builds this with the sanitizers and runs every part. "bench" times the drawing.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "bot.h"
#include "models.h"
#include "test_vectors.h"
#include "view.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
static Game g;

static void tap(int k) { // as the firmware sends it: press, short, release
    bot_tap(&g, k);
}
static void hold(int k, float s) {
    game_key(&g, k, KT_PRESS);
    for(float t = 0, r = 0; t < s; t += g.dt, r += g.dt) {
        for(int i = 0; i < K_COUNT && r > 0.15f;
            i++) // the firmware repeats every button that is down
            if(g.held >> i & 1) game_key(&g, i, KT_REPEAT);
        if(r > 0.15f) r = 0;
        game_tick(&g);
    }
    game_key(&g, k, KT_RELEASE);
}
static void ticks(int n) {
    while(n--)
        game_tick(&g);
}
static void no_traffic(void) {
    memset(g.npc, 0, sizeof(g.npc));
    g.raider_t = g.hauler_t = 1e9f;
    if(g.target == T_NPC) g.target = T_STATION;
}
static void fresh(uint32_t seed, int fps) { // just out of the bay, nobody about
    game_init(&g, seed);
    game_set_fps(&g, fps);
    g.has_save = true;
    tap(K_OK), assert(g.ui == UI_STATION);
    tap(K_OK), assert(g.ui == UI_FLY && g.target == T_STATION);
    no_traffic();
}
static void empty_space(void) {
    memset(g.rocks, 0, sizeof(g.rocks));
    g.pos = v3(5000, 0, 5000);
}
static void square(const Basis* b) {
    assert(
        fabsf(len(b->r) - 1) < 1e-3f && fabsf(len(b->u) - 1) < 1e-3f &&
        fabsf(len(b->f) - 1) < 1e-3f);
    assert(
        fabsf(dot(b->r, b->u)) < 1e-3f && fabsf(dot(b->u, b->f)) < 1e-3f &&
        fabsf(dot(b->f, b->r)) < 1e-3f);
    assert(dot(cross(b->u, b->f), b->r) > 0.99f);
}
static bool sane(V3 v) {
    return isfinite(v.x) && isfinite(v.y) && isfinite(v.z);
}
static void check_pilot(const Pilot* p) { // what must hold whatever has happened
    assert(
        p->credits >= 0 && p->sys < SYSTEM_COUNT && p->port < SYSTEM_COUNT &&
        (p->dest == NONE || p->dest < SYSTEM_COUNT));
    assert(cargo_used(p) <= cargo_cap(p) && p->fuel <= HULLS[p->ship].tank * 10);
    assert(
        p->hull > 0 && p->hull <= HULLS[p->ship].hull && p->missiles <= HULLS[p->ship].missiles);
    for(int i = 0; i < GOODS; i++)
        assert(p->cost[i] >= 0 && (p->cargo[i] || !p->cost[i]));
    uint8_t buf[SAVE_SIZE];
    static Pilot q;
    int n = pilot_save(p, buf);
    assert(n <= SAVE_SIZE && pilot_load(&q, buf, n));
}

// ---------------------------------------------------------------- the rules

static void test_rules(void) { // the same answers as the browser game
    for(int i = 0; i < COUNT(MARKET_V); i++) {
        Good m[GOODS];
        market_for(MARKET_V[i].sys, MARKET_V[i].day, m);
        for(int k = 0; k < GOODS; k++)
            assert(
                m[k].price == MARKET_V[i].price[k] && m[k].sell == MARKET_V[i].sell[k] &&
                m[k].stock == MARKET_V[i].stock[k]);
    }
    for(int i = 0; i < COUNT(NEWS_V); i++) {
        News n[NEWS_MAX];
        assert(news_for(NEWS_V[i].day, n) == NEWS_V[i].n);
        for(int k = 0; k < NEWS_V[i].n; k++) {
            int a, b;
            bool dear;
            news_text(n[k].kind, &a, &b, &dear);
            assert(
                n[k].sys == NEWS_V[i].sys[k] && a == NEWS_V[i].good[k] && n[k].days >= 1 &&
                n[k].days <= 3);
        }
    }
    for(int i = 0; i < COUNT(JOBS_V); i++) {
        Job j[OFFERS];
        offers_for(JOBS_V[i].sys, JOBS_V[i].day, j);
        for(int k = 0; k < OFFERS; k++) {
            assert(
                j[k].type == JOBS_V[i].m[k].type && j[k].pay == JOBS_V[i].m[k].pay &&
                j[k].count == JOBS_V[i].m[k].n);
            if(j[k].type != M_HUNT)
                assert(j[k].to == JOBS_V[i].m[k].to && j[k].to != JOBS_V[i].sys);
            if(j[k].type == M_DELIVER) assert(j[k].good == JOBS_V[i].m[k].good);
        }
    }
    int longest = 0;
    for(int i = 0; i < COUNT(ROUTE_V); i++) {
        uint8_t p[14];
        int n = route(ROUTE_V[i].from, ROUTE_V[i].to, ROUTE_V[i].range, p, 14);
        assert(n == ROUTE_V[i].n && p[0] == ROUTE_V[i].first);
        assert(n <= 14 && p[n - 1] == ROUTE_V[i].to);
    }
    for(int a = 0; a < SYSTEM_COUNT;
        a++) // with the first drive, everywhere can be reached from everywhere
        for(int b = 0; b < SYSTEM_COUNT; b++) {
            uint8_t p[14];
            int n = route(a, b, 7, p, 14);
            assert(n >= 0 && (a == b) == (n == 0));
            if(n > longest) longest = n;
            for(int k = 0, at = a; k < n; at = p[k++])
                assert(sys_dist(at, p[k]) <= 7);
        }
    assert(longest <= 14);
    // every system can be reached with the map's cursor
    uint64_t seen = 1;
    for(int pass = 0; pass < SYSTEM_COUNT; pass++)
        for(int s = 0; s < SYSTEM_COUNT; s++)
            if(seen >> s & 1)
                for(int k = K_UP; k <= K_LEFT; k++)
                    seen |= 1ull << map_step(s, k);
    assert(seen == ~0ull);
    printf("rules: sum %08lx\n", (unsigned long)bot_sum());
    printf(
        "rules: %d markets, %d job boards, %d routes match the browser game; longest course %d jumps\n",
        COUNT(MARKET_V),
        COUNT(JOBS_V),
        COUNT(ROUTE_V),
        longest);
}

static void test_shop(void) {
    Pilot p;
    Good m[GOODS];
    pilot_new(&p), check_pilot(&p);
    market_for(0, 0, m);
    assert(
        m[ALLOYS].price * 2 > 0 && buy(&p, m, PROVISIONS, 100) == 8 &&
        cargo_used(&p) == 8); // the hold is the limit
    assert(p.credits == 1000 - 8 * m[0].price && p.cost[0] == 8 * m[0].price);
    assert(
        sell(&p, m, PROVISIONS, 3) == 3 && p.cost[0] == 5 * m[0].price &&
        p.profit == 3 * (m[0].sell - m[0].price));
    assert(sell(&p, m, PROVISIONS, 99) == 5 && sell(&p, m, PROVISIONS, 1) == 0 && p.cost[0] == 0);
    p.credits = m[0].price * 2 + 1;
    assert(
        buy(&p, m, PROVISIONS, 9) == 2 && p.credits == 1 &&
        buy(&p, m, PROVISIONS, 1) == 0); // then the purse
    m[1].stock = 0, p.credits = 999;
    assert(buy(&p, m, WATER, 1) == 0); // then the shelf
    // fuel and repairs, in full and for what there is
    p.fuel = 100, p.credits = 1000;
    assert(
        refuel_cost(&p) == 60 && refuel(&p) && p.credits == 940 && p.fuel == 200 && !refuel(&p));
    p.fuel = 0, p.credits = 30;
    assert(refuel(&p) && p.fuel == 50 && p.credits == 0 && !refuel(&p));
    p.hull = 90, p.credits = 81;
    assert(repair_cost(&p) == 80 && repair(&p) && p.hull == 100 && p.credits == 1 && !repair(&p));
    p.missiles = 1, p.credits = 700;
    assert(buy_missile(&p) && !buy_missile(&p) && p.credits == 400 && p.missiles == 2);
    // upgrades and ships need the money and the place
    p.credits = 300000;
    assert(SYSTEMS[0].tech == 1 && !upgrade(&p, UP_CARGO) && !buy_ship(&p, HERON));
    int t3 = 0, t2 = 0;
    while(SYSTEMS[t3].tech != 3)
        t3++;
    while(SYSTEMS[t2].tech != 2)
        t2++;
    p.sys = t2;
    assert(
        upgrade(&p, UP_CARGO) && p.credits == 291000 && cargo_cap(&p) == 16 &&
        !upgrade(&p, UP_CARGO));
    p.sys = t3;
    assert(upgrade(&p, UP_CARGO) && cargo_cap(&p) == 32 && !upgrade(&p, UP_CARGO));
    int32_t was = p.credits;
    assert(
        buy_ship(&p, HERON) && p.credits == was - 75000 && cargo_cap(&p) == 112 && p.hull == 180);
    memset(p.cargo, 0, sizeof(p.cargo)), memset(p.cost, 0, sizeof(p.cost));
    p.cargo[ORE] = 30, was = p.credits = 190000;
    assert(!buy_ship(&p, SHRIKE)); // thirty tonnes will not go in twenty-four
    p.cargo[ORE] = 24;
    assert(buy_ship(&p, SHRIKE) && p.credits == was - (110000 - 52500));
    check_pilot(&p);
    // contracts: a delivery takes up the hold, three at most, each only once
    pilot_new(&p);
    int took = 0, paid;
    for(int day = 0; day < 9; day++) {
        Job j[OFFERS];
        offers_for(0, day, j);
        for(int i = 0; i < OFFERS; i++)
            if(job_accept(&p, &j[i])) took++, assert(!job_accept(&p, &j[i]));
        check_pilot(&p);
    }
    assert(took == JOBS);
    for(int i = 0; i < 9; i++)
        note_kill(&p);
    was = p.credits;
    int32_t due = 0, sum;
    for(int i = 0; i < JOBS; i++)
        due += p.jobs[i].pay;
    for(int s = 0; s < SYSTEM_COUNT; s++)
        p.sys = s, sum = jobs_pay(&p, &paid), assert((sum > 0) == (paid > 0));
    assert(p.credits == was + due && cargo_used(&p) == 0);
    // jumps burn fuel, turn the day, and are refused when too far or too dry
    pilot_new(&p);
    assert(!jump(&p, 0) && !jump(&p, NONE));
    int near = -1, far = -1;
    for(int i = 1; i < SYSTEM_COUNT; i++) {
        if(sys_dist(0, i) <= 7)
            near = i;
        else
            far = i;
    }
    assert(!jump(&p, far));
    p.fuel = 10, assert(!jump(&p, near)), p.fuel = 200, p.dest = near;
    assert(
        jump(&p, near) && p.sys == near && p.day == 1 && p.dest == NONE && (p.seen >> near & 1));
    assert(abs(200 - p.fuel - (int)(sys_dist(0, near) * 10)) <= 1);
    // a lost ship
    p.credits = 1000, p.cargo[ORE] = 3, p.cost[ORE] = 90, p.fuel = 4, p.port = 0;
    pilot_lost(&p), check_pilot(&p);
    assert(p.credits == 900 && !cargo_used(&p) && p.fuel == 100 && p.sys == 0 && p.docked);
    assert(
        !strcmp(combat_rank(0), "Greenhorn") && !strcmp(combat_rank(59), "Ace") &&
        !strcmp(combat_rank(9999), "Legend"));
    assert(
        !strcmp(trade_rank(-50), "Peddler") && !strcmp(trade_rank(2000), "Hawker") &&
        !strcmp(trade_rank(9999999), "Tycoon"));
}

static void test_save(void) {
    Pilot p, q;
    uint8_t b[SAVE_SIZE], c[SAVE_SIZE];
    pilot_new(&p);
    p.credits = 123456, p.profit = -77, p.seen = 0x8000000000000005ull, p.day = 300, p.kills = 41,
    p.dest = 9, p.docked = false;
    p.cargo[3] = 5, p.cost[3] = 220, p.taken[23] = 0xdeadbeef, p.up[2] = 3, p.autodock = true;
    Job j[OFFERS];
    offers_for(7, 3, j), p.jobs[1] = j[2];
    p.jobs[1].count = 2;
    int n = pilot_save(&p, b);
    assert(pilot_load(&q, b, n) && pilot_save(&q, c) == n && !memcmp(b, c, n));
    assert(
        q.credits == p.credits && q.profit == -77 && q.seen == p.seen &&
        q.taken[23] == 0xdeadbeef && q.jobs[1].pay == p.jobs[1].pay);
    // any single bit wrong, any length wrong: refused, and the pilot asked for is left alone
    for(int i = 0; i < n * 8; i++) {
        memcpy(c, b, n), c[i / 8] ^= 1 << (i % 8);
        q.credits = 5, assert(!pilot_load(&q, c, n) && q.credits == 5);
    }
    for(int i = 0; i < n; i++)
        assert(!pilot_load(&q, b, i));
    // good checksum, nonsense inside
    Pilot bad = p;
    bad.up[1] = 9, n = pilot_save(&bad, b), assert(!pilot_load(&q, b, n));
    bad = p, bad.ship = 7, n = pilot_save(&bad, b), assert(!pilot_load(&q, b, n));
    bad = p, bad.sys = 64, n = pilot_save(&bad, b), assert(!pilot_load(&q, b, n));
    bad = p, bad.cargo[1] = 200, n = pilot_save(&bad, b), assert(!pilot_load(&q, b, n));
    bad = p, bad.hull = 101, n = pilot_save(&bad, b), assert(!pilot_load(&q, b, n));
    srand(3);
    for(int i = 0; i < 20000; i++) {
        for(int k = 0; k < SAVE_SIZE; k++)
            c[k] = rand();
        if(i & 1) memcpy(c, "BWP\1", 4);
        assert(!pilot_load(&q, c, rand() % (SAVE_SIZE + 1)));
    }
}

// ---------------------------------------------------------------- the flying

static void test_steering(void) {
    for(int fps = 20; fps <= 40; fps += 10) {
        fresh(1, fps), empty_space();
        V3 r = g.b.r, u = g.b.u;
        hold(K_RIGHT, 0.5f);
        assert(dot(g.b.f, r) > 0.2f && fabsf(dot(g.b.f, u)) < 0.02f);
        assert(g.bank > 0.1f);
        fresh(1, fps), empty_space();
        hold(K_LEFT, 0.5f), assert(dot(g.b.f, r) < -0.2f);
        fresh(1, fps), empty_space();
        hold(K_UP, 0.5f), assert(dot(g.b.f, u) < -0.2f); // a stick: forward is down
        fresh(1, fps), empty_space(), g.opt |= OPT_INVERT;
        hold(K_UP, 0.5f), assert(dot(g.b.f, u) > 0.2f);
        // rolls level again after a mess of a turn, from upside down as well
        fresh(1, fps), empty_space();
        hold(K_UP, 3.4f), hold(K_RIGHT, 1), ticks(fps * 12);
        assert(fabsf(g.b.r.y) < 0.03f && g.b.u.y > 0);
        square(&g.b);
    }
    // the same flight covers the same ground at any frame rate
    V3 end[3];
    for(int i = 0; i < 3; i++) {
        fresh(1, FPS_CHOICE[i]), empty_space();
        hold(K_RIGHT, 1.0f), ticks(FPS_CHOICE[i] * 3);
        end[i] = sub(g.pos, v3(5000, 0, 5000));
    }
    assert(
        len(sub(end[0], end[2])) < 0.06f * len(end[0]) &&
        len(sub(end[1], end[2])) < 0.06f * len(end[0]));
}

static void test_buttons(void) {
    fresh(2, 20), empty_space();
    // Back and a direction is the throttle, and does not turn the ship or open the menu
    V3 f = g.b.f;
    game_key(&g, K_BACK, KT_PRESS), hold(K_UP, 1.2f);
    assert(g.thr == 1 && dot(f, g.b.f) > 0.9999f);
    hold(K_UP, 0.5f), assert(g.boost == false || g.power < POWER_MAX);
    hold(K_DOWN, 1.5f), assert(g.thr == 0);
    game_key(&g, K_BACK, KT_SHORT), game_key(&g, K_BACK, KT_RELEASE);
    assert(g.ui == UI_FLY);
    // Back and OK steps through what can be marked, and does not fire
    game_key(&g, K_BACK, KT_PRESS);
    tap(K_OK), assert(g.target == T_STATION); // nothing else out here
    npc_add(&g, N_HAULER, v3(5000, 0, 5400)), npc_add(&g, N_WARDEN, v3(5000, 90, 5400)),
        pod_add(&g, g.pos, v3(0, 0, 0), ORE);
    g.pods[0].pos = v3(5000, 0, 5900),
    g.rocks[3] = (Rock){.pos = {5000, 0, 5600}, .r = 9, .hp = 9, .axis = {0, 1, 0}};
    tap(K_OK), assert(g.target == T_NPC && g.target_i == 0);
    tap(K_OK), assert(g.target == T_NPC && g.target_i == 1);
    tap(K_OK), assert(g.target == T_POD && g.target_i == 0);
    tap(K_OK), assert(g.target == T_ROCK && g.target_i == 3);
    tap(K_OK), assert(g.target == T_STATION);
    ticks(3);
    for(int i = 0; i < MAX_BOLT; i++)
        assert(g.bolts[i].life <= 0);
    int had = g.p.missiles;
    tap(K_RIGHT), assert(g.p.missiles == had); // nothing marked to send it after
    tap(K_LEFT), assert(g.charge <= 0); // no course to jump on
    game_key(&g, K_BACK, KT_SHORT), game_key(&g, K_BACK, KT_RELEASE), assert(g.ui == UI_FLY);
    // Back alone pauses, Back again flies on and stays flying
    tap(K_BACK), assert(g.ui == UI_PAUSE);
    float t = g.t;
    ticks(5), assert(g.t == t);
    tap(K_BACK), assert(g.ui == UI_FLY);
    tap(K_BACK), assert(g.ui == UI_PAUSE);
    // a release that never comes lets go by itself
    fresh(2, 20), empty_space();
    game_key(&g, K_RIGHT, KT_PRESS), ticks(20), assert(!g.held);
    // but a long hold with the firmware's repeats does not
    f = g.b.f, hold(K_RIGHT, 2.0f), assert(dot(g.b.f, f) < 0);
}

static void test_screens(void) {
    Row r;
    // a first-time pilot sees the help, then the station
    game_init(&g, 1);
    tap(K_OK), assert(g.ui == UI_HELP);
    for(int i = 0; i < HELP_PAGES; i++)
        assert(g.ui == UI_HELP), tap(K_OK);
    assert(g.ui == UI_STATION && g.cursor == 0 && g.want_save);
    // into every page from the station and back to the same line
    int pages = 0, rows = screen_rows(&g);
    for(int i = 1; i < rows; i++) {
        g.cursor = i, g.p.credits = 0;
        tap(K_OK);
        if(g.quit) {
            g.quit = false;
            continue;
        }
        if(g.ui == UI_STATION) continue;
        pages++;
        tap(K_BACK), assert(g.ui == UI_STATION && g.cursor == i);
    }
    assert(pages == 10);
    // the market by its buttons, one at a time and held down
    g.p.credits = 1000, g.p.up[UP_CARGO] = 3, screen_open(&g, UI_MARKET);
    tap(K_RIGHT), assert(g.p.cargo[0] == 1), tap(K_LEFT), assert(g.p.cargo[0] == 0), tap(K_LEFT),
        assert(g.sfx & SFX_DENY);
    game_key(&g, K_RIGHT, KT_PRESS);
    for(int i = 0; i < 30; i++)
        game_key(&g, K_RIGHT, KT_REPEAT);
    game_key(&g, K_RIGHT, KT_RELEASE), assert(g.p.cargo[0] >= 24);
    tap(K_UP), assert(g.cursor == GOODS - 1), tap(K_DOWN), assert(g.cursor == 0);
    game_key(&g, K_UP, KT_PRESS), assert(g.cursor == GOODS - 1);
    for(int i = 0; i < 30; i++)
        game_key(&g, K_UP, KT_REPEAT);
    assert(g.cursor == 0), game_key(&g, K_UP, KT_RELEASE); // a held button stops at the end
    // a contract, and the course to it
    g.p.cargo[0] = 0, g.p.cost[0] = 0;
    tap(K_BACK), screen_open(&g, UI_OFFERS);
    while(g.offers[g.cursor].type == M_HUNT)
        tap(K_DOWN);
    int to = g.offers[g.cursor].to;
    tap(K_OK), assert(g.p.jobs[0].key), tap(K_OK), assert(!g.p.jobs[1].key);
    tap(K_BACK), screen_open(&g, UI_JOBS), tap(K_OK);
    assert(g.ui == UI_MAP && g.p.dest == to && g.sel == to && g.hops != NONE);
    tap(K_OK), assert(g.p.dest == NONE), tap(K_OK), assert(g.p.dest == to);
    for(int i = 0; i < 40; i++)
        tap(i % 4), assert(g.sel < SYSTEM_COUNT);
    tap(K_BACK), assert(g.ui == UI_STATION);
    // settings: every row both ways round, and a wipe needs two presses
    uint8_t opt = g.opt, fps = g.fps;
    screen_open(&g, UI_SETTINGS);
    int n = screen_rows(&g);
    for(int i = 0; i < n - 1; i++, tap(K_DOWN)) {
        char was[24];
        screen_row(&g, i, &r), strcpy(was, r.value);
        tap(K_RIGHT), screen_row(&g, i, &r), assert(strcmp(was, r.value) && g.want_opt);
        for(int k = 0; k < 3 && strcmp(was, r.value); k++)
            tap(K_LEFT), screen_row(&g, i, &r);
        assert(!strcmp(was, r.value));
    }
    assert(g.opt == opt && g.fps == fps && g.cursor == n - 1);
    tap(K_OK), assert(g.p.jobs[0].key && g.sure), tap(K_UP), assert(!g.sure), tap(K_DOWN),
        tap(K_OK), assert(g.p.jobs[0].key);
    tap(K_OK), assert(
                   g.ui == UI_TITLE && !g.p.jobs[0].key && g.p.credits == 1000 && g.want_save &&
                   !g.has_save);
    // buying a ship also needs two
    fresh(4, 30), dock(&g);
    while(SYSTEMS[g.p.sys].tech < 3)
        g.p.sys++;
    g.p.credits = 199999, dock(&g), screen_open(&g, UI_SHIPS), assert(g.cursor == WREN);
    tap(K_RIGHT), tap(K_OK), assert(g.p.ship == WREN), tap(K_OK), assert(g.p.ship == HERON);
    launch(&g), assert(g.hull == 180);
    // leaving in flight keeps the hull as it is
    g.hull = 41.5f, tap(K_BACK), g.cursor = screen_rows(&g) - 1, tap(K_OK),
    assert(g.quit && g.p.hull == 42 && !g.p.docked && g.want_save);
}

static void test_guns(void) {
    // a rock dead ahead breaks, a big one leaves two, a small one leaves ore, and the ore can be scooped
    fresh(3, 20), empty_space();
    g.thr = 0, ticks(80);
    g.rocks[4] = (Rock){.pos = mad(g.pos, g.b.f, 200), .axis = {0, 1, 0}, .r = 24, .hp = 30};
    hold(K_OK, 2.5f);
    int n = 0;
    for(int i = 0; i < MAX_ROCK; i++)
        n += g.rocks[i].r > 0 && g.rocks[i].r < 17;
    assert(g.rocks[4].r != 24 && n >= 2);
    empty_space(), g.power = 100;
    g.rocks[4] =
        (Rock){.pos = mad(g.pos, g.b.f, 150), .axis = {0, 1, 0}, .r = 12, .hp = 15, .rich = true};
    g.target = T_ROCK, g.target_i = 4;
    hold(K_OK, 1.5f), assert(g.target == T_POD);
    for(int t = 0; t < 20 * 60 && cargo_used(&g.p) < 3; t++) {
        for(int i = 0; i < MAX_ROCK; i++)
            g.rocks[i].r = 0;
        bot_hunt(&g), game_tick(&g);
    }
    assert(cargo_used(&g.p) == 3);
    // the guns run down if held for ever, and come back
    fresh(3, 20), empty_space();
    hold(K_OK, 20), assert(g.power < 15), ticks(140), assert(g.power == POWER_MAX);
    // every mark of laser does the damage it says
    for(int mark = 1; mark <= 3; mark++) {
        fresh(3, 30), empty_space(), g.p.up[UP_LASER] = mark, g.thr = 0, ticks(90);
        Npc* e = npc_add(&g, N_HAULER, mad(g.pos, g.b.f, 60));
        e->hull = e->hull0 = 500, e->shield = 0;
        game_key(&g, K_OK, KT_PRESS), game_tick(&g), game_key(&g, K_OK, KT_RELEASE);
        for(int i = 0; i < 12; i++)
            e->pos = mad(g.pos, g.b.f, 60), game_tick(&g);
        assert(fabsf(500 - e->hull - laser_damage(&g.p)) < 0.01f);
    }
    // shots at the lead point meet a ship flying straight across
    V3 v = v3(60, 0, 0), at = v3(0, 0, 220),
       aim = norm(lead_point(v3(0, 0, 0), v3(0, 0, 40), at, v, BOLT_SPEED));
    float d = 220;
    for(float t = 0; t < 2; t += 0.002f) {
        float now = len(sub(mul(mad(v3(0, 0, 40), aim, BOLT_SPEED), t), mad(at, v, t)));
        if(now < d) d = now;
    }
    assert(d < 9);
    // a missile finds what it was sent after, and one is gone from the rack
    int hits = 0;
    for(int i = 0; i < 20; i++) {
        fresh(i + 1, 30), empty_space();
        Npc* e = npc_add(&g, N_RAIDER, add(mad(g.pos, g.b.f, 320), v3(i * 8 - 80, 20, 0)));
        e->hull = 400, e->vel = v3(40, 0, 0), g.target = T_NPC, g.target_i = 0;
        game_key(&g, K_BACK, KT_PRESS), tap(K_RIGHT), game_key(&g, K_BACK, KT_RELEASE);
        assert(g.p.missiles == 1);
        ticks(150), hits += e->hull + e->shield < 400 + e->shield0 - 40;
    }
    printf("missiles: %d of 20 hit\n", hits);
    assert(hits >= 14);
}

static void test_law(void) {
    // shooting a hauler makes the pilot wanted: wardens turn, the bay is shut, and a jump clears it
    fresh(5, 30), empty_space();
    Npc* w = npc_add(&g, N_WARDEN, mad(g.pos, g.b.f, 300));
    Npc* h = npc_add(&g, N_HAULER, mad(g.pos, g.b.f, 200));
    ticks(30 * 5), assert(!g.wanted && g.shield == 60); // nobody minds until then
    npc_hit(&g, h - g.npc, 5, h->pos, AT_PILOT), assert(!g.wanted); // a stray shot is let go
    g.target = T_NPC, g.target_i = h - g.npc;
    npc_hit(&g, h - g.npc, 5, h->pos, AT_PILOT),
        assert(g.wanted && npc_hostile(&g, w) && !npc_hostile(&g, h));
    for(int i = 0; i < 30 * 60 && g.shield >= 60 && g.ui == UI_FLY; i++)
        game_tick(&g);
    assert(g.shield < 60);
    int credits = g.p.credits, kills = g.p.kills;
    npc_hit(&g, w - g.npc, 999, w->pos, AT_PILOT),
        assert(g.p.credits == credits && g.p.kills == kills); // no bounty on the law
    no_traffic(), g.pos = v3(0, -10, 110), basis_face(&g.b, v3(0, 0, -1)), g.vel = v3(0, 0, -30),
                  g.thr = 0.4f;
    ticks(60), assert(g.ui == UI_FLY);
    g.p.dest = 14, g.pos = v3(5000, 0, 5000), g.hull = 50;
    game_key(&g, K_BACK, KT_PRESS), tap(K_LEFT), game_key(&g, K_BACK, KT_RELEASE),
        assert(g.charge > 0);
    ticks(30 * 4), assert(
                       !g.wanted && g.p.sys == 14 && g.p.day == 1 && g.p.dest == NONE &&
                       g.p.hull == 50 && g.p.fuel < 200);
    // a raider's bounty is paid and counts towards a hunt
    no_traffic(),
        g.p.jobs[0] = (Job){.key = 9, .type = M_HUNT, .to = NONE, .count = 2, .pay = 680};
    npc_add(&g, N_RAIDER, v3(0, 0, 900)), npc_hit(&g, 0, 999, v3(0, 0, 900), AT_PILOT);
    assert(g.p.kills == kills + 1 && g.p.credits > credits && g.p.jobs[0].got == 1);
    // wardens and raiders fight each other without the pilot
    int won = 0;
    for(int i = 0; i < 10; i++) {
        fresh(i + 20, 30), empty_space(), g.pos = v3(0, 0, 1400), g.thr = 0;
        npc_add(&g, N_WARDEN, v3(0, 60, 500));
        Npc* e = npc_add(&g, N_RAIDER, v3(200, 60, 700));
        for(int t = 0; t < 30 * 120 && e->kind && g.npc[0].kind; t++)
            g.pos = v3(0, 0, 1400), g.hull = 100, game_tick(&g);
        won += !e->kind && g.npc[0].kind;
    }
    printf("wardens beat raiders %d times in 10\n", won);
    assert(won >= 6);
}

// Flown at from everywhere at full speed, no kind of station ever lets the ship in but by the bay.
static void test_station(void) {
    static const uint8_t KIND[6] = {0, 5, 6, 14, 3, 2};
    V3 out;
    int bumps = 0;
    for(int i = 0; i < 480; i++) {
        fresh(i + 1, 20);
        g.p.sys = KIND[i % 6];
        assert(SYSTEMS[g.p.sys].econ == i % 6);
        memset(g.rocks, 0, sizeof(g.rocks));
        float a = i * 0.7f, h = (i % 21 - 10) * 14.0f;
        g.pos = v3(sinf(a) * 240, h, cosf(a) * 240);
        basis_face(&g.b, norm(sub(v3((i % 7 - 3) * 20.0f, h * 0.6f, 0), g.pos)));
        g.thr = 1, g.vel = mul(g.b.f, 90);
        for(int t = 0; t < 120 && g.ui == UI_FLY; t++) {
            V3 was = g.pos;
            game_tick(&g);
            assert(len(sub(g.pos, was)) < 40);
            assert(station_depth(g.p.sys, g.pos, 0, &out) < 9);
            if(g.sfx & SFX_BUMP) bumps++, g.sfx = 0;
        }
        assert(
            g.ui < UI_PAGES || g.ui == UI_STATION); // now and then a slow one goes in by the bay
    }
    assert(bumps > 300);
    for(int s = 0; s < SYSTEM_COUNT; s++) // and the way in is clear at every one
        for(float z = 420; z > 96; z -= 4)
            assert(station_depth(s, v3(0, -10, z), 9, &out) == 0);
}

static void test_dock(void) {
    // by hand and by the computer, from all round, at each frame rate and in each ship
    float slowest = 0;
    for(int i = 0; i < 180; i++) {
        fresh(i + 1, FPS_CHOICE[i % 3]);
        g.p.sys = i % SYSTEM_COUNT, g.p.ship = i / 3 % 3, g.p.hull = HULLS[g.p.ship].hull,
        ship_ready(&g);
        memset(g.rocks, 0, sizeof(g.rocks));
        float a = i * 0.61f, r = 300 + i % 9 * 90;
        g.pos = v3(sinf(a) * r, (i % 11 - 5) * 40.0f, cosf(a) * r);
        basis_face(&g.b, rndv(&g));
        bool hand = i & 1;
        if(!hand) {
            g.p.autodock = true;
            tap(K_BACK), assert(g.ui == UI_PAUSE), tap(K_DOWN), tap(K_DOWN), tap(K_DOWN),
                tap(K_OK), assert(g.autodock);
        }
        int t = 0;
        for(; t < 120 * g.fps && g.ui != UI_STATION; t++) {
            if(hand) bot_dock(&g);
            game_tick(&g);
        }
        assert(g.ui == UI_STATION && g.p.docked && g.p.port == g.p.sys && g.want_save);
        assert(g.p.hull == HULLS[g.p.ship].hull); // without a scratch
        if(t * g.dt > slowest) slowest = t * g.dt;
    }
    printf("docking: 180 ways in, the slowest %.0f s\n", (double)slowest);
    // too fast is turned away, and touching the pad takes the helm back from the computer
    fresh(1, 30), g.pos = v3(0, -10, 200), basis_face(&g.b, v3(0, 0, -1)), g.vel = v3(0, 0, -88),
                  g.thr = 1;
    memset(g.rocks, 0, sizeof(g.rocks)), ticks(60), assert(g.ui != UI_STATION);
    fresh(1, 30), g.autodock = true, ticks(3), assert(g.autodock), hold(K_LEFT, 0.1f),
                  assert(!g.autodock);
    // haulers find their own way in and out
    int docked = 0;
    for(int s = 0; s < 24; s++) {
        fresh(s + 1, 20), g.p.sys = s, g.pos = v3(0, 900, 0), g.thr = 0;
        V3 out;
        float a = s * 0.8f;
        npc_add(&g, N_HAULER, v3(sinf(a) * 700, 60, cosf(a) * 700));
        for(int t = 0; t < 20 * 180 && g.npc[0].kind; t++) {
            g.pos = v3(0, 900, 0), game_tick(&g);
            if(g.npc[0].kind)
                assert(sane(g.npc[0].pos) && station_depth(s, g.npc[0].pos, 0, &out) < 22);
        }
        docked += !g.npc[0].kind;
    }
    printf("haulers: %d of 24 docked in three minutes\n", docked);
    assert(docked >= 22);
}

static void watch(void) { // called every tick of the long runs
    square(&g.b);
    for(int i = 0; i < MAX_NPC; i++)
        if(g.npc[i].kind)
            square(&g.npc[i].b), assert(sane(g.npc[i].pos) && len(g.npc[i].pos) < 9000);
    assert(sane(g.pos) && sane(g.vel) && len(g.vel) < 260);
    assert(
        g.hull <= HULLS[g.p.ship].hull && g.shield >= 0 && g.shield <= shield_max(&g.p) &&
        g.power >= 0);
    assert(cargo_used(&g.p) <= cargo_cap(&g.p) && g.p.credits >= 0);
}

// The autopilot fights and mines for minutes: raiders are beaten, now and then not, and nothing breaks.
static void test_play(void) {
    int kills = 0, lost = 0, scooped = 0;
    int32_t earned = 0;
    for(int seed = 1; seed <= 12; seed++) {
        fresh(seed * 77, FPS_CHOICE[seed % 3]);
        g.p.sys = seed * 5 % SYSTEM_COUNT, launch(&g), g.raider_t = 5;
        int ui = g.ui, used = 0;
        int32_t c0 = g.p.credits;
        for(int t = 0; t < 180 * g.fps; t++) {
            bot_hunt(&g);
            if(g.ui == UI_STATION) g.cursor = 0, tap(K_OK); // a new ship, straight out again
            game_tick(&g);
            if(g.ui == UI_LOST && ui == UI_FLY) lost++;
            ui = g.ui;
            if(cargo_used(&g.p) > used) scooped++;
            used = cargo_used(&g.p);
            watch();
        }
        kills += g.p.kills, earned += g.p.credits - c0;
    }
    printf(
        "fighting: 36 minutes, %d raiders, %d tonnes scooped, %ld cr, ship lost %d times\n",
        kills,
        scooped,
        (long)earned,
        lost);
    assert(kills > 15 && scooped > 30 && lost < kills);
}

// A whole career through the real rules: buy, launch, jump, fight off what comes, dock, sell, upgrade.
static void career(int seed, int minutes, int* jumps, int* lost) {
    float heron = 0, full = 0;
    fresh(seed, 20), dock(&g);
    Pilot* p = &g.p;
    float clock = 0;
    int ui = g.ui, wait = 0;
    while(clock < minutes * 60) {
        if(g.ui == UI_STATION) {
            for(int i = 0; i < GOODS; i++)
                sell(p, g.market, i, 255);
            refuel(p), repair(p);
            if(p->credits > 6500) buy_autodock(p);
            static const uint8_t WANT[8] = {
                UP_CARGO, UP_LASER, UP_SHIELD, UP_DRIVE, UP_CARGO, UP_LASER, UP_SHIELD, UP_DRIVE};
            for(int i = 0; i < 8; i++)
                if(p->credits > upgrade_cost(p, WANT[i]) + 1500) upgrade(p, WANT[i]);
            if(p->ship == WREN && p->credits > 80000) buy_ship(p, HERON);
            if(!heron && p->ship == HERON) heron = clock / 60;
            if(!full && p->up[0] + p->up[1] + p->up[2] + p->up[3] == 12) full = clock / 60;
            int to = -1, good = -1;
            float best = -1;
            for(int s = 0; s < SYSTEM_COUNT; s++) {
                if(jump_block(p, s)) continue;
                int gain, c = best_cargo(p, g.market, s, &gain), n = cargo_cap(p) - cargo_used(p);
                if(c >= 0 && n > g.market[c].stock) n = g.market[c].stock;
                if(c >= 0 && n > p->credits / g.market[c].price)
                    n = p->credits / g.market[c].price;
                float v = c < 0 ? 0 : (float)(gain * n);
                for(int k = 0; k < JOBS; k++)
                    if(p->jobs[k].key && p->jobs[k].to == s) v += p->jobs[k].pay;
                v -= SYSTEMS[s].sec == 0 ? 200 : 0;
                if(v > best) best = v, to = s, good = c;
            }
            for(int i = 0; i < OFFERS; i++)
                if(to >= 0 && (g.offers[i].to == to || g.offers[i].type == M_HUNT))
                    job_accept(p, &g.offers[i]);
            assert(to >= 0); // there is always somewhere to go
            if(good >= 0) buy(p, g.market, good, 255);
            p->dest = to;
            check_pilot(p);
            g.cursor = 0, tap(K_OK), assert(g.ui == UI_FLY);
            wait = 2 * g.fps;
        }
        if(g.ui == UI_FLY && !bot_fight(&g, 700)) {
            if(p->dest != NONE) {
                if(wait-- == 0) jump_start(&g), ++*jumps;
                if(wait < -4 * g.fps) wait = 0;
            } else if(p->autodock && !g.autodock && len(g.pos) < 500 && !g.wanted)
                bot_key(&g, K_BACK, false), g.held = 0, g.autodock = true;
            else if(!g.autodock)
                bot_dock(&g);
        }
        if(g.ui == UI_LOST && g.lost_t > 1.5f) tap(K_OK);
        game_tick(&g), clock += g.dt;
        if(g.ui == UI_LOST && ui == UI_FLY) ++*lost;
        ui = g.ui;
        watch();
    }
    printf(
        "  Heron after %.0f minutes, everything at Mk 3 after %.0f\n",
        (double)heron,
        (double)full);
}
static void test_career(void) {
    int jumps = 0, lost = 0, seen = 0, ships = 0;
    int32_t worth = 0;
    for(int seed = 1; seed <= 6; seed++) {
        career(seed * 31, 60, &jumps, &lost);
        for(int i = 0; i < SYSTEM_COUNT; i++)
            seen += g.p.seen >> i & 1;
        ships += g.p.ship != WREN;
        worth += g.p.profit;
        printf(
            "  pilot %d after an hour: %ld cr, profit %ld, %s, Mk %d%d%d%d, %d raiders, day %d\n",
            seed,
            (long)g.p.credits,
            (long)g.p.profit,
            HULLS[g.p.ship].name,
            g.p.up[0],
            g.p.up[1],
            g.p.up[2],
            g.p.up[3],
            g.p.kills,
            g.p.day);
    }
    printf(
        "careers: 6 hours, %d jumps, %d ships lost, %d systems seen, %d changed ship\n",
        jumps,
        lost,
        seen,
        ships);
    assert(jumps > 150 && worth > 20000 && lost < jumps / 8);
}

static void test_left_alone(
    void) { // a pilot who does nothing in lawless space is in trouble, but not at once
    int gone = 0, safe = 0;
    float first = 1e9f;
    for(int seed = 1; seed <= 20; seed++)
        for(int law = 0; law < 2; law++) {
            fresh(seed, 20), g.p.sys = law ? 0 : 17, launch(&g); // 0 is secure, 17 lawless
            assert(SYSTEMS[g.p.sys].sec == (law ? 3 : 0));
            for(int t = 0; t < 20 * 240 && g.ui == UI_FLY; t++)
                game_tick(&g);
            if(law)
                safe += g.ui == UI_FLY;
            else if(g.ui == UI_LOST) {
                gone++;
                if(g.t < first) first = g.t;
            }
        }
    printf(
        "left alone for four minutes: lost %d times in 20 in lawless space, the first after %.0f s; safe %d times in 20 in secure space\n",
        gone,
        (double)first,
        safe);
    assert(gone >= 10 && first > 30 && safe >= 16);
}

// Guard bytes round the picture, and any button at any time.
static void test_fuzz(void) {
    static uint8_t mem[FB_SIZE + 64], pages[FB_SIZE + 64];
    int faces = 0, uis = 0;
    for(int run = 0; run < 24; run++) {
        game_init(&g, run + 1);
        g.p.sys = run * 3 % SYSTEM_COUNT, g.p.credits = run & 1 ? 200000 : 1000,
        g.p.autodock = run & 2;
        srand(run);
        memset(mem, 0xa5, sizeof(mem)), memset(pages, 0xa5, sizeof(pages));
        for(int t = 0; t < 4000; t++) {
            if(rand() % 3 == 0) game_key(&g, rand() % 7, rand() % 5);
            if(rand() % 3 == 0) tap(rand() % 5);
            if(g.ui == UI_FLY && rand() % 400 == 0)
                g.pos = v3(rand() % 300 - 150, rand() % 300 - 150, rand() % 300 - 150);
            if(g.ui == UI_FLY && rand() % 500 == 0)
                g.pos = v3(0, -10, 92), basis_face(&g.b, v3(0, 0, -1)), g.vel = v3(0, 0, -20);
            if(rand() % 300 == 0) g.raider_t = 0;
            if(rand() % 500 == 0 && g.npc[0].kind)
                g.npc[0].pos = mad(g.pos, g.b.f, 5 + rand() % 20);
            game_tick(&g);
            uis |= 1 << g.ui;
            g.sfx = 0, g.quit = false;
            if(g.ui != UI_TITLE) check_pilot(&g.p);
            if(g.ui >= UI_PAGES) { // whatever a list says is ended properly and inside its rows
                char a[34], b[34], r[16];
                Row row;
                int n = screen_rows(&g);
                assert(g.cursor < (n ? n : 1));
                screen_head(&g, a, r), assert(strlen(r) < 16), screen_foot(&g, a, b),
                    assert(strlen(a) < 34 && strlen(b) < 34);
                for(int i = 0; i < n; i++)
                    screen_row(&g, i, &row),
                        assert(strlen(row.label) < 34 && strlen(row.value) < 20);
            }
            if(t % 3 == 0) {
                view_render(&g, mem + 32), view_pages(mem + 32, pages + 32, t & 1, t & 2);
                if(view_faces > faces) faces = view_faces;
            }
        }
        for(int i = 0; i < 32; i++)
            assert(
                mem[i] == 0xa5 && mem[FB_SIZE + 32 + i] == 0xa5 && pages[i] == 0xa5 &&
                pages[FB_SIZE + 32 + i] == 0xa5);
    }
    printf("fuzz: up to %d faces in a picture, screens seen %x\n", faces, uis);
    assert(uis == (1 << (UI_MAP + 1)) - 1);
}

static void test_pages(void) {
    uint8_t in[FB_SIZE], out[FB_SIZE];
    srand(5);
    for(int i = 0; i < FB_SIZE; i++)
        in[i] = rand();
    for(int mode = 0; mode < 4; mode++) {
        bool dark = mode & 1, flip = mode & 2;
        view_pages(in, out, dark, flip);
        for(int y = 0; y < SCR_H; y++)
            for(int x = 0; x < SCR_W; x++) {
                int a = flip ? 127 - x : x, b = flip ? 63 - y : y;
                assert(
                    (out[b / 8 * 128 + a] >> (b & 7) & 1) ==
                    ((in[y * 16 + x / 8] >> (x & 7) & 1) ^ dark));
            }
    }
}

static void test_models(void) { // the renderer's tables hold the biggest station whole
    int most_v = 0, most_f = 0;
    for(int s = 0; s < SYSTEM_COUNT; s++) {
        int p = station_parts(s), v = STATION.nv, f = STATION.nf;
        if(p & P_ARRAYS) v += ARRAYS.nv, f += ARRAYS.nf;
        if(p & P_TANKS) v += TANKS.nv, f += TANKS.nf;
        if(p & P_RING) v += RING.nv, f += RING.nf;
        if(p & P_CROWN) v += CROWN.nv, f += CROWN.nf;
        if(v > most_v) most_v = v;
        if(f > most_f) most_f = f;
    }
    assert(most_v <= 190);
    const Mesh* m[] = {
        &STATION,
        &ARRAYS,
        &TANKS,
        &CROWN,
        &RING,
        &RAIDER,
        &HAULER,
        &WARDEN,
        &SHIP_WREN,
        &SHIP_HERON,
        &SHIP_SHRIKE,
        &POD,
        &ROCK_A,
        &ROCK_B};
    for(int i = 0; i < COUNT(m); i++)
        for(int k = 0; k < m[i]->nf; k++) {
            assert(m[i]->f[k].n <= 6);
            for(int j = 0; j < m[i]->f[k].n; j++)
                assert(m[i]->f[k].v[j] < m[i]->nv);
        }
    // from all round, the faces that are queued fit as well
    static uint8_t fb[FB_SIZE];
    int seen = 0;
    static const uint8_t KIND[6] = {0, 5, 6, 14, 3, 2};
    fresh(1, 20);
    for(int i = 0; i < 4000; i++) {
        g.p.sys = KIND[i % 6], g.ring = i * 0.1f;
        float a = i * 0.137f, r = 150 + i % 5 * 60;
        g.pos = v3(sinf(a) * r, (i % 13 - 6) * 30.0f, cosf(a) * r),
        basis_face(&g.b, norm(mul(g.pos, -1)));
        view_render(&g, fb);
        if(view_queued > seen) seen = view_queued;
    }
    printf("stations: up to %d points, %d faces, %d of them queued\n", most_v, most_f, seen);
    assert(seen < 150);
}

static double now_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}
static void bench(void) {
    static uint8_t fb[FB_SIZE], pages[FB_SIZE];
    double r = 0, worst = 0, tk = 0, p = 0;
    int n = 0;
    fresh(9, 20), g.raider_t = 5;
    for(int t = 0; t < 20 * 240; t++) {
        bot_hunt(&g);
        double a = now_us();
        game_tick(&g);
        double b = now_us();
        view_render(&g, fb);
        double c = now_us();
        view_pages(fb, pages, true, false);
        double d = now_us();
        tk += b - a, r += c - b, p += d - c, n++;
        if(c - b > worst && c - b < 200) worst = c - b;
    }
    printf(
        "play: tick %.2f us, render %.2f us (worst %.1f), pages %.2f us\n",
        tk / n,
        r / n,
        worst,
        p / n);
    static const uint8_t KIND[6] = {0, 5, 6, 14, 3, 2};
    for(int k = 0; k < 6; k++) {
        r = 0, n = 0, g.ui = UI_FLY, g.p.sys = KIND[k];
        for(int t = 0; t < 4000; t++) {
            float a = t * 0.01f;
            g.pos = v3(sinf(a) * 150, 45, cosf(a) * 150),
            basis_face(&g.b, norm(sub(v3(0, 30, 0), g.pos)));
            double b = now_us();
            view_render(&g, fb);
            r += now_us() - b, n++;
        }
        printf("%s station filling the window: render %.2f us\n", ECON_NAME[k], r / n);
    }
}

static const struct {
    const char* name;
    void (*run)(void);
} PART[] = {
    {"rules", test_rules},
    {"shop", test_shop},
    {"save", test_save},
    {"models", test_models},
    {"pages", test_pages},
    {"steering", test_steering},
    {"buttons", test_buttons},
    {"screens", test_screens},
    {"guns", test_guns},
    {"law", test_law},
    {"station", test_station},
    {"dock", test_dock},
    {"play", test_play},
    {"career", test_career},
    {"alone", test_left_alone},
    {"fuzz", test_fuzz}};

int main(int argc, char** argv) {
    if(argc < 2) return 2;
    if(!strcmp(argv[1], "bench")) return bench(), 0;
    for(int i = 0; i < COUNT(PART); i++) {
        if(!strcmp(argv[1], "list")) puts(PART[i].name);
        if(!strcmp(argv[1], PART[i].name)) return PART[i].run(), 0;
    }
    return strcmp(argv[1], "list") != 0;
}
