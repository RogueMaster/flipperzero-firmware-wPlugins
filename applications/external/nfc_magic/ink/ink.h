// A guard, not #pragma once: a PC preview includes the app's copy and the repo's own
#ifndef FLIPPER_INK_H
#define FLIPPER_INK_H

// Ink - https://github.com/DarkFlippers/flipper-ink
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 mishamyte. The full license is at the end of ink.c
//
// The screens the stock modules don't have, for 128x64 apps that draw their own. Keep Submenu,
// VariableItemList, DialogEx and the inputs for everything they already do.
// Stateless draw calls on a Canvas, so they work the same in a View and in a bare ViewPort.
//
// OK picks and runs. Right agrees to a risk. Left or Back gets you out.
// Your own rows: see ink_focus(). In your own drawing keep solid black for keys and the focused row.
// State is a glyph: check, cross or question mark.
//
// Set the color to black before calls below the header. Calls may change the font, so set yours
// before drawing your own text. NULL text draws nothing.
//
// Don't edit this copy inside an app: updates replace it. Coding agents: read AGENTS.md in the repo
// above before adding or changing a screen.

#include <gui/canvas.h>
#include <input/input.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INK_VERSION   "1.2.0"
#define INK_W         (128)
#define INK_H         (64)
#define INK_RULE_Y    (13) // under the header
#define INK_BODY_Y    (15)
#define INK_ROW_H     (12) // four rows fit under a header, three above the keys
#define INK_ROWS      (4)
#define INK_ROWS_KEYS (3)
#define INK_KEYS_Y    (52)
#define INK_HOLD_MS   (1200)

typedef enum {
    InkGlyphNone,
    InkGlyphCheck, // yes
    InkGlyphCross, // no
    InkGlyphUnknown, // not known yet
    InkGlyphFile,
    InkGlyphFolder,
    InkGlyphLock,
} InkGlyph;

typedef struct {
    uint8_t pin; // number printed on the case, 1..18
    const char* to; // what it connects to on the module
    bool optional; // drawn checkered
} InkWire;

typedef struct {
    uint16_t selected;
    uint16_t offset;
} InkList;

typedef struct {
    uint32_t since;
    bool down;
} InkHold;

/** Draw str in the current font, ended with ".." when wider than width. The fonts are ASCII only. */
void ink_str_fit(Canvas* canvas, int32_t x, int32_t y, const char* str, int32_t width);

/** Title over a rule, with a short fact at the right. info may be NULL. */
void ink_header(Canvas* canvas, const char* title, const char* info);

/** The same, with arrows that say Up and Down change info. */
void ink_header_adjust(Canvas* canvas, const char* title, const char* info);

/** The header of a screen where Right opens a related page: tab names it. Not for a risky action,
 *  which belongs in ink_keys. NULL tab draws a plain header. */
void ink_header_tab(Canvas* canvas, const char* title, const char* tab);

/** One line under a rule, in place of the keys: a status or a count. Leaves INK_ROWS_KEYS rows. */
void ink_footer(Canvas* canvas, const char* text);

/** Bottom row, drawn like the stock buttons. NULL leaves a key out. A risky action goes on right,
 *  with left as the way out and nothing on ok. */
void ink_keys(Canvas* canvas, const char* left, const char* ok, const char* right);

/** Bottom row for a big loss: Cancel on Left, and Right held until the bar is full. progress 0..1. */
void ink_keys_hold(Canvas* canvas, const char* action, float progress);

/** The same bar for the key you pass, which must be the one your input handler checks: InputKeyRight,
 *  InputKeyOk, InputKeyUp or InputKeyDown. Hold OK when it already runs that action and the question
 *  only warns, like a write that will leave a part out. What deletes, wipes or can't be undone stays on
 *  Right. Left and Back stay the way out: they, and any other value, draw no mark. */
void ink_keys_hold_on(Canvas* canvas, InputKey key, const char* action, float progress);

/** Call on the held key's InputTypePress and InputTypeRelease. now_ms is furi_get_tick(). */
void ink_hold_set(InkHold* hold, bool down, uint32_t now_ms);

