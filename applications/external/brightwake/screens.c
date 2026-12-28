// What the pages say and do. How they look is in ui.c (lists, in the Flipper's fonts) and view.c (the map and
// the shipyard, which have pictures in them).
#include "flight.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

const char* const HELP[HELP_PAGES][7] = {
    {"Flying",
     "Pad: steer",
     "OK: fire",
     "Back+Up/Down: throttle",
     "Back+OK: next target",
     "Back+Right: missile",
     "Back+Left: jump"},
    {"Making a living",
     "Buy goods where they are",
     "made, sell where they are",
     "wanted. The map shows the",
     "best cargo for each system.",
     "Contracts, bounties and ore",
     "pay as well."},
    {"Jumping",
     "Pick a system on the map",
     "to set a course, then use",
     "Back+Left in flight. Fuel",
     "is six credits a light year.",
     "Long courses take several",
     "jumps."},
    {"Docking",
     "Mark the station and fly to",
     "the lit bay on its long arm.",
     "Slow to under 50 and go",
     "straight in. A docking",
     "computer does it for you.",
     ""},
    {"Trouble",
     "Hold full throttle to boost;",
     "it drains the guns. Shields",
     "mend if left alone. Lose the",
     "ship and you are back at the",
     "last port, cargo gone, a",
     "tenth of your credits spent."}};

enum {
    S_LAUNCH,
    S_MARKET,
    S_OFFERS,
    S_JOBS,
    S_FUEL,
    S_REPAIR,
    S_MISSILE,
    S_OUTFIT,
    S_SHIPS,
    S_MAP,
    S_NEWS,
    S_PILOT,
    S_SETTINGS,
    S_HELP,
    S_QUIT,
    S_ROWS
};
enum {
    P_RESUME,
    P_JUMP,
    P_MAP,
    P_DOCK,
    P_JOBS,
    P_PILOT,
    P_SETTINGS,
    P_HELP,
    P_QUIT,
    P_ROWS
};
enum {
    O_PAD,
    O_AUTOFIRE,
    O_ASSIST,
    O_SOUND,
    O_VIBRO,
    O_SKY,
    O_LIGHT,
    O_FPS,
    O_NEW,
    O_ROWS
};
static const uint8_t OPT_OF[O_FPS] =
    {OPT_INVERT, OPT_AUTOFIRE, OPT_ASSIST, OPT_SOUND, OPT_VIBRO, OPT_PAPER, OPT_LIGHT};

static const Job* job_at(const Game* g, int i) { // the i-th contract held
    for(int k = 0; k < JOBS; k++)
        if(g->p.jobs[k].key && i-- == 0) return &g->p.jobs[k];
    return NULL;
}
static int job_count(const Game* g) {
    int n = 0;
    while(job_at(g, n))
        n++;
    return n;
}

int screen_rows(const Game* g) {
    switch(g->ui) {
    case UI_STATION:
        return S_ROWS;
    case UI_PAUSE:
        return P_ROWS;
    case UI_MARKET:
        return GOODS;
    case UI_OFFERS:
        return OFFERS;
    case UI_JOBS:
        return job_count(g);
    case UI_OUTFIT:
        return UP_COUNT + 1;
    case UI_SHIPS:
        return HULL_COUNT;
    case UI_NEWS:
        return g->news_n;
    case UI_PILOT:
        return 11;
    case UI_SETTINGS:
        return O_ROWS;
    }
    return 0;
}

#define LABEL(...) snprintf(r->label, sizeof(r->label), __VA_ARGS__)
#define VALUE(...) snprintf(r->value, sizeof(r->value), __VA_ARGS__)

