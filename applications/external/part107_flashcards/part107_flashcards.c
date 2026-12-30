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
// v1.5 splits every quiz / practice-test question across two
// full screens: first the question alone in the biggest font that
// fits, then the three answers alone, also as big as they fit.
// Question + answers crammed on one 128x64 screen was hard to
// read on hardware; each half now gets the whole screen. Back on
// the answers page returns to the question (selection kept);
// Back on the question page quits the quiz, as before. The main
// menu also gets bigger text: FontPrimary rows, 4 visible at a
// time, scrolling with Up/Down. Answering plays a short verdict
// animation (celebrating drone loop for correct, drooping drone
// under a rain cloud plus the correct answer written out for
// wrong; any button skips) with vibration feedback - two short
// pulses for correct, one steady buzz for wrong, through the
// notification service so the system vibration setting is
// respected. Every text screen is fully readable end to end:
// flashcards and the quiz question page scroll with Up/Down
// when the text is taller than the screen (big font kept,
// never shrunk or cut off with "..."), and the answers page
// is a scrolling list that always keeps the highlighted
// choice fully visible. In Study, short Up/Down scrolls (or
// grades Know/Miss when the card fits one screen); holding
// Up/Down always grades. Scoring, quotas, distractors, and
// card text are unchanged, and the draw code keeps the v1.4
// heap-buffer pattern (no large stack locals in draw
// callbacks). Footer/status labels are compact and measured
// against the real font widths at worst-case values, after a
// hardware screenshot showed the question-page footer
// overlapping ("OK: answers" + "Score 0  Streak 0" was wider
// than the 128 px screen).
//
// Controls:
//   Splash: OK (or any button except Back) = continue, Back = exit
//   Menu:   Up/Down = choose (list scrolls), OK = start, Back = exit
//   Card:   Left = previous, Right = next, OK = flip question/answer
//           Up/Down = scroll long text (grades Know/Miss instead
//           when the card fits one screen); hold Up = Know,
//           hold Down = Miss, always. Back = back to menu
//   Quiz:   question page first (OK/Right = see answers,
//           Back = quit quiz to menu), then answers page
//           (Up/Down = pick, OK = answer / next question,
//           Back = re-read the question). Practice Test works
//           the same, with 60 questions and an elapsed timer.
//   Menu:   big rows, 4 visible at a time, list scrolls with
//           Up/Down (v1.5).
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
#include <notification/notification.h>
#include <notification/notification_messages.h>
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
#define FRAME_MS            70
#define SPLASH_FRAMES       60 // auto-continue after ~4.2 seconds
#define FLIP_FRAMES         4 // card flip wipe length
#define FEEDBACK_FRAMES     7 // Study Know/Miss flash length (~0.5 s)
// Quiz verdict animation lengths, in 70 ms frames (v1.5).
#define CORRECT_ANIM_FRAMES 14 // ~1.0 s celebration
#define WRONG_ANIM_FRAMES   20 // ~1.4 s, time to read the correct answer
// Wrong animation: OK may advance to the next question only
// after this many frames, so the correct answer is always
// seen at least briefly (~0.35 s) before it can be skipped.
#define WRONG_MIN_FRAMES    5
#define QUIZ_QUESTIONS      10 // questions per quick quiz session
#define PRACTICE_QUESTIONS  60 // questions per practice test (like the real exam)
#define QUIZ_PASS_PCT       70 // real Part 107 pass mark is 70%
#define AREA_COUNT          5 // ACS areas used for weighting/breakdown

