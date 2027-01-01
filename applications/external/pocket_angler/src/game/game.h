#pragma once

#include <gui/canvas.h>
#include <input/input.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// ---------------------------------------------------------------------------
// Tunables
// ---------------------------------------------------------------------------

#define GAME_HAS_BOUNTY 1 // Bounty Board fields present in GameState

#define SAVE_VERSION     3u
#define SAVE_BYTES       80u
#define SAVE_MIN_BYTES   68u // shortest supported file (v1/v2 legacy layout)
#define SAVE_SPECIES_MAX 6u // v2+: 6 best sizes + 6 catch counts

#define TRIP_CASTS      6u
#define MAX_ROD_LEVEL   3u
#define MAX_LINE_LEVEL  3u
#define BAIT_MAX        5u
#define BAIT_PRICE      30u
#define ROD_COST_2      120u
#define ROD_COST_3      400u
#define LINE_COST_2     100u
#define LINE_COST_3     350u
// One-time shop lures (loot-ui): SPOON / JIG are bought once, then selected on
// the GEAR screen.
#define LURE_COST_SPOON 180u
#define LURE_COST_JIG   260u

#define POWER_MAX     1000
#define ZONE_NEAR_END 334
#define ZONE_MID_END  667

// Fight rules the renderer visualises (tension gauge thresholds, telegraph).
#define SLACK_TENSION  120
#define THRASH_WARN_MS 400

// Playfield anchors shared by the logic and the renderer (pixels).
#define WATER_Y        18 // waterline row (boat floats on it)
#define LURE_Y_MAX     51 // deepest the lure can sink to (just above the seabed)
#define CAST_FLIGHT_MS 320 // lure flight time before it hits the water
#define ROD_TIP_X      34 // rod tip anchor (rest pose) when the boat is at BOAT_X_MIN
#define ROD_TIP_Y      8

// Scrollable world: the play field is 3 screens wide and every play-field x in
// GameState is a world x (px, 0..WORLD_W). The camera is derived from the
// boat: cam_x = clamp(boat_x - BOAT_X_MIN, 0, WORLD_W - VIEW_W).
#define WORLD_W          384 // world width in px (3 screens), the one definition
#define VIEW_W           128 // visible width
#define BOAT_X_MIN       8 // hull left edge at the world's left end (== render.h BOAT_X)
#define BOAT_X_MAX       (WORLD_W - 28) // hull left edge at the world's right end
#define ROD_TIP_OFF      26 // rod tip world x - hull left edge, facing right (ROD_TIP_X - BOAT_X_MIN)
// Facing left mirrors the whole boat about the hull box (sprite 24 wide drawn
// at base_x - 1 .. base_x + 22, mirror axis base_x + 10.5): the rod tip at
// +26 lands at 2*10.5 - 26 = -5 relative to the hull left edge.
#define ROD_TIP_OFF_LEFT (-5)
#define ROW_SPEED_PX     22 // steady rowing speed (px/s)
#define ROW_ACCEL_PX     160 // rowing acceleration (px/s^2)
#define ROW_DECEL_PX     240 // rowing deceleration when no key is held (px/s^2)
// Turning around: the boat faces its travel direction (+1 right / -1 left).
// On the cast screen (rod free) holding the opposite row key for this long
// flips the facing; a shorter tap does not turn the boat. The turn animation
// timer is purely visual (a bow splash for TURN_ANIM_MS).
#define TURN_FLIP_MS     150
#define TURN_ANIM_MS     200

#define MAX_FISH   5u // fish swimming in the water column at once
#define LINE_NODES 12u // rope nodes between the rod tip and the lure / fish

// Jigging (Down tap in the wait). A Down press shorter than JIG_TAP_MS is a
// tap: the lure hops up and the water is fish-attractive for JIG_PULSE_MS.
// Holding Down to JIG_TAP_MS falls through to the old line release (sink).
#define JIG_TAP_MS   250u // press shorter than this = tap (hop), longer = hold (sink)
#define JIG_PULSE_MS 600 // ms the hop keeps calling fish in / speeding them up
#define JIG_ANIM_MS  450 // ms the hop's ripple / ticks stay on screen

