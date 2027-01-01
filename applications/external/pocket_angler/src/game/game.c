// Pocket Angler - pure game logic: state machine, screen flow transitions,
// input handling, the shop and the fixed-step simulation loop.
//
// No furi/storage dependencies: only Canvas typedefs + InputKey from the
// SDK headers. The rules live in dedicated modules:
//   game_data.c   species / mode / habitat tables + lookup accessors
//   game_cast.c   cast charging, lure physics, retrieve, cast/lure accessors
//   game_fish.c   the swimming fish population and species rolls
//   game_fight.c  hooking, tension fight, landing / losing a fish
//   game_util.c   rng / sound cue latch / integer helpers
// Rendering lives in render*.c, persistence in save.c.

#include "game.h"
#include "game_internal.h"
#include "bounty.h" // BOUNTY BOARD (per-trip goal)

#include <string.h>

// ---------------------------------------------------------------------------
// Tunables
// ---------------------------------------------------------------------------

#define MAX_STEP_MS 100
#define SIM_STEP_MS 5 // fixed simulation step; all rates are milli-units per step

#define STRIKE_LOCKOUT_MS  120
#define RESULT_MIN_AGE_MS  350
#define SUMMARY_MIN_AGE_MS 400
#define SPOOK_QUIET_MS     2500

// ---------------------------------------------------------------------------
// World / camera helpers
// ---------------------------------------------------------------------------

// Rounded hull left-edge world x, clamped to the rowable stretch.
int32_t game_boat_x(const GameState* state) {
    int32_t x = (state->boat_x_milli + 500) / MILLI;
    if(x < BOAT_X_MIN) x = BOAT_X_MIN;
    if(x > BOAT_X_MAX) x = BOAT_X_MAX;
    return x;
}

// Rod tip world x (the rope anchor and the cast origin). The boat faces its
// travel side: facing right the tip is ROD_TIP_OFF right of the hull edge,
// facing left the whole boat is mirrored and the tip is ROD_TIP_OFF_LEFT
// (left of the hull edge), so casts/line/rope all aim to the facing side.
int32_t game_rod_tip_x(const GameState* state) {
    if(state->boat_dir < 0) return game_boat_x(state) + ROD_TIP_OFF_LEFT;
    return game_boat_x(state) + ROD_TIP_OFF;
}

// Camera left edge: follows the boat while it is BOAT_X_MIN from the screen's
// left edge, then clamps at the world ends so the boat rides across the screen.
int32_t game_cam_x(const GameState* state) {
    int32_t cam = game_boat_x(state) - BOAT_X_MIN;
    if(cam < 0) cam = 0;
    if(cam > WORLD_W - VIEW_W) cam = WORLD_W - VIEW_W;
    return cam;
}

// One fixed step of rowing: accelerate toward the held direction, coast to a
// stop with no key, clamp at the world ends. On the cast screen (the rod is
// free) holding the opposite row key for TURN_FLIP_MS turns the boat around;
// once a cast is out the facing stays locked through wait/retrieve/fight and
// the boat backs up instead of turning.
static void boat_update(GameState* state, int32_t dt) {
    if(state->screen == ScreenCast) {
        int32_t want = (state->row_right ? 1 : 0) - (state->row_left ? 1 : 0);
        if(want != 0 && want != state->boat_dir) {
            state->turn_hold_ms = (uint16_t)(state->turn_hold_ms + dt);
            if(state->turn_hold_ms >= TURN_FLIP_MS) {
                state->boat_dir = (int8_t)want;
                state->turn_hold_ms = 0;
                state->turn_anim_ms = TURN_ANIM_MS;
            }
        } else {
            state->turn_hold_ms = 0;
        }
    } else {
        state->turn_hold_ms = 0;
    }
    int32_t dir = (state->row_right ? 1 : 0) - (state->row_left ? 1 : 0);
    int32_t target = dir * ROW_SPEED_PX * MILLI;
    int32_t rate = (dir != 0 ? ROW_ACCEL_PX : ROW_DECEL_PX) * MILLI;
    if(state->boat_vx_milli < target) {
        state->boat_vx_milli += rate * dt / 1000;
        if(state->boat_vx_milli > target) state->boat_vx_milli = target;
    } else if(state->boat_vx_milli > target) {
        state->boat_vx_milli -= rate * dt / 1000;
        if(state->boat_vx_milli < target) state->boat_vx_milli = target;
    }
    state->boat_x_milli += state->boat_vx_milli * dt / 1000;
    if(state->boat_x_milli < BOAT_X_MIN * MILLI) {
        state->boat_x_milli = BOAT_X_MIN * MILLI;
        state->boat_vx_milli = 0;
    }
    if(state->boat_x_milli > BOAT_X_MAX * MILLI) {
        state->boat_x_milli = BOAT_X_MAX * MILLI;
        state->boat_vx_milli = 0;
    }
}

// ---------------------------------------------------------------------------
// Init and screen transitions
// ---------------------------------------------------------------------------

static void enter_cast(GameState* state);
static void enter_retrieve(GameState* state);

