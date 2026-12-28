#include "galaxy.h"
#include "galaxy_data.h"
#include <math.h>
#include <string.h>

const char* const GOOD_NAME[GOODS] = {
    "Provisions",
    "Water",
    "Textiles",
    "Ore",
    "Salvage",
    "Fuel Cells",
    "Polymers",
    "Alloys",
    "Machinery",
    "Electronics",
    "Medicines",
    "Luxuries"};
const uint16_t GOOD_BASE[GOODS] = {20, 8, 32, 45, 25, 60, 70, 90, 140, 210, 260, 380};
const char* const ECON_NAME[6] =
    {"Agrarian", "Extraction", "Refinery", "Industrial", "High Tech", "Leisure"};
const char* const SEC_NAME[4] = {"Lawless", "Frontier", "Patrolled", "Secure"};
const char* const UP_NAME[UP_COUNT] = {"Cargo racks", "Hyperdrive", "Shield cell", "Pulse laser"};
const Hull HULLS[HULL_COUNT] = {
    {"Wren", "Courier", 0, 1, 8, 100, 90, 20, 2, 1.0f, 1.0f},
    {"Heron", "Freighter", 75000, 2, 28, 180, 70, 24, 2, 1.2f, 0.7f},
    {"Shrike", "Interceptor", 110000, 3, 6, 130, 110, 18, 6, 1.4f, 1.25f}};

// What each economy makes and wants, a bit for each good
static const uint16_t MAKES[6] = {0x007, 0x018, 0x0e0, 0x104, 0x600, 0x800};
static const uint16_t WANTS[6] = {0x520, 0x103, 0x019, 0x2c0, 0x8c0, 0x605};

static const struct {
    const char* text;
    uint8_t a, b, mult; // mult in tenths
} NEWS[8] = {
    {"Crop failure", 0, 1, 18},
    {"Building boom", 7, 8, 16},
    {"Bumper harvest", 0, NONE, 5},
    {"Fever outbreak", 10, NONE, 17},
    {"Dock strike", 5, 6, 16},
    {"Festival", 11, 2, 16},
    {"Wreck field", 4, NONE, 5},
    {"New foundry", 3, NONE, 18}};

static const uint8_t CARGO_MULT[3] = {1, 2, 4}, RANGE[3] = {7, 10, 14}, SHIELD[3] = {60, 110, 180},
                     LASER[3] = {8, 13, 20};
// Trips are a third as long as in the browser, so the yard charges about three times as much.
static const uint16_t UP_COST[UP_COUNT][3] =
    {{0, 9000, 45000}, {0, 20000, 65000}, {0, 12000, 50000}, {0, 15000, 60000}};

// ---------------------------------------------------------------- chance, exactly as the browser game rolls it
// Doubles, as in the browser. The L matters: the firmware is built with plain constants read as floats, and
// on this chip a long double is a double.

double rng_next(uint32_t* s) {
    uint32_t a = *s += 0x6D2B79F5u;
    uint32_t t = (a ^ (a >> 15)) * (1 | a);
    t = (t + (t ^ (t >> 7)) * (61 | t)) ^ t;
    return (double)(t ^ (t >> 14)) / 4294967296.0L;
}
uint32_t hash3(int n, uint32_t a, uint32_t b, uint32_t c) {
    const uint32_t v[3] = {a, b, c};
    uint32_t h = 2166136261u;
    for(int i = 0; i < n; i++) {
        h ^= v[i] + 0x9e3779b9u;
        h *= 16777619u;
        h ^= h >> 13;
    }
    return h;
}
static int pick(uint32_t* s, int n) {
    return (int)(rng_next(s) * n);
}
static int32_t round_js(double v) {
    return (int32_t)(v + 0.5L); // nothing here is negative
}

// ---------------------------------------------------------------- places and prices