/** Progress for ink_keys_hold and ink_keys_hold_on; once it reaches 1, call ink_hold_set(hold, false, 0) first
 *  and act after that. Reset it the same way whenever the screen opens or closes. */
float ink_hold_progress(const InkHold* hold, uint32_t now_ms);

/** Move the selection by delta with wrap-around. Call with 0 after the list
 *  changes and before reading rows. */
void ink_list_move(InkList* list, int32_t delta, uint16_t count, uint8_t rows);

/** One dense row; slot is its place on screen. For logs and results: menus stay on Submenu.
 *  scrollbar leaves room for one: pass count > rows, and draw it with ink_scrollbar. */
void ink_row(
    Canvas* canvas,
    uint8_t slot,
    bool selected,
    InkGlyph glyph,
    const char* label,
    const char* value,
    bool scrollbar);

/** Mark a row of your own as focused by inverting it, so its text and pictures turn white. Any size
 *  from 3x3. Draw the row first, in black on a blank background, then call this once: a second call
 *  undoes it. */
void ink_focus(Canvas* canvas, int32_t x, int32_t y, int32_t width, int32_t height);

/** Scrollbar for rows; draws nothing when all fit. */
void ink_scrollbar(Canvas* canvas, const InkList* list, uint16_t count, uint8_t rows);

/** Quiet label at the left of width, value at its right. */
void ink_fact(
    Canvas* canvas,
    int32_t x,
    int32_t base,
    int32_t width,
    const char* label,
    const char* value);

/** The one number the screen is about. value takes digits and . : - + only, and
 *  about 9 of them with a unit; a longer one is drawn in a smaller font. */
void ink_reading(Canvas* canvas, int32_t base, const char* value, const char* unit);

/** Level bar, 7 px high. level and mark are 0..1. mark is a threshold tick that needs 4 px above
 *  the bar, or below 0 for none. */
void ink_gauge(Canvas* canvas, int32_t x, int32_t y, int32_t width, float level, float mark);

/** Moving bar for work of unknown length. phase is a plain counter: add 1 on a timer,
 *  about 10 times a second. */
void ink_busy(Canvas* canvas, int32_t x, int32_t y, int32_t width, uint32_t phase);

/** Outcome badge (none for InkGlyphNone), verdict, then up to two lines of what it means or what to do next. */
void ink_verdict(
    Canvas* canvas,
    InkGlyph glyph,
    const char* title,
    const char* line1,
    const char* line2);

/** The text of ink_verdict alone, at x and at most width wide. For a picture or an animation of your
 *  own beside it. The height is fixed: baselines at y 26, 37 and 47. */
void ink_verdict_text(
    Canvas* canvas,
    int32_t x,
    int32_t width,
    const char* title,
    const char* line1,
    const char* line2);

/** A small mark and its label: one check of several. @return x after it */
int32_t ink_check(Canvas* canvas, int32_t x, int32_t base, InkGlyph glyph, const char* label);

/** Dim what is drawn and open a panel over it. @return the panel's top y */
int32_t ink_sheet(Canvas* canvas, int32_t width, int32_t height);

/** One wire at a time, and where it sits on the Flipper's header. Leaves the keys row free.
 *  Pass furi_hal_rtc_is_flag_set(FuriHalRtcFlagHandOrient) as flipped. */
void ink_wire(Canvas* canvas, const InkWire* wires, uint8_t count, uint8_t selected, bool flipped);

/** All wires at once by pin number, in two columns: up to eight. Optional ones in brackets. */
void ink_wire_all(Canvas* canvas, const InkWire* wires, uint8_t count);

/** Samples (0..1, oldest first) as a filled trace, newest at the right. Only the last 64 fit. */
void ink_trace(Canvas* canvas, int32_t y, int32_t height, const float* samples, size_t count);

/** A 9x9 mark in the current color, with its top left at x, y. */
void ink_glyph(Canvas* canvas, int32_t x, int32_t y, InkGlyph glyph);

#ifdef __cplusplus
}
#endif

#endif
