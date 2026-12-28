// Duskwick for Flipper Zero: pure game logic, no Furi dependencies, so test.c and
// tools/preview.c can run it on the host. lanternfall.c is the device shell.
//   world.c  the island (regions, roads, villages, dungeon doors) and the dungeon maps
//   game.c   the simulation: hero, creatures, bosses, fishing, gathering, pets
//   idle.c   auto-attack, path finding, idle
//   tale.c   the story: townsfolk with tales to tell, choices, the journal
//   menu.c   menus, crafting, shop, keys, saves
//   render.c the 1-bit picture;  ui.c the menus and dialogue in Flipper fonts
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define TILE      8
#define SCR_W     128
#define SCR_H     64
#define WORLD     256 // tiles per side; the edges are ocean
#define FPS       20
#define DAY_LEN   (FPS * 300) // one day is five minutes
#define MAX_ENT   16
#define MAX_PART  24
#define MAX_FOOT  12
#define CELL      48 // village grid cell, in tiles
#define VIL_W     23
#define VIL_H     19
#define DUN_W     48 // dungeon map, in tiles
#define DUN_H     36
#define N_DOOR    6 // dungeons on the island: one a region, and the Hollow Deep
#define MAX_SHOT  8
#define MAX_SPENT 16
#define N_ROOM    12

// Keys and event types mirror Flipper's InputKey / InputType values.
enum {
    K_UP,
    K_DOWN,
    K_RIGHT,
    K_LEFT,
    K_OK,
    K_BACK
};
enum {
    KT_PRESS,
    KT_RELEASE,
    KT_SHORT,
    KT_LONG,
    KT_REPEAT
};
enum {
    F_DOWN,
    F_UP,
    F_LEFT,
    F_RIGHT
};

enum {
    T_DEEP,
    T_WATER,
    T_SAND,
    T_GRASS,
    T_TALL,
    T_FLOWER,
    T_TREE,
    T_PINE,
    T_ROCK,
    T_BUSH,
    T_PATH,
    T_PLAZA,
    T_FARM,
    T_CROP,
    T_HOUSE,
    T_LANTERN,
    T_WELL,
    T_STALL,
    T_BOARD,
    T_FENCE,
    // regions
    T_SNOW,
    T_ICE, // the shallows of the frozen north: walkable
    T_DUNE,
    T_BOG, // slow going
    T_REED,
    T_SPINE, // snowy pine
    T_CACTUS,
    T_DEAD, // dead tree
    T_MUSH,
    T_ROAD,
    T_BRIDGE,
    T_DOOR, // the way into a dungeon
    T_RUIN,
    T_BENCH, // village workbench
    // dungeons
    D_VOID,
    D_WALL,
    D_TORCH,
    D_FLOOR,
    D_BONES, // floor with old bones on it
    D_SPIKE,
    D_PILLAR,
    D_CHEST,
    D_OPEN, // an emptied chest
    D_GATE, // the boss's door
    D_STAIRS,
};
enum {
    R_VALE,
    R_ELDER,
    R_MIRE,
    R_FROST,
    R_SUN,
    R_COUNT
};
#define DEEP 5 // the sixth door

enum {
    E_NONE,
    E_SLIME,
    E_WOLF,
    E_BOAR,
    E_SHADE,
    E_VILLAGER,
    E_CRITTER, // a wild animal that could be befriended (seed: which)
    E_BAT,
    E_SKEL,
    E_SPIDER,
    E_TOAD,
    E_SCORP,
    E_YETI,
    E_WISP,
    E_BOSS, // the first boss: E_BOSS + dungeon
    E_WARDEN = E_BOSS,
    E_BROOD,
    E_MOTHER,
    E_FROSTMAW,
    E_SANDKING,
    E_EATER,
    E_COUNT
};
enum {
    S_IDLE,
    S_WIND,
    S_CHARGE,
    S_STUN,
    S_FADE
};
enum {
    P_NONE,
    P_NUM,
    P_CRIT,
    P_SPARK,
    P_POOF,
    P_HEART,
    P_COIN,
    P_LEAF,
    P_WORD, // "+1 TIMBER": val indexes MAT_NAME
    P_RING // the shock of a slam: val is how far it reaches, in pixels
};

enum {
    UI_TITLE,
    UI_PLAY,
    UI_PAUSE,
    UI_BAG,
    UI_HERO,
    UI_MAP,
    UI_TALK,
    UI_SHOP,
    UI_BOARD,
    UI_DEAD,
    UI_SETTINGS,
    UI_BENCH,
    UI_JOURNAL,
    UI_CHOICE, // a tale waits for an answer
};