#define SPECIES_COUNT 6u

// Size class: the hand-drawn large frames are the top tail of a species range.
// A species is large from min_cm + ceil((max_cm - min_cm) * FISH_LARGE_CUT_PCT
// / 100) upward; paired with the skewed spawn roll this puts ~10% of fish in
// the large class.
#define FISH_LARGE_CUT_PCT 68u

// Menu / shop animation timings (ms).
#define SHOP_BOUGHT_MS         1200u
#define SHOP_DENIED_MS         400u
#define SHOP_FLASH_MS          100u
#define SHOP_BOUGHT_LOCKOUT_MS 250u
#define MODE_WIPE_MS           120u
#define MODE_DENIED_MS         120u

typedef struct {
    const char* name;
    uint8_t difficulty; // 1..3 solid bars on the mode card
    bool available;
} ModeInfo;

// ---------------------------------------------------------------------------
// Fish species
// ---------------------------------------------------------------------------

typedef enum {
    RarityCommon = 0,
    RarityUncommon,
    RarityRare,
    RarityLegendary,
    RarityCount,
} Rarity;

typedef struct {
    const char* name;
    Rarity rarity;
    uint16_t base_price; // coins before the size bonus
    uint16_t cm_mult; // coins per cm
    uint8_t zone_mask; // bit 0 = near, bit 1 = mid, bit 2 = far
    uint16_t burst_period_ms; // calm time between bursts
    uint16_t burst_len_ms; // length of one burst
    uint16_t burst_strength; // extra tension per second while holding during a burst
    uint8_t bursts_to_tire; // bursts until the fish stops fighting
    uint16_t min_cm;
    uint16_t max_cm;
    uint8_t power_pct; // typical pull at mid-size (100 = baseline "hold rate" fish)
} SpeciesInfo;

// ---------------------------------------------------------------------------
// World landmarks (fixed world x; some bias the fish table)
// ---------------------------------------------------------------------------

#define LANDMARK_COUNT 4u

typedef enum {
    LandmarkReeds = 0, // reed bed: MINNOW / PERCH up
    LandmarkRocks, // rock pile: PIKE up
    LandmarkBuoy, // marker buoy (deep water): CATFISH / GOLDEN CARP up
    LandmarkDriftwood, // driftwood log (decoration only)
} LandmarkKind;

typedef struct {
    int16_t x0, x1; // world x range of the landmark (px)
    uint8_t kind; // LandmarkKind
    uint16_t mult[SPECIES_COUNT]; // species weight multiplier in percent (100 = neutral)
} Landmark;

// ---------------------------------------------------------------------------
// Loot / trinkets / lures / bait / snags
// ---------------------------------------------------------------------------
//
// Pure ids live in game.h so the renderer can switch on them; the drop tables
// (TRINKETS, LURES, BAITS, SNAGS) and the modifier/roll API live in loot.h.
// Save v3 stores a bit per id in trinkets_mask / lures_mask / snags_mask /
// trophies_mask (see save.c for the byte layout).

typedef enum {
    TrinketCompass = 0, // perfect-cast window +20%
    TrinketSpoon, // rarity luck +1
    TrinketAnchor, // snap threshold +40
    TrinketFeather, // big-fish cut -6 points
    TrinketFloat, // strike window +150 ms
    TrinketPenny, // coins +10%
    TrinketBloodHook, // CURSED: bite/settle 25% faster, snap threshold -60
    TrinketTooth, // bounty bonus +25%
    TrinketCount = 8,
} TrinketId;
#define NO_TRINKET 0xFFu

// GEAR screen tabs and rows (shared by game.c input and render/menus.c).
#define GEAR_SECTION_TRINKETS 0u
#define GEAR_SECTION_LURES    1u
#define GEAR_SECTION_BAITS    2u
#define GEAR_SECTION_COUNT    3u
#define GEAR_TRINKET_ROWS     (TrinketCount + 1u) // row 0 = NONE, row id+1 = TrinketId

