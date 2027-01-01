// Pocket Angler - loot, trinkets, lures, bait and snags: static tables,
// modifier getters and deterministic rolls. See loot.h for the contract.

#include "loot.h"
#include "game_internal.h"

#include <string.h>

// ---------------------------------------------------------------------------
// Tables
// ---------------------------------------------------------------------------

const TrinketInfo TRINKETS[TrinketCount] = {
    // name, one-line effect, rarity
    {"COMPASS", "PERFECT +20%", RarityRare},
    {"SPOON", "LUCK +1", RarityRare},
    {"ANCHOR", "SNAP +40", RarityRare},
    {"FEATHER", "BIG CUT -6", RarityLegendary},
    {"FLOAT", "STRIKE +150MS", RarityRare},
    {"PENNY", "COINS +10%", RarityRare},
    {"BLOOD HOOK", "CURSED: FASTER, SNAP -60", RarityLegendary},
    {"TOOTH", "BOUNTY +25%", RarityRare},
};

const TrinketInfo* game_trinket_info(uint8_t id) {
    if(id >= TrinketCount) return NULL;
    return &TRINKETS[id];
}

// species order: MINNOW, PERCH, BREAM, PIKE, CATFISH, GOLDEN CARP
const LureInfo LURES[LureCount] = {
    {"FLOAT", "NEUTRAL", {100, 100, 100, 100, 100, 100}, 100, 100},
    {"SPOON", "PIKE / CATFISH", {80, 90, 100, 250, 150, 120}, 90, 100},
    {"JIG", "BOTTOM / JIG +50%", {50, 80, 130, 90, 200, 200}, 110, 150},
};

const BaitInfo BAITS[BaitCount] = {
    {"WORM", "ALL ROUND", 85, {100, 100, 100, 100, 100, 100}, 1},
    {"MAGGOT", "FAST BITES", 65, {100, 100, 100, 100, 100, 100}, 0},
    {"MINNOW", "PIKE & CATFISH", 100, {100, 100, 100, 180, 150, 100}, 0},
    {"CHEESE", "GOLDEN CARP", 110, {100, 100, 100, 100, 100, 300}, 0},
};

const SnagInfo SNAGS[SnagCount] = {
    {"OLD BOOT", "SEABED JUNK", 0, 1},
    {"TIN CAN", "COINS ON THE SEABED", 2, 6},
    {"RIVER BOTTLE", "MESSAGE INSIDE", 8, 12},
    {"SUNKEN CRATE", "TREASURE ON THE SEABED", 18, 35},
};

// LEGACY slot bounds (world x, px, inclusive) kept only so old render code
// compiles. The real per-save placement is random: loot_snag_present() +
// loot_snag_x() hash save.loot_seed into these slots. Snags do not bite: the
// player rows over one, bottoms the lure (Down) and tugs it free.
const SnagSpot SNAG_SPOTS[SnagCount] = {
    {SNAG_SLOT_BOOT_X0, SNAG_SLOT_BOOT_X1, SnagBoot},
    {SNAG_SLOT_CAN_X0, SNAG_SLOT_CAN_X1, SnagCan},
    {SNAG_SLOT_BOTTLE_X0, SNAG_SLOT_BOTTLE_X1, SnagBottle},
    {SNAG_SLOT_CRATE_X0, SNAG_SLOT_CRATE_X1, SnagCrate},
};

// ---------------------------------------------------------------------------
// Selection / collection accessors
// ---------------------------------------------------------------------------

uint8_t game_trinket_equipped(const GameState* state) {
    uint8_t id = state->save.trinket_equipped;
    if(id >= TrinketCount) return NO_TRINKET;
    if((state->save.trinkets_mask & (uint16_t)(1u << id)) == 0) return NO_TRINKET;
    return id;
}

bool game_has_trinket(const GameState* state, uint8_t id) {
    if(id >= TrinketCount) return false;
    return (state->save.trinkets_mask & (uint16_t)(1u << id)) != 0;
}

uint8_t game_lure_selected(const GameState* state) {
    uint8_t id = state->save.lure_selected;
    if(id >= LureCount) return LureFloat;
    if((state->save.lures_mask & (uint8_t)(1u << id)) == 0) return LureFloat;
    return id;
}

bool game_has_lure(const GameState* state, uint8_t id) {
    if(id >= LureCount) return false;
    return (state->save.lures_mask & (uint8_t)(1u << id)) != 0;
}

uint8_t game_bait_selected(const GameState* state) {
    uint8_t id = state->save.bait_selected;
    return id < BaitCount ? id : (uint8_t)BaitWorm;
}

