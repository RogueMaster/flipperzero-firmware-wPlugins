#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    HamType,
    HamRead,
    HamMove,
    HamEdit
} HamEpisode;
/* HamBreakJoin: one long line. HamBreakKeep: every line break is Enter (one blank line at most).
 * HamBreakParagraphs: blank lines are Enter twice; single breaks (hard-wrapped lines) become spaces. */
typedef enum {
    HamBreakJoin,
    HamBreakKeep,
    HamBreakParagraphs
} HamBreaks;
/* How the host accepts a typed hex code point: Windows Alt and keypad plus (needs the
 * EnableHexNumpad registry value), Linux Ctrl+Shift+U, macOS Option with the Unicode Hex Input
 * keyboard. */
typedef enum {
    HamUnicodeOff,
    HamUnicodeWindows,
    HamUnicodeLinux,
    HamUnicodeMac
} HamUnicode;
#define HAM_BURST_MAX  512
#define HAM_RECENT_MAX 5
typedef enum {
    HamNone,
    HamKeyDown,
    HamKeyUp,
    HamMouseMove,
    HamClickDown,
    HamClickUp
} HamEventKind;
typedef struct {
    HamEventKind kind;
    /* '\b' is backspace and '\n' is Enter. Printable ASCII, or a BMP code point (>= 0xA1) when
     * profile.unicode_input is on; the platform types those through the host's Unicode input. */
    uint32_t character;
    int8_t dx, dy;
} HamEvent;
typedef struct {
    /* duration_seconds == 0 means no time limit. */
    unsigned activity, radius, duration_seconds, wpm_min, wpm_max, click_percent;
    unsigned line_breaks; /* HamBreaks: how the text file's line breaks are typed. */
    unsigned allow_clicks; /* 0 (default): never click, so the text field keeps focus and caret. */
    unsigned unicode_input; /* HamUnicode: 0 (default) skips non-ASCII text such as Japanese. */
    uint32_t seed; /* 0: device chooses a fresh random seed. */
} HamProfile;
/* Streams the typed text one raw byte at a time, so the whole file never has to fit in RAM.
 * next returns the next byte, or -1 at the end of the text; rewind restarts from the beginning. */
typedef struct {
    int (*next)(void* context);
    void (*rewind)(void* context);
    void* context;
} HamTextSource;
typedef struct {
    const char* text;
    size_t length, position;
} HamMemoryText;
typedef struct {
    HamProfile profile;
    uint32_t random, due, last_tick, move_start, move_duration, read_start;
    uint64_t elapsed;
    HamEpisode episode;
    bool running, complete, key_down, click_down, known_text, read_move, correcting;
    bool text_failed, prev_space, click_pending;
    uint8_t nl_run, extra_nl; /* Line breaks since the last visible character; Enter still owed. */
    unsigned wpm, count, index, recent_count, hesitations, words;
    uint32_t burst[HAM_BURST_MAX], recent[HAM_RECENT_MAX], held;
    HamTextSource source;
    HamMemoryText memory;
    uint8_t utf[4], utf_length, utf_left;
    float x, y, p0x, p0y, p1x, p1y, p2x, p2y, p3x, p3y, final_x, final_y;
    unsigned move_stage, correction_stage, moves_remaining;
    uint32_t next_key;
    uint32_t typed, moves, clicks, episodes;
} HamEngine;

HamProfile ham_defaults(void);
void ham_init(HamEngine* e, HamProfile profile, const char* text, uint32_t seed);
void ham_init_source(HamEngine* e, HamProfile profile, HamTextSource source, uint32_t seed);
/* Call after the source switches to different text. */
void ham_text_changed(HamEngine* e);
void ham_start(HamEngine* e, uint32_t now);
void ham_pause(HamEngine* e);
void ham_activity(HamEngine* e, unsigned activity, uint32_t now);
unsigned ham_duration_step(unsigned seconds, int direction);
/* Clicks are limited to HAM_CLICK_ZONE counts (or 8% of the radius, if smaller) from the start. */
#define HAM_CLICK_ZONE 40.0f
bool ham_click_allowed(const HamEngine* e);
HamEvent ham_tick(HamEngine* e, uint32_t now);
const char* ham_episode_name(const HamEngine* e);