// Fish log pages (shared by game.c paging and render/menus.c): the species
// cards first (two per page), then the collection cards (trinkets, snags,
// trophies).
#define LOG_PAGES_SPECIES ((SPECIES_COUNT + 1u) / 2u)
#define LOG_PAGES_TOTAL   (LOG_PAGES_SPECIES + 3u)

typedef enum {
    LureFloat = 0, // neutral
    LureSpoon, // predator bias
    LureJig, // bottom bias, stronger jig pulse
    LureCount = 3,
} LureId;

typedef enum {
    BaitWorm = 0, // the classic worm (85% settle, +1 luck)
    BaitMaggot, // fast bites (65% settle)
    BaitMinnow, // PIKE / CATFISH bias
    BaitCheese, // GOLDEN CARP bias
    BaitCount = 4,
} BaitId;

typedef enum {
    SnagBoot = 0,
    SnagCan,
    SnagBottle, // one per save (snags_mask bit)
    SnagCrate,
    SnagCount = 4,
} SnagId;

// Upper-case spelling for array dimensions / loops.
#define BAIT_COUNT BaitCount

typedef enum {
    LootNone = 0,
    LootTrinket,
    LootLure,
    LootBait,
    LootSnag,
} LootKind;

// One drop (landing bonus, crate extra or snag result). `kind` is a LootKind
// held in a byte so the GameState block stays tiny; `id` is a TrinketId /
// LureId / BaitId / SnagId; `amount` is coins (LootSnag) or bait charges
// (LootBait), else 0.
typedef struct {
    uint8_t kind; // LootKind
    uint8_t id;
    uint8_t amount;
} LootDrop;

// ---------------------------------------------------------------------------
// Persistent save data (serialized with save_serialize / save_parse)
// ---------------------------------------------------------------------------

typedef struct {
    uint8_t sound_on;
    uint8_t rod_level; // 1..MAX_ROD_LEVEL
    uint8_t line_level; // 1..MAX_LINE_LEVEL
    uint8_t bait_count[BaitCount]; // charges per BaitId, 0..BAIT_MAX
    uint32_t coins;
    uint32_t best_trip;
    uint16_t best_cm;
    uint32_t total_casts;
    uint32_t total_catches;
    uint32_t seen_mask; // one bit per species
    uint16_t species_best_cm[SPECIES_COUNT];
    uint16_t species_caught[SPECIES_COUNT]; // total landings per species
    uint8_t bait_selected; // BaitId
    uint8_t lures_mask; // bit per LureId owned (LureFloat always set)
    uint8_t lure_selected; // LureId
    uint16_t trinkets_mask; // bit per TrinketId found/owned
    uint8_t trinket_equipped; // TrinketId or NO_TRINKET
    uint8_t snags_mask; // bit per SnagId hauled (01 bit = gone forever)
    uint8_t trophies_mask; // bit per species with a mounted big fish
    // --- loot-redesign: per-save random seabed layout (file bytes 70..71) ----
    uint16_t loot_seed; // nonzero seed; placement is a pure function of it
    uint8_t loot_seed_derived; // RAM only: save_parse derived it from 0 (needs save_dirty)
    // -------------------------------------------------------------------------
    // --- haptics (agent/haptics): SaveData byte 5 flags bit 0 inverted ------
    // File byte 5 bit0 = 0 means haptics ON (default, so old saves stay on);
    // bit0 = 1 means OFF.  Other bits stay 0.
    uint8_t haptics_on; // 1 = vibrator cues enabled (default)
    // -------------------------------------------------------------------------
} SaveData;

// ---------------------------------------------------------------------------
// Screens and menus
// ---------------------------------------------------------------------------

typedef enum {
    ScreenTitle,
    ScreenModeSelect,
    ScreenDock,
    ScreenLog,
    ScreenShop,
    ScreenLogDetail,
    ScreenGear,
    ScreenCast,
    ScreenWait,
    ScreenFight,
    ScreenRetrieve, // reeling the lure back to the rod before the next cast
    ScreenResult,
    ScreenSummary,
} Screen;

// ---------------------------------------------------------------------------
// Fish population (real swimming fish; the lure attracts nearby ones)
// ---------------------------------------------------------------------------

