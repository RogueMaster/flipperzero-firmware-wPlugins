// Part 107 Flashcards - native Flipper Zero app (.fap)
//
// Port of Humberto's JavaScript flashcard script to C, expanded and
// verified against 14 CFR Part 107 / FAA guidance (December 2026).
// v1.1 adds a visual polish pass: animated drone splash screen,
// cleaner menu and card screens, a flip wipe, and Know/Miss flashes.
// v1.2 adds Quiz mode: 10 multiple-choice questions (real answer +
// two plausible same-topic distractors, shuffled position), score
// and streak tracking, 70% pass mark like the real test, best score
// saved, and wrong answers added to Review Missed.
// v1.3 is a readability pass (card and quiz text uses the big bold
// FontPrimary whenever it fits, with a roomier FontSecondary layout
// as fallback for long text) and adds Practice Test mode: a full
// 60-question test modeled on the real FAA exam - questions drawn
// across topics weighted roughly like the FAA ACS areas, 70% to
// pass, elapsed timer, score breakdown by area at the end. The
// deck also grew to 206 cards with original scenario-style
// practice questions. (The FAA does not publish its actual test
// questions, so none are reproduced; every item here is original
// and verified against Part 107 / FAA guidance.)
// v1.4 is a crash fix: v1.3's adaptive quiz layout kept four
// wrapped-text buffers (~1.5 KB) as locals in the draw callback.
// Draw callbacks run on the GUI service thread, NOT on this app's
// thread, so the app stack_size in application.fam does not cover
// them - that overflowed the GUI thread stack ("MPU fault,
// possibly stack overflow"). All large buffers now live in the
// heap-allocated AppState (or static storage where a function is
// provably single-threaded and non-reentrant), and several others
// were shrunk. No behavior or card text changed.
//
// Controls:
//   Splash: OK (or any button except Back) = continue, Back = exit
//   Menu:   Up/Down = choose, OK = start, Back = exit app
//   Card:   Left = previous, Right = next, OK = flip question/answer
//           Up = "I know this" (clears missed mark, next card)
//           Down = "I missed this" (marks card for review, next card)
//           Back = back to menu
//   Quiz:   Up/Down = pick an answer, OK = answer / next question
//           Back = quit quiz to menu (Practice Test works the same,
//           with 60 questions and an elapsed timer)
//   Quiz end: OK = play again, Back = menu
//
// This app only draws on the screen. It does not use radio, NFC,
// RFID, infrared, sub-GHz, or GPIO. Progress (which cards you
// missed) is saved to the SD card so Review Missed survives restarts.
//
// STUDY NOTE: verify every card against the FAA's current Part 107
// materials before the real exam. Rules can change.

#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <stdlib.h>
#include <string.h>

#include "cards.h"

// Where progress is saved on the SD card.
#define SAVE_DIR  "/ext/apps_data/part107_flashcards"
#define SAVE_PATH SAVE_DIR "/progress.txt"

// Animation timing: one frame every 70 ms is about 14 frames per
// second - smooth enough for a tiny screen, gentle on the battery.
// The timer only runs while something is actually animating.
#define FRAME_MS         70
#define SPLASH_FRAMES    60 // auto-continue after ~4.2 seconds
#define FLIP_FRAMES      4 // card flip wipe length
#define FEEDBACK_FRAMES  7 // Know/Miss flash length (~0.5 s)
#define QUIZ_QUESTIONS     10 // questions per quick quiz session
#define PRACTICE_QUESTIONS 60 // questions per practice test (like the real exam)
#define QUIZ_PASS_PCT      70 // real Part 107 pass mark is 70%
#define AREA_COUNT         5 // ACS areas used for weighting/breakdown

// ------------------------------------------------------------------
// App state: everything the screen needs to draw itself.
// ------------------------------------------------------------------
// Wrapped text: up to 6 lines of up to 63 chars. One of these is
// ~390 bytes, so they must never be stack locals in draw code
// (see the v1.4 note at the top) - AppState owns them on the heap.
#define WRAP_MAX_LINES 6

typedef struct {
    char lines[WRAP_MAX_LINES][64];
    uint8_t count; // lines actually used
    bool truncated; // true if some text did not fit
} Wrapped;

typedef enum {
    ScreenSplash,
    ScreenMenu,
    ScreenCard,
    ScreenQuiz,
    ScreenQuizEnd,
} Screen;

typedef struct {
    Screen screen;
    uint8_t menu_sel; // highlighted menu row
    uint8_t difficulty_sel; // 0=All 1=Easy 2=Medium 3=Hard
    uint16_t order[CARD_COUNT]; // card indexes in current deck order
    uint16_t deck_len; // how many cards in this deck
    uint16_t pos; // position inside the deck (0-based)
    bool show_answer;
    bool missed[CARD_COUNT]; // true = marked "don't know"
    // Quiz / Practice Test state (v1.2, expanded v1.3).
    uint16_t quiz_q[PRACTICE_QUESTIONS]; // card indexes for this session
    uint8_t quiz_total; // questions this session (usually 10)
    uint8_t quiz_idx; // current question (0-based)
    uint8_t quiz_score; // correct answers so far
    uint8_t quiz_streak; // current correct-in-a-row
    uint8_t quiz_best_streak; // best streak this session
    uint8_t quiz_wrong; // wrong answers (sent to Review Missed)
    uint8_t quiz_best; // best completed-quiz score, saved to SD
    uint8_t practice_best; // best practice-test score, saved to SD
    bool quiz_is_practice; // true = 60-question Practice Test
    uint32_t quiz_start_tick; // when the session started (for the timer)
    uint32_t quiz_elapsed_sec; // final time of a finished session
    uint8_t area_correct[AREA_COUNT]; // per-ACS-area score breakdown
    uint8_t area_total[AREA_COUNT];
    uint16_t quiz_choices[3]; // card indexes behind choices A/B/C
    uint8_t quiz_correct_pos; // which choice (0-2) is the real answer
    uint8_t quiz_sel; // highlighted choice (0-2)
    bool quiz_answered; // true once OK has locked in an answer
    bool quiz_last_correct; // was the locked-in answer right?
    // Animation state (v1.1).
    uint32_t anim_frame; // counts up while animating (drives props/bob)
    uint8_t flip_frames; // >0 while the flip wipe is playing
    uint8_t feedback; // 0 = none, 1 = Know check, 2 = Miss X
    uint8_t feedback_frames; // >0 while the feedback flash shows
    // Heap scratch space (v1.4 crash fix). AppState itself is
    // malloc'd, so these big buffers cost heap, not stack. The
    // draw buffers are only touched by the draw callback while
    // holding the mutex; the rest only by the app thread.
    Wrapped card_wrap; // flashcard body text
    Wrapped quiz_q_wrap; // quiz question text
    Wrapped quiz_c_wrap[3]; // quiz choice texts
    bool practice_used[CARD_COUNT]; // practice-test draw scratch
    char progress_buf[CARD_COUNT + 12]; // save/load scratch
    FuriMutex* mutex;
} AppState;

static const char* menu_items[] = {
    "Study",
    "Shuffle",
    "Quiz",
    "Practice Test",
    "Difficulty",
    "Review Missed",
    "Reset Progress",
};
// ACS area names for the practice-test score breakdown.
static const char* area_names[AREA_COUNT] = {"Regs", "Airsp", "Wx", "Perf", "Ops"};
static const char* difficulty_names[] = {"All", "Easy", "Medium", "Hard"};
#define MENU_COUNT (sizeof(menu_items) / sizeof(menu_items[0]))

