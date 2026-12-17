#pragma once

#include <stdbool.h>
#include <stdint.h>

#define UC_W           10
#define UC_H           7
#define UC_MAX_ENEMIES 12
#define UC_MAX_LASERS  2
#define UC_FLOORS      5
#define UC_MAX_HP      10
#define UC_WIN_CYCLE   6

typedef struct {
    int8_t x;
    int8_t y;
} UcPos;

typedef enum {
    UcScav,
    UcRam,
    UcMortar,
    UcCoil,
    UcFurnace,
    UcSwitchboard,
    UcHowitzer,
    UcPincer,
    UcBreaker,
    UcCourier,
    UcVolatile,
    UcSplitter,
    UcSpark,
    UcCapacitor,
    UcWarden,
} UcType;
enum {
    UcFloorTile,
    UcSolid,
    UcCracked
};
#define UC_LIVE_PAD UINT8_MAX
typedef enum {
    UcSweepIdle,
    UcSweepRow,
    UcSweepColumn,
    UcOpenFirst,
    UcOpenLast,
    UcRelocating
} UcSweep;
typedef enum {
    UcBolt,
    UcBlast,
    UcBlink,
    UcToolCount
} UcTool;
typedef enum {
    UcStandard,
    UcOverclock,
    UcGauntlet,
    UcDifficultyCount
} UcDifficulty;

typedef struct {
    UcPos start;
    UcPos step;
    int length;
    int phase;
} UcLaser;

typedef struct {
    UcType type;
    UcPos pos;
    int hp;
    bool aiming;
    UcPos target;
    UcPos segments[2];
    int segment_count;
    bool venting;
    UcSweep sweep;
    int fuse;
    int recovery;
    unsigned volleys;
    int bank_size;
    int relay_jumps;
    int echo_line;
    int surge_fuse;
    UcPos surge_cell;
    bool summoned;
    bool key_carrier;
    UcPos facing;
    UcPos dent_direction;
    UcPos aftershock_cell;
    int aftershock_eta;
    bool charged;
    bool guard_spent;
    bool shoved;
    bool shedding;
    bool belly;
} UcEnemy;

typedef enum {
    UcPlaying,
    UcShop,
    UcWon,
    UcDead
} UcPhase;
typedef enum {
    UcRepair,
    UcPower,
    UcShove,
    UcHull,
    UcReach,
    UcCoolant,
    UcMod,
    UcOverkill,
    UcReactor,
    UcItemCount,
} UcItem;
typedef enum {
    UcDrive,
    UcPlating,
    UcCounter,
    UcCoreCount
} UcCore;
typedef enum {
    UcReady,
    UcMoved,
    UcWaited,
    UcWall,
    UcStrike,
    UcPushed,
    UcSalvaged,
    UcHurt,
    UcWarning,
    UcMissed,
    UcFriendlyFire,
    UcRepaired,
    UcUpgraded,
    UcNoSale,
    UcWeakHit,
    UcPlated,
    UcBoltHit,
    UcBoltMiss,
    UcLocked,
    UcCooling,
    UcCoreDown,
    UcShielded,
    UcBlastFired,
    UcBlinked,
    UcNoLanding,
    UcCoreShift,
    UcTailOnly,
    UcWallCrash,
    UcRearOnly,
    UcSecurity,
    UcAlarm,
    UcLaserHit,
    UcDentedWall,
    UcBreach,
    UcWard,
} UcEvent;

typedef enum {
    UcImpact,
    UcScrapped,
    UcDebris,
    UcDetonation,
    UcMeltdown
} UcEffect;
typedef struct {
    UcPos pos;
    uint8_t kind;
} UcParticle;

// Collected during one paid action. The renderer never advances combat.
typedef struct {
    UcParticle particles[UC_MAX_ENEMIES + 6];
    int count;
    uint16_t dead;
    int kills;
    bool core_down;
    bool hurt;
    bool chain_reaction;
} UcEffects;

typedef struct {
    int floor;
    int hp;
    int max_hp;
    int scrap;
    int power;
    int shove;
    int turn;
    int kills;
    int cycle;
    int reach;
    int reload;
    int cooldown;
    int counter;
    bool mod;
    bool overkill;
    bool reactor;
    uint32_t score;
    int clean_rooms;
    int chain;
    int best_chain;
    int room_start;
    bool room_hit;
    bool quick_boss;
    UcTool tool;
    bool repair_used;
    UcDifficulty difficulty;
    bool cycle_service;
    uint32_t rng;
    uint8_t walls[UC_H][UC_W];
    uint8_t heat[UC_H][UC_W];
    UcPos bombs[UC_MAX_ENEMIES + 1];
    int bomb_count;
    UcEffects effects;
    UcPos player;
    UcPos lift;
    bool alarm_live;
    UcPos alarm;
    int laser_count;
    UcLaser lasers[UC_MAX_LASERS];
    UcEnemy enemies[UC_MAX_ENEMIES];
    int enemy_count;
    UcPhase phase;
    UcEvent event;
} UcGame;

void uc_generate(UcGame* game);
void uc_new(UcGame* game, uint32_t seed);
void uc_new_run(UcGame* game, uint32_t seed, UcTool tool);
void uc_new_run_mode(UcGame* game, uint32_t seed, UcTool tool, UcDifficulty difficulty);
int uc_floor_count(UcDifficulty difficulty);
UcType uc_cycle_boss(int cycle);
int uc_repair_amount(const UcGame* game);
int uc_workshop_cycle(const UcGame* game);
int uc_power_cap(int cycle);
const char* uc_rank(const UcGame* game);
int uc_reload_turns(const UcGame* game);
void uc_act(UcGame* game, int dx, int dy);
bool uc_fire(UcGame* game, int dx, int dy);
bool uc_use_power(UcGame* game, int dx, int dy);
bool uc_bolt_passes(const UcGame* game, const UcEnemy* enemy, UcPos cell, uint16_t pierced);
bool uc_blast_cell(const UcGame* game, UcPos pos);
bool uc_blink_dest(const UcGame* game, int dx, int dy, UcPos* out);
bool uc_blink_pinned(const UcGame* game);
bool uc_lift_locked(const UcGame* game);
int uc_enemy_at(const UcGame* game, UcPos cell);
void uc_descend(UcGame* game);
void uc_take_core(UcGame* game, UcCore core);
bool uc_can_take_core(const UcGame* game, UcCore core);
int uc_reach_cap(UcTool tool);
bool uc_buy(UcGame* game, UcItem item);
int uc_price(const UcGame* game, UcItem item);
bool uc_can_buy(const UcGame* game, UcItem item);
bool uc_item_maxed(const UcGame* game, UcItem item);
bool uc_marked(const UcGame* game, UcPos pos);
int uc_enemy_threat_eta(const UcGame* game, UcPos pos);
int uc_threat_eta(const UcGame* game, UcPos pos);
bool uc_laser_cell(const UcLaser* laser, UcPos pos);
UcLaser uc_laser_path(const UcGame* game, const UcLaser* laser);
int uc_laser_eta(const UcLaser* laser, UcPos pos);
bool uc_relay_pad(UcPos pos);
bool uc_sweep_echo(const UcEnemy* enemy);
bool uc_breaker_spent_lane(const UcEnemy* enemy);
bool uc_warded(const UcGame* game, const UcEnemy* enemy);
bool uc_furnace_weak(const UcEnemy* enemy, UcPos cell);
bool uc_cracked(const UcGame* game, UcPos cell);