static double dist_d(int a, int b) {
    double x = (SYSTEMS[a].x - SYSTEMS[b].x) / 100.0L, y = (SYSTEMS[a].y - SYSTEMS[b].y) / 100.0L,
           z = (SYSTEMS[a].z - SYSTEMS[b].z) / 100.0L;
    return sqrt(x * x + y * y + z * z);
}
float sys_dist(int a, int b) {
    float x = SYSTEMS[a].x - SYSTEMS[b].x, y = SYSTEMS[a].y - SYSTEMS[b].y,
          z = SYSTEMS[a].z - SYSTEMS[b].z;
    return sqrtf(x * x + y * y + z * z) * 0.01f;
}

int news_for(int day, News* out) {
    int n = 0;
    for(int d = day > 2 ? day - 2 : 0; d <= day; d++) {
        uint32_t r = hash3(2, d, 9001, 0);
        for(int i = 0; i < 2; i++) {
            int s = pick(&r, SYSTEM_COUNT), e = pick(&r, 8);
            out[n++] = (News){s, e, d + 3 - day};
        }
    }
    return n;
}
const char* news_text(int kind, int* a, int* b, bool* dear) {
    *a = NEWS[kind].a, *b = NEWS[kind].b == NONE ? -1 : NEWS[kind].b, *dear = NEWS[kind].mult > 10;
    return NEWS[kind].text;
}

void market_for(int sys, int day, Good* out) {
    News news[NEWS_MAX];
    int n = news_for(day, news), eco = SYSTEMS[sys].econ;
    for(int i = 0; i < GOODS; i++) {
        bool makes = MAKES[eco] >> i & 1, wants = WANTS[eco] >> i & 1;
        uint32_t r = hash3(2, sys, i, 0);
        double fixed = rng_next(&r);
        r = hash3(3, sys, i, day + 1000);
        double drift = rng_next(&r);
        double mod = (makes ? 0.62L :
                      wants ? 1.45L :
                              1.0L) *
                     (0.9L + fixed * 0.2L) * (0.96L + drift * 0.08L);
        int32_t price = round_js(GOOD_BASE[i] * mod);
        if(price < 2) price = 2;
        int stock = makes ? 24 + (int)(drift * 30) : wants ? 0 : 4 + (int)(fixed * 8);
        for(int k = 0; k < n; k++) {
            if(news[k].sys != sys || (NEWS[news[k].kind].a != i && NEWS[news[k].kind].b != i))
                continue;
            price = round_js(price * (NEWS[news[k].kind].mult / 10.0L));
            if(price < 2) price = 2;
            stock = NEWS[news[k].kind].mult > 10 ? 0 : stock + 30;
        }
        int32_t sell = (int32_t)(price * 0.94L);
        out[i] = (Good){price, sell < 1 ? 1 : sell, stock};
    }
}

int route(int from, int to, float range, uint8_t* path, int cap) {
    float cost[SYSTEM_COUNT];
    uint8_t prev[SYSTEM_COUNT];
    uint64_t open = 1ull << from;
    for(int i = 0; i < SYSTEM_COUNT; i++)
        cost[i] = 1e9f, prev[i] = NONE;
    cost[from] = 0;
    while(open) {
        int a = -1;
        for(int i = 0; i < SYSTEM_COUNT; i++)
            if((open >> i & 1) && (a < 0 || cost[i] < cost[a])) a = i;
        open &= ~(1ull << a);
        if(a == to) break;
        for(int b = 0; b < SYSTEM_COUNT; b++) {
            float d = sys_dist(a, b), c = cost[a] + 100 + d;
            if(b != a && d <= range && c < cost[b]) cost[b] = c, prev[b] = a, open |= 1ull << b;
        }
    }
    if(cost[to] >= 1e9f) return -1;
    int n = 0, k;
    for(int i = to; i != from; i = prev[i])
        n++;
    k = n;
    for(int i = to; i != from; i = prev[i])
        if(--k < cap) path[k] = i;
    return n;
}