// Legacy saves: a v2 migration derives its seed in save_parse with
// loot_seed_derived = 1 (save_parse has no access to GameState.save_dirty),
// and an old v3 file with loot_seed == 0 is left at 0. Either way the first
// update/input derives (if 0) and raises save_dirty so the seed is written
// back. Also handles any state assigned a zero seed directly.
static void loot_seed_sync(GameState* state) {
    if(state->save.loot_seed == 0) {
        state->save.loot_seed = save_loot_seed_derive(&state->save);
        state->save.loot_seed_derived = 0;
        state->save_dirty = true;
    } else if(state->save.loot_seed_derived != 0) {
        state->save.loot_seed_derived = 0;
        state->save_dirty = true;
    }
}

void game_init(GameState* state, uint32_t seed) {
    memset(state, 0, sizeof(*state));
    save_defaults(&state->save);
    // Fresh saves get a nonzero seabed layout seed derived from the game seed.
    uint16_t loot_seed = (uint16_t)((seed >> 8) ^ 0x5A5Au);
    if(loot_seed == 0) loot_seed = (uint16_t)0x5A5Bu;
    state->save.loot_seed = loot_seed;
    state->rng = seed != 0 ? seed : 0x9E3779B9u;
    state->screen = ScreenTitle;
    state->mode_index = 0;
    state->dock_cursor = DockActionCast;
    state->casts_left = TRIP_CASTS;
    state->cast_charging = false;
    state->boat_x_milli = BOAT_X_MIN * MILLI; // home water, camera at 0
    state->boat_vx_milli = 0;
    state->boat_dir = 1; // fresh game faces right (base geometry)
    state->turn_hold_ms = 0;
    state->turn_anim_ms = 0;
    fish_populate(state);
}

static void start_trip(GameState* state) {
    // WORLD REFRESH: every trip leaving the dock rolls a new seabed seed and
    // clears the per-trip caught mask, so the layout (which snags are out,
    // their x, whether a crate is in) is re-rolled for each trip. The bottle
    // stays once-per-save through save.snags_mask; the collection mask keeps
    // what was ever found. No rng draw: placement stays a pure hash of the
    // seed.
    state->save.loot_seed = save_loot_seed_advance(state->save.loot_seed);
    state->snag_trip_mask = 0;
    state->save_dirty = true;
    state->casts_left = TRIP_CASTS;
    state->trip_catches = 0;
    state->trip_new_species = 0;
    state->trip_coins = 0;
    state->trip_score = 0;
    state->trip_best_cm = 0;
    state->trip_new_best = false;
    bounty_roll(state); // BOUNTY BOARD: one deterministic goal per trip
    state->paused = false;
    state->pay_line = false;
    fish_calm_down(state);
    enter_cast(state);
}

static void enter_cast(GameState* state) {
    state->screen = ScreenCast;
    state->power_milli = 0;
    state->cast_charging = false; // OK must be pressed fresh to start a pull
    state->turn_hold_ms = 0;
    state->paused = false;
    state->holding = false;
    state->pay_line = false;
    state->biting = false;
    state->quiet_ms = 0;
    state->nibble_anim_ms = 0;
    state->nibble_window_ms = 0;
    // A fresh cast starts clean: no snag hooked/used, no stale result drop.
    state->snag_hooked = 0;
    state->snag_used = 0;
    state->result_drop.kind = LootNone;
    state->result_drop.id = 0;
    state->result_drop.amount = 0;
    state->result_trinket = 0;
    state->result_trinket_new = false;
    fish_calm_down(state);
}

void enter_wait(GameState* state) {
    state->screen = ScreenWait;
    state->paused = false;
    state->holding = false;
    state->biting = false;
    state->bite_age_ms = 0;
    state->bite_window_ms = 0;
    state->nibble_anim_ms = 0;
    state->nibble_window_ms = 0;
    state->quiet_ms = 0;
    fish_calm_down(state);
    line_reset(state); // rope laid straight from the rod tip to the lure
}

static void enter_retrieve(GameState* state) {
    bool from_wait = state->screen == ScreenWait;
    state->screen = ScreenRetrieve;
    state->paused = false;
    // The OK press that switches into the retrieve is already on its way to
    // reeling; if it is still held the line starts shortening, releasing it
    // just stops reeling (the lure keeps hanging / swinging on the line).
    state->holding = true;
    state->pay_line = false;
    state->cast_charging = false;
    state->power_milli = 0;
    state->quiet_ms = 0;
    fish_calm_down(state);
    if(from_wait) {
        // Early reel-in from the wait: keep the lure velocity, line length and
        // rope exactly as they are — reeling is just shortening the line.
    } else {
        // Coming off a result (snap / slack): the line out runs from the rod
        // tip to the lure at the hook spot.
        int32_t dx = state->lure_x_milli - game_rod_tip_x(state) * MILLI;
        int32_t dy = state->lure_y_milli - ROD_TIP_Y * MILLI;
        state->lure_line_len_milli =
            (int32_t)isqrt_u64((uint64_t)((int64_t)dx * dx + (int64_t)dy * dy));
        state->lure_vx_milli = 0;
        state->lure_vy_milli = 0;
        state->lure_wet = true;
        line_reset(state);
    }
}

// Called once the lure is back at the rod (or when the trip is over).
void advance_after_cast(GameState* state) {
    if(state->casts_left == 0) {
        state->trip_new_best = state->trip_score > state->save.best_trip;
        if(state->trip_new_best) {
            state->save.best_trip = state->trip_score;
        }
        // Trip end is a real save point: total_casts and any bait spent during
        // the trip must be persisted even when the trip set no new best score.
        state->save_dirty = true;
        state->summary_age_ms = 0;
        state->screen = ScreenSummary;
        queue_sfx(state, GameSfxTripEnd);
    } else {
        enter_cast(state);
    }
}