// Settings (kept in their own file by the device, so a new journey keeps them)
enum {
    OPT_AUTO = 1 << 0, // auto-attack: swing at any creature beside you when the weapon is ready
    OPT_SOUND = 1 << 1,
    OPT_VIBRO = 1 << 2,
    OPT_LED = 1 << 3,
    OPT_LIGHT = 1 << 4, // backlight always on (off: the Flipper's own timeout)
    OPT_SHAKE = 1 << 5,
    OPT_FLASH = 1 << 6, // lightning lights up the screen
    OPT_RAIN = 1 << 7, // draw the weather
    OPT_GUIDE = 1 << 9, // point the way the tale leads
    OPT_ROAM = 1 << 8, // idle roams the island exploring (off: stays near where it began)
};
#define OPT_DEFAULT \
    (OPT_SOUND | OPT_VIBRO | OPT_LED | OPT_LIGHT | OPT_SHAKE | OPT_FLASH | OPT_RAIN | OPT_GUIDE)
#define OPT_ALL 0x3ff

enum {
    G_NONE,
    G_WANDER,
    G_HUNT,
    G_ROAM,
    G_BACK
};
#define IDLE_WIN  16 // path search reaches this many tiles each way
#define IDLE_WIDE 40 // and this far when that finds no way on
#define IDLE_PATH 255

enum {
    SFX_SWING = 1 << 0,
    SFX_HIT = 1 << 1,
    SFX_CRIT = 1 << 2,
    SFX_KILL = 1 << 3,
    SFX_HURT = 1 << 4,
    SFX_COIN = 1 << 5,
    SFX_LEVEL = 1 << 6,
    SFX_THUNDER = 1 << 7,
    SFX_BUY = 1 << 8,
    SFX_DENY = 1 << 9,
    SFX_QUEST = 1 << 10,
    SFX_EAT = 1 << 11,
    SFX_MENU = 1 << 12,
    SFX_DIE = 1 << 13,
    SFX_SAVE = 1 << 14,
    SFX_BITE = 1 << 15, // a fish on the line, a boss gathering itself
};

enum {
    L_GEL,
    L_PELT,
    L_TUSK,
    L_EMBER,
    L_BONE,
    L_SILK,
    L_VENOM,
    L_HORN,
    L_COUNT
};
enum {
    M_TIMBER,
    M_STONE,
    M_IRON,
    M_HERB,
    M_COUNT
};
enum {
    F_MINNOW,
    F_PERCH,
    F_PIKE,
    F_ICEFIN,
    F_MUDEEL,
    F_SUNSCALE,
    F_LANTERN,
    F_COUNT
};
enum {
    PET_NONE,
    PET_FOX, // finds a quarter more coins
    PET_HARE, // mends twice as fast out of a fight
    PET_FROG, // fish bite sooner, twice the herbs
    PET_LIZARD, // sniffs out iron
    PET_OWL, // carries a light of its own at night
    PET_COUNT
};
// Relics, one from each boss: bit = the dungeon. All are always at work once won.
enum {
    RL_BELL, // Warden's bell: +2 defence
    RL_BOOTS, // Silk boots: a quicker step, and no wading
    RL_HEART, // Slime heart: mends three times as fast out of a fight
    RL_RIME, // Rime edge: a crit freezes
    RL_CROWN, // Sun crown: +3 attack
    RL_FLAME, // the Lost Flame: a far wider light
};
// Boss attacks (Ent.steps while S_WIND)
enum {
    A_SLAM, // everything near
    A_LEAP, // lands where the hero stood
    A_CHARGE,
    A_VOLLEY,
    A_SUMMON,
    A_BLINK,
};

// Tales: who tells them, and the flags their choices leave behind
enum {
    TL_MAREN,
    TL_LOOM, // Elderwood
    TL_FERRY, // Mirefen
    TL_BELL, // Frostfell
    TL_WELL, // Sunscar
    TL_LETTER,
    TL_COUNT
};
enum {
    N_MAREN,
    N_ISOLDE,
    N_CORIN,
    N_MERRIN,
    N_YARA,
    N_TOBIN,
    N_VERITY,
    N_COUNT
};
enum {
    FL_LIT = 1 << 0, // endings: the Sun Lantern burns again
    FL_ROADS = 1 << 1, // the shards light the roads
    FL_KEPT = 1 << 2, // the hero kept them
    FL_REST = 1 << 3, // laid the Warden to rest
    FL_SPARED = 1 << 4, // spared the brood
    FL_FERRY = 1 << 5, // forgave the ferryman
    FL_RANG = 1 << 6, // rang the bell under the ice
    FL_SHARED = 1 << 7, // the desert well is open to all
    FL_OPENED = 1 << 8, // read the letter
    FL_TRUTH = 1 << 9, // told Verity the truth
};

