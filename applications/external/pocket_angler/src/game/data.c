// Pocket Angler - static data tables (species, modes, habitats) and their
// lookup accessors.

#include "game_internal.h"

// Mode selector entries (only the first one is playable for now).
const ModeInfo MODES[] = {
    {"OPEN WATER", 1, true},
    {"DEEP SEA", 3, false},
    {"RIVER", 2, false},
};
#define MODE_COUNT ((uint8_t)(sizeof(MODES) / sizeof(MODES[0])))

const SpeciesInfo SPECIES[SPECIES_COUNT] = {
    // name, rarity, base, cm_mult, zones, period, burst_len, strength, tire, min_cm, max_cm, power_pct
    // base_price tuned up slightly with the skewed bigfish size roll so the
    // mean coins per catch stays within ~5% of the old uniform-size economy.
    // power_pct is the typical pull at mid-size (75%..125% of it across the
    // species' cm range; see hook_fish): a MINNOW barely loads the line while
    // a CATFISH is a long grind on even a level-3 setup.
    {"MINNOW", RarityCommon, 8, 1, 0x1, 1050, 340, 380, 2, 5, 14, 30},
    {"PERCH", RarityCommon, 9, 1, 0x3, 1500, 450, 480, 3, 12, 30, 46},
    {"BREAM", RarityCommon, 8, 1, 0x2, 1900, 1000, 460, 3, 20, 46, 42},
    {"PIKE", RarityUncommon, 22, 2, 0x6, 1300, 450, 800, 3, 38, 92, 95},
    {"CATFISH", RarityRare, 48, 4, 0x4, 2300, 1100, 560, 5, 60, 130, 88},
    {"GOLDEN CARP", RarityLegendary, 170, 8, 0x4, 1600, 800, 680, 4, 30, 70, 92},
};

static const char* const RARITY_NAME[RarityCount] = {
    "COMMON",
    "UNCOMMON",
    "RARE",
    "LEGENDARY",
};

// Rarity weights used when rolling a fish (integer arithmetic only).
const uint32_t RARITY_WEIGHT[RarityCount] = {1000, 340, 110, 12};

// Sweet spot per cast zone (shallow / mid / deep) on the 0..1000 power scale.
const int32_t SWEET_SPOT[3] = {200, 500, 880};

// Depth bands only: the lure's x is irrelevant now that the world scrolls.
// The bands meet the three sweet-spot casts exactly: near hangs at y 32, mid
// at y 49 and far bottoms out at y 51; Down pays the line out 32 -> 51.
const Habitat HABITATS[3] = {
    {22, 36}, // near: shallow (MINNOW, PERCH)
    {37, 49}, // mid: (PERCH, BREAM, PIKE)
    {50, 51}, // far: deepest (PIKE, CATFISH, GOLDEN CARP)
};

// World landmarks (fixed world x). The first three bias the species roll
// while the lure is within their x-range (integer percent multipliers, 100 =
// neutral); driftwood is decoration. Placed outside the home water 0..128 so
// the starting stretch keeps the vanilla fish table (see fish.c).
const Landmark LANDMARKS[LANDMARK_COUNT] = {
    // x0, x1, kind, mult[MINNOW, PERCH, BREAM, PIKE, CATFISH, GOLDEN CARP]
    {140, 168, LandmarkReeds, {300, 200, 100, 100, 100, 100}},
    {204, 232, LandmarkRocks, {100, 100, 100, 200, 100, 100}},
    {292, 316, LandmarkBuoy, {100, 100, 100, 100, 200, 200}},
    {340, 376, LandmarkDriftwood, {100, 100, 100, 100, 100, 100}},
};

uint8_t game_landmark_count(void) {
    return LANDMARK_COUNT;
}

const Landmark* game_landmark(uint8_t index) {
    return &LANDMARKS[index < LANDMARK_COUNT ? index : 0];
}

// Depth bands (fish center y, px) that cruising fish of each zone swim in.
const int16_t ZONE_CY_MIN[3] = {26, 36, 41};
const int16_t ZONE_CY_MAX[3] = {33, 46, 49};

const SpeciesInfo* game_species(uint8_t index) {
    return &SPECIES[index < SPECIES_COUNT ? index : 0];
}

const char* game_rarity_name(Rarity rarity) {
    return RARITY_NAME[rarity < RarityCount ? rarity : RarityCommon];
}

// Large-class cut in cm for the base rule (pct = FISH_LARGE_CUT_PCT) or the
// state-aware rule (pct shifted by the equipped trinket's big-cut delta).
static uint32_t large_cut_with_pct(uint8_t index, int32_t pct) {
    const SpeciesInfo* sp = game_species(index);
    if(pct < 0) pct = 0;
    if(pct > 100) pct = 100;
    uint32_t range = (uint32_t)(sp->max_cm - sp->min_cm);
    return (uint32_t)sp->min_cm + (range * (uint32_t)pct + 99u) / 100u;
}

bool game_fish_is_large(uint8_t index, uint16_t cm) {
    return (uint32_t)cm >= large_cut_with_pct(index, (int32_t)FISH_LARGE_CUT_PCT);
}

uint32_t game_large_cut_cm(const GameState* state, uint8_t index) {
    return large_cut_with_pct(index, (int32_t)FISH_LARGE_CUT_PCT + game_mod_big_cut_delta(state));
}

bool game_fish_is_large_for_state(const GameState* state, uint8_t index, uint16_t cm) {
    return (uint32_t)cm >= game_large_cut_cm(state, index);
}

uint8_t game_mode_count(void) {
    return MODE_COUNT;
}

const ModeInfo* game_mode_info(uint8_t index) {
    return &MODES[index < MODE_COUNT ? index : 0];
}

int32_t game_sweet_spot(uint8_t zone) {
    return SWEET_SPOT[zone < 3 ? zone : 0];
}