uint8_t game_bait_charges(const GameState* state, uint8_t id) {
    if(id >= BaitCount) return 0;
    return state->save.bait_count[id];
}

// ---------------------------------------------------------------------------
// Modifier getters
// ---------------------------------------------------------------------------

int16_t game_mod_perfect_window_pct(const GameState* state) {
    return game_trinket_equipped(state) == TrinketCompass ? 120 : 100;
}

int16_t game_mod_snap_bonus(const GameState* state) {
    switch(game_trinket_equipped(state)) {
    case TrinketAnchor:
        return 40;
    case TrinketBloodHook:
        return -60;
    default:
        return 0;
    }
}

int16_t game_mod_strike_window_ms_add(const GameState* state) {
    return game_trinket_equipped(state) == TrinketFloat ? 150 : 0;
}

int16_t game_mod_big_cut_delta(const GameState* state) {
    return game_trinket_equipped(state) == TrinketFeather ? -6 : 0;
}

int16_t game_mod_coin_pct(const GameState* state) {
    return game_trinket_equipped(state) == TrinketPenny ? 110 : 100;
}

int16_t game_mod_bounty_pct(const GameState* state) {
    return game_trinket_equipped(state) == TrinketTooth ? 125 : 100;
}

int16_t game_mod_luck(const GameState* state) {
    int16_t luck = (int16_t)BAITS[game_bait_selected(state)].luck_add;
    if(game_trinket_equipped(state) == TrinketSpoon) luck += 1;
    return luck;
}

int16_t game_mod_settle_pct(const GameState* state) {
    int32_t lure = (int32_t)LURES[game_lure_selected(state)].settle_pct;
    int32_t bait = (int32_t)BAITS[game_bait_selected(state)].settle_pct;
    int32_t pct = lure * bait / 100;
    if(game_trinket_equipped(state) == TrinketBloodHook) pct = pct * 75 / 100;
    return (int16_t)pct;
}

int16_t game_mod_species_weight_pct(const GameState* state, uint8_t species) {
    if(species >= SPECIES_COUNT) return 100;
    int32_t lure = (int32_t)LURES[game_lure_selected(state)].species_pct[species];
    int32_t bait = (int32_t)BAITS[game_bait_selected(state)].species_pct[species];
    return (int16_t)(lure * bait / 100);
}

int16_t game_mod_jig_pulse_pct(const GameState* state) {
    return LURES[game_lure_selected(state)].jig_pulse_pct;
}

// ---------------------------------------------------------------------------
// Bait-gated wrappers (selected bait only counts while it has charges)
// ---------------------------------------------------------------------------

bool game_bait_active(const GameState* state) {
    return game_bait_charges(state, game_bait_selected(state)) > 0;
}

int16_t game_mod_luck_active(const GameState* state) {
    int16_t luck = game_mod_luck(state);
    if(!game_bait_active(state)) luck -= BAITS[game_bait_selected(state)].luck_add;
    return luck;
}

int16_t game_mod_settle_pct_active(const GameState* state) {
    if(game_bait_active(state)) return game_mod_settle_pct(state);
    int32_t pct = (int32_t)LURES[game_lure_selected(state)].settle_pct;
    if(game_trinket_equipped(state) == TrinketBloodHook) pct = pct * 75 / 100;
    return (int16_t)pct;
}

int16_t game_mod_species_weight_pct_active(const GameState* state, uint8_t species) {
    if(species >= SPECIES_COUNT) return 100;
    if(game_bait_active(state)) return game_mod_species_weight_pct(state, species);
    return LURES[game_lure_selected(state)].species_pct[species];
}

// ---------------------------------------------------------------------------
// Drop rolls
// ---------------------------------------------------------------------------

static void drop_clear(LootDrop* out) {
    if(out == NULL) return;
    out->kind = LootNone;
    out->id = 0;
    out->amount = 0;
}

// Pick a random unowned trinket. Duplicates are never rolled; if every trinket
// is owned the roll is lost (returns false).
static bool drop_trinket(GameState* state, LootDrop* out) {
    uint16_t mask = state->save.trinkets_mask;
    uint8_t left = 0;
    for(uint8_t i = 0; i < TrinketCount; i++) {
        if((mask & (uint16_t)(1u << i)) == 0) left++;
    }
    if(left == 0) return false;

    uint8_t pick = (uint8_t)(rng_next(state) % left);
    uint8_t id = 0;
    for(uint8_t i = 0; i < TrinketCount; i++) {
        if((mask & (uint16_t)(1u << i)) != 0) continue;
        if(pick == 0) {
            id = i;
            break;
        }
        pick--;
    }
    state->save.trinkets_mask |= (uint16_t)(1u << id);
    state->save_dirty = true;
    // drop_trinket only ever picks an unowned trinket, so this grant is new;
    // loot_roll_catch / loot_snag_apply turn this flag into the card state.
    state->result_trinket_new = true;
    if(out != NULL) {
        out->kind = LootTrinket;
        out->id = id;
        out->amount = 0;
    }
    return true;
}