static void result_continue(GameState* state) {
    // A fish catch whose landing roll yielded a trinket shows the catch card
    // first, then its rarity card on the first OK. The cast is NOT advanced
    // yet: the next OK on ResultTrinket advances it. result_kind no longer
    // being ResultCaught is what stops the card repeating.
    if(state->result_kind == ResultCaught && state->result_drop.kind == LootTrinket) {
        state->result_kind = ResultTrinket;
        state->result_trinket = state->result_drop.id;
        // result_trinket_new was recorded at roll time (land_fish / drop).
        state->result_age_ms = 0;
        state->holding = false;
        state->pay_line = false;
        state->screen = ScreenResult;
        queue_sfx(state, GameSfxTrinket);
        return;
    }
    if(state->result_kind == ResultCaught || state->result_kind == ResultLoot ||
       state->result_kind == ResultTrinket) {
        // The fish/snag is landed at the boat, so the lure came in with it: the
        // cast is over and the rod resets for the next cast (or the summary).
        advance_after_cast(state);
    } else {
        enter_retrieve(state); // the lure is still out: reel it back before casting
    }
}

// ---------------------------------------------------------------------------
// Seafloor snags (lure bottomed over a PRESENT per-save snag; a tug hooks it)
// ---------------------------------------------------------------------------

// Try to hook a snag on a tug (Down tap or early-reel OK) while the lure is
// bottomed over a spot and no snag has been hooked this cast. On a hit the
// jig/bite state is cancelled, the snag is latched and the haul starts in
// ScreenRetrieve (hold OK to reel; release stops; Down is ignored while the
// snag is stuck). Returns true when a snag was hooked.
static bool snag_try_hook(GameState* state, bool holding_ok) {
    if(state->screen != ScreenWait) return false;
    if(!state->lure_wet || state->lure_age_ms < CAST_FLIGHT_MS) return false;
    if(state->biting || state->snag_hooked != 0 || state->snag_used != 0) return false;
    SnagId id;
    if(!loot_snag_at(state, game_lure_x(state), game_lure_y(state), &id)) return false;

    state->snag_hooked = (uint8_t)(id + 1);
    state->snag_used = 1;
    state->jig_down = false;
    state->jig_pulse_ms = 0;
    state->jig_anim_ms = 0;
    state->nibble_anim_ms = 0;
    state->nibble_window_ms = 0;
    state->quiet_ms = 0;
    fish_cancel_focus(state);
    fish_calm_down(state);
    queue_sfx(state, GameSfxSnag);
    enter_retrieve(state);
    state->holding = holding_ok; // Down-tap snag starts idle; OK press is held
    return true;
}

// The lure reached the rod tip while hauling a snag: pay it, fill the result
// card (no fish) and show ScreenResult. A crate that yields a trinket opens
// the trinket rarity card directly; other snags use ResultLoot. Snags never
// call the bounty board.
void snag_resolve(GameState* state) {
    if(state->snag_hooked == 0) return;
    uint8_t id = (uint8_t)(state->snag_hooked - 1);
    state->snag_hooked = 0;

    state->result_drop.kind = LootNone;
    state->result_drop.id = 0;
    state->result_drop.amount = 0;
    state->result_trinket = 0;
    state->result_trinket_new = false;
    LootDrop drop = {LootNone, 0, 0};
    loot_snag_apply(state, (SnagId)id, &drop); // sets result_drop to the final drop
    uint32_t coins = drop.kind == LootSnag ? (uint32_t)drop.amount : 0u;
    state->trip_coins += coins;
    state->trip_score += coins;

    // A crate that yielded a trinket shows the trinket rarity card directly;
    // the crate coins are still credited (and kept in result_coins for
    // bookkeeping). Other crates (no bonus / lure / bait) keep ResultLoot.
    if(state->result_drop.kind == LootTrinket) {
        state->result_kind = ResultTrinket;
        state->result_trinket = state->result_drop.id;
        // result_trinket_new was set by loot_snag_apply's trinket grant.
        state->result_drop.amount = 1; // {LootTrinket, id, 1} per the contract
        queue_sfx(state, GameSfxTrinket);
    } else {
        state->result_kind = ResultLoot;
        state->result_trinket_new = false;
    }
    // Carry the snag id in result_fish: loot_snag_apply() overwrites
    // result_drop with a crate's bonus item, so the card needs the primary
    // snag identity here (draw_snag_card falls back to result_fish).
    state->result_fish = id;
    state->result_cm = 0;
    state->result_coins = coins;
    state->result_new_species = false;
    state->result_new_best = false;
    state->result_first_catch = false;
    state->result_perfect = state->cast_perfect;
    state->result_big = false;
    state->result_zone = 0;
    state->result_age_ms = 0;

    state->holding = false;
    state->pay_line = false;
    state->biting = false;
    fish_calm_down(state);
    state->screen = ScreenResult;
}

// ---------------------------------------------------------------------------
// Wait input
// ---------------------------------------------------------------------------