// ------------------------------------------------------------------
// Progress save/load: one character per card, '1' = missed, '0' = ok.
// v1.2 appends a newline plus the best quiz score as two digits
// (e.g. "08"); v1.3 appends the best practice-test score the same
// way. Old save files without the tails still load fine, and old
// app versions reading a new file just see the missed-card part.
// ------------------------------------------------------------------
static void progress_save(AppState* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, SAVE_DIR);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char* buf = app->progress_buf;
        for(size_t i = 0; i < CARD_COUNT; i++) {
            buf[i] = app->missed[i] ? '1' : '0';
        }
        buf[CARD_COUNT] = '\n';
        buf[CARD_COUNT + 1] = (char)('0' + (app->quiz_best / 10) % 10);
        buf[CARD_COUNT + 2] = (char)('0' + app->quiz_best % 10);
        buf[CARD_COUNT + 3] = '\n';
        buf[CARD_COUNT + 4] = (char)('0' + (app->practice_best / 10) % 10);
        buf[CARD_COUNT + 5] = (char)('0' + app->practice_best % 10);
        buf[CARD_COUNT + 6] = '\n';
        storage_file_write(file, buf, CARD_COUNT + 7);
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void progress_load(AppState* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char* buf = app->progress_buf;
        uint16_t read = storage_file_read(file, buf, CARD_COUNT + 8);
        for(uint16_t i = 0; i < read && i < CARD_COUNT; i++) {
            app->missed[i] = (buf[i] == '1');
        }
        // Best quiz score, if this save file has the v1.2 tail.
        if(read >= CARD_COUNT + 3 && buf[CARD_COUNT] == '\n' &&
           buf[CARD_COUNT + 1] >= '0' && buf[CARD_COUNT + 1] <= '9' &&
           buf[CARD_COUNT + 2] >= '0' && buf[CARD_COUNT + 2] <= '9') {
            app->quiz_best =
                (uint8_t)((buf[CARD_COUNT + 1] - '0') * 10 + (buf[CARD_COUNT + 2] - '0'));
            if(app->quiz_best > QUIZ_QUESTIONS) app->quiz_best = QUIZ_QUESTIONS;
        }
        // Best practice-test score, if this save file has the v1.3 tail.
        if(read >= CARD_COUNT + 6 && buf[CARD_COUNT + 3] == '\n' &&
           buf[CARD_COUNT + 4] >= '0' && buf[CARD_COUNT + 4] <= '9' &&
           buf[CARD_COUNT + 5] >= '0' && buf[CARD_COUNT + 5] <= '9') {
            app->practice_best =
                (uint8_t)((buf[CARD_COUNT + 4] - '0') * 10 + (buf[CARD_COUNT + 5] - '0'));
            if(app->practice_best > PRACTICE_QUESTIONS) {
                app->practice_best = PRACTICE_QUESTIONS;
            }
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static uint16_t missed_count(AppState* app) {
    uint16_t n = 0;
    for(size_t i = 0; i < CARD_COUNT; i++) {
        if(app->missed[i]) n++;
    }
    return n;
}

// ------------------------------------------------------------------
// Build a deck: difficulty 0 = all, 1/2/3 = that level,
// missed_only = only cards marked missed. Optionally shuffled.
// ------------------------------------------------------------------
static void deck_build(AppState* app, uint8_t difficulty, bool missed_only, bool shuffle) {
    app->deck_len = 0;
    for(size_t i = 0; i < CARD_COUNT; i++) {
        if(difficulty != 0 && cards[i].difficulty != difficulty) continue;
        if(missed_only && !app->missed[i]) continue;
        app->order[app->deck_len++] = (uint16_t)i;
    }
    if(shuffle && app->deck_len > 1) {
        srand((unsigned int)furi_get_tick());
        for(int i = app->deck_len - 1; i > 0; i--) {
            int j = rand() % (i + 1);
            uint16_t tmp = app->order[i];
            app->order[i] = app->order[j];
            app->order[j] = tmp;
        }
    }
    app->pos = 0;
    app->show_answer = false;
}

// ------------------------------------------------------------------
// Which FAA ACS area a card topic belongs to. Used to weight the
// Practice Test draw and to break the score down by area:
//   0 Regulations (incl. night / over people / Remote ID / waivers)
//   1 Airspace   2 Weather   3 Loading & Performance
//   4 Operations (emergency, CRM, radio, physiology, decisions,
//     airports, preflight)
// ------------------------------------------------------------------
static uint8_t card_area(const Card* card) {
    const char* t = card->topic;
    if(strcmp(t, "Airspace") == 0) return 1;
    if(strcmp(t, "Weather") == 0) return 2;
    if(strcmp(t, "Performance") == 0) return 3;
    if(strcmp(t, "Regulations") == 0 || strcmp(t, "Night") == 0 ||
       strcmp(t, "Over People") == 0 || strcmp(t, "Remote ID") == 0 ||
       strcmp(t, "Waivers") == 0) {
        return 0;
    }
    return 4; // everything else is Operations
}

// ------------------------------------------------------------------
// Quiz mode (v1.2): 10 multiple-choice questions. Each question
// shows the real answer plus two distractors - wrong answers drawn
// from other cards, preferably the same topic and a similar length,
// so they look plausible but are clearly wrong if you know the
// material. The correct choice lands in a random position every
// time, never usually first or second.
// ------------------------------------------------------------------

// Split text into lowercase words (letters/digits only).
static uint8_t split_words(const char* text, char words[][16], uint8_t max_words) {
    uint8_t count = 0;
    const char* p = text;
    while(*p && count < max_words) {
        while(*p && !((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
                      (*p >= '0' && *p <= '9'))) {
            p++;
        }
        if(!*p) break;
        uint8_t len = 0;
        while(*p && ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
                     (*p >= '0' && *p <= '9'))) {
            if(len < 15) {
                char c = *p;
                if(c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
                words[count][len++] = c;
            }
            p++;
        }
        words[count][len] = '\0';
        count++;
    }
    return count;
}

// Case-insensitive substring check.
static bool contains_ci(const char* haystack, const char* needle) {
    size_t nlen = strlen(needle);
    if(nlen == 0) return true;
    for(const char* h = haystack; *h; h++) {
        size_t i = 0;
        while(i < nlen && h[i]) {
            char a = h[i], b = needle[i];
            if(a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if(b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if(a != b) break;
            i++;
        }
        if(i == nlen) return true;
    }
    return false;
}

// True if two answers are too alike to be fair choices against each
// other - e.g. the night-light range and the twilight light rule
// both say "3 statute miles", so one could defend either. Such
// pairs are never put on the same question.
static bool answers_too_similar(const char* a, const char* b) {
    if(contains_ci(a, b) || contains_ci(b, a)) return true;
    // Static, not stack: 512 bytes is a lot for a helper called
    // deep inside quiz setup. Safe because this only ever runs on
    // the app thread during question setup, never reentrantly and
    // never from the draw callback.
    static char words_a[16][16], words_b[16][16];
    uint8_t count_a = split_words(a, words_a, 16);
    uint8_t count_b = split_words(b, words_b, 16);
    // Count how many words of the shorter answer appear in the other.
    bool a_is_shorter = count_a <= count_b;
    uint8_t small_count = a_is_shorter ? count_a : count_b;
    if(small_count < 3) return false; // "Class B." vs "Class C." is fair game
    uint8_t shared = 0;
    for(uint8_t i = 0; i < small_count; i++) {
        const char* word = a_is_shorter ? words_a[i] : words_b[i];
        uint8_t other_count = a_is_shorter ? count_b : count_a;
        for(uint8_t j = 0; j < other_count; j++) {
            const char* other = a_is_shorter ? words_b[j] : words_a[j];
            if(strcmp(word, other) == 0) {
                shared++;
                break;
            }
        }
    }
    return shared * 2 >= small_count;
}

static bool text_has_digit(const char* text) {
    for(const char* p = text; *p; p++) {
        if(*p >= '0' && *p <= '9') return true;
    }
    return false;
}

// Pick two distractor cards for a question card. Scoring favors
// same topic, similar answer length, number-vs-number matching,
// and the same opening word ("Class B" / "Class C" / "Class D").
// Long answers are penalized so choices fit the little screen.
static void quiz_pick_distractors(uint16_t question_card, uint16_t distractors[2]) {
    const Card* card = &cards[question_card];
    // Only the first word is compared, so only split out one word
    // (16 bytes) instead of a full 16-word table (256 bytes).
    char first_words[1][16];
    uint8_t first_count = split_words(card->answer, first_words, 1);

    distractors[0] = distractors[1] = question_card; // "none yet" marker
    for(uint8_t pick = 0; pick < 2; pick++) {
        int best_score = -100000;
        uint16_t best = question_card;
        for(size_t i = 0; i < CARD_COUNT; i++) {
            if(i == question_card) continue;
            if(i == distractors[0] || i == distractors[1]) continue;
            const Card* cand = &cards[i];
            if(answers_too_similar(card->answer, cand->answer)) continue;
            if(pick == 1 &&
               answers_too_similar(cards[distractors[0]].answer, cand->answer)) {
                continue;
            }
            int score = rand() % 16; // a little variety between quizzes
            if(strcmp(cand->topic, card->topic) == 0) score += 100;
            if(text_has_digit(card->answer) && text_has_digit(cand->answer)) {
                score += 30;
            } else if(!text_has_digit(card->answer) && !text_has_digit(cand->answer)) {
                score += 10;
            }
            if(first_count > 0) {
                char cand_words[1][16];
                if(split_words(cand->answer, cand_words, 1) > 0 &&
                   strcmp(first_words[0], cand_words[0]) == 0 &&
                   strcmp(first_words[0], "the") != 0 && strcmp(first_words[0], "a") != 0 &&
                   strcmp(first_words[0], "yes") != 0 && strcmp(first_words[0], "no") != 0 &&
                   strcmp(first_words[0], "it") != 0) {
                    score += 15;
                }
            }
            int len_diff = (int)strlen(card->answer) - (int)strlen(cand->answer);
            if(len_diff < 0) len_diff = -len_diff;
            score -= len_diff > 40 ? 40 : len_diff;
            if(strlen(cand->answer) > 58) score -= 60; // would truncate on screen
            if(strlen(cand->answer) > 72) score -= 60;
            if(score > best_score) {
                best_score = score;
                best = (uint16_t)i;
            }
        }
        distractors[pick] = best;
    }
    // Safety net for a tiny deck: never leave a choice pointing at
    // the question card itself.
    for(uint8_t pick = 0; pick < 2; pick++) {
        if(distractors[pick] == question_card) {
            distractors[pick] = (uint16_t)((question_card + pick + 1) % CARD_COUNT);
        }
    }
}

// Set up the current quiz question: distractors + shuffled position.
static void quiz_setup_question(AppState* app) {
    uint16_t question_card = app->quiz_q[app->quiz_idx];
    uint16_t distractors[2];
    quiz_pick_distractors(question_card, distractors);
    app->quiz_correct_pos = (uint8_t)(rand() % 3); // uniform A/B/C
    uint8_t d = 0;
    for(uint8_t pos = 0; pos < 3; pos++) {
        app->quiz_choices[pos] = (pos == app->quiz_correct_pos) ? question_card : distractors[d++];
    }
    app->quiz_sel = 0;
    app->quiz_answered = false;
    app->quiz_last_correct = false;
}

// Start a quiz: 10 questions, shuffled, respecting the difficulty
// filter. Cards with shorter answers are preferred so the choices
// fit the screen; if that pool is too small, longer cards join in.
static bool quiz_start(AppState* app) {
    srand((unsigned int)furi_get_tick());
    uint16_t pool_len = 0;
    for(size_t i = 0; i < CARD_COUNT; i++) {
        if(app->difficulty_sel != 0 && cards[i].difficulty != app->difficulty_sel) continue;
        if(strlen(cards[i].answer) > 58) continue;
        app->order[pool_len++] = (uint16_t)i;
    }
    if(pool_len < QUIZ_QUESTIONS) {
        for(size_t i = 0; i < CARD_COUNT; i++) {
            if(app->difficulty_sel != 0 && cards[i].difficulty != app->difficulty_sel) continue;
            if(strlen(cards[i].answer) <= 58) continue; // already in
            app->order[pool_len++] = (uint16_t)i;
        }
    }
    if(pool_len < 3) return false;
    for(int i = pool_len - 1; i > 0; i--) { // shuffle the pool
        int j = rand() % (i + 1);
        uint16_t tmp = app->order[i];
        app->order[i] = app->order[j];
        app->order[j] = tmp;
    }
    app->quiz_total = pool_len < QUIZ_QUESTIONS ? (uint8_t)pool_len : QUIZ_QUESTIONS;
    for(uint8_t i = 0; i < app->quiz_total; i++) {
        app->quiz_q[i] = app->order[i];
    }
    app->quiz_idx = 0;
    app->quiz_score = 0;
    app->quiz_streak = 0;
    app->quiz_best_streak = 0;
    app->quiz_wrong = 0;
    app->quiz_is_practice = false;
    app->quiz_start_tick = furi_get_tick();
    app->quiz_elapsed_sec = 0;
    memset(app->area_correct, 0, sizeof(app->area_correct));
    memset(app->area_total, 0, sizeof(app->area_total));
    for(uint8_t i = 0; i < app->quiz_total; i++) {
        app->area_total[card_area(&cards[app->quiz_q[i]])]++;
    }
    quiz_setup_question(app);
    app->screen = ScreenQuiz;
    return true;
}

// ------------------------------------------------------------------
// Practice Test (v1.3): a full 60-question test modeled on the
// real FAA Part 107 knowledge test. Questions are drawn without
// repeats across the ACS areas, weighted roughly like the real
// exam (Regulations heaviest, then Operations and Airspace, then
// Weather, then Loading & Performance), 70% to pass, with an
// elapsed timer (the real test allows 2 hours) and a per-area
// score breakdown at the end. It uses the whole deck at every
// difficulty, like the real thing. Questions are original
// practice items - the FAA does not publish its test questions.
// ------------------------------------------------------------------
static bool practice_start(AppState* app) {
    // Questions per ACS area, adding up to 60.
    static const uint8_t quota[AREA_COUNT] = {18, 12, 9, 6, 15};
    srand((unsigned int)furi_get_tick());

    uint16_t picked = 0;
    bool* used = app->practice_used; // heap scratch, not stack
    memset(used, 0, CARD_COUNT * sizeof(bool));

    for(uint8_t area = 0; area < AREA_COUNT; area++) {
        // Collect this area's cards, shuffle them, then prefer
        // shorter answers first (they fit the choice list better)
        // while keeping the shuffled order inside each group.
        uint16_t pool_len = 0;
        for(size_t i = 0; i < CARD_COUNT; i++) {
            if(card_area(&cards[i]) == area) app->order[pool_len++] = (uint16_t)i;
        }
        for(int i = pool_len - 1; i > 0; i--) {
            int j = rand() % (i + 1);
            uint16_t tmp = app->order[i];
            app->order[i] = app->order[j];
            app->order[j] = tmp;
        }
        uint8_t taken = 0;
        for(uint8_t pass = 0; pass < 2 && taken < quota[area]; pass++) {
            for(uint16_t i = 0; i < pool_len && taken < quota[area]; i++) {
                uint16_t idx = app->order[i];
                if(used[idx]) continue;
                bool short_answer = strlen(cards[idx].answer) <= 58;
                if((pass == 0) != short_answer) continue;
                used[idx] = true;
                app->quiz_q[picked++] = idx;
                taken++;
            }
        }
    }
    // Safety net: if any area ran short, fill up from unused cards
    // so the test is still 60 questions (deck is 206, so this is
    // not expected to trigger).
    for(size_t i = 0; picked < PRACTICE_QUESTIONS && i < CARD_COUNT; i++) {
        if(!used[i]) {
            used[i] = true;
            app->quiz_q[picked++] = (uint16_t)i;
        }
    }
    if(picked < 3) return false;

    // Shuffle the 60 so areas are mixed together, like the real test.
    for(int i = picked - 1; i > 0; i--) {
        int j = rand() % (i + 1);
        uint16_t tmp = app->quiz_q[i];
        app->quiz_q[i] = app->quiz_q[j];
        app->quiz_q[j] = tmp;
    }

    app->quiz_total = (uint8_t)picked;
    app->quiz_idx = 0;
    app->quiz_score = 0;
    app->quiz_streak = 0;
    app->quiz_best_streak = 0;
    app->quiz_wrong = 0;
    app->quiz_is_practice = true;
    app->quiz_start_tick = furi_get_tick();
    app->quiz_elapsed_sec = 0;
    memset(app->area_correct, 0, sizeof(app->area_correct));
    memset(app->area_total, 0, sizeof(app->area_total));
    for(uint8_t i = 0; i < app->quiz_total; i++) {
        app->area_total[card_area(&cards[app->quiz_q[i]])]++;
    }
    quiz_setup_question(app);
    app->screen = ScreenQuiz;
    return true;
}

// Lock in the highlighted answer: score, streak, feedback flash,
// and wrong answers go straight onto the Review Missed list.
static void quiz_answer(AppState* app) {
    if(app->quiz_answered) return;
    app->quiz_answered = true;
    app->quiz_last_correct = (app->quiz_sel == app->quiz_correct_pos);
    if(app->quiz_last_correct) {
        app->quiz_score++;
        app->area_correct[card_area(&cards[app->quiz_q[app->quiz_idx]])]++;
        app->quiz_streak++;
        if(app->quiz_streak > app->quiz_best_streak) {
            app->quiz_best_streak = app->quiz_streak;
        }
        app->feedback = 1;
    } else {
        app->quiz_streak = 0;
        app->quiz_wrong++;
        app->missed[app->quiz_q[app->quiz_idx]] = true;
        progress_save(app);
        app->feedback = 2;
    }
    app->feedback_frames = FEEDBACK_FRAMES;
}

// Move to the next question, or finish and save the best score.
static void quiz_next(AppState* app) {
    if(app->quiz_idx + 1 >= app->quiz_total) {
        app->quiz_elapsed_sec = (furi_get_tick() - app->quiz_start_tick) / 1000;
        if(app->quiz_is_practice) {
            if(app->quiz_score > app->practice_best) {
                app->practice_best = app->quiz_score;
                progress_save(app);
            }
        } else if(app->quiz_score > app->quiz_best) {
            app->quiz_best = app->quiz_score;
            progress_save(app);
        }
        app->screen = ScreenQuizEnd;
    } else {
        app->quiz_idx++;
        quiz_setup_question(app);
    }
}

// ------------------------------------------------------------------
// Word-wrap (v1.3): split text into lines that fit max_width pixels
// in the canvas's current font, BEFORE drawing anything. Measuring
// first is what lets the card and quiz screens pick the biggest
// font that still fits: try FontPrimary (big and bold), and only
// fall back to FontSecondary when the text is too long for it.
// If the text needs more than max_lines lines, "truncated" is set
// and the last line ends with "..." so a cut-off answer never
// looks like the whole answer.
// ------------------------------------------------------------------
static void wrap_text(
    Canvas* canvas,
    const char* text,
    uint8_t max_width,
    uint8_t max_lines,
    Wrapped* out) {
    if(max_lines > WRAP_MAX_LINES) max_lines = WRAP_MAX_LINES;
    out->count = 0;
    out->truncated = false;
    // Static scratch, not stack: this runs on the GUI thread from
    // the draw callback, whose stack is small. Only ever called
    // sequentially under the app mutex, never reentrantly.
    static char line[64];
    size_t line_len = 0;
    line[0] = '\0';

    const char* p = text;
    while(*p) {
        // Find the next word.
        const char* word_start = p;
        while(*p && *p != ' ') p++;
        size_t word_len = (size_t)(p - word_start);
        if(*p == ' ') p++;

        // Would this word still fit on the current line?
        // Words in the deck are short; cap defensively for the buffer.
        if(word_len > 40) word_len = 40;
        static char candidate[64];
        size_t cand_len = 0;
        if(line_len > 0) {
            memcpy(candidate, line, line_len);
            cand_len = line_len;
            candidate[cand_len++] = ' ';
        }
        memcpy(candidate + cand_len, word_start, word_len);
        cand_len += word_len;
        candidate[cand_len] = '\0';

        if(canvas_string_width(canvas, candidate) <= max_width || line_len == 0) {
            strncpy(line, candidate, sizeof(line) - 1);
            line[sizeof(line) - 1] = '\0';
            line_len = strlen(line);
        } else {
            if(out->count + 1 >= max_lines) {
                // Last allowed line and words remain: trim to fit
                // and mark the cut with "..." instead of silently
                // dropping the rest of the answer.
                out->truncated = true;
                // Trim "line" in place; nothing else needs it now.
                while(strlen(line) > 0) {
                    static char with_dots[68];
                    snprintf(with_dots, sizeof(with_dots), "%s...", line);
                    if(canvas_string_width(canvas, with_dots) <= max_width) {
                        strncpy(out->lines[out->count], with_dots, 63);
                        out->lines[out->count][63] = '\0';
                        out->count++;
                        return;
                    }
                    line[strlen(line) - 1] = '\0';
                }
                strncpy(out->lines[out->count], "...", 63);
                out->count++;
                return;
            }
            strncpy(out->lines[out->count], line, 63);
            out->lines[out->count][63] = '\0';
            out->count++;
            memcpy(line, word_start, word_len);
            line[word_len] = '\0';
            line_len = word_len;
        }
    }
    if(line_len > 0 && out->count < max_lines) {
        strncpy(out->lines[out->count], line, 63);
        out->lines[out->count][63] = '\0';
        out->count++;
    } else if(line_len > 0) {
        out->truncated = true;
    }
}

// Draw already-wrapped lines. first_baseline is the y of the first
// line's baseline; lines below it are line_height px apart. When
// centered is true, x is the center of the screen area instead of
// the left edge.
static void draw_wrapped_lines(
    Canvas* canvas,
    const Wrapped* wrapped,
    int32_t x,
    int32_t first_baseline,
    uint8_t line_height,
    bool centered) {
    for(uint8_t i = 0; i < wrapped->count; i++) {
        int32_t y = first_baseline + i * line_height;
        if(centered) {
            canvas_draw_str_aligned(canvas, x, y, AlignCenter, AlignBottom, wrapped->lines[i]);
        } else {
            canvas_draw_str(canvas, x, y, wrapped->lines[i]);
        }
    }
}

// ------------------------------------------------------------------
// The drone, drawn with plain lines/boxes/circles (no image files).
// Front view of a quadcopter: two big front props, two smaller rear
// props behind them. "frame" spins the propellers; "large" picks
// the splash-screen size or the small menu-icon size.
// ------------------------------------------------------------------
static void draw_propeller(Canvas* canvas, int32_t cx, int32_t cy, int32_t radius, uint32_t frame) {
    // 8 blade angles, as (dx, dy) in eighths so we need no trig.
    static const int8_t blade[8][2] = {
        {8, 0}, {6, 3}, {0, 4}, {-6, 3}, {-8, 0}, {-6, -3}, {0, -4}, {6, -3}};
    const int8_t* b = blade[frame % 8];
    int32_t dx = (b[0] * radius) / 8;
    int32_t dy = (b[1] * radius) / 8;

    // Faint blur line = the disc the spinning prop sweeps out.
    canvas_draw_line(canvas, cx - radius, cy, cx + radius, cy);
    // The blade itself, drawn twice (1 px apart) so it reads bold.
    canvas_draw_line(canvas, cx - dx, cy - dy, cx + dx, cy + dy);
    canvas_draw_line(canvas, cx - dx, cy - dy + 1, cx + dx, cy + dy + 1);
    // Motor hub.
    canvas_draw_disc(canvas, cx, cy, 2);
}

static void draw_drone(Canvas* canvas, int32_t cx, int32_t cy, uint32_t frame, bool large) {
    // Sizes for the two variants (splash vs. little menu icon).
    int32_t front_dx = large ? 33 : 14; // front motors, sideways
    int32_t front_dy = large ? -7 : -3; // front motors, up from body
    int32_t front_r = large ? 15 : 7; // front propeller radius
    int32_t rear_dx = large ? 18 : 8;
    int32_t rear_dy = large ? -13 : -6;
    int32_t rear_r = large ? 11 : 5;
    int32_t body_w = large ? 28 : 13;
    int32_t body_h = large ? 13 : 6;

    canvas_set_color(canvas, ColorBlack);

    // Arms first, so the body and motors draw over their ends.
    canvas_draw_line(canvas, cx, cy, cx - rear_dx, cy + rear_dy);
    canvas_draw_line(canvas, cx, cy, cx + rear_dx, cy + rear_dy);
    canvas_draw_line(canvas, cx, cy, cx - front_dx, cy + front_dy);
    canvas_draw_line(canvas, cx, cy, cx + front_dx, cy + front_dy);
    if(large) { // thicken the front arms a touch
        canvas_draw_line(canvas, cx, cy + 1, cx - front_dx, cy + front_dy + 1);
        canvas_draw_line(canvas, cx, cy + 1, cx + front_dx, cy + front_dy + 1);
    }

    // Rear props spin one step out of phase with the front pair.
    draw_propeller(canvas, cx - rear_dx, cy + rear_dy, rear_r, frame + 2);
    draw_propeller(canvas, cx + rear_dx, cy + rear_dy, rear_r, frame + 6);
    draw_propeller(canvas, cx - front_dx, cy + front_dy, front_r, frame);
    draw_propeller(canvas, cx + front_dx, cy + front_dy, front_r, frame + 4);

    // Landing legs with little feet.
    int32_t leg_dx = large ? 10 : 5;
    int32_t leg_dy = large ? 12 : 6;
    canvas_draw_line(canvas, cx - leg_dx + 3, cy + body_h / 2, cx - leg_dx, cy + leg_dy);
    canvas_draw_line(canvas, cx + leg_dx - 3, cy + body_h / 2, cx + leg_dx, cy + leg_dy);
    canvas_draw_line(canvas, cx - leg_dx - 3, cy + leg_dy, cx - leg_dx + 3, cy + leg_dy);
    canvas_draw_line(canvas, cx + leg_dx - 3, cy + leg_dy, cx + leg_dx + 3, cy + leg_dy);

    // Body: a rounded black box with a white camera eye.
    canvas_draw_rbox(canvas, cx - body_w / 2, cy - body_h / 2, body_w, body_h, 3);
    if(large) {
        // GPS dome on top.
        canvas_draw_rbox(canvas, cx - 5, cy - body_h / 2 - 3, 10, 4, 2);
        // Camera gimbal under the nose.
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, cx, cy + 2, 4);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_disc(canvas, cx, cy + 2, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_dot(canvas, cx - 1, cy + 1); // glint in the lens
        // Blinking belly light (on for 2 frames, off for 6).
        if(frame % 8 < 2) canvas_draw_disc(canvas, cx, cy + body_h / 2 - 1, 1);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, cx, cy, 2);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_dot(canvas, cx, cy);
    }
}

// A puffy little cloud outline that drifts across the splash.
static void draw_cloud(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_circle(canvas, x, y, 3);
    canvas_draw_circle(canvas, x + 5, y - 2, 4);
    canvas_draw_circle(canvas, x + 10, y, 3);
    canvas_set_color(canvas, ColorWhite); // hollow out the bottoms
    canvas_draw_box(canvas, x - 3, y + 1, 17, 3);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, x - 2, y + 3, x + 12, y + 3);
}

// ------------------------------------------------------------------
// Splash screen: hovering drone, drifting clouds, blinking prompt.
// ------------------------------------------------------------------
static void draw_splash(Canvas* canvas, AppState* app) {
    uint32_t frame = app->anim_frame;

    // Title bar.
    canvas_draw_box(canvas, 0, 0, 128, 13);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 7, AlignCenter, AlignCenter, "Part 107 Flashcards");
    canvas_set_color(canvas, ColorBlack);

    // Clouds drift slowly left-to-right and wrap around.
    draw_cloud(canvas, (int32_t)((frame / 2) % 150) - 20, 23);
    draw_cloud(canvas, (int32_t)((frame / 3 + 70) % 150) - 20, 20);

    // The drone bobs gently up and down while it hovers.
    static const int8_t bob[8] = {0, -1, -2, -1, 0, 1, 2, 1};
    int32_t cy = 36 + bob[frame % 8];
    draw_drone(canvas, 64, cy, frame, true);

    // Ground: dashed line plus a shadow that shrinks as it rises.
    for(int32_t x = 6; x < 122; x += 8) canvas_draw_line(canvas, x, 55, x + 4, 55);
    int32_t shadow_half = 16 + bob[frame % 8] * 2;
    canvas_draw_line(canvas, 64 - shadow_half, 53, 64 + shadow_half, 53);

    // Blinking "Press OK" prompt, in the big font.
    canvas_set_font(canvas, FontPrimary);
    if((frame / 7) % 2 == 0) {
        canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "Press OK to study");
    }
}

// ------------------------------------------------------------------
// Menu: slim title bar, rounded selection highlight. Seven rows
// (Practice Test joined in v1.3), so no subtitle row - the missed
// count and best scores live in the right-side badges instead.
// ------------------------------------------------------------------
static void draw_menu(Canvas* canvas, AppState* app) {
    // Title bar with the card count on the right.
    canvas_draw_box(canvas, 0, 0, 128, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 4, 8, "Part 107");
    canvas_set_font(canvas, FontSecondary);
    char count[12];
    snprintf(count, sizeof(count), "%u cards", (unsigned)CARD_COUNT);
    canvas_draw_str_aligned(canvas, 124, 8, AlignRight, AlignBottom, count);
    canvas_set_color(canvas, ColorBlack);

    // Menu rows. Selected row = black rounded bar, white text, ">".
    canvas_set_font(canvas, FontSecondary);
    for(size_t i = 0; i < MENU_COUNT; i++) {
        int32_t y = 12 + (int32_t)i * 7; // top of this row
        bool selected = (i == app->menu_sel);
        if(selected) {
            canvas_draw_rbox(canvas, 3, y, 122, 7, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str(canvas, 7, y + 6, ">");
        }

        char row[32];
        if(i == 4) { // Difficulty shows current choice, Left/Right changes it
            snprintf(row, sizeof(row), "Difficulty: < %s >", difficulty_names[app->difficulty_sel]);
        } else {
            snprintf(row, sizeof(row), "%s", menu_items[i]);
        }
        canvas_draw_str(canvas, 15, y + 6, row);

        // Right-side extras: session sizes / best scores, missed
        // badge, difficulty dots.
        char badge[16];
        badge[0] = '\0';
        if(i == 2) {
            if(app->quiz_best > 0) {
                snprintf(badge, sizeof(badge), "Best %u/%u", app->quiz_best, QUIZ_QUESTIONS);
            } else {
                snprintf(badge, sizeof(badge), "(%u Qs)", QUIZ_QUESTIONS);
            }
        } else if(i == 3) {
            if(app->practice_best > 0) {
                snprintf(
                    badge, sizeof(badge), "Best %u/%u", app->practice_best, PRACTICE_QUESTIONS);
            } else {
                snprintf(badge, sizeof(badge), "(%u Qs)", PRACTICE_QUESTIONS);
            }
        } else if(i == 5) {
            snprintf(badge, sizeof(badge), "(%u)", (unsigned)missed_count(app));
        }
        if(badge[0]) {
            canvas_draw_str_aligned(canvas, 121, y + 6, AlignRight, AlignBottom, badge);
        } else if(i == 4) {
            for(uint8_t d = 0; d < 3; d++) {
                int32_t cx = 108 + d * 6;
                if(d < app->difficulty_sel) {
                    canvas_draw_disc(canvas, cx, y + 3, 2);
                } else {
                    canvas_draw_circle(canvas, cx, y + 3, 2);
                }
            }
        }
        canvas_set_color(canvas, ColorBlack);
    }
}

// ------------------------------------------------------------------
// Card screen (v1.3 readability pass): slim header, thin progress
// line, and the question/answer as large as it fits, centered in
// almost the whole screen. Short text gets the big bold
// FontPrimary; only long answers fall back to FontSecondary (with
// wider lines and more of them, so nothing is cut off). Question =
// white header, Answer = black header, so the flip is obvious at
// a glance. Difficulty dots sit in the header corner.
// ------------------------------------------------------------------
static void draw_card(Canvas* canvas, AppState* app) {
    if(app->deck_len == 0) {
        draw_drone(canvas, 64, 24, 1, false);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 40, AlignCenter, AlignTop, "No cards here");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 52, AlignCenter, AlignTop, "Back = menu");
        return;
    }

    const Card* card = &cards[app->order[app->pos]];
    const char* text = app->show_answer ? card->answer : card->question;

    // Slim header bar (11 px, was 13).
    if(app->show_answer) canvas_draw_box(canvas, 0, 0, 128, 11);
    canvas_set_color(canvas, app->show_answer ? ColorWhite : ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    char header[32];
    if(app->show_answer) {
        snprintf(header, sizeof(header), "ANSWER %u/%u", app->pos + 1, app->deck_len);
    } else {
        snprintf(header, sizeof(header), "%u/%u %s", app->pos + 1, app->deck_len, card->topic);
    }
    // Drawn twice, 1 px apart, for a bold look at this small size -
    // and so long topics ("206/206 Regulations") clear the dots.
    canvas_draw_str(canvas, 3, 8, header);
    canvas_draw_str(canvas, 4, 8, header);

    // Difficulty dots in the top-right corner (1-3 filled dots).
    for(uint8_t i = 0; i < 3; i++) {
        int32_t cx = 110 + i * 7;
        if(i < card->difficulty) {
            canvas_draw_disc(canvas, cx, 5, 2);
        } else {
            canvas_draw_circle(canvas, cx, 5, 2);
        }
    }
    canvas_set_color(canvas, ColorBlack);

    // Progress: one thin line under the header (was a boxed bar
    // eating its own row). Filled part = how far through the deck.
    canvas_draw_line(canvas, 0, 12, 127, 12);
    uint32_t filled = ((uint32_t)(app->pos + 1) * 128) / app->deck_len;
    if(filled > 0) canvas_draw_box(canvas, 0, 11, filled, 2);

    // Body: full width, no frame or badge competing for space -
    // just a slim accent bar on the left edge. Try the big font
    // first (up to 3 lines); long text falls back to the small
    // font with up to 5 lines so the whole answer still shows.
    canvas_draw_box(canvas, 0, 15, 3, 34);
    // Heap buffer from AppState - a Wrapped local here would put
    // ~390 bytes on the GUI thread's small stack (v1.4 fix).
    Wrapped* wrapped = &app->card_wrap;
    canvas_set_font(canvas, FontPrimary);
    wrap_text(canvas, text, 118, 3, wrapped);
    uint8_t line_height = 11;
    uint8_t font_height = 8;
    if(wrapped->truncated) {
        canvas_set_font(canvas, FontSecondary);
        wrap_text(canvas, text, 118, 5, wrapped);
        line_height = wrapped->count > 4 ? 8 : 9;
        font_height = 6;
    }
    // Center the block of lines in the body area (y 14..50).
    int32_t block_height = (wrapped->count - 1) * line_height + font_height;
    int32_t first_baseline = 14 + (37 - block_height) / 2 + font_height - 1;
    draw_wrapped_lines(canvas, wrapped, 66, first_baseline, line_height, true);

    // Footer hints, two compact lines.
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 57, AlignCenter, AlignBottom, "^ Know    v Miss");
    canvas_draw_str(canvas, 3, 63, "<Prev");
    canvas_draw_str_aligned(
        canvas, 64, 63, AlignCenter, AlignBottom, app->show_answer ? "OK: Back" : "OK: Flip");
    canvas_draw_str_aligned(canvas, 125, 63, AlignRight, AlignBottom, "Next>");
}