static void station_row(const Game* g, int i, Row* r) {
    static const char* const NAME[S_ROWS] = {
        "Launch",
        "Market",
        "Contracts",
        "My contracts",
        "Refuel",
        "Repair",
        "Buy missile",
        "Outfitting",
        "Shipyard",
        "Star map",
        "News",
        "Pilot",
        "Settings",
        "Help",
        "Save and leave"};
    const Pilot* p = &g->p;
    LABEL("%s", NAME[i]);
    int n = 0;
    switch(i) {
    case S_LAUNCH:
        if(p->dest != NONE) VALUE("to %s", SYSTEMS[p->dest].name);
        break;
    case S_MARKET:
        VALUE("%d of %d t", cargo_used(p), cargo_cap(p));
        break;
    case S_OFFERS:
        for(int k = 0; k < OFFERS; k++)
            n += !job_taken(p, g->offers[k].key);
        VALUE("%d", n);
        break;
    case S_JOBS:
        VALUE("%d of %d", job_count(g), JOBS);
        break;
    case S_FUEL:
        if((n = refuel_cost(p)))
            VALUE("%d cr", n);
        else
            VALUE("Full");
        break;
    case S_REPAIR:
        if((n = repair_cost(p)))
            VALUE("%d cr", n);
        else
            VALUE("Sound");
        break;
    case S_MISSILE:
        if(p->missiles < HULLS[p->ship].missiles)
            VALUE("%d cr", MISSILE_PRICE);
        else
            VALUE("%d aboard", p->missiles);
        break;
    case S_SHIPS:
        VALUE("%s", HULLS[p->ship].name);
        break;
    }
}

static void pilot_row(const Game* g, int i, Row* r) {
    static const char* const NAME[] = {
        "Credits",
        "Trader",
        "Fighter",
        "Profit",
        "Raiders",
        "Ship",
        "Hull",
        "Fuel",
        "Hold",
        "Systems seen",
        "Day"};
    const Pilot* p = &g->p;
    const Hull* h = &HULLS[p->ship];
    int seen = 0;
    LABEL("%s", NAME[i]);
    for(int k = 0; k < SYSTEM_COUNT; k++)
        seen += p->seen >> k & 1;
    if(i == 0) VALUE("%ld", (long)p->credits);
    if(i == 1) VALUE("%s", trade_rank(p->profit));
    if(i == 2) VALUE("%s", combat_rank(p->kills));
    if(i == 3) VALUE("%ld", (long)p->profit);
    if(i == 4) VALUE("%u", p->kills);
    if(i == 5) VALUE("%s", h->name);
    if(i == 6) VALUE("%d of %d", p->docked ? p->hull : (int)(g->hull + 0.99f), h->hull);
    if(i == 7) VALUE("%d.%d of %d ly", p->fuel / 10, p->fuel % 10, h->tank);
    if(i == 8) VALUE("%d of %d t", cargo_used(p), cargo_cap(p));
    if(i == 9) VALUE("%d of %d", seen, SYSTEM_COUNT);
    if(i == 10) VALUE("%u", p->day);
}

static void job_row(const Job* j, Row* r) {
    if(j->type == M_HUNT)
        LABEL("Hunt %d raiders", j->count);
    else
        LABEL("%s to %s", j->type == M_DELIVER ? "Cargo" : "Data", SYSTEMS[j->to].name);
    VALUE("%u", j->pay);
}

