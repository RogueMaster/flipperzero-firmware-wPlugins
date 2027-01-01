// Pocket Angler - loot, trinkets, lures, bait and snag data layer.
//
// Pure data + deterministic rules (no furi/storage, integer only). The
// tables and modifier getters are what the gameplay formulas (L) and the UI
// (U) code against; the roll functions are called from the landing / wait
// hooks. Enums and LootDrop live in game.h (included by this header, and
// game.h includes this header last so a plain `#include "game.h"` exposes
// everything here too).
//
// Save v3 owns the collection state: trinkets_mask / lures_mask / snags_mask /
// trophies_mask plus the selected ids and per-bait charges.

#pragma once

#include "game.h"

#include <stdbool.h>
#include <stdint.h>

// ---------------------------------------------------------------------------
// Tables (defined in src/game/loot.c)
// ---------------------------------------------------------------------------

typedef struct {
    const char* name; // short uppercase label (fits the 3x5 / 5x7 UI fonts)
    const char* desc; // one-line effect
    Rarity rarity; // Rare for the six utility trinkets, Legendary for FEATHER/BLOOD HOOK
} TrinketInfo;

extern const TrinketInfo TRINKETS[TrinketCount];

// Trinket table accessor (NULL for an invalid id). TRINKETS[id].rarity is the
// rarity shown on the rarity card (game_rarity_name() gives the label).
const TrinketInfo* game_trinket_info(uint8_t id);

typedef struct {
    const char* name;
    const char* desc;
    int16_t species_pct[SPECIES_COUNT]; // weight multiplier per species (100 = neutral)
    int16_t settle_pct; // interest / settle timer multiplier (100 = neutral)
    int16_t jig_pulse_pct; // jig pulse strength multiplier (100 = neutral)
} LureInfo;

extern const LureInfo LURES[LureCount];

typedef struct {
    const char* name;
    const char* desc;
    int16_t settle_pct; // interest / settle timer multiplier (100 = neutral)
    int16_t species_pct[SPECIES_COUNT]; // weight multiplier per species (100 = neutral)
    int16_t luck_add; // additive rarity luck (0 = neutral)
} BaitInfo;

extern const BaitInfo BAITS[BaitCount];

typedef struct {
    const char* name;
    const char* desc;
    uint8_t coins_min; // payout range (inclusive)
    uint8_t coins_max;
} SnagInfo;

extern const SnagInfo SNAGS[SnagCount];

// LEGACY (deprecated, kept only so old render code compiles): the per-type
// placement SLOTS, not fixed spots. The real placement is random per save via
// loot_snag_present() / loot_snag_x(); the renderer should use those two.
typedef struct {
    int16_t x0; // slot bounds (inclusive)
    int16_t x1;
    uint8_t id; // SnagId
} SnagSpot;

extern const SnagSpot SNAG_SPOTS[SnagCount];

// Lure depth (px) that counts as "on the bottom": the lure must be paid out
// deep (Down) to at least this row (up to LURE_Y_MAX = 51) before a snag can
// be hooked.
#define SNAG_MIN_LURE_Y 47

// Per-catch landing drop chances (percent). `big` uses the trinket chance for
// the large size class. Only lures not yet owned are ever rolled.
#define TRINKET_DROP_PCT     3
#define TRINKET_DROP_BIG_PCT 12
#define LURE_DROP_PCT        1
#define BAIT_DROP_PCT        6
#define BAIT_DROP_MIN        1u
#define BAIT_DROP_MAX        3u

// Sunken crate bonus item chances (percent), rolled when the crate is struck.
// Crates are the trinket source: 60% trinket, 5% lure, 20% bait, 15% nothing.
#define CRATE_TRINKET_PCT 60
#define CRATE_LURE_PCT    5
#define CRATE_BAIT_PCT    20

// Random per-TRIP seafloor placement (world refresh): start_trip advances
// save.loot_seed and clears snag_trip_mask, so every trip leaving the dock
// gets a fresh layout. Presence chance per type (percent, from the trip
// seed): CRATE 50 (not every trip), BOOT 85, CAN 80, BOTTLE 65. If none of
// BOOT/CAN/BOTTLE rolls present, BOOT is forced present so every trip always
// has at least one non-crate snag. Pure functions, never consume rng.
#define SNAG_PRESENT_PCT_BOOT   85u
#define SNAG_PRESENT_PCT_CAN    80u
#define SNAG_PRESENT_PCT_BOTTLE 65u
#define SNAG_PRESENT_PCT_CRATE  50u
// Placement slots (world x centre ranges, inclusive): crate sits furthest out.
#define SNAG_SLOT_BOOT_X0       56
#define SNAG_SLOT_BOOT_X1       120
#define SNAG_SLOT_CAN_X0        130
#define SNAG_SLOT_CAN_X1        200
#define SNAG_SLOT_BOTTLE_X0     210
#define SNAG_SLOT_BOTTLE_X1     270
#define SNAG_SLOT_CRATE_X0      280
#define SNAG_SLOT_CRATE_X1      340
// Half-width (px) of the tug hit window around a snag's world x centre.
#define SNAG_HIT_HALF_W         6

// ---------------------------------------------------------------------------
// Selection / collection accessors
// ---------------------------------------------------------------------------

uint8_t game_trinket_equipped(const GameState* state); // TrinketId or NO_TRINKET
bool game_has_trinket(const GameState* state, uint8_t id);
uint8_t game_lure_selected(const GameState* state); // LureId
bool game_has_lure(const GameState* state, uint8_t id);
uint8_t game_bait_selected(const GameState* state); // BaitId
uint8_t game_bait_charges(const GameState* state, uint8_t id); // 0..BAIT_MAX