// Flip wipe: a white curtain with a black edge sweeps off the card
// body, so flipping feels like the card turning over.
static void draw_flip_wipe(Canvas* canvas, AppState* app) {
    if(app->flip_frames == 0) return;
    int32_t cover = app->flip_frames * 30; // 120 -> 90 -> 60 -> 30 -> gone
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 128 - cover, 13, cover, 38);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 128 - cover, 13, 128 - cover, 50);
}

// ------------------------------------------------------------------
// Quiz / Practice Test screen (v1.3 readability pass).
//
// The 128x64 screen must hold a status bar, the question, and
// three choices, so no single font size fits every question. The
// layout is adaptive: it measures the actual text and picks the
// biggest combination that fits, in this order -
//   1. big question + big choices
//   2. big question + roomy small choices
//   3. bold small question + roomy small choices
//   4. big question + tight small choices (full text, up to 3 lines)
//   5. bold small question + tight small choices (full text)
//   6. tight small everything (always fits; "..." if needed)
// Choices get the full width with a clear A/B/C letter badge;
// the selected choice is a solid black bar, and after answering
// the correct choice turns black with a check while a wrong pick
// gets a double frame and an X, so the right answer always shows.
// Practice Test status bar also shows the elapsed timer.
// ------------------------------------------------------------------
typedef struct {
    Font q_font;
    uint8_t q_leading;
    Font c_font;
    uint8_t c_leading;
    uint8_t c_max_lines;
    bool allow_truncate;
} QuizLayout;

