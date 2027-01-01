// Pocket Angler - internal declarations shared between the game modules.
//
// Not part of the public API: main.c, save.c and the emulator only include
// game.h. Everything here is pure logic (no furi/storage dependencies).

#pragma once

#include "game.h"

#include <stdbool.h>
#include <stdint.h>

// Fixed-point scale: rates are milli-units so a dt never loses a remainder.
#define MILLI 1000

// ---------------------------------------------------------------------------
// Tables (game_data.c)
// ---------------------------------------------------------------------------

extern const SpeciesInfo SPECIES[SPECIES_COUNT];
extern const uint32_t RARITY_WEIGHT[RarityCount];
extern const int32_t SWEET_SPOT[3];
extern const ModeInfo MODES[];

// Habitat depth bands: where a lure has to be presented for a zone's species
// to be interested. With the scrollable world the habitats are depth bands
// only (a lure's x no longer matters): the fixed cast line swings the lure
// down under gravity, so a near cast settles shallow, a mid cast deeper, and
// a far cast bottoms out deep; releasing line (Down) sinks it deeper from one
// band into the next (near -> mid -> far).
typedef struct {
    int16_t y0, y1; // lure depth band (px, absolute play-field rows)
} Habitat;
extern const Habitat HABITATS[3];

// Depth bands (fish center y, px) that cruising fish of each zone swim in.
extern const int16_t ZONE_CY_MIN[3];
extern const int16_t ZONE_CY_MAX[3];

// ---------------------------------------------------------------------------
// Loot modifiers with the "bait only while charges last" gate (loot.c)
// ---------------------------------------------------------------------------

bool game_bait_active(const GameState* state);
int16_t game_mod_luck_active(const GameState* state);
int16_t game_mod_settle_pct_active(const GameState* state);
int16_t game_mod_species_weight_pct_active(const GameState* state, uint8_t species);

// Base large-class cut in cm (field pct 68 for the base rule; state-aware
// version applies the equipped trinket's big-cut delta).
uint32_t game_large_cut_cm(const GameState* state, uint8_t index);

// ---------------------------------------------------------------------------
// Small helpers (game_util.c)
// ---------------------------------------------------------------------------

uint32_t rng_next(GameState* state);
void queue_sfx(GameState* state, uint32_t sfx);
int32_t abs_i(int32_t v);
bool move_toward(int32_t* x, int32_t* y, int32_t tx, int32_t ty, int32_t step);
uint32_t isqrt_u64(uint64_t n);

// ---------------------------------------------------------------------------
// Fish population (game_fish.c)
// ---------------------------------------------------------------------------

void fish_populate(GameState* state);
void fish_update(GameState* state, int32_t dt);
void fish_calm_down(GameState* state);
bool fish_spook_focus(GameState* state);
void fish_cancel_focus(GameState* state);
bool fish_take_hooked(GameState* state, uint8_t* species_out, uint16_t* cm_out);
void fish_on_caught(GameState* state);
void fish_on_escaped(GameState* state);

// ---------------------------------------------------------------------------
// Cast / lure / retrieve (game_cast.c)
// ---------------------------------------------------------------------------

void cast_update(GameState* state, int32_t dt);
void cast_lock(GameState* state);
void lure_update(GameState* state, int32_t dt);
void lure_jig(GameState* state);
void retrieve_update(GameState* state, int32_t dt);

// ---------------------------------------------------------------------------
// Fishing line rope (game_line.c)
// ---------------------------------------------------------------------------

void line_update(GameState* state, int32_t dt);
void line_reset(GameState* state);

// ---------------------------------------------------------------------------
// Fight (game_fight.c)
// ---------------------------------------------------------------------------

void hook_fish(GameState* state);
void fight_update(GameState* state, int32_t dt);

// ---------------------------------------------------------------------------
// Flow transitions (game.c)
// ---------------------------------------------------------------------------

void enter_wait(GameState* state);
void advance_after_cast(GameState* state);

// Snag haul resolution (called from retrieve_update when the lure reaches the
// rod tip while state->snag_hooked != 0).
void snag_resolve(GameState* state);