int best_cargo(const Pilot* p, const Good* here, int to, int* gain) {
    Good there[GOODS];
    market_for(to, p->day + 1, there);
    int best = -1;
    *gain = 0;
    for(int i = 0; i < GOODS; i++) {
        int g = there[i].sell - here[i].price;
        if(here[i].stock && g > *gain) best = i, *gain = g;
    }
    return best;
}

// ---------------------------------------------------------------- the pilot

void pilot_new(Pilot* p) {
    memset(p, 0, sizeof(*p));
    p->credits = 1000;
    p->fuel = HULLS[WREN].tank * 10, p->hull = HULLS[WREN].hull,
    p->missiles = HULLS[WREN].missiles;
    p->dest = NONE;
    p->docked = true;
    p->seen = 1;
    memset(p->up, 1, sizeof(p->up));
}
int cargo_cap(const Pilot* p) {
    return HULLS[p->ship].cargo * CARGO_MULT[p->up[UP_CARGO] - 1];
}
int cargo_used(const Pilot* p) { // a client's cargo rides in the hold too
    int n = 0;
    for(int i = 0; i < GOODS; i++)
        n += p->cargo[i];
    for(int i = 0; i < JOBS; i++)
        if(p->jobs[i].key && p->jobs[i].type == M_DELIVER) n += p->jobs[i].count;
    return n;
}
int shield_max(const Pilot* p) {
    return (int)(SHIELD[p->up[UP_SHIELD] - 1] * HULLS[p->ship].shield + 0.5f);
}
float jump_range(const Pilot* p) {
    return RANGE[p->up[UP_DRIVE] - 1];
}
int laser_damage(const Pilot* p) {
    return LASER[p->up[UP_LASER] - 1];
}

int buy(Pilot* p, Good* m, int g, int n) {
    int room = cargo_cap(p) - cargo_used(p), can = p->credits / m[g].price;
    if(n > m[g].stock) n = m[g].stock;
    if(n > room) n = room;
    if(n > can) n = can;
    if(n <= 0) return 0;
    p->credits -= n * m[g].price;
    p->cost[g] += n * m[g].price;
    m[g].stock -= n;
    p->cargo[g] += n;
    return n;
}
int sell(Pilot* p, Good* m, int g, int n) {
    if(n > p->cargo[g]) n = p->cargo[g];
    if(n > 255 - m[g].stock) n = 255 - m[g].stock;
    if(n <= 0) return 0;
    int32_t basis = p->cost[g] * n / p->cargo[g], got = n * m[g].sell;
    p->credits += got;
    p->profit += got - basis;
    p->cost[g] -= basis;
    p->cargo[g] -= n;
    m[g].stock += n;
    if(!p->cargo[g]) p->cost[g] = 0;
    return n;
}
int cargo_add(Pilot* p, int g, int n) {
    int room = cargo_cap(p) - cargo_used(p);
    if(n > room) n = room;
    if(n <= 0) return 0;
    p->cargo[g] += n;
    return n;
}

int refuel_cost(const Pilot* p) {
    int need = HULLS[p->ship].tank * 10 - p->fuel;
    return need <= 0 ? 0 : (need * FUEL_PRICE + 9) / 10;
}
bool refuel(Pilot* p) { // as much as the pilot can pay for
    int cost = refuel_cost(p);
    if(!cost || p->credits <= 0) return false;
    if(cost <= p->credits)
        p->credits -= cost, p->fuel = HULLS[p->ship].tank * 10;
    else
        p->fuel += p->credits * 10 / FUEL_PRICE, p->credits = 0;
    return true;
}
int repair_cost(const Pilot* p) {
    return (HULLS[p->ship].hull - p->hull) * REPAIR_PRICE;
}
bool repair(Pilot* p) {
    int n = HULLS[p->ship].hull - p->hull, can = p->credits / REPAIR_PRICE;
    if(n > can) n = can;
    if(n <= 0) return false;
    p->credits -= n * REPAIR_PRICE;
    p->hull += n;
    return true;
}
bool buy_missile(Pilot* p) {
    if(p->missiles >= HULLS[p->ship].missiles || p->credits < MISSILE_PRICE) return false;
    p->credits -= MISSILE_PRICE;
    p->missiles++;
    return true;
}
bool buy_autodock(Pilot* p) {
    if(p->autodock || p->credits < AUTODOCK_PRICE) return false;
    p->credits -= AUTODOCK_PRICE;
    return p->autodock = true;
}