typedef enum {
    FishCruise = 0, // swimming across its home depth band
    FishInterested, // noticed the lure, sizing it up
    FishApproach, // swimming toward the lure
    FishHover, // beside the lure, inspecting / nibbling
    FishBite, // has the lure in its mouth (strike window)
    FishHooked, // on the line (fight; position comes from the fight state)
    FishLeaving, // spooked or lost, swimming off
} FishState;

typedef struct {
    uint8_t active;
    uint8_t species;
    uint8_t state; // FishState
    uint8_t zone; // home habitat band: 0 near, 1 mid, 2 far
    int8_t dir; // facing / swim direction: +1 right, -1 left
    int8_t side; // which side of the lure it is working: +1 right, -1 left
    uint16_t cm;
    uint16_t speed; // cruise speed px/s
    int32_t x_milli; // center x, px * 1000
    int32_t y_milli; // center y, px * 1000
    int32_t home_y_milli; // cruise depth center, px * 1000
    int32_t bob_phase; // vertical wander phase (ms)
    int32_t timer_ms; // interest / hover / leaving timer
    int32_t nibbles_left; // >= 0 once inspecting; -1 while pre-nibble settle
    int32_t nibble_timer_ms;
    int32_t nibble_gap_ms;
    int32_t cooldown_ms; // ignores the lure until this runs out
} Fish;

typedef enum {
    ResultCaught,
    ResultSnap,
    ResultSlack,
    ResultLoot, // hauled a seafloor snag (no fish)
    ResultTrinket, // trinket rarity card (LAST value; U codes against it)
} ResultKind;

typedef enum {
    DockActionCast = 0,
    DockActionGear,
    DockActionShop,
    DockActionLog,
    DockActionCount,
} DockAction;

typedef enum {
    ShopFeedbackNone = 0,
    ShopFeedbackBought,
    ShopFeedbackDenied,
} ShopFeedback;

typedef enum {
    ShopItemRod = 0,
    ShopItemLine,
    ShopItemBait,
    ShopItemLureSpoon,
    ShopItemLureJig,
    ShopItemCount,
} ShopItem;

typedef enum {
    PauseResume = 0,
    PauseSound,
    PauseHaptics, // vibrator ON/OFF toggle beside SOUND
    PauseQuit,
    PauseCount,
} PauseItem;

// Sound cues are latched into GameState.pending_sfx; the device glue drains
// them with game_take_sfx() and plays NotificationSequences.
typedef enum {
    GameSfxCast = 1u << 0,
    GameSfxPerfect = 1u << 1,
    GameSfxNibble = 1u << 2,
    GameSfxBite = 1u << 3,
    GameSfxHook = 1u << 4,
    GameSfxThrash = 1u << 5,
    GameSfxLanded = 1u << 6,
    GameSfxSpecial = 1u << 7,
    GameSfxSnap = 1u << 8,
    GameSfxEscape = 1u << 9,
    GameSfxUi = 1u << 10,
    GameSfxBuy = 1u << 11,
    GameSfxDenied = 1u << 12,
    GameSfxEquip = 1u << 13, // equip / select confirm in GEAR
    GameSfxTrinket = 1u << 14, // trinket rarity card shimmer
    GameSfxSnag = 1u << 15, // seafloor snag hooked / hauled (low thud)
    GameSfxTripEnd = 1u << 16, // trip summary gentle double
} GameSfx;

// ---------------------------------------------------------------------------
// Game state
// ---------------------------------------------------------------------------