static uint8_t font_height_of(Font font) {
    return font == FontPrimary ? 8 : 6;
}

static void draw_quiz(Canvas* canvas, AppState* app) {
    const Card* card = &cards[app->quiz_q[app->quiz_idx]];

    // Status bar: question number, score, streak / timer - or verdict.
    canvas_draw_box(canvas, 0, 0, 128, 7);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    char left[24], right[24];
    uint32_t elapsed = (furi_get_tick() - app->quiz_start_tick) / 1000;
    if(app->quiz_answered) {
        snprintf(left, sizeof(left), "%s", app->quiz_last_correct ? "Correct!" : "Wrong");
        if(app->quiz_is_practice) {
            snprintf(
                right,
                sizeof(right),
                "OK> %02lu:%02lu",
                (unsigned long)(elapsed / 60),
                (unsigned long)(elapsed % 60));
        } else {
            snprintf(right, sizeof(right), "OK: Next");
        }
    } else if(app->quiz_is_practice) {
        snprintf(left, sizeof(left), "Test %u/%u", app->quiz_idx + 1, app->quiz_total);
        snprintf(
            right,
            sizeof(right),
            "Score %u  %02lu:%02lu",
            app->quiz_score,
            (unsigned long)(elapsed / 60),
            (unsigned long)(elapsed % 60));
    } else {
        snprintf(left, sizeof(left), "Quiz %u/%u", app->quiz_idx + 1, app->quiz_total);
        snprintf(right, sizeof(right), "Score %u  Streak %u", app->quiz_score, app->quiz_streak);
    }
    canvas_draw_str(canvas, 3, 5, left);
    canvas_draw_str_aligned(canvas, 125, 5, AlignRight, AlignBottom, right);
    canvas_set_color(canvas, ColorBlack);

    // Pick the biggest layout that fits this question + choices.
    static const QuizLayout layouts[] = {
        {FontPrimary, 10, FontPrimary, 10, 2, false},
        {FontPrimary, 10, FontSecondary, 7, 3, false},
        {FontSecondary, 8, FontSecondary, 7, 3, false},
        {FontPrimary, 9, FontSecondary, 6, 3, false},
        {FontSecondary, 7, FontSecondary, 6, 3, false},
        {FontSecondary, 7, FontSecondary, 6, 2, true},
    };
    // Heap buffers from AppState. As stack locals these four
    // Wrapped structs were ~1.5 KB on the GUI thread's stack and
    // crashed v1.3 in the quiz (v1.4 fix).
    Wrapped* q_wrap = &app->quiz_q_wrap;
    Wrapped* c_wrap = app->quiz_c_wrap;
    const QuizLayout* layout = &layouts[5];
    int32_t q_top = 8, choices_top = 22;
    int32_t block_h[3] = {13, 13, 13};
    for(size_t li = 0; li < sizeof(layouts) / sizeof(layouts[0]); li++) {
        const QuizLayout* cand = &layouts[li];
        canvas_set_font(canvas, cand->q_font);
        // Small question text is double-struck for boldness, so
        // leave 1 px for the offset copy.
        wrap_text(canvas, card->question, cand->q_font == FontPrimary ? 122 : 121, 2, q_wrap);
        if(q_wrap->truncated && !cand->allow_truncate) continue;
        canvas_set_font(canvas, cand->c_font);
        bool fits = true;
        int32_t total = 0;
        for(uint8_t pos = 0; pos < 3; pos++) {
            wrap_text(
                canvas, cards[app->quiz_choices[pos]].answer, 104, cand->c_max_lines, &c_wrap[pos]);
            if(c_wrap[pos].truncated && !cand->allow_truncate) fits = false;
            block_h[pos] =
                (c_wrap[pos].count - 1) * cand->c_leading + font_height_of(cand->c_font) + 1;
            total += block_h[pos] + 1; // block + 1 px gap
        }
        int32_t q_block_h = (q_wrap->count - 1) * cand->q_leading + font_height_of(cand->q_font);
        int32_t bottom = q_top + q_block_h + 1 + total - 1;
        if(fits && bottom <= 63) {
            layout = cand;
            choices_top = q_top + q_block_h + 1;
            break;
        }
        if(li == sizeof(layouts) / sizeof(layouts[0]) - 1) {
            // Fallback layout: recompute its wraps (the loop above
            // already measured them) and place choices below the
            // question; this combination always fits by design.
            layout = cand;
            choices_top = q_top + q_block_h + 1;
        }
    }

    // The question. Small font gets a double strike for boldness.
    canvas_set_font(canvas, layout->q_font);
    int32_t q_baseline = q_top + font_height_of(layout->q_font) - 1;
    draw_wrapped_lines(canvas, q_wrap, 3, q_baseline, layout->q_leading, false);
    if(layout->q_font == FontSecondary) {
        draw_wrapped_lines(canvas, q_wrap, 4, q_baseline, layout->q_leading, false);
    }

    // The three choices, full width, letter badge on the left.
    canvas_set_font(canvas, layout->c_font);
    int32_t y = choices_top;
    for(uint8_t pos = 0; pos < 3; pos++) {
        bool selected = (pos == app->quiz_sel);
        bool is_correct = (pos == app->quiz_correct_pos);
        // Highlight: selected before answering, correct after.
        bool filled = app->quiz_answered ? is_correct : selected;
        if(filled) {
            canvas_draw_rbox(canvas, 1, y, 126, block_h[pos], 2);
            canvas_set_color(canvas, ColorWhite);
        } else if(app->quiz_answered && selected) {
            canvas_draw_rframe(canvas, 1, y, 126, block_h[pos], 2); // wrong pick
            canvas_draw_rframe(canvas, 2, y + 1, 124, block_h[pos] - 2, 2);
        }
        // Letter badge: inverted square so A/B/C pops either way.
        int32_t badge = block_h[pos] - 2;
        if(badge > 11) badge = 11;
        int32_t badge_y = y + (block_h[pos] - badge) / 2;
        if(filled) {
            canvas_draw_rbox(canvas, 3, badge_y, badge, badge, 1);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rbox(canvas, 3, badge_y, badge, badge, 1);
            canvas_set_color(canvas, ColorWhite);
        }
        char letter[2] = {(char)('A' + pos), '\0'};
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, 3 + badge / 2, badge_y + badge / 2, AlignCenter, AlignCenter, letter);
        canvas_set_color(canvas, filled ? ColorWhite : ColorBlack);
        canvas_set_font(canvas, layout->c_font);
        int32_t first_baseline = y + font_height_of(layout->c_font);
        draw_wrapped_lines(canvas, &c_wrap[pos], 15, first_baseline, layout->c_leading, false);
        // Check on the right answer, X on a wrong pick.
        int32_t mark_y = y + block_h[pos] / 2;
        if(app->quiz_answered && is_correct) {
            for(int32_t o = 0; o < 2; o++) {
                canvas_draw_line(canvas, 119, mark_y + o, 122, mark_y + 3 + o);
                canvas_draw_line(canvas, 122, mark_y + 3 + o, 126, mark_y - 3 + o);
            }
        } else if(app->quiz_answered && selected) {
            for(int32_t o = 0; o < 2; o++) {
                canvas_draw_line(canvas, 120 + o, mark_y - 3, 126 + o, mark_y + 3);
                canvas_draw_line(canvas, 126 + o, mark_y - 3, 120 + o, mark_y + 3);
            }
        }
        canvas_set_color(canvas, ColorBlack);
        y += block_h[pos] + 1;
    }

    // Progress line along the very bottom.
    uint32_t done = app->quiz_idx + (app->quiz_answered ? 1 : 0);
    uint32_t filled_px = (done * 128) / app->quiz_total;
    if(filled_px > 0) canvas_draw_box(canvas, 0, 63, filled_px, 1);
}