void screen_row(const Game* g, int i, Row* r) {
    const Pilot* p = &g->p;
    r->label[0] = r->value[0] = 0;
    if(g->ui == UI_STATION) station_row(g, i, r);
    if(g->ui == UI_PILOT) pilot_row(g, i, r);
    if(g->ui == UI_PAUSE) {
        static const char* const NAME[P_ROWS] = {
            "Fly on",
            "Jump",
            "Star map",
            "Dock for me",
            "My contracts",
            "Pilot",
            "Settings",
            "Help",
            "Save and leave"};
        LABEL("%s", i == P_JUMP && g->charge > 0 ? "Call off jump" : NAME[i]);
        if(i == P_JUMP) VALUE("%s", p->dest == NONE ? "No course" : SYSTEMS[p->dest].name);
        if(i == P_DOCK) VALUE("%s", !p->autodock ? "Not fitted" : g->autodock ? "On" : "");
        if(i == P_JOBS) VALUE("%d of %d", job_count(g), JOBS);
    }
    if(g->ui == UI_MARKET) {
        const Good* m = &g->market[i];
        LABEL("%s", GOOD_NAME[i]);
        char stock[8] = "-", held[8] = "-";
        if(m->stock) snprintf(stock, sizeof(stock), "%d", m->stock);
        if(p->cargo[i]) snprintf(held, sizeof(held), "%d", p->cargo[i]);
        VALUE("%u\t%s\t%s", m->price, stock, held);
    }
    if(g->ui == UI_OFFERS) {
        job_row(&g->offers[i], r);
        if(job_taken(p, g->offers[i].key)) VALUE("Taken");
    }
    if(g->ui == UI_JOBS) {
        const Job* j = job_at(g, i);
        if(j) job_row(j, r);
        if(j && j->type == M_HUNT) VALUE("%d of %d", j->got, j->count);
    }
    if(g->ui == UI_OUTFIT) {
        if(i < UP_COUNT) {
            LABEL("%s Mk %d", UP_NAME[i], p->up[i]);
            if(p->up[i] < 3)
                VALUE("%d", upgrade_cost(p, i));
            else
                VALUE("Best");
        } else {
            LABEL("Docking computer");
            if(p->autodock)
                VALUE("Fitted");
            else
                VALUE("%d", AUTODOCK_PRICE);
        }
    }
    if(g->ui == UI_NEWS) {
        int a, b;
        bool dear;
        LABEL("%s", news_text(g->news[i].kind, &a, &b, &dear));
        VALUE("%s", SYSTEMS[g->news[i].sys].name);
    }
    if(g->ui == UI_SETTINGS) {
        static const char* const NAME[O_ROWS] = {
            "Pad up",
            "Auto fire",
            "Aim assist",
            "Sound",
            "Vibration",
            "Sky",
            "Backlight",
            "Pictures a second",
            "New pilot"};
        LABEL("%s", NAME[i]);
        bool on = i < O_FPS && (g->opt & OPT_OF[i]);
        if(i == O_PAD)
            VALUE("%s", on ? "Climb" : "Dive");
        else if(i == O_SKY)
            VALUE("%s", on ? "Light" : "Dark");
        else if(i == O_LIGHT)
            VALUE("%s", on ? "Always" : "Auto");
        else if(i == O_FPS)
            VALUE("%d", g->fps);
        else if(i == O_NEW)
            VALUE("%s", g->sure ? "OK to wipe" : "");
        else
            VALUE("%s", on ? "On" : "Off");
    }
}

void screen_head(const Game* g, char* title, char* right) {
    const Pilot* p = &g->p;
    const System* s = &SYSTEMS[p->sys];
    title[0] = right[0] = 0;
    const char* t = "";
    switch(g->ui) {
    case UI_STATION:
        snprintf(title, 34, "%s %s", s->name, STATION_WORD[s->word]);
        return;
    case UI_PAUSE:
        t = s->name;
        snprintf(right, 16, "%s", SEC_NAME[s->sec]);
        break;
    case UI_MARKET:
        t = "Market";
        snprintf(right, 16, "Cost\tQty\tHeld");
        break;
    case UI_OFFERS:
        t = "Contracts";
        snprintf(right, 16, "%d of %d held", job_count(g), JOBS);
        break;
    case UI_JOBS:
        t = "My contracts";
        break;
    case UI_OUTFIT:
        t = "Outfitting";
        snprintf(right, 16, "%ld cr", (long)p->credits);
        break;
    case UI_NEWS:
        t = "News";
        snprintf(right, 16, "Day %u", p->day);
        break;
    case UI_PILOT:
        t = "Pilot";
        break;
    case UI_SETTINGS:
        t = "Settings";
        break;
    case UI_HELP:
        t = HELP[g->help][0];
        snprintf(right, 16, "%d of %d", g->help + 1, HELP_PAGES);
        break;
    }
    snprintf(title, 34, "%s", t);
}