typedef struct {
    SaveData save;
    bool save_dirty;

    Screen screen;
    bool paused;
    uint8_t pause_cursor;

    uint8_t mode_index; // selected game mode on ScreenModeSelect
    uint8_t mode_wipe_from; // previous mode while the 120 ms wipe runs
    uint16_t mode_wipe_ms; // >0 while the mode-select wipe bar is active
    uint16_t mode_denied_ms; // >0 while the locked-mode overlay jitter runs
    uint8_t dock_cursor; // DockAction on the hub
    uint8_t shop_cursor;
    uint8_t log_cursor;
    // --- LOOT UI (added by agent/loot-ui; merge, do not reorder) --------------
    uint8_t log_page; // fish log page: 0..2 species, 3 trinkets, 4 snags, 5 trophies
    uint8_t gear_section; // GEAR tab: 0 trinkets, 1 lures, 2 baits
    uint8_t gear_cursor[3]; // row within each GEAR section
    uint16_t gear_denied_ms; // >0 while the denied feedback flash runs
    // -------------------------------------------------------------------------
    ShopFeedback shop_feedback;
    uint16_t shop_feedback_ms; // ms since the last Bought / Denied cue

    // Trip
    uint8_t casts_left; // casts still to resolve in this trip
    uint8_t trip_catches;
    uint8_t trip_new_species;
    uint32_t trip_coins;
    uint32_t trip_score;
    uint16_t trip_best_cm;
    bool trip_new_best;

    // --- BOUNTY BOARD (in-RAM per-trip goal; src/game/bounty.c) -------------
    // Deliberately not persisted: SaveData stays 68 bytes and the save format
    // is untouched. `bounty_kind` is a BountyKind (bounty.h).
    uint8_t bounty_kind;
    uint8_t bounty_progress;
    uint8_t bounty_species;
    uint8_t bounty_zone_mask;
    bool bounty_done;
    // -------------------------------------------------------------------------

    // Boat / world scroll (world x, px*1000; see game_cam_x / game_boat_x)
    int32_t boat_x_milli; // hull left edge world x, px * 1000
    int32_t boat_vx_milli; // rowing velocity, px/s * 1000
    bool row_left; // Left is held (rowing on the play screens)
    bool row_right; // Right is held
    int32_t cast_tip_x; // world rod tip x at the moment the cast was locked
    // >>> boat-turn block (facing; the boat turns to face its travel side) ---
    int8_t boat_dir; // facing: +1 right (default), -1 left (mirrored boat/cast)
    uint16_t turn_hold_ms; // ms the opposite row key has been held (ScreenCast)
    uint16_t turn_anim_ms; // >0 while the turn splash plays (visual only)
    // <<< boat-turn block

    // Cast (power/rates are fixed-point: milli-units so dt never loses a remainder)
    int32_t power_milli; // 0..POWER_MAX*1000 (charged while OK is held)
    bool cast_charging; // OK is held down: the rod is pulled back, loading power
    uint8_t cast_zone; // 0 near, 1 mid, 2 far
    bool cast_perfect;
    bool easy_first; // first catch of a save: common fish, no bursts
    int32_t float_x; // where the lure lands (px)
    int32_t lure_depth_y; // settle depth of the cast (px); at hook = fight depth

    // Lure & wait (the lure is a little point mass: air arc, then water)
    int32_t lure_x_milli; // current lure x, px * 1000
    int32_t lure_y_milli; // current lure depth, px * 1000 (flight / sinking / paid out)
    int32_t lure_vx_milli; // velocity px/s * 1000
    int32_t lure_vy_milli;
    int32_t lure_line_len_milli; // line out from rod tip to lure, px * 1000 (fixed while hanging)
    bool lure_wet; // the lure has hit the water
    int32_t lure_age_ms; // ms since the cast was locked (flight + sink)
    bool pay_line; // Down held: release the line
    // Jig (Down tap in the wait; see wait_update / wait_jig in game.c).
    bool jig_down; // Down is held and still inside the tap window
    uint32_t jig_press_ms; // now_ms at that press (the tap/hold threshold)
    int32_t jig_pulse_ms; // >0 while the hop is calling fish in
    int32_t jig_anim_ms; // >0 while the hop's ripple / ticks are drawn
    int32_t quiet_ms; // spook cooldown: no fish shows interest while > 0
    uint8_t wait_fish_index; // species of the fish on the lure
    uint8_t bite_fish; // Fish slot of the fish on the lure (bite / hook)
    int32_t nibble_anim_ms;
    int32_t nibble_window_ms;
    bool biting;
    int32_t bite_age_ms;
    int32_t bite_window_ms;

    // Fishing line: a simulated rope from the rod tip to the lure / fish
    int32_t line_x_milli[LINE_NODES]; // px * 1000
    int32_t line_y_milli[LINE_NODES];
    int32_t line_vx_milli[LINE_NODES]; // px/s * 1000
    int32_t line_vy_milli[LINE_NODES];

    // Fish population swimming in the water column
    Fish fish[MAX_FISH];

    // Fight
    uint8_t fish_index;
    uint16_t fish_cm;
    int32_t fight_x; // where the fish was hooked (outer end of the line-out)
    bool holding; // OK is currently held
    int32_t tension_milli; // 0..1000*1000
    int32_t distance_milli; // 1000*1000..0, 0 = landed
    int32_t stamina; // 0..1000
    int32_t snap_hold_ms;
    int32_t slack_ms;
    bool bursting;
    bool telegraph;
    bool telegraph_cued;
    int32_t burst_phase_ms;
    int32_t burst_period_ms;
    int32_t burst_len_ms;
    int32_t burst_strength;
    uint8_t bursts_left;
    uint8_t bursts_total;
    // >>> fight-feel block (added by agent/fight-feel; merge, do not reorder)
    // Effective per-fish pull (species power_pct scaled by where the cm sits
    // in the species range; see hook_fish). 0 in hand-built states = 100.
    int32_t fish_power_pct;
    // <<< fight-feel block

    // Result card
    ResultKind result_kind;
    uint8_t result_fish;
    uint16_t result_cm;
    uint32_t result_coins;
    bool result_new_species;
    bool result_new_best; // first catch of the species excluded (NEW! wins)
    bool result_first_catch; // first catch of this save: FIRST CATCH! band, no chip
    bool result_perfect;
    // >>> bigfish block (added by agent/bigfish; merge, do not reorder)
    bool result_big; // landed fish is in the large (top-tail) size class
    // <<< bigfish block
    uint8_t result_zone; // habitat zone where the fish was hooked: 0 near, 1 mid, 2 far
    int32_t result_age_ms;

    // Summary
    int32_t summary_age_ms;

    // Timing / animation / rng
    int32_t step_accum_ms; // leftover time not yet simulated (fixed-step loop)
    uint32_t rng;
    uint32_t now_ms; // total simulated time (wall dt, drives animation)
    uint32_t pending_sfx;

    // --- LOOT / SNAG (src/game/loot.c; per-cast result drop) ------------------
    // result_drop: the landing / snag drop shown on the result card (LootNone
    //   when nothing dropped). Loot functions also mark new items owned in
    //   state->save and set save_dirty.
    // snag_hooked: 0 = no snag being hauled, else SnagId + 1. L sets this when
    //   the player tugs a seafloor snag free and U can read it for the haul;
    //   the logic agent clears it after the haul resolves.
    // loot_anim_ms: countdown for the result card's drop line animation.
    LootDrop result_drop;
    uint8_t snag_hooked;
    uint8_t snag_used; // 1 once this cast has hooked a seafloor snag
    uint16_t loot_anim_ms;
    // >>> loot-redesign block (agent/loot2-logic; merge, do not reorder) ------
    // ResultTrinket card: which TrinketId to show and whether it was new when
    // granted (set by drop_trinket via state->result_trinket_new at roll time).
    uint8_t result_trinket; // TrinketId shown on the ResultTrinket card
    bool result_trinket_new; // true when the drop was added to trinkets_mask
    // <<< loot-redesign block
    // >>> world-refresh block (agent/world-refresh; merge, do not reorder) ----
    // Per-trip seabed state: bit id set once that snag has been hauled THIS
    // trip (it vanishes until the next trip re-rolls the world in start_trip).
    // save.snags_mask stays the permanent collection mask. RAM only.
    uint8_t snag_trip_mask;
    // <<< world-refresh block
    // -------------------------------------------------------------------------
} GameState;