int upgrade_cost(const Pilot* p, int up) {
    return p->up[up] >= 3 ? 0 : UP_COST[up][p->up[up]];
}
const char* upgrade_block(const Pilot* p, int up) {
    int next = p->up[up] + 1;
    if(next > 3) return "Fitted";
    if(next > SYSTEMS[p->sys].tech) return next == 2 ? "Needs tech 2" : "Needs tech 3";
    if(p->credits < upgrade_cost(p, up)) return "Too costly";
    return NULL;
}
bool upgrade(Pilot* p, int up) {
    if(upgrade_block(p, up)) return false;
    p->credits -= upgrade_cost(p, up);
    p->up[up]++;
    return true;
}
int32_t ship_cost(const Pilot* p, int ship) { // seven tenths back on the old one
    return HULLS[ship].price - HULLS[p->ship].price * 7 / 10;
}
const char* ship_block(const Pilot* p, int ship) {
    if(ship == p->ship) return "Your ship";
    if(HULLS[ship].tech > SYSTEMS[p->sys].tech)
        return HULLS[ship].tech == 2 ? "Needs tech 2" : "Needs tech 3";
    if(p->credits < ship_cost(p, ship)) return "Too costly";
    if(cargo_used(p) > HULLS[ship].cargo * CARGO_MULT[p->up[UP_CARGO] - 1]) return "Hold too full";
    return NULL;
}
bool buy_ship(Pilot* p, int ship) {
    if(ship_block(p, ship)) return false;
    p->credits -= ship_cost(p, ship);
    p->ship = ship;
    p->hull = HULLS[ship].hull;
    if(p->fuel > HULLS[ship].tank * 10) p->fuel = HULLS[ship].tank * 10;
    if(p->missiles > HULLS[ship].missiles) p->missiles = HULLS[ship].missiles;
    return true;
}

// ---------------------------------------------------------------- contracts