static void job_foot(const Game* g, const Job* j, char* a, char* b) {
    const Pilot* p = &g->p;
    if(j->type == M_HUNT) {
        snprintf(a, 34, "Destroy %d raiders", j->count);
        snprintf(b, 34, "Then dock at any station");
        return;
    }
    if(j->type == M_DELIVER)
        snprintf(a, 34, "%d t of %s", j->count, GOOD_NAME[j->good]);
    else
        snprintf(a, 34, "Sealed data, no hold space");
    float d = sys_dist(p->sys, j->to);
    snprintf(
        b,
        34,
        "%d.%d ly, %s, %s",
        (int)d,
        (int)(d * 10) % 10,
        ECON_NAME[SYSTEMS[j->to].econ],
        SEC_NAME[SYSTEMS[j->to].sec]);
}

int screen_foot(const Game* g, char* a, char* b) {
    const Pilot* p = &g->p;
    int i = g->cursor;
    a[0] = b[0] = 0;
    switch(g->ui) {
    case UI_STATION:
        snprintf(
            a,
            34,
            "%ld cr   %s T%d",
            (long)p->credits,
            ECON_NAME[SYSTEMS[p->sys].econ],
            SYSTEMS[p->sys].tech);
        return 1;
    case UI_MARKET: {
        int at = snprintf(a, 34, "Sells %u", g->market[i].sell);
        if(p->dest != NONE && p->dest != p->sys) {
            Good there[GOODS];
            market_for(p->dest, p->day + 1, there);
            snprintf(a + at, 34 - at, ", %s %u", SYSTEMS[p->dest].name, there[i].sell);
        } else if(p->cargo[i])
            snprintf(a + at, 34 - at, ", you paid %ld", (long)(p->cost[i] / p->cargo[i]));
        snprintf(b, 34, "%ld cr   Hold %d of %d", (long)p->credits, cargo_used(p), cargo_cap(p));
        return 2;
    }
    case UI_OFFERS:
        job_foot(g, &g->offers[i], a, b);
        return 2;
    case UI_JOBS:
        if(job_at(g, i))
            job_foot(g, job_at(g, i), a, b);
        else
            snprintf(a, 34, "None held. Stations post five"),
                snprintf(b, 34, "new ones every day.");
        return 2;
    case UI_OUTFIT: {
        if(i == UP_COUNT) {
            snprintf(a, 34, "Flies you into the bay");
            snprintf(
                b,
                34,
                "%s",
                p->autodock                 ? "Fitted" :
                p->credits < AUTODOCK_PRICE ? "Too costly" :
                                              "OK fits it");
            return 2;
        }
        Pilot n = *p;
        if(n.up[i] < 3) n.up[i]++;
        if(i == UP_CARGO) snprintf(a, 34, "Hold %d t, next %d t", cargo_cap(p), cargo_cap(&n));
        if(i == UP_DRIVE)
            snprintf(a, 34, "Jumps %d ly, next %d ly", (int)jump_range(p), (int)jump_range(&n));
        if(i == UP_SHIELD) snprintf(a, 34, "Shield %d, next %d", shield_max(p), shield_max(&n));
        if(i == UP_LASER) snprintf(a, 34, "Damage %d, next %d", laser_damage(p), laser_damage(&n));
        if(p->up[i] == 3) *strchr(a, ',') = 0;
        const char* why = upgrade_block(p, i);
        snprintf(b, 34, "%s", why ? why : "OK fits it");
        return 2;
    }
    case UI_NEWS: {
        int x, y;
        bool dear;
        news_text(g->news[i].kind, &x, &y, &dear);
        if(y < 0)
            snprintf(a, 34, "%s: prices %s", GOOD_NAME[x], dear ? "high" : "low");
        else
            snprintf(a, 34, "%s, %s %s", GOOD_NAME[x], GOOD_NAME[y], dear ? "high" : "low");
        float d = sys_dist(p->sys, g->news[i].sys);
        int days = g->news[i].days;
        snprintf(
            b,
            34,
            "%d.%d ly, %s",
            (int)d,
            (int)(d * 10) % 10,
            days == 1 ? "last day" :
            days == 2 ? "2 days left" :
                        "3 days left");
        return 2;
    }
    }
    return 0;
}

