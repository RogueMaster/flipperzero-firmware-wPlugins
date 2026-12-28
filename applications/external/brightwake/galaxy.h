// The rules of trade: 64 systems, markets, news, contracts, ships and what they cost, ranks, jumps, the save.
// Places, prices, news, contracts and routes are the browser game's (src/galaxy.js), and tested against it; what
// the yard charges is this version's own. No Furi.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SYSTEM_COUNT 64
#define GOODS        12
#define NONE         0xff

enum {
    AGRARIAN,
    EXTRACTION,
    REFINERY,
    INDUSTRIAL,
    HIGH_TECH,
    LEISURE
};
enum {
    W_ROCKY,
    W_OCEAN,
    W_GAS,
    W_ICE,
    W_LAVA
};
enum {
    PROVISIONS,
    WATER,
    TEXTILES,
    ORE,
    SALVAGE,
    FUEL_CELLS,
    POLYMERS,
    ALLOYS
};
enum {
    UP_CARGO,
    UP_DRIVE,
    UP_SHIELD,
    UP_LASER,
    UP_COUNT
};
enum {
    WREN,
    HERON,
    SHRIKE,
    HULL_COUNT
};
enum {
    M_DELIVER,
    M_COURIER,
    M_HUNT
};

typedef struct {
    char name[10];
    int16_t x, y, z; // hundredths of a light year
    uint8_t econ, sec, tech, word, star, world, ring, belt;
} System;

typedef struct {
    const char *name, *role;
    int32_t price;
    uint8_t tech, cargo, hull, speed, tank, missiles;
    float shield, turn;
} Hull;

typedef struct {
    uint16_t price, sell;
    uint8_t stock;
} Good;

typedef struct {
    uint8_t sys, kind, days;
} News;
#define NEWS_MAX 6

typedef struct {
    uint32_t key; // 0: no contract
    uint8_t type, to, good, count, got;
    uint16_t pay;
} Job;
#define JOBS   3 // a pilot can hold
#define OFFERS 5 // a station posts
#define TAKEN  24

typedef struct {
    int32_t credits, profit, cost[GOODS]; // cost: what was paid for the goods still aboard
    uint32_t taken[TAKEN]; // contracts already accepted, oldest dropped first
    uint64_t seen; // systems visited, a bit each
    Job jobs[JOBS];
    uint16_t day, kills, fuel, hull; // fuel in tenths of a light year
    uint8_t cargo[GOODS], up[UP_COUNT];
    uint8_t sys, dest, port, ship, missiles;
    bool autodock, docked;
} Pilot;

extern const System SYSTEMS[SYSTEM_COUNT];
extern const char* const STATION_WORD[];
extern const char* const GOOD_NAME[GOODS];
extern const uint16_t GOOD_BASE[GOODS];
extern const char* const ECON_NAME[6];
extern const char* const SEC_NAME[4];
extern const Hull HULLS[HULL_COUNT];
extern const char* const UP_NAME[UP_COUNT];

#define FUEL_PRICE     6 // a light year
#define REPAIR_PRICE   8 // a point
#define MISSILE_PRICE  300
#define AUTODOCK_PRICE 5000

uint32_t hash3(int n, uint32_t a, uint32_t b, uint32_t c);
double rng_next(uint32_t* state);

float sys_dist(int a, int b); // light years
void market_for(int sys, int day, Good* out);
int news_for(int day, News* out); // returns how many
const char* news_text(int kind, int* first_good, int* second_good, bool* dear);
void offers_for(int sys, int day, Job* out);
// Jumps to get there, -1 if there is no way. The first cap stops go into path.
int route(int from, int to, float range, uint8_t* path, int cap);
int best_cargo(const Pilot* p, const Good* here, int to, int* gain); // the good, or -1

void pilot_new(Pilot* p);
int cargo_cap(const Pilot* p);
int cargo_used(const Pilot* p);
int shield_max(const Pilot* p);
float jump_range(const Pilot* p);
int laser_damage(const Pilot* p);

int buy(Pilot* p, Good* m, int good, int n); // these three return the tonnes moved
int sell(Pilot* p, Good* m, int good, int n);
int cargo_add(Pilot* p, int good, int n);
int refuel_cost(const Pilot* p);
bool refuel(Pilot* p);
int repair_cost(const Pilot* p);
bool repair(Pilot* p);
bool buy_missile(Pilot* p);
bool buy_autodock(Pilot* p);
int upgrade_cost(const Pilot* p, int up);
const char* upgrade_block(const Pilot* p, int up); // NULL when it can be bought here, else why not
bool upgrade(Pilot* p, int up);
int32_t ship_cost(const Pilot* p, int ship);
const char* ship_block(const Pilot* p, int ship);
bool buy_ship(Pilot* p, int ship);

bool job_taken(const Pilot* p, uint32_t key);
const char* job_block(const Pilot* p, const Job* j);
bool job_accept(Pilot* p, const Job* j);
int32_t jobs_pay(Pilot* p, int* done); // hands in what is finished at p->sys
void note_kill(Pilot* p);
const char* combat_rank(int kills);
const char* trade_rank(int32_t profit);

const char* jump_block(const Pilot* p, int to);
bool jump(Pilot* p, int to);
void pilot_lost(
    Pilot* p); // a new ship at the last port, a tenth of the credits gone, the hold empty

#define SAVE_SIZE 288
int pilot_save(const Pilot* p, uint8_t* buf); // returns the length
bool pilot_load(
    Pilot* p,
    const uint8_t* buf,
    int len); // false, and p untouched, if anything is wrong