// ---------------------------------------------------------------------------
// API used by main.c and emu/sim
// ---------------------------------------------------------------------------

// Set up a fresh state with default save data. `seed` only needs to differ
// between runs.
void game_init(GameState* state, uint32_t seed);

// Advance the simulation by dt_ms milliseconds.
void game_update(GameState* state, uint32_t dt_ms);

// Feed a button press (pressed = true) or release (pressed = false).
// Returns true when the app should exit (Back on the title screen).
bool game_on_input(GameState* state, InputKey key, bool pressed);

// Render the whole 128x64 screen.
void game_draw(Canvas* canvas, const GameState* state);

// Return and clear the pending sound cue bitmask (GameSfx flags).
uint32_t game_take_sfx(GameState* state);

// ---------------------------------------------------------------------------
// Lookup + save helpers (pure, usable from the device glue and renderer)
// ---------------------------------------------------------------------------

const SpeciesInfo* game_species(uint8_t index);
const char* game_rarity_name(Rarity rarity);

// One definition of the large-sprite size class, shared by the spawn side
// (fight scaling, result_big) and the renderer (sprites, catch card).
bool game_fish_is_large(uint8_t index, uint16_t cm);

// State-aware big-size class used by the gameplay formulas (hook burst/stamina,
// land coins/score, result_big, trophy mask): the base cut shifted by the
// equipped trinket's big-cut delta (FEATHER -6 points). The renderer keeps
// using game_fish_is_large() above for the sprite class.
bool game_fish_is_large_for_state(const GameState* state, uint8_t index, uint16_t cm);