// ---------------------------------------------------------------- the map

int map_step(int from, int key) {
    float dx = (float)((key == K_RIGHT) - (key == K_LEFT)),
          dy = (float)((key == K_UP) - (key == K_DOWN));
    int best = from;
    float bd = 1e9f;
    for(int i = 0; i < SYSTEM_COUNT; i++) {
        float x = SYSTEMS[i].x - SYSTEMS[from].x, y = SYSTEMS[i].y - SYSTEMS[from].y;
        float on = x * dx + y * dy, off = fabsf(x * dy) + fabsf(y * dx);
        if(on <= 0 || off > on * 1.5f) continue;
        float d = on + off * 1.6f;
        if(d < bd) bd = d, best = i;
    }
    return best;
}

void map_pick(Game* g, int sys) {
    g->sel = sys;
    int n = route(g->p.sys, sys, jump_range(&g->p), g->path, sizeof(g->path));
    g->hops = n < 0 ? NONE : n;
    g->tip = NONE, g->tip_gain = 0;
    if(g->p.docked && sys != g->p.sys) {
        int gain, good = best_cargo(&g->p, g->market, sys, &gain);
        if(good >= 0) g->tip = good, g->tip_gain = gain;
    }
}

// ---------------------------------------------------------------- buttons

static bool is_root(int ui) {
    return ui == UI_STATION || ui == UI_PAUSE;
}
void screen_open(Game* g, int ui) {
    if(is_root(g->ui)) g->root_cursor = g->cursor;
    g->cursor = is_root(ui) && g->ui >= UI_PAGES ? g->root_cursor : 0;
    if(ui == UI_SHIPS) g->cursor = g->p.ship;
    g->ui = ui;
    g->sure = false, g->repeats = 0;
    if(ui == UI_HELP) g->help = 0;
    if(ui == UI_MAP) map_pick(g, g->p.dest != NONE ? g->p.dest : g->p.sys);
}

static void ok(Game* g, const char* what) {
    say(g, "%s", what);
    g->sfx |= SFX_COIN;
}
static void deny(Game* g, const char* why) {
    say(g, "%s", why);
    g->sfx |= SFX_DENY;
}

static void leave(Game* g) {
    if(!g->p.docked) ship_store(g);
    g->want_save = g->quit = true;
}

static void station_ok(Game* g) {
    static const uint8_t PAGE[S_ROWS] = {
        [S_MARKET] = UI_MARKET,
        [S_OFFERS] = UI_OFFERS,
        [S_JOBS] = UI_JOBS,
        [S_OUTFIT] = UI_OUTFIT,
        [S_SHIPS] = UI_SHIPS,
        [S_MAP] = UI_MAP,
        [S_NEWS] = UI_NEWS,
        [S_PILOT] = UI_PILOT,
        [S_SETTINGS] = UI_SETTINGS,
        [S_HELP] = UI_HELP};
    Pilot* p = &g->p;
    int i = g->cursor;
    if(PAGE[i]) {
        screen_open(g, PAGE[i]);
        g->sfx |= SFX_MENU;
    }
    if(i == S_LAUNCH) launch(g), g->want_save = true;
    if(i == S_QUIT) leave(g);
    if(i == S_FUEL) {
        if(!refuel_cost(p))
            deny(g, "The tank is full");
        else if(!refuel(p))
            deny(g, "No credits left");
        else
            ok(g, refuel_cost(p) ? "All you could pay for" : "Tank filled");
    }
    if(i == S_REPAIR) {
        if(!repair_cost(p))
            deny(g, "The hull is sound");
        else if(!repair(p))
            deny(g, "Too costly");
        else
            ok(g, repair_cost(p) ? "All you could pay for" : "Hull made good");
    }
    if(i == S_MISSILE) {
        if(p->missiles >= HULLS[p->ship].missiles)
            deny(g, "The racks are full");
        else if(!buy_missile(p))
            deny(g, "Too costly");
        else
            ok(g, "Missile loaded");
    }
}