static void wait_on_ok(GameState* state) {
    if(state->biting) {
        if(state->bite_age_ms >= STRIKE_LOCKOUT_MS) {
            hook_fish(state);
        }
        return;
    }
    if(state->nibble_window_ms > 0) {
        // Struck too early: the fish is spooked and bolts, the spot goes
        // quiet, and the bait charge is deducted (persisted at the next save).
        uint8_t bait = game_bait_selected(state);
        if(state->save.bait_count[bait] > 0) {
            state->save.bait_count[bait]--;
        }
        if(fish_spook_focus(state)) state->quiet_ms = SPOOK_QUIET_MS;
        fish_cancel_focus(state);
        return;
    }
    // Early-reel OK over a bottomed seafloor snag hauls it instead of
    // reeling the lure in.
    if(snag_try_hook(state, true)) return;
    // Early reel-in: the lure heads back to the rod. The cast was already
    // spent when it left the rod, and the lure has to come all the way in
    // before the next cast can start.
    queue_sfx(state, GameSfxUi);
    enter_retrieve(state);
}

// A fish is already on the lure (hovering / nibbling): the same thing an early
// strike does is wrong with the lure.
static bool wait_nibbling(const GameState* state) {
    if(state->nibble_window_ms > 0) return true;
    for(uint8_t i = 0; i < MAX_FISH; i++) {
        const Fish* f = &state->fish[i];
        if(f->active && f->state == FishHover) return true;
    }
    return false;
}

// Spook the fish on the lure: it bolts, the spot goes quiet for 2.5 s and the
// bait charge is deducted (persisted at the next save). Shared by an early
// strike and by a jig that yanks the lure while a fish is on it.
static void wait_spook(GameState* state) {
    uint8_t bait = game_bait_selected(state);
    if(state->save.bait_count[bait] > 0) {
        state->save.bait_count[bait]--;
    }
    if(fish_spook_focus(state)) state->quiet_ms = SPOOK_QUIET_MS;
    fish_cancel_focus(state);
}

// Down tap: the jig. The lure hops up (a velocity impulse on the hanging lure)
// and the hop calls fish in for JIG_PULSE_MS. A tap that lands while a fish is
// already on the lure is an over-eager action: the fish is spooked exactly
// like an early strike (see wait_spook), the hop included.
static void wait_jig(GameState* state) {
    // The jig pulse length scales with the selected lure (JIG 150%).
    state->jig_pulse_ms = (int32_t)((JIG_PULSE_MS * game_mod_jig_pulse_pct(state)) / 100);
    state->jig_anim_ms = JIG_ANIM_MS;
    lure_jig(state); // the yank itself always shows in the water
    if(wait_nibbling(state)) {
        wait_spook(state);
        return;
    }
    queue_sfx(state, GameSfxNibble);
}

// ---------------------------------------------------------------------------
// Shop
// ---------------------------------------------------------------------------

uint32_t game_shop_price(const GameState* state, ShopItem item) {
    switch(item) {
    case ShopItemRod:
        return state->save.rod_level == 1 ? ROD_COST_2 : ROD_COST_3;
    case ShopItemLine:
        return state->save.line_level == 1 ? LINE_COST_2 : LINE_COST_3;
    case ShopItemBait:
    default:
        return BAIT_PRICE;
    // --- loot-ui: one-time lure purchases ------------------------------------
    case ShopItemLureSpoon:
        return LURE_COST_SPOON;
    case ShopItemLureJig:
        return LURE_COST_JIG;
    }
}

static ShopFeedback shop_buy(GameState* state) {
    SaveData* save = &state->save;
    ShopItem item = (ShopItem)state->shop_cursor;

    switch(item) {
    case ShopItemRod:
        if(save->rod_level >= MAX_ROD_LEVEL) return ShopFeedbackNone;
        if(save->coins >= game_shop_price(state, item)) {
            save->coins -= game_shop_price(state, item);
            save->rod_level++;
            state->save_dirty = true;
            queue_sfx(state, GameSfxBuy);
            return ShopFeedbackBought;
        }
        queue_sfx(state, GameSfxDenied);
        return ShopFeedbackDenied;
    case ShopItemLine:
        if(save->line_level >= MAX_LINE_LEVEL) return ShopFeedbackNone;
        if(save->coins >= game_shop_price(state, item)) {
            save->coins -= game_shop_price(state, item);
            save->line_level++;
            state->save_dirty = true;
            queue_sfx(state, GameSfxBuy);
            return ShopFeedbackBought;
        }
        queue_sfx(state, GameSfxDenied);
        return ShopFeedbackDenied;
    case ShopItemBait:
    default:
        if(save->bait_count[BaitWorm] >= BAIT_MAX) return ShopFeedbackNone;
        if(save->coins >= BAIT_PRICE) {
            save->coins -= BAIT_PRICE;
            save->bait_count[BaitWorm] = BAIT_MAX;
            state->save_dirty = true;
            queue_sfx(state, GameSfxBuy);
            return ShopFeedbackBought;
        }
        queue_sfx(state, GameSfxDenied);
        return ShopFeedbackDenied;
    // --- loot-ui: one-time lures (SPOON / JIG) -------------------------------
    case ShopItemLureSpoon:
    case ShopItemLureJig: {
        uint8_t lure = (item == ShopItemLureSpoon) ? LureSpoon : LureJig;
        uint8_t bit = (uint8_t)(1u << lure);
        if(save->lures_mask & bit) return ShopFeedbackNone;
        if(save->coins >= game_shop_price(state, item)) {
            save->coins -= game_shop_price(state, item);
            save->lures_mask |= bit;
            save->lure_selected = lure;
            state->save_dirty = true;
            queue_sfx(state, GameSfxBuy);
            return ShopFeedbackBought;
        }
        queue_sfx(state, GameSfxDenied);
        return ShopFeedbackDenied;
    }
    }
}

