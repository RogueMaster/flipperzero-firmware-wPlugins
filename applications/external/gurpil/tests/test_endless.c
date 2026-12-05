#include "include/domain/endless.h"

#include <assert.h>
#include <stdio.h>

// Tuning values are public in endless.h (single source of truth); tests reference them (and the
// endless_checkpoint_bonus_ms function) directly instead of mirroring the numbers.
#define EXPECT_START_TIME_MS      ((uint32_t)ENDLESS_START_TIME_MS)
#define EXPECT_FIRST_BONUS_MS     (endless_checkpoint_bonus_ms(0)) // bonus for the first checkpoint.
#define EXPECT_CHECKPOINT_SPACING ENDLESS_CHECKPOINT_SPACING
#define EXPECT_MAX_TIME_MS        ((uint32_t)ENDLESS_MAX_TIME_MS)

static void test_init_sets_expected_resting_state(void) {
    EndlessState state;
    endless_init(&state);

    assert(state.phase == EndlessIdle);
    assert(state.time_left_ms == EXPECT_START_TIME_MS);
    assert(state.distance == 0);
    assert(state.next_checkpoint == EXPECT_CHECKPOINT_SPACING);
    assert(state.checkpoints_hit == 0);
    assert(state.last_bonus_ms == 0);
}

static void test_checkpoint_bonus_decays_per_checkpoint_then_floors(void) {
    // First checkpoint pays the base; each later one pays DECAY less, never below the floor.
    assert(endless_checkpoint_bonus_ms(0) == (uint32_t)ENDLESS_CHECKPOINT_BONUS_BASE_MS);
    assert(
        endless_checkpoint_bonus_ms(1) ==
        (uint32_t)(ENDLESS_CHECKPOINT_BONUS_BASE_MS - ENDLESS_CHECKPOINT_BONUS_DECAY_MS));
    assert(endless_checkpoint_bonus_ms(2) < endless_checkpoint_bonus_ms(1));

    // Far enough out that the linear decay has undershot the floor: it clamps, never underflows.
    uint32_t deep = (ENDLESS_CHECKPOINT_BONUS_BASE_MS / ENDLESS_CHECKPOINT_BONUS_DECAY_MS) + 100u;
    assert(endless_checkpoint_bonus_ms(deep) == (uint32_t)ENDLESS_CHECKPOINT_BONUS_FLOOR_MS);
}

static void test_crossing_several_checkpoints_in_one_tick(void) {
    EndlessState state;
    endless_init(&state);
    endless_start(&state);

    // Drain the budget down to a small, known value first (no checkpoint crossed: distance
    // stays at 0) so the bonus math below stays well clear of MAX_TIME_MS and is checkable
    // by plain addition instead of tangling with the cap (covered separately below).
    uint32_t drained_time = 100u;
    endless_tick(&state, EXPECT_START_TIME_MS - drained_time, 0);
    assert(state.time_left_ms == drained_time);
    assert(state.phase == EndlessRunning);

    // A single big distance jump spanning 2 checkpoint spacings must grant 2 bonuses, each the
    // decaying value for its own checkpoint index (0, 1). Two (not more) so the sum stays under
    // the tight MAX_TIME_MS cap and is checkable by plain addition (the cap is covered separately).
    int32_t jump_distance = EXPECT_CHECKPOINT_SPACING * 2;
    endless_tick(&state, 0u, jump_distance);

    uint32_t expected_time =
        drained_time + endless_checkpoint_bonus_ms(0) + endless_checkpoint_bonus_ms(1);
    assert(state.time_left_ms == expected_time);
    assert(state.last_bonus_ms == endless_checkpoint_bonus_ms(1));
    assert(state.next_checkpoint == EXPECT_CHECKPOINT_SPACING * 3);
    assert(state.checkpoints_hit == 2);
    assert(state.distance == jump_distance);
}

static void test_tick_while_over_does_nothing_beyond_freeze(void) {
    EndlessState state;
    endless_init(&state);
    endless_start(&state);
    // Distance stays below the first checkpoint so no bonus rescues the timer from 0.
    int32_t distance_below_checkpoint = EXPECT_CHECKPOINT_SPACING - 1;
    endless_tick(&state, EXPECT_START_TIME_MS, distance_below_checkpoint);
    assert(state.phase == EndlessOver);

    endless_tick(&state, 1000u, 900);

    assert(state.phase == EndlessOver);
    assert(state.distance == distance_below_checkpoint);
    assert(state.time_left_ms == 0);
}

static void test_time_bonus_is_capped_at_max_time(void) {
    EndlessState state;
    endless_init(&state);
    endless_start(&state);

    // Enough checkpoints crossed at once that uncapped bonuses would exceed MAX_TIME_MS.
    int32_t jump_distance = EXPECT_CHECKPOINT_SPACING * 10;
    endless_tick(&state, 0u, jump_distance);

    assert(state.time_left_ms == EXPECT_MAX_TIME_MS);
    assert(state.checkpoints_hit == 10);
}

int main(void) {
    test_init_sets_expected_resting_state();
    printf("test_init_sets_expected_resting_state: PASS\n");

    test_checkpoint_bonus_decays_per_checkpoint_then_floors();
    printf("test_checkpoint_bonus_decays_per_checkpoint_then_floors: PASS\n");

    test_crossing_several_checkpoints_in_one_tick();
    printf("test_crossing_several_checkpoints_in_one_tick: PASS\n");

    test_tick_while_over_does_nothing_beyond_freeze();
    printf("test_tick_while_over_does_nothing_beyond_freeze: PASS\n");

    test_time_bonus_is_capped_at_max_time();
    printf("test_time_bonus_is_capped_at_max_time: PASS\n");

    return 0;
}