// End screen: score, percent, pass/fail vs the real 70% mark.
// Practice Test also shows time, best score, and the per-area
// breakdown so he can see which ACS area to study next.
static void draw_quiz_end(Canvas* canvas, AppState* app) {
    canvas_draw_box(canvas, 0, 0, 128, 13);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas,
        64,
        7,
        AlignCenter,
        AlignCenter,
        app->quiz_is_practice ? "Practice Test Done" : "Quiz Complete");
    canvas_set_color(canvas, ColorBlack);

    uint32_t pct = app->quiz_total ? (app->quiz_score * 100U) / app->quiz_total : 0;
    bool passed = pct >= QUIZ_PASS_PCT;
    char line[48];
    canvas_set_font(canvas, FontPrimary);
    snprintf(
        line,
        sizeof(line),
        "%u/%u - %lu%% - %s",
        app->quiz_score,
        app->quiz_total,
        (unsigned long)pct,
        passed ? "PASS" : "FAIL");
    // Drawn twice, 1 px apart, for a bold look.
    canvas_draw_str_aligned(canvas, 63, app->quiz_is_practice ? 24 : 40, AlignCenter, AlignBottom, line);
    canvas_draw_str_aligned(canvas, 64, app->quiz_is_practice ? 24 : 40, AlignCenter, AlignBottom, line);

    canvas_set_font(canvas, FontSecondary);
    if(app->quiz_is_practice) {
        snprintf(
            line,
            sizeof(line),
            "Time %02lu:%02lu  Best %u/%u  Missed %u",
            (unsigned long)(app->quiz_elapsed_sec / 60),
            (unsigned long)(app->quiz_elapsed_sec % 60),
            app->practice_best,
            PRACTICE_QUESTIONS,
            app->quiz_wrong);
        canvas_draw_str_aligned(canvas, 64, 33, AlignCenter, AlignBottom, line);
        // Per-area breakdown, two columns: Regs/Airsp/Wx, Perf/Ops.
        for(uint8_t area = 0; area < AREA_COUNT; area++) {
            int32_t x = area < 3 ? 10 : 72;
            int32_t row_y = 42 + (area % 3) * 8;
            snprintf(
                line,
                sizeof(line),
                "%s %u/%u",
                area_names[area],
                app->area_correct[area],
                app->area_total[area]);
            canvas_draw_str(canvas, x, row_y, line);
        }
        snprintf(line, sizeof(line), "Missed -> Review");
        canvas_draw_str(canvas, 72, 58, line);
    } else {
        draw_drone(canvas, 64, 24, 1, false); // parked mini drone
        snprintf(
            line,
            sizeof(line),
            "Best %u/%u   Best streak %u",
            app->quiz_best,
            QUIZ_QUESTIONS,
            app->quiz_best_streak);
        canvas_draw_str_aligned(canvas, 64, 50, AlignCenter, AlignBottom, line);
        if(app->quiz_wrong > 0) {
            snprintf(line, sizeof(line), "%u sent to Review Missed", app->quiz_wrong);
        } else {
            snprintf(line, sizeof(line), "Perfect - nothing missed!");
        }
        canvas_draw_str_aligned(canvas, 64, 58, AlignCenter, AlignBottom, line);
    }
    canvas_draw_str(canvas, 3, 63, "OK: Again");
    canvas_draw_str_aligned(canvas, 125, 63, AlignRight, AlignBottom, "Back: Menu");
}