// ---------------------------------------------------------------------------
// Updates
// ---------------------------------------------------------------------------

static void wait_update(GameState* state, int32_t dt) {
    state->lure_age_ms += dt;

    if(state->nibble_anim_ms > 0) {
        state->nibble_anim_ms -= dt;
        if(state->nibble_anim_ms < 0) state->nibble_anim_ms = 0;
    }
    if(state->nibble_window_ms > 0) {
        state->nibble_window_ms -= dt;
        if(state->nibble_window_ms < 0) state->nibble_window_ms = 0;
    }
    if(state->quiet_ms > 0) {
        state->quiet_ms -= dt;
        if(state->quiet_ms < 0) state->quiet_ms = 0;
    }

    // Jig: a Down press that is still held after the tap window is a hold —
    // the line is released exactly as before (Down hold = sink). A press that
    // started before a pause is stale (the gap is far larger than one frame),
    // so it is dropped instead of releasing the line on its own.
    if(state->jig_down && (uint32_t)(state->now_ms - state->jig_press_ms) > JIG_TAP_MS) {
        uint32_t held = state->now_ms - state->jig_press_ms;
        state->jig_down = false;
        if(held <= JIG_TAP_MS + MAX_STEP_MS) state->pay_line = true;
    }
    if(state->jig_pulse_ms > 0) {
        state->jig_pulse_ms -= dt;
        if(state->jig_pulse_ms < 0) state->jig_pulse_ms = 0;
    }
    if(state->jig_anim_ms > 0) {
        state->jig_anim_ms -= dt;
        if(state->jig_anim_ms < 0) state->jig_anim_ms = 0;
    }

    lure_update(state, dt);
    fish_update(state, dt);
}

// One fixed 5 ms simulation step. Rates are applied in milli-units so nothing
// is rounded away regardless of the frame dt the caller delivers.
static void sim_step(GameState* state, int32_t dt) {
    // Turn splash is visual only: it counts down on every screen.
    if(state->turn_anim_ms > (uint16_t)dt) {
        state->turn_anim_ms = (uint16_t)(state->turn_anim_ms - (uint16_t)dt);
    } else {
        state->turn_anim_ms = 0;
    }
    if(state->screen != ScreenWait) fish_update(state, dt);

    switch(state->screen) {
    case ScreenCast:
        boat_update(state, dt);
        cast_update(state, dt);
        break;
    case ScreenWait:
        boat_update(state, dt);
        wait_update(state, dt);
        break;
    case ScreenFight:
        fight_update(state, dt);
        break;
    case ScreenRetrieve:
        boat_update(state, dt);
        retrieve_update(state, dt);
        break;
    case ScreenResult:
        state->result_age_ms += dt;
        break;
    case ScreenSummary:
        state->summary_age_ms += dt;
        break;
    default:
        break;
    }
    // The rope follows whatever moved this step (lure, fish, rod line-out).
    line_update(state, dt);
}

void game_update(GameState* state, uint32_t dt_ms) {
    if(dt_ms == 0) return;
    if(dt_ms > MAX_STEP_MS) dt_ms = MAX_STEP_MS;
    loot_seed_sync(state);
    state->now_ms += dt_ms;

    if(state->mode_wipe_ms > 0) {
        state->mode_wipe_ms =
            (uint16_t)(state->mode_wipe_ms > dt_ms ? state->mode_wipe_ms - dt_ms : 0);
    }
    if(state->mode_denied_ms > 0) {
        state->mode_denied_ms =
            (uint16_t)(state->mode_denied_ms > dt_ms ? state->mode_denied_ms - dt_ms : 0);
    }
    if(state->shop_feedback != ShopFeedbackNone) {
        uint32_t elapsed = (uint32_t)state->shop_feedback_ms + dt_ms;
        uint32_t limit = state->shop_feedback == ShopFeedbackBought ? SHOP_BOUGHT_MS :
                                                                      SHOP_DENIED_MS;
        if(elapsed >= limit) {
            state->shop_feedback = ShopFeedbackNone;
            state->shop_feedback_ms = 0;
        } else {
            state->shop_feedback_ms = (uint16_t)elapsed;
        }
    }
    // --- loot-ui: GEAR denied flash countdown --------------------------------
    if(state->gear_denied_ms > 0) {
        state->gear_denied_ms =
            (uint16_t)(state->gear_denied_ms > dt_ms ? state->gear_denied_ms - dt_ms : 0);
    }
    // -------------------------------------------------------------------------

    if(state->paused) return;
    state->step_accum_ms += (int32_t)dt_ms;
    while(state->step_accum_ms >= SIM_STEP_MS) {
        state->step_accum_ms -= SIM_STEP_MS;
        sim_step(state, SIM_STEP_MS);
    }
}