// ------------------------------------------------------------------
// App state: everything the screen needs to draw itself.
// ------------------------------------------------------------------
// Wrapped text: up to 12 lines of up to 63 chars - enough for
// the longest card in the deck at the big font, so no text is
// ever truncated (v1.5 full-text scrolling). One of these is
// ~770 bytes, so they must never be stack locals in draw code
// (see the v1.4 note at the top) - AppState owns them on the heap.
#define WRAP_MAX_LINES 12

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
    uint8_t menu_scroll; // first visible menu row (v1.5 big menu)
    uint8_t difficulty_sel; // 0=All 1=Easy 2=Medium 3=Hard
    uint16_t order[CARD_COUNT]; // card indexes in current deck order
    uint16_t deck_len; // how many cards in this deck
    uint16_t pos; // position inside the deck (0-based)
    bool show_answer;
    uint8_t card_scroll; // first visible line of the card text (v1.5)
    uint8_t card_lines; // wrapped line count from the last draw (0 = unknown)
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
    bool quiz_show_answers; // v1.5: false = question page, true = answers page
    uint8_t quiz_q_scroll; // first visible line of the quiz question
    uint8_t quiz_q_lines; // wrapped question lines from the last draw
    uint8_t quiz_picked_pos; // choice locked in (review focus may move after)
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
    NotificationApp* notifications; // for answer vibration (v1.5)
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
        if(read >= CARD_COUNT + 3 && buf[CARD_COUNT] == '\n' && buf[CARD_COUNT + 1] >= '0' &&
           buf[CARD_COUNT + 1] <= '9' && buf[CARD_COUNT + 2] >= '0' &&
           buf[CARD_COUNT + 2] <= '9') {
            app->quiz_best =
                (uint8_t)((buf[CARD_COUNT + 1] - '0') * 10 + (buf[CARD_COUNT + 2] - '0'));
            if(app->quiz_best > QUIZ_QUESTIONS) app->quiz_best = QUIZ_QUESTIONS;
        }
        // Best practice-test score, if this save file has the v1.3 tail.
        if(read >= CARD_COUNT + 6 && buf[CARD_COUNT + 3] == '\n' && buf[CARD_COUNT + 4] >= '0' &&
           buf[CARD_COUNT + 4] <= '9' && buf[CARD_COUNT + 5] >= '0' &&
           buf[CARD_COUNT + 5] <= '9') {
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
    app->card_scroll = 0;
    app->card_lines = 0;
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
    if(strcmp(t, "Regulations") == 0 || strcmp(t, "Night") == 0 || strcmp(t, "Over People") == 0 ||
       strcmp(t, "Remote ID") == 0 || strcmp(t, "Waivers") == 0) {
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
        while(*p &&
              ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9'))) {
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
            if(pick == 1 && answers_too_similar(cards[distractors[0]].answer, cand->answer)) {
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
            if(strlen(cand->answer) > 58) score -= 60; // very long choices scroll more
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
    app->quiz_show_answers = false; // every question starts on its question page
    app->quiz_q_scroll = 0;
    app->quiz_q_lines = 0;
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

// Answer vibration (v1.5), through the notification service so
// the user's system vibration setting is respected (no force
// message). Correct = two short pulses; wrong = one steady
// buzz. notification_message() only queues the sequence, so
// nothing blocks the UI thread or the animation timer.
static const NotificationSequence sequence_answer_correct = {
    &message_vibro_on,
    &message_delay_50,
    &message_vibro_off,
    &message_delay_50,
    &message_delay_25,
    &message_vibro_on,
    &message_delay_50,
    &message_vibro_off,
    NULL,
};
static const NotificationSequence sequence_answer_wrong = {
    &message_vibro_on,
    &message_delay_250,
    &message_delay_50,
    &message_vibro_off,
    NULL,
};

// Lock in the highlighted answer: score, streak, verdict
// animation + vibration, and wrong answers go straight onto
// the Review Missed list.
static void quiz_answer(AppState* app) {
    if(app->quiz_answered) return;
    app->quiz_answered = true;
    app->quiz_picked_pos = app->quiz_sel;
    app->quiz_last_correct = (app->quiz_sel == app->quiz_correct_pos);
    if(app->quiz_last_correct) {
        app->quiz_score++;
        app->area_correct[card_area(&cards[app->quiz_q[app->quiz_idx]])]++;
        app->quiz_streak++;
        if(app->quiz_streak > app->quiz_best_streak) {
            app->quiz_best_streak = app->quiz_streak;
        }
        app->feedback = 1;
        app->feedback_frames = CORRECT_ANIM_FRAMES;
        notification_message(app->notifications, &sequence_answer_correct);
    } else {
        app->quiz_streak = 0;
        app->quiz_wrong++;
        app->missed[app->quiz_q[app->quiz_idx]] = true;
        progress_save(app);
        app->feedback = 2;
        app->feedback_frames = WRONG_ANIM_FRAMES;
        notification_message(app->notifications, &sequence_answer_wrong);
    }
    // Review focus starts on the correct choice so the answers
    // list scrolls it fully into view; Up/Down can then move
    // the focus to re-read the other choices in full.
    app->quiz_sel = app->quiz_correct_pos;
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
static void
    wrap_text(Canvas* canvas, const char* text, uint8_t max_width, uint8_t max_lines, Wrapped* out) {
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
        while(*p && *p != ' ')
            p++;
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

// Draw a window of wrapped lines (v1.5 scrolling text): lines
// [start, start+count) of the wrapped text, first_baseline for
// the first of them.
static void draw_wrapped_window(
    Canvas* canvas,
    const Wrapped* wrapped,
    uint8_t start,
    uint8_t count,
    int32_t x,
    int32_t first_baseline,
    uint8_t line_height,
    bool centered) {
    for(uint8_t i = 0; i < count && start + i < wrapped->count; i++) {
        int32_t y = first_baseline + i * line_height;
        if(centered) {
            canvas_draw_str_aligned(
                canvas, x, y, AlignCenter, AlignBottom, wrapped->lines[start + i]);
        } else {
            canvas_draw_str(canvas, x, y, wrapped->lines[start + i]);
        }
    }
}

// Slim scrollbar for scrolling text: track plus a thumb sized
// by the visible fraction. Drawn only when total > visible.
static void draw_scrollbar(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t height,
    uint8_t total,
    uint8_t visible,
    uint8_t scroll) {
    if(total <= visible) return;
    canvas_draw_line(canvas, x + 1, y, x + 1, y + height - 1);
    int32_t thumb_h = (visible * height) / total;
    if(thumb_h < 6) thumb_h = 6;
    int32_t thumb_y = y + (scroll * (height - thumb_h)) / (total - visible);
    canvas_draw_rbox(canvas, x, thumb_y, 3, thumb_h, 1);
}

// ------------------------------------------------------------------
// The drone, drawn with plain lines/boxes/circles (no image files).
// Front view of a quadcopter: two big front props, two smaller rear
// props behind them. "frame" spins the propellers; "large" picks
// the splash-screen size or the small menu-icon size.
// ------------------------------------------------------------------
static void
    draw_propeller(Canvas* canvas, int32_t cx, int32_t cy, int32_t radius, uint32_t frame) {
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
    for(int32_t x = 6; x < 122; x += 8)
        canvas_draw_line(canvas, x, 55, x + 4, 55);
    int32_t shadow_half = 16 + bob[frame % 8] * 2;
    canvas_draw_line(canvas, 64 - shadow_half, 53, 64 + shadow_half, 53);

    // Blinking "Press OK" prompt, in the big font.
    canvas_set_font(canvas, FontPrimary);
    if((frame / 7) % 2 == 0) {
        canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "Press OK to study");
    }
}

// ------------------------------------------------------------------
// Menu (v1.5 big-text pass): rows in the big bold FontPrimary,
// stretched out to 13 px each, so only 4 of the 7 rows fit at
// once and the list scrolls as Up/Down moves the selection
// (menu_scroll tracks the first visible row; input handling
// keeps the selection on screen). A slim scrollbar on the right
// edge shows where you are in the list. Badges (session size /
// best score / missed count) stay in FontSecondary on the right
// so the big row labels never collide with them; the Difficulty
// value itself is big, right-aligned, changed with Left/Right.
// ------------------------------------------------------------------
#define MENU_VISIBLE_ROWS 4

static void __attribute__((noinline)) draw_menu(Canvas* canvas, AppState* app) {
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

    // Clamp the scroll window defensively (input keeps it valid).
    uint8_t scroll = app->menu_scroll;
    if(scroll > MENU_COUNT - MENU_VISIBLE_ROWS) scroll = MENU_COUNT - MENU_VISIBLE_ROWS;
    if(app->menu_sel < scroll) scroll = app->menu_sel;
    if(app->menu_sel >= scroll + MENU_VISIBLE_ROWS) {
        scroll = app->menu_sel - MENU_VISIBLE_ROWS + 1;
    }

    for(uint8_t visible = 0; visible < MENU_VISIBLE_ROWS; visible++) {
        size_t i = scroll + visible;
        int32_t y = 12 + (int32_t)visible * 13; // top of this row
        bool selected = (i == app->menu_sel);
        if(selected) {
            canvas_draw_rbox(canvas, 2, y, 120, 12, 2);
            canvas_set_color(canvas, ColorWhite);
        }

        // Big row label.
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 5, y + 10, menu_items[i]);

        if(i == 4) {
            // Difficulty value, big and right-aligned: < All >.
            char value[12];
            snprintf(value, sizeof(value), "< %s >", difficulty_names[app->difficulty_sel]);
            canvas_draw_str_aligned(canvas, 119, y + 10, AlignRight, AlignBottom, value);
        } else {
            // Right-side badge in the small font: session size or
            // best score for Quiz/Practice, missed count for Review.
            char badge[12];
            badge[0] = '\0';
            if(i == 2) {
                if(app->quiz_best > 0) {
                    snprintf(badge, sizeof(badge), "Best %u", app->quiz_best);
                } else {
                    snprintf(badge, sizeof(badge), "(%u Qs)", QUIZ_QUESTIONS);
                }
            } else if(i == 3) {
                if(app->practice_best > 0) {
                    snprintf(badge, sizeof(badge), "Best %u", app->practice_best);
                } else {
                    snprintf(badge, sizeof(badge), "(%u Qs)", PRACTICE_QUESTIONS);
                }
            } else if(i == 5) {
                snprintf(badge, sizeof(badge), "(%u)", (unsigned)missed_count(app));
            }
            if(badge[0]) {
                canvas_set_font(canvas, FontSecondary);
                canvas_draw_str_aligned(canvas, 119, y + 10, AlignRight, AlignBottom, badge);
            }
        }
        canvas_set_color(canvas, ColorBlack);
    }

    // Scrollbar: thin track on the right edge, thumb sized by the
    // visible fraction (4 of 7 rows) and positioned by scroll.
    canvas_draw_line(canvas, 125, 12, 125, 63);
    int32_t thumb_h = (MENU_VISIBLE_ROWS * 52) / (int32_t)MENU_COUNT; // 29 px
    int32_t thumb_y = 12 + (scroll * (52 - thumb_h)) / (int32_t)(MENU_COUNT - MENU_VISIBLE_ROWS);
    canvas_draw_rbox(canvas, 124, thumb_y, 3, thumb_h, 1);
}

// ------------------------------------------------------------------
// Card screen (v1.5 full-text scrolling): slim header, thin
// progress line, and the question/answer in the big bold
// FontPrimary, always - never shrunk, never cut off. Three
// lines fit the body; longer text (the longest answer in the
// deck wraps to 5 lines) scrolls one line per Up/Down press
// with a scrollbar and a "more" cue. Short Up/Down grades
// Know/Miss when the card fits one screen; holding Up/Down
// grades always (see input handling). Question = white
// header, Answer = black header, so the flip is obvious.
//
// Footer spacing (catalog review fix): FontSecondary glyphs
// span 9 px (7 px height + 2 px descender), so the two footer
// hint lines need at least 9 px between their bottom edges -
// at the old 57/63 spacing the Know/Miss line overlapped the
// OK/Back line. The body now shows 3 lines (area y 13..42)
// and the footer lines sit at y 54 and y 63, clear of the
// body text and of each other.
// ------------------------------------------------------------------
#define CARD_VISIBLE_LINES 3

static void __attribute__((noinline)) draw_card(Canvas* canvas, AppState* app) {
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

    // Slim header bar.
    if(app->show_answer) canvas_draw_box(canvas, 0, 0, 128, 11);
    canvas_set_color(canvas, app->show_answer ? ColorWhite : ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    char header[32];
    if(app->show_answer) {
        snprintf(header, sizeof(header), "ANSWER %u/%u", app->pos + 1, app->deck_len);
    } else {
        snprintf(header, sizeof(header), "%u/%u %s", app->pos + 1, app->deck_len, card->topic);
    }
    // Drawn twice, 1 px apart, for a bold look at this small size.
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

    // Progress line under the header.
    canvas_draw_line(canvas, 0, 12, 127, 12);
    uint32_t filled = ((uint32_t)(app->pos + 1) * 128) / app->deck_len;
    if(filled > 0) canvas_draw_box(canvas, 0, 11, filled, 2);

    // Body: big font, full width (minus accent bar + scrollbar),
    // wrapped with room for every line - no truncation. The
    // wrapped count is stored so input handling knows whether
    // short Up/Down should scroll or grade.
    canvas_draw_box(canvas, 0, 13, 3, 30);
    Wrapped* wrapped = &app->card_wrap; // heap buffer (v1.4)
    canvas_set_font(canvas, FontPrimary);
    wrap_text(canvas, text, 114, WRAP_MAX_LINES, wrapped);
    app->card_lines = wrapped->count;
    uint8_t scroll = app->card_scroll;
    if(wrapped->count > CARD_VISIBLE_LINES) {
        uint8_t max_scroll = wrapped->count - CARD_VISIBLE_LINES;
        if(scroll > max_scroll) scroll = max_scroll;
    } else {
        scroll = 0;
    }
    int32_t first_baseline;
    if(wrapped->count <= CARD_VISIBLE_LINES) {
        // Fits: center the block in the body area (y 13..42).
        int32_t block_height = (wrapped->count - 1) * 10 + 8;
        first_baseline = 13 + (30 - block_height) / 2 + 7;
    } else {
        first_baseline = 20; // scrolling: lines at 20/30/40
    }
    draw_wrapped_window(canvas, wrapped, scroll, CARD_VISIBLE_LINES, 7, first_baseline, 10, false);
    draw_scrollbar(canvas, 124, 13, 30, wrapped->count, CARD_VISIBLE_LINES, scroll);

    // Footer hints, two compact lines. When the text scrolls,
    // line 1 shows the more-above/below cue and the hold-to-
    // grade reminder; otherwise the classic Know/Miss hint.
    canvas_set_font(canvas, FontSecondary);
    if(wrapped->count > CARD_VISIBLE_LINES) {
        const char* cue = scroll == 0                                   ? "v more" :
                          scroll + CARD_VISIBLE_LINES >= wrapped->count ? "^ more" :
                                                                          "^v more";
        canvas_draw_str_aligned(canvas, 3, 54, AlignLeft, AlignBottom, cue);
        canvas_draw_str_aligned(canvas, 125, 54, AlignRight, AlignBottom, "hold ^Know vMiss");
    } else {
        canvas_draw_str_aligned(canvas, 64, 54, AlignCenter, AlignBottom, "^ Know    v Miss");
    }
    canvas_draw_str_aligned(canvas, 3, 63, AlignLeft, AlignBottom, "<Prev");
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
    canvas_draw_box(canvas, 128 - cover, 13, cover, 30);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 128 - cover, 13, 128 - cover, 42);
}

// ------------------------------------------------------------------
// Quiz / Practice Test screens (v1.5 two-page flow).
//
// Each question gets two full screens instead of one crammed
// screen: first the QUESTION page (question alone, biggest font
// that fits, OK/Right to continue, Back quits the quiz), then
// the ANSWERS page (three choices alone, as big as they fit,
// Up/Down + OK to lock in, Back re-reads the question with the
// selection kept). Locking in plays a short verdict animation
// (v1.5): a celebrating drone loop with sparkles for correct
// (~1 s, streak shown from x2), a drooping drone under a rain
// cloud for wrong (~1.4 s) with the correct answer written out
// big underneath. Any button skips the animation; OK during it
// moves straight to the next question (for wrong, only after
// the correct answer has been on screen a few frames - an
// earlier press just skips to the answers review page, where
// the correct choice stays highlighted). After the animation
// the answers page returns with the correct choice filled
// black and a check, a wrong pick double-framed with an X.
// Practice Test headers also show the elapsed timer.
//
// Layouts are measured before drawing (wrap first, then pick
// the biggest font whose choices each fit the viewport), so
// text never overlaps and nothing is ever cut off: long text
// scrolls instead (v1.5).
// All wrapped-text buffers are the heap ones in AppState -
// draw callbacks run on the GUI thread's small stack (v1.4).
// ------------------------------------------------------------------
static uint8_t font_height_of(Font font) {
    return font == FontPrimary ? 8 : 6;
}

static uint8_t quiz_anim_total(AppState* app) {
    return app->feedback == 1 ? CORRECT_ANIM_FRAMES : WRONG_ANIM_FRAMES;
}

// Elapsed clock for status lines, width-bounded so footers can
// never collide however long a session runs: "59:59" under an
// hour, "1h05" / "12h05" past it (same 5 characters).
static void format_clock(char* buf, size_t size, uint32_t elapsed_sec) {
    if(elapsed_sec >= 3600) {
        unsigned long hours = elapsed_sec / 3600;
        if(hours > 99) hours = 99; // keep the label width-bounded
        snprintf(buf, size, "%luh%02lu", hours, (unsigned long)((elapsed_sec / 60) % 60));
    } else {
        snprintf(
            buf,
            size,
            "%02lu:%02lu",
            (unsigned long)(elapsed_sec / 60),
            (unsigned long)(elapsed_sec % 60));
    }
}

// QUESTION page: header with progress + topic, the question
// alone in the biggest font that fits, footer hint + score /
// timer / verdict.
static void __attribute__((noinline)) draw_quiz_question(Canvas* canvas, AppState* app) {
    const Card* card = &cards[app->quiz_q[app->quiz_idx]];

    // Header bar: Q n/total on the left, topic on the right.
    canvas_draw_box(canvas, 0, 0, 128, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    char header[16];
    snprintf(header, sizeof(header), "Q %u/%u", app->quiz_idx + 1, app->quiz_total);
    canvas_draw_str(canvas, 4, 8, header);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 124, 8, AlignRight, AlignBottom, card->topic);
    canvas_set_color(canvas, ColorBlack);

    // Progress line under the header.
    canvas_draw_line(canvas, 0, 12, 127, 12);
    uint32_t filled = ((uint32_t)(app->quiz_idx + 1) * 128) / app->quiz_total;
    if(filled > 0) canvas_draw_box(canvas, 0, 11, filled, 2);

    // Question body: big font, full width, vertically centered
    // in y 14..54 when it fits (every question in the deck
    // wraps to at most 4 lines, which fits). Longer text is
    // never shrunk or cut off: it scrolls with Up/Down, four
    // lines at a time, with a scrollbar (v1.5).
    canvas_draw_box(canvas, 0, 14, 3, 41);
    Wrapped* wrapped = &app->quiz_q_wrap; // heap buffer (v1.4)
    canvas_set_font(canvas, FontPrimary);
    wrap_text(canvas, card->question, 114, WRAP_MAX_LINES, wrapped);
    app->quiz_q_lines = wrapped->count;
    uint8_t scroll = app->quiz_q_scroll;
    if(wrapped->count > 4) {
        if(scroll > wrapped->count - 4) scroll = wrapped->count - 4;
    } else {
        scroll = 0;
    }
    int32_t first_baseline;
    if(wrapped->count <= 4) {
        int32_t text_h = (wrapped->count - 1) * 11 + 8;
        first_baseline = 14 + (41 - text_h) / 2 + 7;
    } else {
        first_baseline = 21; // scrolling: lines at 21/32/43/54
    }
    draw_wrapped_window(canvas, wrapped, scroll, 4, 7, first_baseline, 11, false);
    draw_scrollbar(canvas, 124, 14, 41, wrapped->count, 4, scroll);

    // Footer: how to continue, plus score / timer / verdict.
    // Labels are compact on purpose, measured in FontSecondary
    // against the real glyph widths: "OK: answers >" is 57 px
    // and the widest right side ("60 pts  59:59") is 57 px, so
    // at x=3 and right-aligned to 125 they always keep an 8 px
    // gap. The old "Score 0  Streak 0" wording was 74 px and
    // overlapped the left hint even at score 0 (hardware
    // screenshot, Dec 22). Streak shows as "xN", matching the
    // correct-animation wording; the answers page status bar
    // spells Score/Streak out in full where there is room.
    canvas_set_font(canvas, FontSecondary);
    if(app->quiz_q_lines > 4) {
        canvas_draw_str(canvas, 3, 63, "^v scroll  OK>");
    } else {
        canvas_draw_str(canvas, 3, 63, "OK: answers >");
    }
    char right[24];
    if(app->quiz_answered) {
        snprintf(right, sizeof(right), "%s", app->quiz_last_correct ? "Correct!" : "Wrong");
    } else if(app->quiz_is_practice) {
        char clock[8];
        format_clock(clock, sizeof(clock), (furi_get_tick() - app->quiz_start_tick) / 1000);
        snprintf(right, sizeof(right), "%u pts  %s", app->quiz_score, clock);
    } else {
        snprintf(right, sizeof(right), "%u pts  x%u", app->quiz_score, app->quiz_streak);
    }
    canvas_draw_str_aligned(canvas, 125, 63, AlignRight, AlignBottom, right);
}

// ANSWERS page: slim status bar (progress, score/streak or
// timer, verdict after answering), the three choices alone at
// the biggest size that fits, footer hints.
typedef struct {
    Font font;
    uint8_t leading;
} AnswerLayout;

static void __attribute__((noinline)) draw_quiz_answers(Canvas* canvas, AppState* app) {
    // Status bar: question number, score, streak / timer - or verdict.
    canvas_draw_box(canvas, 0, 0, 128, 7);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    char left[24], right[24], clock[8];
    format_clock(clock, sizeof(clock), (furi_get_tick() - app->quiz_start_tick) / 1000);
    if(app->quiz_answered) {
        snprintf(left, sizeof(left), "%s", app->quiz_last_correct ? "Correct!" : "Wrong");
        if(app->quiz_is_practice) {
            snprintf(right, sizeof(right), "OK> %s", clock);
        } else {
            snprintf(right, sizeof(right), "OK: Next");
        }
    } else if(app->quiz_is_practice) {
        // Short "Q n/total" left side (40 px worst case) so the
        // full Score + clock right side (69 px) keeps a clear
        // gap; "Test 60/60" + "Score 60  59:59" used to touch.
        snprintf(left, sizeof(left), "Q %u/%u", app->quiz_idx + 1, app->quiz_total);
        snprintf(right, sizeof(right), "Score %u  %s", app->quiz_score, clock);
    } else {
        // "Q 10/10" (34 px) + "Score 10  Streak 10" (80 px)
        // fits with an 8 px gap; "Quiz 10/10" overlapped by 4.
        snprintf(left, sizeof(left), "Q %u/%u", app->quiz_idx + 1, app->quiz_total);
        snprintf(right, sizeof(right), "Score %u  Streak %u", app->quiz_score, app->quiz_streak);
    }
    canvas_draw_str(canvas, 3, 5, left);
    canvas_draw_str_aligned(canvas, 125, 5, AlignRight, AlignBottom, right);
    canvas_set_color(canvas, ColorBlack);

    // Pick the biggest layout in which every choice, wrapped in
    // full (never truncated), fits inside the 48 px viewport on
    // its own. The list as a whole may be taller than the
    // viewport; it scrolls so the highlighted choice is always
    // fully visible (v1.5). In this deck the big font works
    // unless a choice is very long, in which case the small
    // font still shows every word.
    static const AnswerLayout layouts[] = {
        {FontPrimary, 10},
        {FontSecondary, 8},
        {FontSecondary, 7},
        {FontSecondary, 6},
    };
    Wrapped* c_wrap = app->quiz_c_wrap; // heap buffers (v1.4)
    const AnswerLayout* layout = &layouts[3];
    int32_t block_h[3] = {9, 9, 9};
    int32_t block_top[3] = {0, 0, 0};
    int32_t total_h = 0;
    for(size_t li = 0; li < sizeof(layouts) / sizeof(layouts[0]); li++) {
        const AnswerLayout* cand = &layouts[li];
        canvas_set_font(canvas, cand->font);
        bool fits = true;
        total_h = 2; // two 1 px gaps between blocks
        for(uint8_t pos = 0; pos < 3; pos++) {
            // Wrap at 97 px: text starts at x=14, so lines end
            // by x=111 and never touch the check/X mark at 114.
            wrap_text(
                canvas, cards[app->quiz_choices[pos]].answer, 97, WRAP_MAX_LINES, &c_wrap[pos]);
            int32_t text_h = (c_wrap[pos].count - 1) * cand->leading + font_height_of(cand->font);
            block_h[pos] = text_h + 2;
            if(block_h[pos] < 9) block_h[pos] = 9;
            if(block_h[pos] > 48) fits = false; // one choice taller than the viewport
            total_h += block_h[pos];
        }
        layout = cand;
        if(fits) break;
    }
    block_top[0] = 0;
    block_top[1] = block_h[0] + 1;
    block_top[2] = block_top[1] + block_h[1] + 1;

    // Scroll offset: keep the highlighted choice fully inside
    // the viewport (y 8..55). After answering, the focus starts
    // on the correct choice, so it is the one scrolled into view.
    int32_t offset = 0;
    if(total_h > 48) {
        int32_t sel_top = block_top[app->quiz_sel];
        int32_t sel_bottom = sel_top + block_h[app->quiz_sel];
        offset = sel_top;
        if(offset > total_h - 48) offset = total_h - 48;
        if(sel_bottom - offset > 48) offset = sel_bottom - 48;
        if(offset < 0) offset = 0;
    }

    // The three choices, full width, letter badge on the left.
    // Blocks are clipped to the viewport: only lines fully
    // inside it are drawn, and bars/frames are cut at its edges.
    canvas_set_font(canvas, layout->font);
    for(uint8_t pos = 0; pos < 3; pos++) {
        int32_t y = 8 + block_top[pos] - offset; // block top on screen
        if(y + block_h[pos] <= 8 || y >= 56) continue; // fully scrolled out
        bool selected = (pos == app->quiz_sel);
        bool is_correct = (pos == app->quiz_correct_pos);
        bool picked = (pos == app->quiz_picked_pos);
        // Highlight: the focused choice before answering, the
        // correct choice after. The focus frame shows where
        // Up/Down review currently sits after answering.
        bool filled = app->quiz_answered ? is_correct : selected;
        int32_t clip_top = y < 8 ? 8 : y;
        int32_t clip_bottom = y + block_h[pos] > 56 ? 56 : y + block_h[pos];
        if(filled) {
            if(clip_top == y && clip_bottom == y + block_h[pos]) {
                canvas_draw_rbox(canvas, 1, y, 120, block_h[pos], 2);
            } else {
                canvas_draw_box(canvas, 1, clip_top, 120, clip_bottom - clip_top);
            }
            canvas_set_color(canvas, ColorWhite);
        } else if(app->quiz_answered && picked && !is_correct) {
            canvas_draw_rframe(canvas, 1, clip_top, 120, clip_bottom - clip_top, 2);
            if(clip_bottom - clip_top > 4) {
                canvas_draw_rframe(canvas, 2, clip_top + 1, 118, clip_bottom - clip_top - 2, 2);
            }
        } else if(app->quiz_answered && selected && !is_correct) {
            canvas_draw_rframe(canvas, 1, clip_top, 120, clip_bottom - clip_top, 2);
        }
        // Letter badge: inverted 9x9 square so A/B/C pops either
        // way. Drawn only when fully inside the viewport.
        int32_t badge_y = y + (block_h[pos] - 9) / 2;
        if(badge_y >= 8 && badge_y + 9 <= 56) {
            if(filled) {
                canvas_draw_rbox(canvas, 2, badge_y, 9, 9, 1);
                canvas_set_color(canvas, ColorBlack);
            } else {
                canvas_set_color(canvas, ColorBlack);
                canvas_draw_rbox(canvas, 2, badge_y, 9, 9, 1);
                canvas_set_color(canvas, ColorWhite);
            }
            char letter[2] = {(char)('A' + pos), '\0'};
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(canvas, 6, badge_y + 4, AlignCenter, AlignCenter, letter);
            canvas_set_color(canvas, filled ? ColorWhite : ColorBlack);
            canvas_set_font(canvas, layout->font);
        }
        // Choice text, line by line, skipping lines outside the
        // viewport so nothing draws over header or footer.
        int32_t text_h = (c_wrap[pos].count - 1) * layout->leading + font_height_of(layout->font);
        int32_t first_baseline =
            y + (block_h[pos] - text_h + 1) / 2 + font_height_of(layout->font) - 1;
        for(uint8_t line = 0; line < c_wrap[pos].count; line++) {
            int32_t baseline = first_baseline + line * layout->leading;
            if(baseline - font_height_of(layout->font) < 7 || baseline > 55) continue;
            canvas_draw_str(canvas, 14, baseline, c_wrap[pos].lines[line]);
        }
        // Check on the right answer, X on a wrong pick.
        int32_t mark_y = y + block_h[pos] / 2;
        if(mark_y >= 11 && mark_y <= 52) {
            if(app->quiz_answered && is_correct) {
                for(int32_t o = 0; o < 2; o++) {
                    canvas_draw_line(canvas, 114, mark_y + o, 117, mark_y + 3 + o);
                    canvas_draw_line(canvas, 117, mark_y + 3 + o, 120, mark_y - 3 + o);
                }
            } else if(app->quiz_answered && picked && !is_correct) {
                for(int32_t o = 0; o < 2; o++) {
                    canvas_draw_line(canvas, 115 + o, mark_y - 3, 120 + o, mark_y + 3);
                    canvas_draw_line(canvas, 120 + o, mark_y - 3, 115 + o, mark_y + 3);
                }
            }
        }
        canvas_set_color(canvas, ColorBlack);
    }

    // Scrollbar when the list is taller than the viewport.
    if(total_h > 48) {
        canvas_draw_line(canvas, 125, 8, 125, 55);
        int32_t thumb_h = (48 * 48) / total_h;
        if(thumb_h < 8) thumb_h = 8;
        int32_t thumb_y = 8 + (offset * (48 - thumb_h)) / (total_h - 48);
        canvas_draw_rbox(canvas, 124, thumb_y, 3, thumb_h, 1);
    }

    // Footer hints.
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 3, 63, "Back: question");
    canvas_draw_str_aligned(
        canvas,
        125,
        63,
        AlignRight,
        AlignBottom,
        app->quiz_answered ? "OK: next >" : "OK: lock in");
}

// One sparkle star: plus shape with diagonal ticks.
static void draw_sparkle(Canvas* canvas, int32_t cx, int32_t cy, int32_t r) {
    canvas_draw_line(canvas, cx - r, cy, cx + r, cy);
    canvas_draw_line(canvas, cx, cy - r, cx, cy + r);
    if(r > 2) {
        canvas_draw_dot(canvas, cx - r + 1, cy - r + 1);
        canvas_draw_dot(canvas, cx + r - 1, cy - r + 1);
        canvas_draw_dot(canvas, cx - r + 1, cy + r - 1);
        canvas_draw_dot(canvas, cx + r - 1, cy + r - 1);
    }
}

// CORRECT animation (~1 s): the drone flies a happy loop-the-
// loop with fast props and sparkle bursts, CORRECT! up top,
// streak (from x2) and score along the bottom.
static void __attribute__((noinline))
draw_quiz_correct_anim(Canvas* canvas, AppState* app, uint8_t frame) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 63, 10, AlignCenter, AlignBottom, "CORRECT!");
    canvas_draw_str_aligned(canvas, 64, 10, AlignCenter, AlignBottom, "CORRECT!");

    // Sparkles twinkle around the flight path.
    static const int8_t sparkles[8][2] = {
        {14, 22}, {34, 15}, {64, 16}, {94, 15}, {114, 22}, {20, 44}, {108, 44}, {64, 52}};
    for(uint8_t i = 0; i < 8; i++) {
        if((frame + i) % 3 == 0) continue; // twinkle: each star rests a frame
        draw_sparkle(canvas, sparkles[i][0], sparkles[i][1], (frame + i) % 3 == 1 ? 3 : 2);
    }

    // Loop-the-loop: the drone circles its hover point.
    static const int8_t loop_x[8] = {0, 11, 16, 11, 0, -11, -16, -11};
    static const int8_t loop_y[8] = {0, -6, -9, -6, 0, 6, 9, 6};
    uint8_t phase = frame % 8;
    draw_drone(canvas, 64 + loop_x[phase], 33 + loop_y[phase], frame * 2, true);

    // Footer: score, streak celebration, skip hint. Compact
    // segments, measured in FontSecondary so the three can
    // never collide at worst-case values: "60/60" ends at
    // x=35, centered "Streak x60!" spans 39..89, "OK>" starts
    // at 107. ("Score 60/60" + streak + "OK: next >" all
    // overlapped each other.)
    canvas_set_font(canvas, FontSecondary);
    char left[16];
    snprintf(left, sizeof(left), "%u/%u", app->quiz_score, app->quiz_total);
    canvas_draw_str(canvas, 3, 63, left);
    if(app->quiz_streak >= 2) {
        char streak[16];
        snprintf(streak, sizeof(streak), "Streak x%u!", app->quiz_streak);
        canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, streak);
    }
    canvas_draw_str_aligned(canvas, 125, 63, AlignRight, AlignBottom, "OK>");
}

