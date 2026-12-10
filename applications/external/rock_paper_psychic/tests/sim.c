// Plays the Flipper's brain against simulated players, on the computer.
//   cc -O2 -I.. ../brain.c sim.c -o /tmp/rps_sim && /tmp/rps_sim    (from tests/)
// Or: make -C tests  (from the repo root)
// Prints, for each player and level, how often the Flipper wins, loses and draws.
// Against truly random play nothing can do better than 1/3 each; against a habit
// the Flipper should win far more than it loses.
#include "../brain.h"

#include <stdio.h>
#include <stdlib.h>

uint32_t rps_rand_below(uint32_t n) {
    return (uint32_t)rand() % n;
}

typedef struct {
    int round;
    int you_last, flipper_last; // -1 before the first round
    int counts[MoveCount];
} History;

typedef struct {
    const char* name;
    Move (*play)(const History* h);
} Player;

static Move p_random(const History* h) {
    (void)h;
    return (Move)(rand() % 3);
}
static Move p_rock_lover(const History* h) { // Rock half the time
    (void)h;
    int r = rand() % 4;
    return r < 2 ? Rock : (Move)(r - 1);
}
static Move p_cycler(const History* h) { // Rock, Paper, Scissors, Rock...
    return (Move)(h->round % 3);
}
static Move p_win_stay_lose_shift(const History* h) { // a common human habit
    if(h->you_last < 0) return Rock;
    Outcome o = outcome_of((Move)h->you_last, (Move)h->flipper_last);
    if(o == Win) return (Move)h->you_last;
    if(o == Lose) return beater((Move)h->flipper_last);
    return (Move)(rand() % 3);
}
static Move p_counter(const History* h) { // beats the Flipper's last move
    return h->flipper_last < 0 ? Paper : beater((Move)h->flipper_last);
}
static Move p_outthinker(const History* h) { // expects to be read by its favourite, and dodges
    int fav = 0;
    for(int m = 1; m < MoveCount; m++)
        if(h->counts[m] > h->counts[fav]) fav = m;
    // The Flipper would play beater(fav); this player beats that.
    return rand() % 5 == 0 ? (Move)(rand() % 3) : beater(beater((Move)fav));
}
static Move p_habit_changer(const History* h) { // a new habit every 25 rounds
    int phase = (h->round / 25) % 3;
    if(phase == 0) return rand() % 3 == 0 ? (Move)(rand() % 3) : Scissors;
    if(phase == 1) return p_cycler(h);
    return p_counter(h);
}

static const Player players[] = {
    {"random", p_random},
    {"loves Rock (50%)", p_rock_lover},
    {"cycles R-P-S", p_cycler},
    {"win-stay, lose-shift", p_win_stay_lose_shift},
    {"beats Flipper's last", p_counter},
    {"dodges its own favourite", p_outthinker},
    {"new habit every 25", p_habit_changer},
};
static const char* const level_names[LevelCount] = {"Easy", "Normal", "Hard"};

int main(void) {
    const int rounds = 300, games = 200;
    srand(1);
    printf("Flipper's results over %d games of %d rounds (win / lose / draw)\n\n", games, rounds);
    printf("%-26s", "player");
    for(int l = 0; l < LevelCount; l++)
        printf("  %-18s", level_names[l]);
    printf("\n");
    for(size_t p = 0; p < sizeof(players) / sizeof(players[0]); p++) {
        printf("%-26s", players[p].name);
        for(int l = 0; l < LevelCount; l++) {
            long w = 0, lo = 0, d = 0;
            for(int g = 0; g < games; g++) {
                Brain b;
                brain_reset(&b);
                History h = {0, -1, -1, {0}};
                for(h.round = 0; h.round < rounds; h.round++) {
                    Move f = brain_choose(&b, (Level)l);
                    Move y = players[p].play(&h);
                    Outcome o = outcome_of(y, f);
                    if(o == Lose)
                        w++; // you lose: the Flipper wins
                    else if(o == Win)
                        lo++;
                    else
                        d++;
                    brain_learn(&b, y, f);
                    h.you_last = (int)y;
                    h.flipper_last = (int)f;
                    h.counts[y]++;
                }
            }
            double n = (double)rounds * games / 100;
            printf("  %4.0f%% /%4.0f%% /%4.0f%%", (double)w / n, (double)lo / n, (double)d / n);
        }
        printf("\n");
    }
    return 0;
}
