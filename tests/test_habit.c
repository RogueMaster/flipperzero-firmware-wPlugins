#include "include/domain/habit.h"
#include "include/domain/habit_date.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

// Expected dates come from Python's datetime, except year 0 (proleptic Gregorian, leap).
static void test_date_arithmetic_across_calendar_edges(void) {
    static const struct {
        uint16_t y;
        uint8_t m, d;
        int32_t delta;
        uint16_t ey;
        uint8_t em, ed;
    } cases[] = {
        {2024, 2, 28, 1, 2024, 2, 29},     {2023, 2, 28, 1, 2023, 3, 1},
        {2024, 2, 29, 1, 2024, 3, 1},      {2100, 2, 28, 1, 2100, 3, 1},
        {2000, 2, 28, 1, 2000, 2, 29},     {1900, 2, 28, 1, 1900, 3, 1},
        {2400, 2, 28, 2, 2400, 3, 1},      {2024, 3, 1, -1, 2024, 2, 29},
        {2023, 3, 1, -1, 2023, 2, 28},     {2100, 3, 1, -1, 2100, 2, 28},
        {2025, 12, 31, 1, 2026, 1, 1},     {2026, 1, 1, -1, 2025, 12, 31},
        {2026, 1, 31, 1, 2026, 2, 1},      {2026, 4, 30, 1, 2026, 5, 1},
        {2026, 10, 31, 1, 2026, 11, 1},    {2026, 12, 4, 30, 2027, 1, 3},
        {2026, 12, 4, -340, 2025, 12, 29}, {2026, 3, 31, 1, 2026, 4, 1},
        {2026, 2, 1, -1, 2026, 1, 31},     {1970, 1, 1, -1, 1969, 12, 31},
        {1969, 12, 31, 1, 1970, 1, 1},     {2026, 12, 4, 365, 2027, 12, 4},
        {2024, 12, 31, 366, 2026, 1, 1},   {2000, 1, 1, 10957, 2029, 12, 31},
        {1, 3, 1, -1, 1, 2, 28},           {1, 1, 1, 400, 2, 2, 5},
        {9999, 12, 31, 0, 9999, 12, 31},   {2026, 11, 30, 1, 2026, 12, 1},
        {2026, 6, 30, 1, 2026, 7, 1},      {2026, 8, 31, 1, 2026, 9, 1},
        {0, 3, 1, -1, 0, 2, 29},           {0, 1, 1, 59, 0, 2, 29},
        {0, 2, 28, 1, 0, 2, 29},           {0, 12, 31, 1, 1, 1, 1},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const uint32_t from = hf_date_pack(cases[i].y, cases[i].m, cases[i].d);
        const uint32_t to = hf_date_pack(cases[i].ey, cases[i].em, cases[i].ed);
        assert(hf_date_add_days(from, cases[i].delta) == to);
        assert(hf_date_diff_days(from, to) == cases[i].delta);
        assert(hf_date_diff_days(to, from) == -cases[i].delta);
    }
}

static void test_toggle_and_streak(void) {
    Habit h;
    hf_habit_set_defaults(&h, "Run");
    bool m = false;
    assert(h.streak == 0);
    hf_habit_toggle_today(&h, &m);
    assert(h.completed_today && h.streak == 1 && h.max_streak == 1 && !m);
    hf_habit_toggle_today(&h, &m);
    assert(!h.completed_today && h.streak == 0);
    assert(h.max_streak == 1);
}

static void test_toggle_off_at_zero_streak_stays_zero(void) {
    Habit h;
    hf_habit_set_defaults(&h, "Run");
    h.completed_today = true;
    hf_habit_toggle_today(&h, NULL);
    assert(!h.completed_today && h.streak == 0);
}

static void test_toggle_on_saturates_streak(void) {
    Habit h;
    hf_habit_set_defaults(&h, "Run");
    h.streak = UINT16_MAX;
    hf_habit_toggle_today(&h, NULL);
    assert(h.completed_today && h.streak == UINT16_MAX);
}