// Know/Miss flash: a bold check or X in a rounded badge, centered.
// In Quiz mode the same badge reads Correct! / Wrong.
static void draw_feedback(Canvas* canvas, AppState* app) {
    if(app->feedback_frames == 0 || app->feedback == 0) return;

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rbox(canvas, 39, 14, 50, 36, 4);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 39, 14, 50, 36, 4);
    canvas_draw_rframe(canvas, 40, 15, 48, 34, 4); // double border = bold

    if(app->feedback == 1) { // Know: big checkmark, drawn thick
        for(int32_t o = 0; o < 3; o++) {
            canvas_draw_line(canvas, 52, 30 + o, 60, 38 + o);
            canvas_draw_line(canvas, 60, 38 + o, 77, 21 + o);
        }
    } else { // Miss: big X, drawn thick
        for(int32_t o = -1; o < 2; o++) {
            canvas_draw_line(canvas, 53 + o, 21, 75 + o, 38);
            canvas_draw_line(canvas, 75 + o, 21, 53 + o, 38);
        }
    }
    canvas_set_font(canvas, FontPrimary);
    const char* label;
    if(app->screen == ScreenQuiz) {
        label = app->feedback == 1 ? "Correct!" : "Wrong";
    } else {
        label = app->feedback == 1 ? "Know!" : "Missed";
    }
    canvas_draw_str_aligned(canvas, 64, 47, AlignCenter, AlignBottom, label);
}