static uint16_t round10(double v) {
    return round_js(v / 10.0L) * 10;
}
void offers_for(int sys, int day, Job* out) {
    uint32_t r = hash3(3, sys, day, 4242);
    uint8_t near[SYSTEM_COUNT];
    int n = 0;
    for(int i = 0; i < SYSTEM_COUNT; i++)
        if(i != sys && dist_d(sys, i) <= 13.0L) near[n++] = i;
    for(int i = 0; i < OFFERS; i++) {
        Job* j = &out[i];
        memset(j, 0, sizeof(*j));
        j->key = 1 + (uint32_t)day * SYSTEM_COUNT * OFFERS + sys * OFFERS + i;
        double roll = rng_next(&r);
        j->to = near[pick(&r, n)];
        double d = dist_d(sys, j->to);
        if(roll < 0.5L) {
            j->type = M_DELIVER;
            j->good = pick(&r, GOODS), j->count = 2 + pick(&r, 5);
            j->pay = round10((140 + d * 45) * (1 + j->count / 8.0L));
        } else if(roll < 0.75L) {
            j->type = M_COURIER;
            j->pay = round10(110 + d * 55);
        } else {
            j->type = M_HUNT, j->to = NONE;
            j->count = 2 + pick(&r, 3), j->pay = j->count * 340;
        }
    }
}
bool job_taken(const Pilot* p, uint32_t key) {
    for(int i = 0; i < TAKEN; i++)
        if(p->taken[i] == key) return true;
    return false;
}
static int job_slot(const Pilot* p) {
    for(int i = 0; i < JOBS; i++)
        if(!p->jobs[i].key) return i;
    return -1;
}
const char* job_block(const Pilot* p, const Job* j) {
    if(job_taken(p, j->key)) return "Taken";
    if(job_slot(p) < 0) return "Three held already";
    if(j->type == M_DELIVER && cargo_cap(p) - cargo_used(p) < j->count) return "No hold space";
    return NULL;
}
bool job_accept(Pilot* p, const Job* j) {
    if(!j->key || job_block(p, j)) return false;
    p->jobs[job_slot(p)] = *j;
    memmove(p->taken, p->taken + 1, sizeof(p->taken) - sizeof(p->taken[0]));
    p->taken[TAKEN - 1] = j->key;
    return true;
}
int32_t jobs_pay(Pilot* p, int* done) {
    int32_t sum = 0;
    *done = 0;
    for(int i = 0; i < JOBS; i++) {
        Job* j = &p->jobs[i];
        if(!j->key || (j->type == M_HUNT ? j->got < j->count : j->to != p->sys)) continue;
        sum += j->pay, ++*done;
        memset(j, 0, sizeof(*j));
    }
    p->credits += sum, p->profit += sum;
    return sum;
}
void note_kill(Pilot* p) {
    p->kills++;
    for(int i = 0; i < JOBS; i++)
        if(p->jobs[i].key && p->jobs[i].type == M_HUNT && p->jobs[i].got < p->jobs[i].count)
            p->jobs[i].got++;
}

typedef struct {
    int32_t at;
    const char* name;
} Rank;
static const char* rank(const Rank* t, int32_t v) {
    int i = 5;
    while(i && v < t[i].at)
        i--;
    return t[i].name;
}
const char* combat_rank(int kills) {
    static const Rank T[6] = {
        {0, "Greenhorn"},
        {3, "Scrapper"},
        {10, "Hunter"},
        {25, "Ace"},
        {60, "Reaper"},
        {150, "Legend"}};
    return rank(T, kills);
}
const char* trade_rank(int32_t profit) {
    static const Rank T[6] = {
        {0, "Peddler"},
        {2000, "Hawker"},
        {10000, "Merchant"},
        {40000, "Broker"},
        {150000, "Magnate"},
        {500000, "Tycoon"}};
    return rank(T, profit);
}

// ---------------------------------------------------------------- jumps and losses

const char* jump_block(const Pilot* p, int to) {
    if(to >= SYSTEM_COUNT || to == p->sys) return "No course set";
    float d = sys_dist(p->sys, to);
    if(d > jump_range(p)) return "Out of range";
    if(d * 10 > p->fuel) return "Not enough fuel";
    return NULL;
}
bool jump(Pilot* p, int to) {
    if(jump_block(p, to)) return false;
    int left = (int)(p->fuel - sys_dist(p->sys, to) * 10 + 0.5f);
    p->fuel = left > 0 ? left : 0;
    p->sys = to;
    if(p->dest == to) p->dest = NONE; // a longer course stays set until its last hop
    p->day++;
    p->seen |= 1ull << to;
    return true;
}
void pilot_lost(Pilot* p) {
    memset(p->cargo, 0, sizeof(p->cargo)), memset(p->cost, 0, sizeof(p->cost));
    for(int i = 0; i < JOBS; i++)
        if(p->jobs[i].type == M_DELIVER)
            memset(&p->jobs[i], 0, sizeof(Job)); // its cargo went with the ship
    p->credits -= p->credits / 10;
    p->hull = HULLS[p->ship].hull;
    if(p->fuel < 100) p->fuel = 100; // enough to leave again
    p->sys = p->port, p->docked = true;
    p->dest = NONE;
}

// ---------------------------------------------------------------- the save: "BWP", a version, the fields, a checksum