uint32_t game_take_sfx(GameState* state) {
    uint32_t sfx = state->pending_sfx;
    state->pending_sfx = 0;
    return sfx;
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

static void shop_clear_feedback(GameState* state) {
    state->shop_feedback = ShopFeedbackNone;
    state->shop_feedback_ms = 0;
}

static void dock_on_key(GameState* state, InputKey key) {
    switch(key) {
    case InputKeyLeft:
        state->dock_cursor =
            (uint8_t)((state->dock_cursor + DockActionCount - 1) % DockActionCount);
        break;
    case InputKeyRight:
        state->dock_cursor = (uint8_t)((state->dock_cursor + 1) % DockActionCount);
        break;
    case InputKeyOk:
        if(state->dock_cursor == DockActionCast) {
            start_trip(state);
        } else if(state->dock_cursor == DockActionGear) {
            state->screen = ScreenGear;
            queue_sfx(state, GameSfxUi);
        } else if(state->dock_cursor == DockActionShop) {
            shop_clear_feedback(state);
            state->screen = ScreenShop;
            queue_sfx(state, GameSfxUi);
        } else if(state->dock_cursor == DockActionLog) {
            if(state->log_cursor >= SPECIES_COUNT) state->log_cursor = 0;
            state->log_page = (uint8_t)(state->log_cursor / 2u);
            state->screen = ScreenLog;
            queue_sfx(state, GameSfxUi);
        }
        break;
    case InputKeyBack:
        state->screen = ScreenModeSelect;
        break;
    default:
        break;
    }
}

// Fish log paging (loot-ui): species pages first (2 cards each), then the
// trinket / snag / trophy collection pages. `log_page` holds the visible page;
// `log_cursor` stays the species index so the detail card is unchanged.
static void log_set_species_cursor(GameState* state, uint8_t page, uint8_t row) {
    uint8_t c = (uint8_t)(page * 2u + row);
    if(c >= SPECIES_COUNT) c = (uint8_t)(SPECIES_COUNT - 1u);
    state->log_cursor = c;
}

static void log_on_key(GameState* state, InputKey key) {
    if(state->log_cursor >= SPECIES_COUNT) state->log_cursor = 0;
    uint8_t page = state->log_page;
    if(page >= LOG_PAGES_TOTAL) page = 0;
    state->log_page = page;
    uint8_t row = (uint8_t)(state->log_cursor % 2u);
    if(page < LOG_PAGES_SPECIES && (uint8_t)(state->log_cursor / 2u) != page) {
        log_set_species_cursor(state, page, row);
    }
    switch(key) {
    case InputKeyUp:
        if(page < LOG_PAGES_SPECIES) {
            log_set_species_cursor(state, page, 0);
        }
        break;
    case InputKeyDown:
        if(page < LOG_PAGES_SPECIES && (uint32_t)page * 2u + 1u < SPECIES_COUNT) {
            log_set_species_cursor(state, page, 1);
        }
        break;
    case InputKeyLeft:
        if(page > 0) {
            page--;
            state->log_page = page;
            if(page < LOG_PAGES_SPECIES) log_set_species_cursor(state, page, row);
        }
        break;
    case InputKeyRight:
        if(page + 1u < LOG_PAGES_TOTAL) {
            page++;
            state->log_page = page;
            if(page < LOG_PAGES_SPECIES) log_set_species_cursor(state, page, row);
        }
        break;
    case InputKeyOk:
        if(page < LOG_PAGES_SPECIES && state->log_cursor < SPECIES_COUNT &&
           (state->save.seen_mask & (1u << state->log_cursor))) {
            state->screen = ScreenLogDetail;
            queue_sfx(state, GameSfxUi);
        }
        break;
    case InputKeyBack:
        state->screen = ScreenDock;
        state->dock_cursor = DockActionLog;
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// GEAR screen input (loot-ui): equip a trinket, pick a lure, pick a bait.
// ---------------------------------------------------------------------------

static uint8_t gear_section_rows(uint8_t section) {
    switch(section) {
    case GEAR_SECTION_TRINKETS:
        return (uint8_t)GEAR_TRINKET_ROWS;
    case GEAR_SECTION_LURES:
        return (uint8_t)LureCount;
    case GEAR_SECTION_BAITS:
        return (uint8_t)BaitCount;
    default:
        return 0;
    }
}

static void gear_deny(GameState* state) {
    state->gear_denied_ms = (uint16_t)SHOP_DENIED_MS;
    queue_sfx(state, GameSfxDenied);
}

static void gear_on_ok(GameState* state) {
    SaveData* save = &state->save;
    uint8_t section = state->gear_section;
    if(section >= GEAR_SECTION_COUNT) section = GEAR_SECTION_TRINKETS;
    uint8_t row = state->gear_cursor[section];

    if(section == GEAR_SECTION_TRINKETS) {
        if(row == 0) {
            // NONE: unequip whatever is worn.
            if(save->trinket_equipped != NO_TRINKET) {
                save->trinket_equipped = NO_TRINKET;
                state->save_dirty = true;
                queue_sfx(state, GameSfxEquip);
            }
            return;
        }
        uint8_t id = (uint8_t)(row - 1u);
        if(id >= TrinketCount || !(save->trinkets_mask & (1u << id))) {
            gear_deny(state);
            return;
        }
        // OK on the equipped trinket takes it off (same as NONE).
        save->trinket_equipped = (save->trinket_equipped == id) ? (uint8_t)NO_TRINKET : id;
        state->save_dirty = true;
        queue_sfx(state, GameSfxEquip);
        return;
    }
    if(section == GEAR_SECTION_LURES) {
        if(row >= LureCount) return;
        if(!(save->lures_mask & (uint8_t)(1u << row))) {
            gear_deny(state);
            return;
        }
        if(save->lure_selected != row) {
            save->lure_selected = row;
            state->save_dirty = true;
            queue_sfx(state, GameSfxEquip);
        }
        return;
    }
    // BAITS: a bait with no charges left is denied like an unaffordable shop item.
    if(row >= BaitCount) return;
    if(save->bait_count[row] == 0) {
        gear_deny(state);
        return;
    }
    if(save->bait_selected != row) {
        save->bait_selected = row;
        state->save_dirty = true;
        queue_sfx(state, GameSfxEquip);
    }
}

static void gear_on_key(GameState* state, InputKey key) {
    uint8_t section = state->gear_section;
    if(section >= GEAR_SECTION_COUNT) section = GEAR_SECTION_TRINKETS;
    state->gear_section = section;
    switch(key) {
    case InputKeyLeft:
        state->gear_section = (uint8_t)((section + GEAR_SECTION_COUNT - 1u) % GEAR_SECTION_COUNT);
        break;
    case InputKeyRight:
        state->gear_section = (uint8_t)((section + 1u) % GEAR_SECTION_COUNT);
        break;
    case InputKeyUp:
    case InputKeyDown: {
        uint8_t rows = gear_section_rows(section);
        if(rows == 0) break;
        uint8_t cur = state->gear_cursor[section];
        if(cur >= rows) cur = 0;
        if(key == InputKeyUp) {
            cur = (uint8_t)((cur + rows - 1u) % rows);
        } else {
            cur = (uint8_t)((cur + 1u) % rows);
        }
        state->gear_cursor[section] = cur;
        break;
    }
    case InputKeyOk:
        gear_on_ok(state);
        break;
    case InputKeyBack:
        state->screen = ScreenDock;
        state->dock_cursor = DockActionGear;
        break;
    default:
        break;
    }
}

static void shop_on_key(GameState* state, InputKey key) {
    switch(key) {
    case InputKeyLeft:
        state->shop_cursor = (uint8_t)((state->shop_cursor + ShopItemCount - 1) % ShopItemCount);
        shop_clear_feedback(state);
        break;
    case InputKeyRight:
        state->shop_cursor = (uint8_t)((state->shop_cursor + 1) % ShopItemCount);
        shop_clear_feedback(state);
        break;
    case InputKeyOk: {
        if(state->shop_feedback == ShopFeedbackBought &&
           state->shop_feedback_ms < SHOP_BOUGHT_LOCKOUT_MS) {
            break;
        }
        ShopFeedback result = shop_buy(state);
        if(result == ShopFeedbackBought) {
            state->shop_feedback = ShopFeedbackBought;
            state->shop_feedback_ms = 0;
        } else if(result == ShopFeedbackDenied) {
            state->shop_feedback = ShopFeedbackDenied;
            state->shop_feedback_ms = 0;
        }
        break;
    }
    case InputKeyBack:
        shop_clear_feedback(state);
        state->screen = ScreenDock;
        state->dock_cursor = DockActionShop;
        break;
    default:
        break;
    }
}

static void pause_on_key(GameState* state, InputKey key) {
    switch(key) {
    case InputKeyUp:
        state->pause_cursor = (uint8_t)((state->pause_cursor + PauseCount - 1) % PauseCount);
        break;
    case InputKeyDown:
        state->pause_cursor = (uint8_t)((state->pause_cursor + 1) % PauseCount);
        break;
    case InputKeyOk:
        if(state->pause_cursor == PauseResume) {
            state->paused = false;
        } else if(state->pause_cursor == PauseSound) {
            state->save.sound_on = state->save.sound_on ? 0 : 1;
            state->save_dirty = true;
            if(state->save.sound_on) queue_sfx(state, GameSfxUi);
        } else if(state->pause_cursor == PauseHaptics) {
            state->save.haptics_on = state->save.haptics_on ? 0 : 1;
            state->save_dirty = true;
            if(state->save.haptics_on) queue_sfx(state, GameSfxUi);
        } else if(state->pause_cursor == PauseQuit) {
            state->paused = false;
            state->holding = false;
            state->pay_line = false;
            state->cast_charging = false;
            state->power_milli = 0;
            fish_calm_down(state);
            state->dock_cursor = DockActionCast;
            state->screen = ScreenDock;
        }
        break;
    case InputKeyBack:
        state->paused = false;
        break;
    default:
        break;
    }
}

static void play_on_key(GameState* state, InputKey key, bool pressed) {
    // Rowing: Left/Right move the boat on the cast / wait / retrieve screens.
    // In a fight the boat is anchored and the keys are ignored.
    if(key == InputKeyLeft || key == InputKeyRight) {
        if(pressed && state->screen != ScreenFight) {
            if(key == InputKeyLeft)
                state->row_left = true;
            else
                state->row_right = true;
        }
        return;
    }
    switch(state->screen) {
    case ScreenCast:
        if(key == InputKeyOk) {
            if(pressed) {
                // Start (or restart) the pull-back; a repeated press mid-pull
                // does not reset the charge.
                if(!state->cast_charging) {
                    state->cast_charging = true;
                    state->power_milli = 0;
                }
            } else if(state->cast_charging) {
                // Release casts with whatever power has been loaded.
                state->cast_charging = false;
                cast_lock(state);
            }
        }
        break;
    case ScreenWait:
        if(key == InputKeyOk && pressed) {
            wait_on_ok(state);
        } else if(key == InputKeyDown) {
            if(!pressed) {
                // Down released: either the tap is over (it already hopped) or
                // the hold's line release ends here, as before.
                state->jig_down = false;
                state->pay_line = false;
            } else if(state->lure_wet && state->lure_age_ms >= CAST_FLIGHT_MS && !state->biting) {
                // Down-tap tug over a seafloor snag: hook it (no jig hop).
                if(snag_try_hook(state, false)) break;
                // Down press with the lure hanging in the water: a tap jigs
                // the lure straight away; holding it past JIG_TAP_MS falls
                // through to the line release (wait_update), so hold-to-sink
                // still works. Until then the line is not released.
                state->jig_down = true;
                state->jig_press_ms = state->now_ms;
                wait_jig(state);
            } else {
                // Still in the air (or the fish already has the lure): release
                // the line exactly as before.
                state->pay_line = true;
            }
        }
        break;
    case ScreenFight:
        if(key == InputKeyOk) {
            state->holding = pressed;
        } else if(key == InputKeyDown) {
            state->pay_line = pressed; // release the line: give the fish line
        }
        break;
    case ScreenRetrieve:
        if(key == InputKeyOk) {
            state->holding = pressed; // reel: shorten the line
        } else if(key == InputKeyDown && pressed) {
            // Down is ignored while hauling a stuck snag.
            if(state->snag_hooked != 0) break;
            // Release the line back into the water: the same cast continues
            // with the line running out under gravity.
            state->pay_line = true;
            enter_wait(state);
        }
        break;
    default:
        break;
    }
}

bool game_on_input(GameState* state, InputKey key, bool pressed) {
    loot_seed_sync(state);
    // A row key release always stops rowing, whichever screen delivered it
    // (the press is only latched on the play screens, see play_on_key).
    if(!pressed) {
        if(key == InputKeyLeft)
            state->row_left = false;
        else if(key == InputKeyRight)
            state->row_right = false;
    }
    switch(state->screen) {
    case ScreenTitle:
        if(!pressed) return false;
        if(key == InputKeyBack) return true;
        if(key == InputKeyOk) {
            state->screen = ScreenModeSelect;
            queue_sfx(state, GameSfxUi);
        }
        return false;

    case ScreenModeSelect:
        if(pressed) {
            if(key == InputKeyBack) {
                state->screen = ScreenTitle;
                state->mode_wipe_ms = 0;
            } else if(key == InputKeyLeft || key == InputKeyRight) {
                uint8_t modes = game_mode_count();
                uint8_t old = state->mode_index;
                if(key == InputKeyLeft) {
                    state->mode_index = (uint8_t)((old + modes - 1) % modes);
                } else {
                    state->mode_index = (uint8_t)((old + 1) % modes);
                }
                if(state->mode_index != old) {
                    state->mode_wipe_from = old;
                    state->mode_wipe_ms = MODE_WIPE_MS;
                    state->mode_denied_ms = 0;
                }
            } else if(key == InputKeyOk) {
                if(MODES[state->mode_index].available) {
                    state->mode_wipe_ms = 0;
                    state->mode_denied_ms = 0;
                    state->dock_cursor = DockActionCast;
                    state->screen = ScreenDock;
                    queue_sfx(state, GameSfxUi);
                } else {
                    state->mode_denied_ms = MODE_DENIED_MS;
                    queue_sfx(state, GameSfxDenied);
                }
            }
        }
        return false;

    case ScreenDock:
        if(pressed) dock_on_key(state, key);
        return false;

    case ScreenLog:
        if(pressed) log_on_key(state, key);
        return false;

    case ScreenShop:
        if(pressed) shop_on_key(state, key);
        return false;

    case ScreenLogDetail:
        if(pressed && (key == InputKeyOk || key == InputKeyBack)) {
            state->screen = ScreenLog;
        }
        return false;

    case ScreenGear:
        if(pressed) gear_on_key(state, key);
        return false;

    case ScreenCast:
    case ScreenWait:
    case ScreenFight:
    case ScreenRetrieve:
        if(state->paused) {
            if(pressed) pause_on_key(state, key);
            return false;
        }
        if(pressed && key == InputKeyBack) {
            state->paused = true;
            state->pause_cursor = PauseResume;
            state->holding = false;
            state->pay_line = false;
            state->row_left = false;
            state->row_right = false;
            state->boat_vx_milli = 0;
            // Pausing cancels any cast pull: resuming returns to the cast
            // screen with the rod forward and the charge reset.
            state->cast_charging = false;
            state->power_milli = 0;
            return false;
        }
        play_on_key(state, key, pressed);
        return false;

    case ScreenResult:
        if(pressed && key == InputKeyOk && state->result_age_ms >= RESULT_MIN_AGE_MS) {
            result_continue(state);
        }
        return false;

    case ScreenSummary:
        if(pressed && key == InputKeyOk && state->summary_age_ms >= SUMMARY_MIN_AGE_MS) {
            start_trip(state);
        } else if(pressed && key == InputKeyBack) {
            state->dock_cursor = DockActionCast;
            state->screen = ScreenDock;
        }
        return false;
    }
    return false;
}