// WRONG animation (~1.4 s): the drone droops and sinks with a
// wobble under a rain cloud, props turning slowly, and the
// correct answer written out big underneath so it can be read
// before moving on.
static void __attribute__((noinline))
draw_quiz_wrong_anim(Canvas* canvas, AppState* app, uint8_t frame) {
    // Header bar: WRONG + progress.
    canvas_draw_box(canvas, 0, 0, 128, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 4, 8, "WRONG");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 124, 8, AlignRight, AlignBottom, "correct answer:");
    canvas_set_color(canvas, ColorBlack);

    // Sad little drone: sinks a few px, wobbles side to side,
    // props at a third of their usual speed.
    int32_t sink = frame < 10 ? frame / 2 : 5;
    int32_t wobble = (frame / 2) % 2 ? 1 : -1;
    draw_drone(canvas, 34 + wobble, 21 + sink, frame / 3, false);

    // Rain cloud over on the right, drops falling.
    draw_cloud(canvas, 92, 17);
    for(uint8_t i = 0; i < 4; i++) {
        int32_t drop_x = 94 + i * 5;
        int32_t drop_y = 23 + ((frame * 2 + i * 3) % 7);
        canvas_draw_line(canvas, drop_x, drop_y, drop_x - 1, drop_y + 2);
    }

    // The correct answer in full, as big as it fits in
    // y 32..63: big font up to 2 lines, else small font
    // (double-struck) at the roomiest leading that shows
    // every line. The longest answer in the deck wraps to
    // 4 small-font lines here, which fits - nothing is cut.
    const char* answer = cards[app->quiz_q[app->quiz_idx]].answer;
    Wrapped* wrapped = &app->quiz_q_wrap; // heap buffer (v1.4)
    canvas_set_font(canvas, FontPrimary);
    wrap_text(canvas, answer, 122, WRAP_MAX_LINES, wrapped);
    uint8_t leading = 11;
    if(wrapped->count > 2) {
        canvas_set_font(canvas, FontSecondary);
        wrap_text(canvas, answer, 121, WRAP_MAX_LINES, wrapped);
        leading = wrapped->count <= 4 ? 8 : 6;
    }
    uint8_t font_h = leading == 11 ? 8 : 6;
    int32_t text_h = (wrapped->count - 1) * leading + font_h;
    int32_t first_baseline = 32 + (32 - text_h) / 2 + font_h - 1;
    draw_wrapped_window(canvas, wrapped, 0, wrapped->count, 3, first_baseline, leading, false);
    if(leading != 11) { // double strike = bold small text
        draw_wrapped_window(canvas, wrapped, 0, wrapped->count, 4, first_baseline, leading, false);
    }
}