static void draw_callback(Canvas* canvas, void* ctx) {
    AppState* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);
    if(app->screen == ScreenSplash) {
        draw_splash(canvas, app);
    } else if(app->screen == ScreenMenu) {
        draw_menu(canvas, app);
    } else if(app->screen == ScreenQuiz) {
        draw_quiz(canvas, app);
        draw_feedback(canvas, app); // Correct!/Wrong flash over the choices
    } else if(app->screen == ScreenQuizEnd) {
        draw_quiz_end(canvas, app);
    } else {
        draw_card(canvas, app);
        draw_flip_wipe(canvas, app);
        draw_feedback(canvas, app);
    }
    furi_mutex_release(app->mutex);
}

// ------------------------------------------------------------------
// Input handling
// ------------------------------------------------------------------
static void input_callback(InputEvent* event, void* ctx) {
    FuriMessageQueue* queue = ctx;
    furi_message_queue_put(queue, event, FuriWaitForever);
}

// Start the deck chosen in the menu. Returns false if deck is empty.
static bool menu_start(AppState* app) {
    switch(app->menu_sel) {
    case 0: deck_build(app, app->difficulty_sel, false, false); break; // Study
    case 1: deck_build(app, app->difficulty_sel, false, true); break; // Shuffle
    case 2: return quiz_start(app); // Quiz (sets its own screen)
    case 3: return practice_start(app); // Practice Test (60 questions)
    case 4: // Difficulty row: OK cycles the level
        app->difficulty_sel = (app->difficulty_sel + 1) % 4;
        return false;
    case 5: deck_build(app, 0, true, false); break; // Review Missed
    case 6: // Reset Progress (missed marks and best scores)
        memset(app->missed, 0, sizeof(app->missed));
        app->quiz_best = 0;
        app->practice_best = 0;
        progress_save(app);
        return false;
    default: return false;
    }
    if(app->deck_len == 0) return false;
    app->screen = ScreenCard;
    return true;
}