// ---------------------------------------------------------------------------
// Modifier getters (selected trinket + selected lure + selected bait)
//
// Multipliers are integer percent (100 = neutral); deltas/additions are named
// *_delta / *_add. All are pure and may return neutral when nothing is
// equipped. Bait modifiers apply the selected bait unconditionally: callers
// that want the old "bait only while charges last" rule should gate them on
// game_bait_charges(state, game_bait_selected(state)) > 0.
// ---------------------------------------------------------------------------

int16_t game_mod_perfect_window_pct(const GameState* state); // 120 with COMPASS, else 100
int16_t game_mod_snap_bonus(const GameState* state); // +40 ANCHOR, -60 BLOOD HOOK, else 0
int16_t game_mod_strike_window_ms_add(const GameState* state); // +150 FLOAT, else 0
int16_t game_mod_big_cut_delta(const GameState* state); // -6 FEATHER, else 0
int16_t game_mod_coin_pct(const GameState* state); // 110 PENNY, else 100
int16_t game_mod_bounty_pct(const GameState* state); // 125 TOOTH, else 100
int16_t game_mod_luck(const GameState* state); // SHINY SPOON +1 + bait luck_add
int16_t game_mod_settle_pct(const GameState* state); // lure x bait /100, BLOOD HOOK x75/100
int16_t game_mod_species_weight_pct(const GameState* state, uint8_t species); // lure x bait /100
int16_t game_mod_jig_pulse_pct(const GameState* state); // selected lure jig_pulse_pct

// ---------------------------------------------------------------------------
// Deterministic drop rolls (consume rng_next(state) only for actual rolls).
// All outputs are initialised to {LootNone, 0, 0} on failure.
// ---------------------------------------------------------------------------

// Landing drop: rolls trinket (3%, 12% for a big fish) / lure (1%, unowned
// only) / bait (6%, 1..3 charges added to bait_count, capped at BAIT_MAX).
// New trinkets/lures are marked in trinkets_mask/lures_mask and save_dirty is
// set; duplicate trinkets and owned lures are never rolled (the roll is simply
// lost, keeping the table honest). `species` and `cm` are reserved for future
// weighting and currently unused. Returns true when `out` holds a drop.
bool loot_roll_catch(GameState* state, uint8_t species, uint16_t cm, bool big, LootDrop* out);

// Random per-trip seafloor placement. Both are PURE functions of the trip
// state (save.loot_seed, snag_trip_mask, and save.snags_mask for the bottle):
// no rng draw, no mutation.
//
// loot_snag_present: false once the snag was hauled THIS trip (snag_trip_mask
// bit: it vanishes until the next trip re-rolls the world in start_trip),
// false for the bottle once it was ever collected (save.snags_mask bit: the
// bottle pays once per save and then never respawns), and false when the
// type's presence roll is absent. The presence rolls come from hashing
// loot_seed with a per-type salt; CRATE ~50%, BOOT ~85%, CAN ~80%, BOTTLE
// ~65%. If none of BOOT/CAN/BOTTLE is present, BOOT is forced present (every
// trip has at least one non-crate snag).
bool loot_snag_present(const GameState* state, uint8_t id);

// loot_snag_x: world x centre for a snag type, hashed from loot_seed inside
// its slot (BOOT 56..120, CAN 130..200, BOTTLE 210..270, CRATE 280..340) so
// types never overlap and the crate sits furthest out. Valid for every id.
int16_t loot_snag_x(const GameState* state, uint8_t id);

// Count of currently present (not yet hauled this trip) snags.
uint8_t loot_snag_count(const GameState* state);

// True when the lure at (world_x, lure_y) (whole px, same coordinates as
// game_lure_x/game_lure_y) is within SNAG_HIT_HALF_W of a PRESENT snag's
// loot_snag_x and deep enough (SNAG_MIN_LURE_Y <= lure_y <= LURE_Y_MAX).
// `out` receives the snag id. Pure/geometric: no rng; snags hauled this trip
// (snag_trip_mask bit) are skipped, so a hauled snag can never be hooked
// again until the next trip's world refresh.
bool loot_snag_at(const GameState* state, int32_t world_x, int32_t lure_y, SnagId* out);

// Resolve a snag the player has tugged free (L calls this once the lure is
// hauled): pays coins in [coins_min, coins_max] (rng, inclusive) into
// save.coins, sets the snag_trip_mask bit (gone for the rest of the trip) and
// the permanent snags_mask bit (collection / bottle once-per-save latch),
// marks save_dirty, and always fills `out` with the result-card drop
// {LootSnag, id, coins}. Only a snag that loot_snag_present() says is on the
// seabed this trip can be hauled: anything else produces {LootNone,0,0}, pays
// nothing and returns false. A sunken crate also rolls its bonus item (CRATE_*_PCT: 60%
// trinket, 5% lure, 20% bait, 15% nothing): when that succeeds the function
// returns true, the bonus is granted to the save, and state->result_drop is
// replaced with the bonus item (the snag itself is still in `out`). Whenever
// a trinket is granted (here or in loot_roll_catch) state->result_trinket_new
// is set to true for the rarity card. Out-of-range ids produce LootNone and
// no payment.
bool loot_snag_apply(GameState* state, SnagId id, LootDrop* out);