static void pause_ok(Game* g) {
    static const uint8_t PAGE[P_ROWS] = {
        [P_MAP] = UI_MAP,
        [P_JOBS] = UI_JOBS,
        [P_PILOT] = UI_PILOT,
        [P_SETTINGS] = UI_SETTINGS,
        [P_HELP] = UI_HELP};
    int i = g->cursor;
    g->sfx |= SFX_MENU;
    if(PAGE[i]) screen_open(g, PAGE[i]);
    if(i == P_RESUME) g->ui = UI_FLY;
    if(i == P_JUMP) g->ui = UI_FLY, jump_start(g);
    if(i == P_DOCK) {
        if(!g->p.autodock)
            deny(g, "Sold in Outfitting");
        else if(g->wanted)
            deny(g, "Refused: you are wanted");
        else
            g->autodock = !g->autodock, g->autofinal = false, g->ui = UI_FLY,
            say(g, g->autodock ? "DOCKING COMPUTER ON" : "YOU HAVE THE HELM");
    }
    if(i == P_QUIT) leave(g);
}

static void trade(Game* g, int dir) {
    int i = g->cursor, n = g->repeats > 8 ? 5 : 1;
    int moved = dir > 0 ? buy(&g->p, g->market, i, n) : sell(&g->p, g->market, i, n);
    if(moved) {
        g->sfx |= SFX_COIN;
        g->msg_t = 0;
        return;
    }
    if(g->repeats) return;
    if(dir < 0)
        deny(g, "None aboard to sell");
    else if(!g->market[i].stock)
        deny(g, "None for sale here");
    else if(cargo_used(&g->p) >= cargo_cap(&g->p))
        deny(g, "The hold is full");
    else
        deny(g, "Too costly");
}

static void setting(Game* g, int dir) {
    int i = g->cursor;
    g->sfx |= SFX_MENU;
    if(i == O_NEW) return;
    g->want_opt = true;
    if(i < O_FPS) {
        g->opt ^= OPT_OF[i];
        return;
    }
    int k = 0;
    while(k < 2 && FPS_CHOICE[k] != g->fps)
        k++;
    game_set_fps(g, FPS_CHOICE[(k + dir + 3) % 3]);
}

static void new_pilot(Game* g) {
    if(!g->sure) {
        g->sure = true;
        return;
    }
    uint8_t opt = g->opt, fps = g->fps;
    game_init(g, g->rng);
    g->opt = opt;
    game_set_fps(g, fps);
    g->want_save = true;
}