static void test_overnight(void) {
    Habit h;
    hf_habit_set_defaults(&h, "Read");
    h.streak = 3;
    h.completed_today = true;
    hf_habit_apply_overnight(&h, true);
    assert(h.streak == 3 && !h.completed_today);
    assert(h.history[HF_HISTORY_DAYS - 1] == 1u);

    hf_habit_set_defaults(&h, "Read");
    h.streak = 5;
    h.completed_today = false;
    hf_habit_apply_overnight(&h, false);
    assert(h.streak == 0 && h.history[HF_HISTORY_DAYS - 1] == 0u);
}

static void test_overnight_shifts_history_by_one_day(void) {
    Habit h;
    hf_habit_set_defaults(&h, "Read");
    for (int i = 0; i < HF_HISTORY_DAYS; i++) {
        h.history[i] = (uint8_t)(i + 10);
    }
    hf_habit_apply_overnight(&h, true);
    for (int i = 0; i < HF_HISTORY_DAYS - 1; i++) {
        assert(h.history[i] == (uint8_t)(i + 11));
    }
    assert(h.history[HF_HISTORY_DAYS - 1] == 1u);
    assert(h.goal_days == HF_DEFAULT_GOAL);
}

static void test_mastery_toggle(void) {
    Habit h;
    hf_habit_set_defaults(&h, "Gym");
    h.goal_days = 3;
    h.streak = 2;
    h.completed_today = false;
    bool m = false;
    hf_habit_toggle_today(&h, &m);
    assert(h.streak == 3 && h.mastered && m);
    assert(hf_habit_shows_medal(&h));
    assert(hf_habit_progress_pct(&h) == 100u);
}

static void test_zero_goal_never_masters(void) {
    Habit h;
    hf_habit_set_defaults(&h, "Gym");
    h.goal_days = 0;
    bool m = true;
    hf_habit_toggle_today(&h, &m);
    assert(!h.mastered && !m);
    assert(!hf_habit_shows_medal(&h));
    assert(hf_habit_progress_pct(&h) == 0u);
}

static void test_progress_is_a_capped_percentage(void) {
    Habit h;
    hf_habit_set_defaults(&h, "Gym");
    h.goal_days = 3;
    h.streak = 1;
    assert(hf_habit_progress_pct(&h) == 33u);
    h.streak = 3;
    assert(hf_habit_progress_pct(&h) == 100u);
    h.streak = 5;
    assert(hf_habit_progress_pct(&h) == 100u);
}

static void test_medal_needs_mastery_or_goal_reached(void) {
    Habit h;
    hf_habit_set_defaults(&h, "Gym");
    h.goal_days = 3;
    h.streak = 2;
    assert(!hf_habit_shows_medal(&h));
    h.streak = 3;
    assert(hf_habit_shows_medal(&h));
    h.streak = 0;
    h.mastered = true;
    assert(hf_habit_shows_medal(&h));
}

static void test_long_gap(void) {
    Habit h;
    hf_habit_set_defaults(&h, "X");
    h.streak = 9;
    h.completed_today = true;
    h.history[3] = 1;
    hf_habit_on_long_gap(&h);
    assert(h.streak == 0 && !h.completed_today);
    for (int i = 0; i < HF_HISTORY_DAYS; i++) {
        assert(h.history[i] == 0);
    }
}

static void test_reset_streak(void) {
    Habit h;
    hf_habit_set_defaults(&h, "X");
    h.streak = 9;
    h.max_streak = 12;
    h.completed_today = true;
    hf_habit_reset_streak(&h);
    assert(h.streak == 0 && !h.completed_today && h.max_streak == 12);
}

int main(void) {
    test_date_arithmetic_across_calendar_edges();
    test_toggle_and_streak();
    test_toggle_off_at_zero_streak_stays_zero();
    test_toggle_on_saturates_streak();
    test_overnight();
    test_overnight_shifts_history_by_one_day();
    test_mastery_toggle();
    test_zero_goal_never_masters();
    test_progress_is_a_capped_percentage();
    test_medal_needs_mastery_or_goal_reached();
    test_long_gap();
    test_reset_streak();
    puts("test_habit: ok");
    return 0;
}