static void card_next(AppState* app) {
    if(app->deck_len == 0) return;
    app->pos = (app->pos + 1) % app->deck_len; // wrap to first card
    app->show_answer = false;
}

static void card_prev(AppState* app) {
    if(app->deck_len == 0) return;
    app->pos = (app->pos + app->deck_len - 1) % app->deck_len; // wrap to last
    app->show_answer = false;
}

// True while any animation needs the frame timer running.
static bool is_animating(AppState* app) {
    return app->screen == ScreenSplash || app->flip_frames > 0 || app->feedback_frames > 0;
}

// ------------------------------------------------------------------
// Entry point (named in application.fam)
// ------------------------------------------------------------------
int32_t part107_flashcards_app(void* p) {
    UNUSED(p);

    AppState* app = malloc(sizeof(AppState));
    memset(app, 0, sizeof(AppState));
    app->screen = ScreenSplash;
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    progress_load(app);

    FuriMessageQueue* queue = furi_message_queue_alloc(8, sizeof(InputEvent));

    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, draw_callback, app);
    view_port_input_callback_set(view_port, input_callback, queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);
    view_port_update(view_port); // paint the splash right away

    bool running = true;
    InputEvent event;
    while(running) {
        // While animating, wake up every FRAME_MS to draw the next
        // frame. Otherwise sleep until a button is pressed.
        // During a Practice Test, also wake once a second so the
        // elapsed timer on screen keeps counting.
        bool timer_running = app->screen == ScreenQuiz && app->quiz_is_practice;
        uint32_t timeout = is_animating(app) ? furi_ms_to_ticks(FRAME_MS) :
                           timer_running     ? furi_ms_to_ticks(1000) :
                                               FuriWaitForever;
        if(furi_message_queue_get(queue, &event, timeout) != FuriStatusOk) {
            // Timer tick: advance the animation one frame.
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->anim_frame++;
            if(app->flip_frames > 0) app->flip_frames--;
            if(app->feedback_frames > 0) app->feedback_frames--;
            if(app->screen == ScreenSplash && app->anim_frame >= SPLASH_FRAMES) {
                app->screen = ScreenMenu; // splash done, on to the menu
            }
            furi_mutex_release(app->mutex);
            view_port_update(view_port);
            continue;
        }
        if(event.type != InputTypeShort && event.type != InputTypeRepeat) continue;

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(app->screen == ScreenSplash) {
            if(event.key == InputKeyBack) {
                running = false; // exit app
            } else if(event.type == InputTypeShort) {
                app->screen = ScreenMenu; // any other button skips ahead
            }
        } else if(app->screen == ScreenMenu) {
            if(event.key == InputKeyUp) {
                app->menu_sel = (app->menu_sel + MENU_COUNT - 1) % MENU_COUNT;
            } else if(event.key == InputKeyDown) {
                app->menu_sel = (app->menu_sel + 1) % MENU_COUNT;
            } else if(event.key == InputKeyLeft && app->menu_sel == 4) {
                app->difficulty_sel = (app->difficulty_sel + 3) % 4;
            } else if(event.key == InputKeyRight && app->menu_sel == 4) {
                app->difficulty_sel = (app->difficulty_sel + 1) % 4;
            } else if(event.key == InputKeyOk) {
                menu_start(app);
            } else if(event.key == InputKeyBack) {
                running = false; // exit app
            }
        } else if(app->screen == ScreenQuiz) {
            if(event.key == InputKeyUp && !app->quiz_answered) {
                app->quiz_sel = (app->quiz_sel + 2) % 3; // wrap to bottom choice
            } else if(event.key == InputKeyDown && !app->quiz_answered) {
                app->quiz_sel = (app->quiz_sel + 1) % 3; // wrap to top choice
            } else if(event.key == InputKeyOk && event.type == InputTypeShort) {
                if(!app->quiz_answered) {
                    quiz_answer(app); // lock it in, flash Correct!/Wrong
                } else if(app->feedback_frames == 0) {
                    quiz_next(app); // flash done and right answer seen: move on
                }
            } else if(event.key == InputKeyBack) {
                app->screen = ScreenMenu; // quit quiz (best score only counts finished)
                app->feedback_frames = 0;
            }
        } else if(app->screen == ScreenQuizEnd) {
            if(event.key == InputKeyOk && event.type == InputTypeShort) {
                // Play again in the same mode (quiz keeps its
                // difficulty filter; practice test is always mixed).
                if(app->quiz_is_practice) {
                    practice_start(app);
                } else {
                    quiz_start(app);
                }
            } else if(event.key == InputKeyBack) {
                app->screen = ScreenMenu;
            }
        } else { // ScreenCard
            if(event.key == InputKeyLeft) {
                card_prev(app);
            } else if(event.key == InputKeyRight) {
                card_next(app);
            } else if(event.key == InputKeyOk) {
                app->show_answer = !app->show_answer; // flip card
                app->flip_frames = FLIP_FRAMES; // play the wipe
            } else if(event.key == InputKeyUp) {
                // "I know this": clear missed mark, flash check, move on.
                if(app->deck_len > 0) {
                    app->missed[app->order[app->pos]] = false;
                    progress_save(app);
                    card_next(app);
                    app->feedback = 1;
                    app->feedback_frames = FEEDBACK_FRAMES;
                }
            } else if(event.key == InputKeyDown) {
                // "I missed this": mark for review, flash X, move on.
                if(app->deck_len > 0) {
                    app->missed[app->order[app->pos]] = true;
                    progress_save(app);
                    card_next(app);
                    app->feedback = 2;
                    app->feedback_frames = FEEDBACK_FRAMES;
                }
            } else if(event.key == InputKeyBack) {
                app->screen = ScreenMenu;
                app->feedback_frames = 0;
                app->flip_frames = 0;
            }
        }
        furi_mutex_release(app->mutex);
        view_port_update(view_port);
    }

    gui_remove_view_port(gui, view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(view_port);
    furi_message_queue_free(queue);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