typedef struct {
    uint8_t type, lvl, face, state, timer, flash, anim, mv, mvlen, steps;
    int16_t hp, maxhp, x, y; // x, y in tiles (the tile being walked into while moving)
    int8_t dx, dy;
    uint16_t seed; // villager identity
    int16_t home_x, home_y; // villager's village centre
} Ent;

typedef struct {
    uint8_t kind, life;
    int16_t x, y; // world quarter-pixels
    int8_t vx, vy; // quarter-pixels per tick
    int16_t val;
} Part;

typedef struct {
    int16_t x, y;
    uint8_t age, face;
} Foot;

typedef struct {
    bool ok;
    int16_t x, y; // centre tile (the well)
    uint8_t mirror; // bit0 horizontal, bit1 vertical
    uint16_t id;
    uint32_t h;
} Village;

typedef struct {
    int16_t x, y; // the door itself; it is walked into from below
    bool ok;
} Door;

typedef struct {
    uint8_t life, atk, kind;
    int16_t x, y; // pixels
    int8_t vx, vy;
} Shot;

typedef struct { // a tile that has been chopped, mined or picked; it grows back
    int16_t x, y;
    uint16_t t; // seconds left, 0 none
} Spent;

typedef struct { // where a boss's blow will land
    uint8_t t, kind; // kind A_*
    int16_t x, y; // tiles
    int8_t dx, dy;
    uint8_t r;
} Tele;

typedef struct {
    uint32_t seed, rng, tick;
    uint16_t clock;

    // hero
    Ent pl;
    uint8_t lvl, wpn, arm, lamp, bread, tonic;
    uint16_t xp, coins;
    uint8_t loot[L_COUNT];
    uint16_t kills[E_COUNT];
    uint8_t swing, atk_cd, inv, calm; // calm: ticks since last hurt, to 255
    int16_t home_x, home_y;
    uint32_t play_ticks;

    // quest
    uint8_t q_active, q_type, q_need, q_have;
    uint16_t q_coins, q_xp, q_count;

    Ent ents[MAX_ENT];
    Part parts[MAX_PART];
    Foot foot[MAX_FOOT];
    uint8_t foot_i;

    // things gathered, made and befriended
    uint8_t mat[M_COUNT], fish[F_COUNT], best[F_COUNT]; // best: longest caught, cm
    uint8_t rod, stew, stone, hone, lined; // stone: homestones
    uint8_t relics, pet;
    Ent pt; // the pet, a step behind
    Spent spent[MAX_SPENT];
    uint8_t spent_i, hits;
    int16_t hit_x, hit_y;
    uint8_t fish_st; // 0 none, 1 waiting, 2 a bite
    uint16_t fish_t;
    int16_t fish_x, fish_y;

    // dungeon: 0 outside, else 1 + the door's number
    uint8_t dun, dkey;
    int16_t out_x, out_y; // where the stairs lead back to
    uint16_t rooms, seen; // rooms stocked, rooms walked into
    uint8_t chests; // opened
    int8_t boss; // its index in ents, -1 none
    Shot shots[MAX_SHOT];
    Tele tele;

    // tales
    uint8_t stage[TL_COUNT], track; // track: the tale the compass points to
    uint32_t flags;
    uint8_t region, reg_t; // region the hero stands in; reg_t: until its name may show again
    uint8_t slow, pois; // webbed: ticks left; poisoned: seconds left

    // weather and feel
    uint8_t rain, bolt, shake, hitstop, thunder_in;
    uint16_t rain_t;

    // ui
    uint8_t ui, cursor, toast_t, banner_t, dlg_page, dlg_pages, title_sel;
    bool has_save, quit, want_save, in_village;
    int16_t vil_id; // village the hero is standing in, -1 outside
    char toast[24], banner[24], dlg_name[32], dlg_text[420];
    uint8_t opt_n; // answers to the dialogue, for UI_CHOICE
    char opt_lbl[3][30];
    uint16_t opt_next[3];
    uint8_t opt_eff[3][14];
    uint8_t held; // bitmask of held d-pad keys (1 << K_*)
    int8_t queued; // tapped direction waiting to be walked, -1 none
    uint8_t explored[128]; // 32x32 grid of 8x8-tile chunks seen, for the map
    uint16_t sfx; // sound events raised this tick, the device plays and clears them

    // settings and idle
    uint16_t opt; // OPT_* bits
    bool opt_dirty; // the device writes the settings file and clears this
    uint8_t dlg_ret; // screen the dialogue box returns to
    bool idle, rest; // idle: the hero carries on by themselves, any d-pad or OK press takes over
    uint8_t idle_think, idle_wait, goal, path_n, path_i, stuck, no_hunt_i, no_hunt_t;
    int16_t idle_x, idle_y, goal_x, goal_y, goal_d;
    uint8_t path[IDLE_PATH]; // F_* steps
    uint8_t idle_skip[128]; // chunks roaming gave up on (water, out of reach)
} Game;

