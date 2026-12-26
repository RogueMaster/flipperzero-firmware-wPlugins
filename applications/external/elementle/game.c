#include "game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const Element* element_get(uint8_t z) {
    return &elements[z - 1];
}

static Clue clue_exact(bool same) {
    Clue clue = {same ? MatchExact : MatchNone, ArrowNone};
    return clue;
}

static Clue clue_distance(int guess, int target, int range, Arrow higher, Arrow lower) {
    if(guess == target) return clue_exact(true);
    Clue clue = {
        abs(guess - target) <= range ? MatchClose : MatchNone,
        guess < target ? higher : lower,
    };
    return clue;
}

static bool is_other_metal(uint8_t family) {
    return family == FamilyTransition || family == FamilyPostTransition;
}

Clue clue_get(ClueKind kind, uint8_t guess, uint8_t target) {
    const Element* g = element_get(guess);
    const Element* t = element_get(target);
    switch(kind) {
    case ClueNumber:
        return clue_distance(guess, target, 5, ArrowUp, ArrowDown);
    case ClueGroup:
        /* the f-block has no group, so there is no direction to point in */
        if(!g->group || !t->group) return clue_exact(g->group == t->group);
        return clue_distance(g->group, t->group, 1, ArrowRight, ArrowLeft);
    case ClueRow:
        /* a higher row number is further down the table */
        return clue_distance(g->period, t->period, 1, ArrowDown, ArrowUp);
    case ClueState:
        return clue_exact(g->state == t->state);
    default: {
        Clue clue = clue_exact(g->family == t->family);
        if(clue.match == MatchNone && is_other_metal(g->family) && is_other_metal(t->family)) {
            clue.match = MatchClose;
        }
        return clue;
    }
    }
}

#define DAY_SECONDS   86400
#define EPOCH_SECONDS 1704067200UL /* 1 January 2024 UTC */

int32_t day_number(uint32_t utc_seconds) {
    int64_t since = (int64_t)utc_seconds - (int64_t)EPOCH_SECONDS;
    if(since < 0) since -= DAY_SECONDS - 1;
    return (int32_t)(since / DAY_SECONDS);
}

/* xorshift64* */
static uint32_t next_random(uint64_t* state) {
    *state ^= *state >> 12;
    *state ^= *state << 25;
    *state ^= *state >> 27;
    return (uint32_t)((*state * 0x2545F4914F6CDD1DULL) >> 32);
}

/* Every element comes up once per 118-day cycle, in a seeded order. */
static void daily_order(int32_t cycle, uint8_t* order) {
    uint64_t state = 0x391E43A47CD21103ULL ^ ((uint64_t)(uint32_t)cycle * 0x9E3779B97F4A7C15ULL);
    if(!state) state = 1;
    for(int i = 0; i < 8; i++) {
        next_random(&state);
    }
    for(int i = 0; i < ELEMENT_COUNT; i++) {
        int j = (int)(((uint64_t)next_random(&state) * (uint32_t)(i + 1)) >> 32);
        order[i] = order[j];
        order[j] = i + 1;
    }
}

uint8_t daily_element(int32_t day) {
    int32_t pos = ((day % ELEMENT_COUNT) + ELEMENT_COUNT) % ELEMENT_COUNT;
    int32_t cycle = (day - pos) / ELEMENT_COUNT;
    uint8_t order[ELEMENT_COUNT];
    daily_order(cycle - 1, order);
    uint8_t last = order[ELEMENT_COUNT - 1];
    daily_order(cycle, order);
    /* never the same element two days in a row across cycles */
    if(order[0] == last) {
        order[0] = order[1];
        order[1] = last;
    }
    return order[pos];
}

void round_start(Round* round, uint8_t target) {
    memset(round, 0, sizeof(Round));
    round->target = target;
}

bool round_has_guessed(const Round* round, uint8_t z) {
    return memchr(round->guesses, z, round->guess_count) != NULL;
}

bool round_guess(Round* round, uint8_t z) {
    if(round->status != RoundPlaying || round_has_guessed(round, z)) return false;
    round->guesses[round->guess_count++] = z;
    if(z == round->target) {
        round->status = RoundWon;
    } else if(round->guess_count == MAX_GUESSES) {
        round->status = RoundLost;
    }
    return true;
}

bool round_possible(const Round* round, uint8_t z) {
    for(int i = 0; i < round->guess_count; i++) {
        for(int kind = 0; kind < ClueCount; kind++) {
            Clue seen = clue_get(kind, round->guesses[i], round->target);
            Clue would = clue_get(kind, round->guesses[i], z);
            if(seen.match != would.match || seen.arrow != would.arrow) return false;
        }
    }
    return true;
}

bool round_add_hint(Round* round, uint32_t random) {
    if(round->status != RoundPlaying || round->hint_count == MAX_HINTS) return false;
    uint8_t unused[HINT_KINDS];
    uint32_t count = 0;
    for(uint8_t kind = 0; kind < HINT_KINDS; kind++) {
        if(!memchr(round->hints, kind, round->hint_count)) unused[count++] = kind;
    }
    round->hints[round->hint_count++] = unused[random % count];
    return true;
}

void hint_text(uint8_t kind, uint8_t target, char* out, size_t size) {
    static const char* const family_hints[FamilyCount] = {
        "It's an alkali metal",
        "It's an alkaline earth metal",
        "It's a transition metal",
        "It's a post-transition metal",
        "It's a metalloid",
        "It's a nonmetal",
        "It's a halogen",
        "It's a noble gas",
        "It's a lanthanide",
        "It's an actinide",
        "Its chemistry is unknown",
    };
    static const char* const state_hints[] = {"solid", "liquid", "gas"};
    const Element* t = element_get(target);
    switch(kind) {
    case 0:
        snprintf(out, size, "It's in row %d", t->period);
        break;
    case 1:
        snprintf(out, size, "%s", family_hints[t->family]);
        break;
    case 2:
        snprintf(out, size, "Room temperature: %s", state_hints[t->state]);
        break;
    case 3:
        if(t->group) {
            snprintf(out, size, "It's in group %d", t->group);
        } else {
            snprintf(out, size, "It's below the main table");
        }
        break;
    case 4:
        snprintf(out, size, "Atomic mass is about %d", t->mass);
        break;
    case 5:
        snprintf(out, size, "Symbol starts with %c", t->symbol[0]);
        break;
    default:
        if(t->year < 0) {
            snprintf(out, size, "Known since antiquity");
        } else {
            snprintf(out, size, "Discovered in %d", t->year);
        }
        break;
    }
}

bool round_valid(const Round* round) {
    if(round->target > ELEMENT_COUNT || round->status > RoundLost) return false;
    if(round->guess_count > MAX_GUESSES || round->hint_count > MAX_HINTS) return false;
    for(int i = 0; i < round->guess_count; i++) {
        if(round->guesses[i] < 1 || round->guesses[i] > ELEMENT_COUNT) return false;
    }
    for(int i = 0; i < round->hint_count; i++) {
        if(round->hints[i] >= HINT_KINDS) return false;
    }
    return true;
}