uint8_t game_mode_count(void);
const ModeInfo* game_mode_info(uint8_t index);

// Derived rules the renderer displays.
int32_t game_snap_at(const GameState* state); // tension that breaks the line
int32_t game_sweet_spot(uint8_t zone); // perfect-cast power for near/mid/far
int32_t game_cast_x(const GameState* state); // world landing x for the current power
int32_t game_cast_sweet_x(uint8_t zone); // sweet-spot x offset from the rod tip
int32_t game_cast_sweet_world_x(const GameState* state, uint8_t zone); // world x (clamped)
bool game_cast_sweet(const GameState* state); // current power is in the sweet window

// World / camera helpers (derived from boat_x_milli; no extra state).
int32_t game_boat_x(const GameState* state); // hull left edge world x (px)
int32_t game_rod_tip_x(const GameState* state); // rod tip world x (px)
int32_t game_cam_x(const GameState* state); // camera left edge world x (px)
uint8_t game_landmark_count(void);
const Landmark* game_landmark(uint8_t index);
int32_t game_reel_progress(const GameState* state); // 0..1000 reeling progress
int32_t game_lure_x(const GameState* state); // current lure x in px
int32_t game_lure_y(const GameState* state); // current lure depth in px
int32_t game_power(const GameState* state); // 0..POWER_MAX display units
int32_t game_tension(const GameState* state); // 0..1000 display units
int32_t game_distance(const GameState* state); // 0..1000 display units
uint8_t game_cast_number(const GameState* state); // 1..TRIP_CASTS for the HUD

// Bounty Board: advance/pay the trip's goal on a landing (called from
// land_fish in fight.c once the result fields are final). See bounty.h.
void bounty_on_land(GameState* state);
uint32_t game_shop_price(const GameState* state, ShopItem item);

// Save file payload. `generation` orders the two on-disk slots (A/B): a write
// always targets the slot that is not the newest valid one, so losing power
// mid-write leaves the previous save intact.
void save_defaults(SaveData* save);
size_t save_serialize(const SaveData* save, uint16_t generation, uint8_t* out);
bool save_parse(const uint8_t* in, size_t len, SaveData* out, uint16_t* generation);

// Deterministic nonzero loot seed derived from a save's existing counters
// (coins / total_casts / total_catches / seen_mask). save_parse derives it
// for v1/v2 migration and sets loot_seed_derived = 1; an old v3 save with a
// zero seed (bytes 70..71 == 0) is left 0 by save_parse so it round-trips and
// game_update / game_on_input derive it lazily and set save_dirty.
uint16_t save_loot_seed_derive(const SaveData* save);
// Next trip's seabed seed: a pure mix of the current seed (nonzero). Called by
// start_trip so every trip leaving the dock gets a fresh random layout.
uint16_t save_loot_seed_advance(uint16_t seed);

// Loot tables + modifier / roll API (src/game/loot.h). Included last so it can
// use the enums, LootDrop, SaveData and GameState defined above; every
// translation unit that includes game.h gets the loot declarations too.
#include "loot.h"