// Pick a random lure that is not yet owned. Returns false when all are owned.
static bool drop_lure(GameState* state, LootDrop* out) {
    uint8_t mask = state->save.lures_mask;
    uint8_t left = 0;
    for(uint8_t i = 0; i < LureCount; i++) {
        if((mask & (uint8_t)(1u << i)) == 0) left++;
    }
    if(left == 0) return false;

    uint8_t pick = (uint8_t)(rng_next(state) % left);
    uint8_t id = 0;
    for(uint8_t i = 0; i < LureCount; i++) {
        if((mask & (uint8_t)(1u << i)) != 0) continue;
        if(pick == 0) {
            id = i;
            break;
        }
        pick--;
    }
    state->save.lures_mask |= (uint8_t)(1u << id);
    state->save_dirty = true;
    if(out != NULL) {
        out->kind = LootLure;
        out->id = id;
        out->amount = 0;
    }
    return true;
}

// Add 1..3 charges of a random bait, capped at BAIT_MAX. If the chosen stack
// is already full the drop is lost (returns false).
static bool drop_bait(GameState* state, LootDrop* out) {
    uint8_t id = (uint8_t)(rng_next(state) % BaitCount);
    uint8_t want =
        (uint8_t)(BAIT_DROP_MIN + rng_next(state) % (BAIT_DROP_MAX - BAIT_DROP_MIN + 1u));
    uint8_t have = state->save.bait_count[id];
    uint8_t room = have < BAIT_MAX ? (uint8_t)(BAIT_MAX - have) : 0;
    uint8_t add = want < room ? want : room;
    if(add == 0) return false;

    state->save.bait_count[id] = (uint8_t)(have + add);
    state->save_dirty = true;
    if(out != NULL) {
        out->kind = LootBait;
        out->id = id;
        out->amount = add;
    }
    return true;
}

// One d100 roll shared by the landing table and the crate bonus table: the
// first `trinket_pct` points pick a trinket, the next `lure_pct` a lure, the
// next `bait_pct` bait; the remainder is no drop.
static bool loot_roll_table(
    GameState* state,
    uint16_t trinket_pct,
    uint16_t lure_pct,
    uint16_t bait_pct,
    LootDrop* out) {
    drop_clear(out);
    uint16_t total = (uint16_t)(trinket_pct + lure_pct + bait_pct);
    if(total == 0) return false;
    uint32_t roll = rng_next(state) % 100u;
    if(roll < trinket_pct) return drop_trinket(state, out);
    if(roll < (uint32_t)trinket_pct + lure_pct) return drop_lure(state, out);
    if(roll < total) return drop_bait(state, out);
    return false;
}

bool loot_roll_catch(GameState* state, uint8_t species, uint16_t cm, bool big, LootDrop* out) {
    (void)species;
    (void)cm;
    state->result_trinket_new = false;
    uint16_t trinket_pct = big ? TRINKET_DROP_BIG_PCT : TRINKET_DROP_PCT;
    return loot_roll_table(state, trinket_pct, LURE_DROP_PCT, BAIT_DROP_PCT, out);
}

// ---------------------------------------------------------------------------
// Random per-save seabed placement (pure; see loot.h)
// ---------------------------------------------------------------------------

// Small integer hash (no rng stream use): mixes the save's loot_seed with a
// per-purpose salt so presence and position draws are independent streams.
static uint32_t snag_hash(uint16_t seed, uint8_t salt) {
    uint32_t h = 0x9E3779B9u ^ ((uint32_t)seed * 0x85EBCA6Bu);
    h ^= (uint32_t)salt * 0xC2B2AE35u;
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}