static void page_ok(Game* g) {
    Pilot* p = &g->p;
    int i = g->cursor;
    const char* why;
    switch(g->ui) {
    case UI_OFFERS:
        if((why = job_block(p, &g->offers[i])))
            deny(g, why);
        else
            job_accept(p, &g->offers[i]), ok(g, "Contract taken");
        break;
    case UI_JOBS: {
        const Job* j = job_at(g, i);
        if(!j) break;
        if(j->type == M_HUNT)
            deny(g, "Raiders like lawless space");
        else
            p->dest = j->to, screen_open(g, UI_MAP), g->sfx |= SFX_MENU;
        break;
    }
    case UI_OUTFIT:
        if(i == UP_COUNT) {
            if(buy_autodock(p))
                ok(g, "Docking computer fitted");
            else
                deny(g, p->autodock ? "Fitted already" : "Too costly");
        } else if((why = upgrade_block(p, i)))
            deny(g, p->up[i] == 3 ? "Already the best" : why);
        else
            upgrade(p, i), ok(g, "Fitted");
        break;
    case UI_SHIPS:
        if((why = ship_block(p, i)))
            deny(g, why), g->sure = false;
        else if(!g->sure)
            g->sure = true, g->sfx |= SFX_MENU;
        else
            buy_ship(p, i), g->sure = false, ok(g, "SHE IS YOURS");
        break;
    case UI_NEWS: {
        int at = g->news[i].sys;
        screen_open(g, UI_MAP), map_pick(g, at), g->sfx |= SFX_MENU;
        break;
    }
    case UI_MARKET:
        trade(g, 1);
        break;
    case UI_SETTINGS:
        if(i == O_NEW)
            new_pilot(g);
        else
            setting(g, 1);
        break;
    case UI_MAP:
        if(g->sel == p->sys)
            p->dest = NONE, ok(g, "COURSE CLEARED");
        else if(p->dest == g->sel)
            p->dest = NONE, ok(g, "COURSE CLEARED");
        else if(g->hops == NONE)
            deny(g, "NO WAY THERE");
        else
            p->dest = g->sel, ok(g, "COURSE SET");
        break;
    }
}

static void go_back(Game* g) {
    g->sfx |= SFX_MENU;
    g->msg_t = 0;
    if(g->ui == UI_PAUSE)
        g->ui = UI_FLY;
    else if(g->ui != UI_STATION)
        screen_open(g, g->p.docked ? UI_STATION : UI_PAUSE);
    else
        g->cursor = 0; // Back at the top list goes to Launch
}

void screen_key(Game* g, int key, int type) {
    if(type != KT_PRESS && type != KT_REPEAT) return;
    bool again = type == KT_REPEAT;
    g->repeats = again ? g->repeats + (g->repeats < 200) : 0;
    if(g->ui == UI_TITLE) {
        if(again) return;
        if(key == K_BACK) g->quit = true;
        if(key == K_OK) {
            bool first = !g->has_save;
            g->has_save = true;
            game_begin(g);
            if(first) screen_open(g, UI_HELP);
            g->sfx |= SFX_MENU;
        }
        return;
    }
    if(again && (key == K_OK || key == K_BACK)) return;
    if(key == K_BACK) {
        go_back(g);
        return;
    }
    if(g->ui == UI_HELP) {
        if(key == K_OK || key == K_RIGHT || key == K_DOWN) {
            if(++g->help < HELP_PAGES) return;
            g->help = HELP_PAGES - 1;
            if(key == K_OK) go_back(g);
        } else if(g->help)
            g->help--;
        return;
    }
    if(g->ui == UI_MAP) {
        if(key == K_OK)
            page_ok(g);
        else
            map_pick(g, map_step(g->sel, key)), g->sfx |= SFX_MENU, g->msg_t = 0;
        return;
    }
    int n = screen_rows(g);
    if(g->ui == UI_SHIPS && (key == K_LEFT || key == K_RIGHT)) key = key == K_LEFT ? K_UP : K_DOWN;
    if(key == K_UP || key == K_DOWN) {
        if(n < 2) return;
        int to = g->cursor + (key == K_UP ? -1 : 1);
        if(again && (to < 0 || to >= n))
            return; // a held button stops at the end, a fresh press goes round
        g->cursor = (to + n) % n;
        g->sure = false, g->msg_t = 0;
        g->sfx |= SFX_MENU;
        return;
    }
    if(key == K_OK) {
        if(g->ui == UI_STATION)
            station_ok(g);
        else if(g->ui == UI_PAUSE)
            pause_ok(g);
        else
            page_ok(g);
        return;
    }
    int dir = key == K_RIGHT ? 1 : -1;
    if(g->ui == UI_MARKET) trade(g, dir);
    if(g->ui == UI_SETTINGS && !again) setting(g, dir);
}