typedef struct {
    uint8_t* b;
    const uint8_t* r;
    int at, cap;
} Io;
static uint32_t
    io(Io* s, uint32_t v, int n) { // writes when there is a b, reads when there is an r
    uint32_t got = 0;
    for(int i = 0; i < n; i++, s->at++) {
        if(s->at >= s->cap) continue;
        if(s->b)
            s->b[s->at] = v >> (8 * i);
        else
            got |= (uint32_t)s->r[s->at] << (8 * i);
    }
    return s->b ? v : got;
}
#define IO(f, n) (f) = io(s, (uint32_t)(f), n)
static void fields(Io* s, Pilot* p) {
    IO(p->credits, 4), IO(p->profit, 4);
    IO(p->day, 2), IO(p->kills, 2), IO(p->fuel, 2), IO(p->hull, 2);
    IO(p->sys, 1), IO(p->dest, 1), IO(p->port, 1), IO(p->ship, 1), IO(p->missiles, 1),
        IO(p->autodock, 1), IO(p->docked, 1);
    uint32_t lo = (uint32_t)p->seen, hi = (uint32_t)(p->seen >> 32);
    IO(lo, 4), IO(hi, 4);
    p->seen = (uint64_t)hi << 32 | lo;
    for(int i = 0; i < UP_COUNT; i++)
        IO(p->up[i], 1);
    for(int i = 0; i < GOODS; i++)
        IO(p->cargo[i], 1), IO(p->cost[i], 4);
    for(int i = 0; i < JOBS; i++) {
        Job* j = &p->jobs[i];
        IO(j->key, 4), IO(j->type, 1), IO(j->to, 1), IO(j->good, 1), IO(j->count, 1),
            IO(j->got, 1), IO(j->pay, 2);
    }
    for(int i = 0; i < TAKEN; i++)
        IO(p->taken[i], 4);
}
static uint32_t check(const uint8_t* b, int n) {
    uint32_t h = 2166136261u;
    for(int i = 0; i < n; i++)
        h = (h ^ b[i]) * 16777619u;
    return h;
}
int pilot_save(const Pilot* p, uint8_t* buf) {
    Pilot c = *p;
    memcpy(buf, "BWP\1", 4);
    Io s = {buf, NULL, 4, SAVE_SIZE - 4};
    fields(&s, &c);
    Io e = {buf, NULL, s.at, SAVE_SIZE};
    io(&e, check(buf, s.at), 4);
    return e.at;
}
bool pilot_load(Pilot* p, const uint8_t* buf, int len) {
    if(len < 12 || len > SAVE_SIZE || memcmp(buf, "BWP\1", 4)) return false;
    Io e = {NULL, buf, len - 4, len};
    if(io(&e, 0, 4) != check(buf, len - 4)) return false;
    Pilot c;
    memset(&c, 0, sizeof(c));
    Io s = {NULL, buf, 4, len - 4};
    fields(&s, &c);
    if(s.at != len - 4) return false;
    // A checksum only says the bytes are the ones written. Hold every number to its range as well.
    if(c.sys >= SYSTEM_COUNT || c.port >= SYSTEM_COUNT ||
       (c.dest != NONE && c.dest >= SYSTEM_COUNT))
        return false;
    if(c.ship >= HULL_COUNT || c.credits < 0) return false;
    for(int i = 0; i < UP_COUNT; i++)
        if(c.up[i] < 1 || c.up[i] > 3) return false;
    for(int i = 0; i < JOBS; i++) {
        const Job* j = &c.jobs[i];
        if(j->key &&
           (j->type > M_HUNT || j->good >= GOODS || (j->type != M_HUNT && j->to >= SYSTEM_COUNT)))
            return false;
    }
    const Hull* h = &HULLS[c.ship];
    if(!c.hull || c.hull > h->hull || c.fuel > h->tank * 10 || c.missiles > h->missiles)
        return false;
    if(cargo_used(&c) > cargo_cap(&c)) return false;
    *p = c;
    return true;
}