// Raw presence mask (ignores snags_mask): per-type hash roll plus the rule
// that at least one of BOOT/CAN/BOTTLE is present (BOOT is forced).
static uint8_t snag_presence_raw(uint16_t seed) {
    static const uint8_t pct[SnagCount] = {
        SNAG_PRESENT_PCT_BOOT,
        SNAG_PRESENT_PCT_CAN,
        SNAG_PRESENT_PCT_BOTTLE,
        SNAG_PRESENT_PCT_CRATE,
    };
    uint8_t mask = 0;
    for(uint8_t i = 0; i < SnagCount; i++) {
        uint32_t roll = snag_hash(seed, (uint8_t)(0x10u + i)) % 100u;
        if(roll < pct[i]) mask |= (uint8_t)(1u << i);
    }
    uint8_t non_crate =
        (uint8_t)(mask & (uint8_t)((1u << SnagBoot) | (1u << SnagCan) | (1u << SnagBottle)));
    if(non_crate == 0) mask |= (uint8_t)(1u << SnagBoot);
    return mask;
}

bool loot_snag_present(const GameState* state, uint8_t id) {
    if(state == NULL || id >= SnagCount) return false;
    uint8_t bit = (uint8_t)(1u << id);
    // World refresh: a snag hauled THIS trip is gone until the next trip.
    if((state->snag_trip_mask & bit) != 0) return false;
    // The bottle pays once per SAVE: once collected it never respawns.
    if(id == SnagBottle && (state->save.snags_mask & bit) != 0) return false;
    return (snag_presence_raw(state->save.loot_seed) & bit) != 0;
}

int16_t loot_snag_x(const GameState* state, uint8_t id) {
    if(state == NULL || id >= SnagCount) return 0;
    int16_t x0;
    int16_t x1;
    switch((SnagId)id) {
    case SnagBoot:
        x0 = SNAG_SLOT_BOOT_X0;
        x1 = SNAG_SLOT_BOOT_X1;
        break;
    case SnagCan:
        x0 = SNAG_SLOT_CAN_X0;
        x1 = SNAG_SLOT_CAN_X1;
        break;
    case SnagBottle:
        x0 = SNAG_SLOT_BOTTLE_X0;
        x1 = SNAG_SLOT_BOTTLE_X1;
        break;
    case SnagCrate:
    default:
        x0 = SNAG_SLOT_CRATE_X0;
        x1 = SNAG_SLOT_CRATE_X1;
        break;
    }
    uint32_t span = (uint32_t)(x1 - x0 + 1);
    return (int16_t)(x0 +
                     (int16_t)(snag_hash(state->save.loot_seed, (uint8_t)(0x20u + id)) % span));
}

uint8_t loot_snag_count(const GameState* state) {
    uint8_t n = 0;
    for(uint8_t i = 0; i < SnagCount; i++) {
        if(loot_snag_present(state, i)) n++;
    }
    return n;
}

bool loot_snag_at(const GameState* state, int32_t world_x, int32_t lure_y, SnagId* out) {
    if(state == NULL) return false;
    if(lure_y < SNAG_MIN_LURE_Y || lure_y > LURE_Y_MAX) return false;
    for(uint8_t i = 0; i < SnagCount; i++) {
        if(!loot_snag_present(state, i)) continue;
        int32_t x = loot_snag_x(state, i);
        int32_t dx = world_x - x;
        if(dx < 0) dx = -dx;
        if(dx <= SNAG_HIT_HALF_W) {
            if(out != NULL) *out = (SnagId)i;
            return true;
        }
    }
    return false;
}

bool loot_snag_apply(GameState* state, SnagId id, LootDrop* out) {
    drop_clear(out);
    if(state == NULL || id >= SnagCount) return false;

    // Only a snag that is actually on the seabed this trip can be hauled: a
    // snag caught earlier this trip (trip mask) or an already-collected
    // bottle (save mask) is refused and pays nothing.
    if(!loot_snag_present(state, id)) return false;

    state->result_trinket_new = false;

    const SnagInfo* info = &SNAGS[id];
    uint32_t span = (uint32_t)info->coins_max - (uint32_t)info->coins_min + 1u;
    uint8_t coins = (uint8_t)(info->coins_min + (uint8_t)(rng_next(state) % span));

    state->save.coins += coins;
    // Gone for the rest of this trip; kept in snags_mask as the permanent
    // collection (and the bottle once-per-save latch).
    state->snag_trip_mask |= (uint8_t)(1u << id);
    state->save.snags_mask |= (uint8_t)(1u << id);
    state->save_dirty = true;

    LootDrop primary = {LootSnag, (uint8_t)id, coins};
    if(out != NULL) *out = primary;
    state->result_drop = primary;

    if(id == SnagCrate) {
        LootDrop extra;
        if(loot_roll_table(state, CRATE_TRINKET_PCT, CRATE_LURE_PCT, CRATE_BAIT_PCT, &extra)) {
            state->result_drop = extra;
            return true;
        }
    }
    return false;
}
