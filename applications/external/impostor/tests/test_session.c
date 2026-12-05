#include "include/domain/session.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    const uint32_t* values;
    uint8_t calls;
} Script;

static uint32_t scripted_rng(void* ctx) {
    Script* script = ctx;
    return script->values[script->calls++];
}

static uint32_t g_rng = 1;
static uint32_t lcg_rng(void* ctx) {
    (void)ctx;
    g_rng = g_rng * 1664525u + 1013904223u;
    return g_rng;
}

static GameSetup make_setup(uint8_t players, uint8_t impostors) {
    GameSetup setup = {0};
    setup.player_count = players;
    setup.impostor_count = impostors;
    for(uint8_t i = 0; i < players; ++i) {
        snprintf(setup.names[i], IMPOSTOR_MAX_NAME_LEN, "P%u", (unsigned)i);
    }
    return setup;
}

static void test_begin_rejects_invalid_impostor_count(void) {
    const uint32_t values[] = {0, 0, 0, 0, 0, 0};
    Script script = {values, 0};
    GameSession s;
    GameSetup none = make_setup(4, 0);
    GameSetup too_many = make_setup(4, 3);
    const bool began_none = session_begin(&s, &none, scripted_rng, &script);
    const bool began_too_many = session_begin(&s, &too_many, scripted_rng, &script);
    assert(!began_none);
    assert(!began_too_many);
    assert(script.calls == 0);
}

static void test_reveal_walks_players_in_shuffled_order(void) {
    const uint32_t values[] = {0, 0, 0, 1, 1, 0};
    Script script = {values, 0};
    const GameSetup setup = make_setup(4, 2);

    GameSession s;
    const bool began = session_begin(&s, &setup, scripted_rng, &script);
    assert(began);

    // reveal order [2,0,3,1] with impostors {1,2}
    const bool expected[] = {true, false, false, true};
    for(uint8_t i = 0; i < 4; ++i) {
        assert(!session_reveal_done(&s));
        assert(session_reveal_is_impostor(&s) == expected[i]);
        session_reveal_after_card_ok(&s);
    }

    assert(session_reveal_done(&s));
}

static void test_current_slot_is_zero_once_everyone_revealed(void) {
    const GameSetup setup = make_setup(IMPOSTOR_MAX_PLAYERS, 1);
    GameSession s;
    const bool began = session_begin(&s, &setup, lcg_rng, NULL);
    assert(began);
    assert(s.reveal_player_idx == 0);

    uint8_t seen[IMPOSTOR_MAX_PLAYERS] = {0};
    for(uint8_t i = 0; i < IMPOSTOR_MAX_PLAYERS; ++i) {
        seen[session_reveal_current_slot(&s)]++;
        session_reveal_after_card_ok(&s);
    }
    for(uint8_t i = 0; i < IMPOSTOR_MAX_PLAYERS; ++i) {
        assert(seen[i] == 1);
    }
    assert(session_reveal_done(&s));
    assert(session_reveal_current_slot(&s) == 0);
    assert(session_reveal_current_slot(NULL) == 0);
}

static void test_pick_starter_uses_rng_modulo_player_count(void) {
    const uint32_t values[] = {0, 0, 0, 1, 1, 0, 7};
    Script script = {values, 0};
    const GameSetup setup = make_setup(4, 1);
    GameSession s;
    const bool began = session_begin(&s, &setup, scripted_rng, &script);
    assert(began);

    session_pick_starter(&s, scripted_rng, &script);

    assert(s.starter_picked == 1);
    assert(s.starter_idx == 3);
    assert(script.calls == 7);
}

int main(void) {
    test_begin_rejects_invalid_impostor_count();
    test_reveal_walks_players_in_shuffled_order();
    test_current_slot_is_zero_once_everyone_revealed();
    test_pick_starter_uses_rng_modulo_player_count();

    return 0;
}
