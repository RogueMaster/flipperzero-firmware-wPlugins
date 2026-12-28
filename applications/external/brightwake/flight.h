// Brightwake for Flipper Zero, the state everything shares. galaxy.c has the rules of trade, flight.c the
// flying and shooting, traffic.c the other ships, screens.c what the menus say and do, view.c the 3D picture and the
// cockpit, ui.c the menus drawn in the Flipper's fonts, brightwake.c the device shell. Only the last two know of Furi.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "galaxy.h"

#define SCR_W   128
#define SCR_H   64
#define FB_SIZE (SCR_W * SCR_H / 8)

typedef struct {
    float x, y, z;
} V3;
typedef struct {
    V3 r, u, f; // right, up, forward
} Basis;

static inline V3 v3(float x, float y, float z) {
    return (V3){x, y, z};
}
static inline V3 add(V3 a, V3 b) {
    return v3(a.x + b.x, a.y + b.y, a.z + b.z);
}
static inline V3 sub(V3 a, V3 b) {
    return v3(a.x - b.x, a.y - b.y, a.z - b.z);
}
static inline V3 mul(V3 a, float k) {
    return v3(a.x * k, a.y * k, a.z * k);
}
static inline V3 mad(V3 a, V3 b, float k) { // a + b * k
    return v3(a.x + b.x * k, a.y + b.y * k, a.z + b.z * k);
}
static inline float dot(V3 a, V3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
static inline V3 cross(V3 a, V3 b) {
    return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : v > hi ? hi : v;
}
float len(V3 a);
V3 norm(V3 a);

// The key and event numbers are the firmware's own (checked in brightwake.c).
enum {
    K_UP,
    K_DOWN,
    K_RIGHT,
    K_LEFT,
    K_OK,
    K_BACK,
    K_COUNT
};
enum {
    KT_PRESS,
    KT_RELEASE,
    KT_SHORT,
    KT_LONG,
    KT_REPEAT
};

enum {
    UI_TITLE,
    UI_FLY,
    UI_DOCKING, // sliding into the bay
    UI_LOST,
    // from here on, pages: time stands still
    UI_HELP,
    UI_PAUSE,
    UI_STATION,
    UI_MARKET,
    UI_OFFERS,
    UI_JOBS,
    UI_OUTFIT,
    UI_SHIPS,
    UI_NEWS,
    UI_PILOT,
    UI_SETTINGS,
    UI_MAP
};
#define UI_PAGES UI_HELP

enum {
    OPT_INVERT = 1, // up on the pad raises the nose instead of lowering it
    OPT_AUTOFIRE = 2, // guns fire by themselves when the target is lined up
    OPT_ASSIST = 4, // shots bend towards a target near the sight
    OPT_SOUND = 8,
    OPT_VIBRO = 16,
    OPT_PAPER = 32, // dark lines on a light sky
    OPT_LIGHT = 64 // backlight stays on
};
#define OPT_DEFAULT (OPT_AUTOFIRE | OPT_ASSIST | OPT_SOUND | OPT_VIBRO | OPT_LIGHT)
#define OPT_ALL     127

enum {
    SFX_FIRE = 1,
    SFX_HIT = 2,
    SFX_KILL = 4,
    SFX_BOOM = 8,
    SFX_SHIELD = 16,
    SFX_HULL = 32,
    SFX_BUMP = 64,
    SFX_ALERT = 128,
    SFX_MENU = 256,
    SFX_LAUNCH = 512,
    SFX_LOST = 1024,
    SFX_DOCK = 2048,
    SFX_JUMP = 4096,
    SFX_COIN = 8192,
    SFX_DENY = 16384,
    SFX_MISSILE = 32768
};

#define MAX_ROCK  16
#define MAX_BOLT  26
#define MAX_PART  40
#define MAX_BLAST 4
#define MAX_NPC   6
#define MAX_POD   8

#define BOLT_SPEED 420.0f
#define POWER_MAX  100
#define STATION_R  133.0f
#define DOCK_SPEED 50.0f

typedef struct {
    V3 pos, vel, axis;
    float r, spin, hp; // r 0: not there
    uint8_t kind;
    bool rich;
} Rock;

enum {
    N_NONE,
    N_RAIDER,
    N_REAVER, // a bigger raider, out where the law is thin
    N_HAULER,
    N_WARDEN
};
#define AT_PILOT 0xff // an Npc's prey, or a Bolt's owner, when it is the pilot

typedef struct {
    V3 pos, vel, jink, goal;
    Basis b;
    float hull, shield, hull0, shield0, cd, turn_t, evade_t, hit_t, warp_t;
    uint16_t bounty;
    uint8_t kind, burst, dmg, prey;
    bool breaking, leaving, scared;
} Npc;

typedef struct {
    V3 pos, vel;
    float life; // 0: not there
    uint8_t dmg, owner, side; // side: the N_ kind that fired, N_NONE for the pilot
    uint8_t homing; // 1 + the ship a missile is after
} Bolt;

typedef struct {
    V3 pos, vel;
    float life;
} Part;

typedef struct {
    V3 pos, vel;
    float life;
    uint8_t good;
} Pod;

typedef struct {
    V3 pos;
    float t, size; // t runs 0 to 1; size 0: not there
} Blast;

enum {
    T_STATION,
    T_NPC,
    T_POD,
    T_ROCK
};

typedef struct {
    uint8_t ui, cursor, opt, fps, held;
    uint8_t root_cursor,
        repeats; // where the station's or pause list was left; how long a button has repeated
    uint8_t help;
    bool chord, quit, has_save, sure, want_save, want_opt;
    float held_t[K_COUNT];
    float t, dt; // seconds since launch, seconds a tick
    uint32_t rng;
    uint16_t sfx;
    char msg[32];
    float msg_t;

    // the pilot, and what the station they are in has to offer
    Pilot p;
    Good market[GOODS];
    uint16_t market_day;
    uint8_t market_sys;
    Job offers[OFFERS];
    News news[NEWS_MAX];
    uint8_t news_n;
    // the map: the system picked, and what the browser of it needs to know
    uint8_t sel, hops, tip; // hops NONE: no way there with this drive
    uint8_t path[14];
    int16_t tip_gain;

    // the ship in flight
    V3 pos, vel;
    Basis b;
    float yaw, pitch, bank; // turning rates, and the lean that goes with a turn
    float thr, shield, hull, power, shield_wait, gun_cd, missile_cd;
    uint8_t gun_side, target, target_i;
    bool boost, wanted, autodock, autofinal;
    float shake, shield_t, hull_t, lost_t, flash, charge; // charge: seconds left before the jump
    V3 hit_from;
    float ring; // angle of the station's ring
    float raider_t, hauler_t; // until the next of each may turn up
    Npc npc[MAX_NPC];
    Rock rocks[MAX_ROCK];
    Bolt bolts[MAX_BOLT];
    Pod pods[MAX_POD];
    Part parts[MAX_PART];
    Blast blasts[MAX_BLAST];
} Game;

extern const uint8_t FPS_CHOICE[3];

// ---------------------------------------------------------------- flight.c

void game_init(Game* g, uint32_t seed); // at the title, with a new pilot ready
void game_key(Game* g, int key, int type);
void game_tick(Game* g);
void game_set_fps(Game* g, int fps);
void game_begin(Game* g); // take the pilot in g->p up where the save left them
void launch(Game* g);
void arrive(Game* g); // out of a jump
void dock(Game* g);
void jump_start(Game* g);
void ship_ready(Game* g); // copies the pilot's ship into flight
void ship_store(Game* g); // and back

// Where the current target is. False when there is none.
bool target_info(const Game* g, V3* pos, V3* vel, float* radius);
// The point to shoot at so that a bolt fired from here at this speed meets something moving.
V3 lead_point(V3 from, V3 vel, V3 at, V3 at_vel, float speed);
// How deep a ball is in the station (0 when clear) and the way out.
float station_depth(int sys, V3 p, float r, V3* out);
// Where to steer next on the way into the bay. final: lined up, go in.
V3 dock_point(V3 pos, bool* final);
int nearest_rock(const Game* g);

// What a station is built of, besides the hub and the bay
enum {
    P_RING = 1,
    P_CROWN = 2, // a second, smaller ring
    P_ARRAYS = 4,
    P_TANKS = 8
};
int station_parts(int sys);

float rnd(Game* g); // 0 to 1
float rnds(Game* g); // -1 to 1
V3 rndv(Game* g);
void say(Game* g, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
void sparks(Game* g, V3 pos, V3 vel, int n, float speed, float life);
void blast(Game* g, V3 pos, float size);
void basis_turn(Basis* b, float yaw, float pitch, float roll);
void basis_face(Basis* b, V3 f);
Bolt* bolt_add(Game* g, V3 pos, V3 vel, int dmg, int owner);
void hurt(Game* g, float dmg, V3 from, bool ram);

// ---------------------------------------------------------------- traffic.c

float npc_radius(const Npc* e);
const char* npc_name(const Npc* e);
bool npc_hostile(const Game* g, const Npc* e);
Npc* npc_add(Game* g, int kind, V3 pos);
void npc_hit(Game* g, int i, float dmg, V3 at, int owner);
void traffic_start(Game* g); // the ships about when the pilot arrives
void traffic_tick(Game* g);
void pod_add(Game* g, V3 pos, V3 vel, int good);
void pods_tick(Game* g);

// ---------------------------------------------------------------- screens.c

typedef struct {
    char label[40], value[24]; // a tab in value starts another column
} Row;
void screen_open(Game* g, int ui);
void screen_key(Game* g, int key, int type);
int screen_rows(const Game* g);
void screen_row(const Game* g, int i, Row* r);
void screen_head(const Game* g, char* title, char* right); // 34 and 16 bytes
int screen_foot(
    const Game* g,
    char* a,
    char* b); // lines about the row under the cursor, 34 bytes each: 0, 1 or 2
void map_pick(Game* g, int sys);
int map_step(int from, int key); // the system the cursor goes to
#define HELP_PAGES 5
extern const char* const HELP[HELP_PAGES][7]; // a title, then lines