// Quiz screen dispatcher: verdict animation while it plays,
// otherwise the question or answers page.
static void draw_quiz(Canvas* canvas, AppState* app) {
    if(app->quiz_answered && app->feedback_frames > 0) {
        uint8_t frame = quiz_anim_total(app) - app->feedback_frames;
        if(app->feedback == 1) {
            draw_quiz_correct_anim(canvas, app, frame);
        } else {
            draw_quiz_wrong_anim(canvas, app, frame);
        }
    } else if(app->quiz_show_answers) {
        draw_quiz_answers(canvas, app);
    } else {
        draw_quiz_question(canvas, app);
    }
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
    canvas_draw_str_aligned(
        canvas, 63, app->quiz_is_practice ? 24 : 40, AlignCenter, AlignBottom, line);
    canvas_draw_str_aligned(
        canvas, 64, app->quiz_is_practice ? 24 : 40, AlignCenter, AlignBottom, line);

    canvas_set_font(canvas, FontSecondary);
    if(app->quiz_is_practice) {
        // Compact so the centered line fits: worst case
        // "59:59  Best 60/60  Miss 60" is 119 px. The old
        // "Time ... Missed ..." wording was 152 px and was
        // clipped off both edges of the screen.
        char clock[8];
        format_clock(clock, sizeof(clock), app->quiz_elapsed_sec);
        snprintf(
            line,
            sizeof(line),
            "%s  Best %u/%u  Miss %u",
            clock,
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
        // "Missed -> Review" at x=72 ran off the right edge
        // (72 + 73 px); the missed count is in the line above.
        snprintf(line, sizeof(line), "-> Review");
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
        draw_quiz(canvas, app); // includes the verdict animation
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

// Keep the highlighted menu row inside the 4-row scroll window
// (v1.5 big menu), scrolling only as far as needed.
static void menu_scroll_follow(AppState* app) {
    if(app->menu_sel < app->menu_scroll) {
        app->menu_scroll = app->menu_sel;
    } else if(app->menu_sel >= app->menu_scroll + MENU_VISIBLE_ROWS) {
        app->menu_scroll = app->menu_sel - MENU_VISIBLE_ROWS + 1;
    }
}

// Start the deck chosen in the menu. Returns false if deck is empty.
static bool menu_start(AppState* app) {
    switch(app->menu_sel) {
    case 0:
        deck_build(app, app->difficulty_sel, false, false);
        break; // Study
    case 1:
        deck_build(app, app->difficulty_sel, false, true);
        break; // Shuffle
    case 2:
        return quiz_start(app); // Quiz (sets its own screen)
    case 3:
        return practice_start(app); // Practice Test (60 questions)
    case 4: // Difficulty row: OK cycles the level
        app->difficulty_sel = (app->difficulty_sel + 1) % 4;
        return false;
    case 5:
        deck_build(app, 0, true, false);
        break; // Review Missed
    case 6: // Reset Progress (missed marks and best scores)
        memset(app->missed, 0, sizeof(app->missed));
        app->quiz_best = 0;
        app->practice_best = 0;
        progress_save(app);
        return false;
    default:
        return false;
    }
    if(app->deck_len == 0) return false;
    app->screen = ScreenCard;
    return true;
}

static void card_next(AppState* app) {
    if(app->deck_len == 0) return;
    app->pos = (app->pos + 1) % app->deck_len; // wrap to first card
    app->show_answer = false;
    app->card_scroll = 0;
    app->card_lines = 0;
}

static void card_prev(AppState* app) {
    if(app->deck_len == 0) return;
    app->pos = (app->pos + app->deck_len - 1) % app->deck_len; // wrap to last
    app->show_answer = false;
    app->card_scroll = 0;
    app->card_lines = 0;
}

// Self-grade the current card and move on (v1.5: hold Up/Down
// always, short Up/Down when the card fits one screen).
static void card_grade(AppState* app, bool know) {
    if(app->deck_len == 0) return;
    app->missed[app->order[app->pos]] = !know;
    progress_save(app);
    card_next(app);
    app->feedback = know ? 1 : 2;
    app->feedback_frames = FEEDBACK_FRAMES;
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
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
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
        if(event.type != InputTypeShort && event.type != InputTypeRepeat &&
           event.type != InputTypeLong)
            continue;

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
                menu_scroll_follow(app);
            } else if(event.key == InputKeyDown) {
                app->menu_sel = (app->menu_sel + 1) % MENU_COUNT;
                menu_scroll_follow(app);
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
            if(app->quiz_answered && app->feedback_frames > 0) {
                // Verdict animation playing: any button skips it.
                // OK moves straight to the next question - for a
                // wrong answer only once the correct answer has
                // been on screen a few frames; an earlier press
                // (or any other button) skips to the answers
                // review page, correct choice highlighted.
                if(event.type == InputTypeShort) {
                    uint8_t anim_frame = quiz_anim_total(app) - app->feedback_frames;
                    app->feedback_frames = 0;
                    if(event.key == InputKeyOk &&
                       (app->feedback == 1 || anim_frame >= WRONG_MIN_FRAMES)) {
                        quiz_next(app);
                    }
                }
            } else if(!app->quiz_show_answers) {
                // Question page: OK/Right to the answers page,
                // Up/Down scrolls a long question, Back quits
                // the quiz (as before v1.5).
                if((event.key == InputKeyOk || event.key == InputKeyRight) &&
                   event.type == InputTypeShort) {
                    app->quiz_show_answers = true;
                } else if(event.key == InputKeyUp && event.type == InputTypeShort) {
                    if(app->quiz_q_scroll > 0) app->quiz_q_scroll--;
                } else if(event.key == InputKeyDown && event.type == InputTypeShort) {
                    if(app->quiz_q_lines > 4 && app->quiz_q_scroll < app->quiz_q_lines - 4) {
                        app->quiz_q_scroll++;
                    }
                } else if(event.key == InputKeyBack) {
                    app->screen = ScreenMenu; // quit (best score only counts finished)
                    app->feedback_frames = 0;
                }
            } else {
                // Answers page: pick and lock in; Back re-reads
                // the question, selection and verdict kept.
                if(event.key == InputKeyUp) {
                    // Pick a choice, or move the review focus
                    // after answering (list scrolls it into view).
                    app->quiz_sel = (app->quiz_sel + 2) % 3; // wrap to bottom choice
                } else if(event.key == InputKeyDown) {
                    app->quiz_sel = (app->quiz_sel + 1) % 3; // wrap to top choice
                } else if(event.key == InputKeyOk && event.type == InputTypeShort) {
                    if(!app->quiz_answered) {
                        quiz_answer(app); // lock it in: animation + vibration
                    } else {
                        quiz_next(app); // verdict seen: move on
                    }
                } else if(event.key == InputKeyBack) {
                    app->quiz_show_answers = false; // back to the question page
                }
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
            if(event.key == InputKeyLeft && event.type != InputTypeLong) {
                card_prev(app);
            } else if(event.key == InputKeyRight && event.type != InputTypeLong) {
                card_next(app);
            } else if(event.key == InputKeyOk && event.type == InputTypeShort) {
                app->show_answer = !app->show_answer; // flip card
                app->card_scroll = 0;
                app->card_lines = 0;
                app->flip_frames = FLIP_FRAMES; // play the wipe
            } else if(event.key == InputKeyUp && event.type == InputTypeLong) {
                card_grade(app, true); // hold Up = Know, always
            } else if(event.key == InputKeyDown && event.type == InputTypeLong) {
                card_grade(app, false); // hold Down = Miss, always
            } else if(event.key == InputKeyUp && event.type == InputTypeShort) {
                if(app->card_lines > CARD_VISIBLE_LINES) {
                    if(app->card_scroll > 0) app->card_scroll--; // scroll up
                } else if(app->card_lines > 0) {
                    card_grade(app, true); // fits one screen: short Up = Know
                }
            } else if(event.key == InputKeyDown && event.type == InputTypeShort) {
                if(app->card_lines > CARD_VISIBLE_LINES) {
                    if(app->card_scroll < app->card_lines - CARD_VISIBLE_LINES) {
                        app->card_scroll++; // scroll down
                    }
                } else if(app->card_lines > 0) {
                    card_grade(app, false); // fits one screen: short Down = Miss
                }
            } else if(event.key == InputKeyBack && event.type == InputTypeShort) {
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
    furi_record_close(RECORD_NOTIFICATION);
    view_port_free(view_port);
    furi_message_queue_free(queue);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