// world.c
typedef struct {
    int8_t x0, y0, w, h, parent, depth;
} Room;
extern Room dun_room[N_ROOM]; // the dungeon the hero is in
extern uint8_t dun_n, dun_boss; // rooms in use, and which is the boss's
uint32_t lf_hash(uint32_t seed, int32_t x, int32_t y, uint32_t salt);
uint8_t world_base(uint32_t seed, int x, int y); // terrain without villages
uint8_t world_tile(uint32_t seed, int x, int y);
int region_at(uint32_t seed, int x, int y);
Door world_door(uint32_t seed, int i);
bool world_road(
    uint32_t seed,
    int i,
    int t,
    int* x,
    int* y); // step t along road i of 50, false past its end
bool world_sound(uint32_t seed); // every door has its place and most cells their village
int world_level(uint32_t seed, int x, int y); // of the creatures out here
bool tale_village(uint32_t seed, int npc, Village* v); // where one of the N_* lives
void dun_build(uint32_t seed, int d); // fills the map for dungeon d (0..5)
uint8_t dun_tile(int x, int y);
void dun_set(int x, int y, uint8_t t);
int dun_room_at(int x, int y); // -1 none
uint8_t game_tile(const Game* g, int x, int y); // wherever the hero is
bool tile_spent(const Game* g, int x, int y);
void village_in_cell(uint32_t seed, int cx, int cy, Village* v);
bool village_at(uint32_t seed, int x, int y, Village* v); // is (x, y) inside a village's bounds
void village_name(const Village* v, char* out, int n);
bool tile_blocks(uint8_t t);
int world_villages(uint32_t seed);
bool house_anchor(uint32_t seed, int x, int y); // top-left tile of a 2x2 house

// game
void game_new(Game* g, uint32_t seed);
void game_tick(Game* g);
void game_key(Game* g, uint8_t key, uint8_t type);
void game_set_idle(Game* g, bool on, const char* why);
uint8_t game_darkness(const Game* g); // 0 day .. 16 night
bool game_is_night(const Game* g);
int game_atk(const Game* g);
int game_def(const Game* g);
int game_xp_need(const Game* g);
int game_lamp(const Game* g); // radius of the hero's own light, pixels
bool ent_big(const Ent* e); // bosses stand on 2x2 tiles, x, y the top left
bool ent_foe(const Ent* e);
bool spike_up(const Game* g, int x, int y);
bool tele_hits(const Tele* t, int x, int y); // would the blow land on this tile
bool game_goal(const Game* g, int tale, int* x, int* y); // where a tale leads next
int quest_have(const Game* g);
void quest_brief(const Game* g, char* out, int n); // for the corner of the screen
bool tale_wants(const Game* g, int npc); // is this storyteller waiting to speak to the hero
void game_hero_px(const Game* g, int* x, int* y); // hero's world pixel position
void ent_px(const Ent* e, int* x, int* y);

// menus: line i of the current list screen, returns the number of lines
int game_menu(const Game* g, int i, char* out, int n);
const char* game_menu_title(const Game* g);

// tables shared with the renderer
extern const char* const WPN_NAME[4];
extern const char* const ARM_NAME[4];
extern const char* const LAMP_NAME[3];
extern const uint8_t LAMP_R[3];
extern const char* const LOOT_NAME[L_COUNT];
extern const char* const MON_NAME[E_COUNT];
extern const char* const MAT_NAME[M_COUNT];
extern const char* const FISH_NAME[F_COUNT];
extern const char* const PET_NAME[PET_COUNT];
extern const char* const RELIC_NAME[N_DOOR];
extern const char* const REGION_NAME[R_COUNT];
extern const char* const DUN_NAME[N_DOOR];

// The story's words live in assets/tales.bin (built from tales.txt by tools/gen_tales.py), read a
// passage at a time: on the Flipper from the SD card, in the tests from the file. Returns bytes read.
extern int (*tale_read)(uint32_t off, void* buf, int n);

// save blob
#define SAVE_MAGIC  0x31464E4C // "LNF1", 1.0
#define SAVE_MAGIC2 0x32464E4C // "LNF2", 1.1: the same, then the new fields
#define SAVE_SIZE   384
int game_save(const Game* g, uint8_t* buf); // returns bytes written (<= SAVE_SIZE)
bool game_load(Game* g, const uint8_t* buf, int len);
