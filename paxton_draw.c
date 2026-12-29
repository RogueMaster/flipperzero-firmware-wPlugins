#include "paxton_draw.h"

#include <stdio.h>

#define PAGES_GOOD (6) // in one round

#define TICKS(seconds) ((seconds) * 1000 / PAXTON_TICK_MS)
#define NOTHING_AFTER  TICKS(10)
// A fob that lies well always gets further in this time. The first rounds bring few pages from any
// fob, so a hint that comes sooner would be wrong.
#define HINT_AFTER     TICKS(2) // less than ROUNDS_GONE, or it would never come

#define TEXT_X (46)
#define TEXT_W (INK_W - TEXT_X - 2)

// The fob in hand, with a cell for each page of its memory. The cells fill as pages are read, so
// the picture is the progress bar.
static void draw_fob_picture(Canvas* canvas, int32_t x, int32_t y, const PaxtonFob* fob) {
    canvas_draw_circle(canvas, x + 15, y + 5, 5);
    canvas_draw_circle(canvas, x + 15, y + 5, 2);
    canvas_draw_rframe(canvas, x, y + 11, 31, 35, 6);

    for(int32_t page = 0; page < PAXTON_PAGES; page++) {
        const int32_t cell_x = x + 4 + page / 4 * 12;
        const int32_t cell_y = y + 16 + page % 4 * 7;
        if(paxton_fob_knows(fob, page)) {
            canvas_draw_box(canvas, cell_x, cell_y, 11, 5);
        } else {
            canvas_draw_frame(canvas, cell_x, cell_y, 11, 5);
        }
    }
}

static void draw_read(Canvas* canvas, const PaxtonScreen* screen) {
    ink_header(canvas, "Read", "Net2, Switch2");
    draw_fob_picture(canvas, 6, 16, &screen->fob);

    if(!screen->heard) {
        if(screen->waited < NOTHING_AFTER) {
            ink_verdict_text(
                canvas, TEXT_X, TEXT_W, "Hold the fob", "flat on the back", "of the Flipper");
        } else {
            ink_verdict_text(
                canvas, TEXT_X, TEXT_W, "Nothing read", "Slide or turn it.", "Is it a Paxton?");
        }
        ink_busy(canvas, TEXT_X, 54, TEXT_W, screen->waited);
        return;
    }

    if(screen->waited < HINT_AFTER) {
        ink_verdict_text(canvas, TEXT_X, TEXT_W, "Hold still", "Reading its", "memory");
    } else if(screen->pages < PAGES_GOOD) {
        ink_verdict_text(canvas, TEXT_X, TEXT_W, "Weak signal", "Slide the fob", "a little");
    } else {
        ink_verdict_text(canvas, TEXT_X, TEXT_W, "Part missing", "Slide the fob", "a little");
    }
    ink_gauge(canvas, TEXT_X, 54, TEXT_W, (float)screen->pages / PAXTON_PAGES, -1.f);
}

static void draw_keys(Canvas* canvas, const PaxtonKeys* keys) {
    ink_keys(canvas, keys->left, keys->ok, keys->right);
}

static void page_text(const PaxtonFob* fob, uint8_t page, char* text, size_t size) {
    if(paxton_fob_knows(fob, page)) {
        snprintf(text, size, "%08lX", (unsigned long)fob->page[page]);
    } else {
        snprintf(text, size, "not read");
    }
}

static void draw_fob(Canvas* canvas, const PaxtonScreen* screen) {
    char text[16];
    // Pages are worth a word only when some are missing
    const uint8_t pages = paxton_fob_page_count(&screen->fob);
    snprintf(text, sizeof(text), "%u/%u", pages, PAXTON_PAGES);
    ink_header(canvas, screen->info.title, pages < PAXTON_PAGES ? text : NULL);
    ink_reading(canvas, 31, screen->info.number, NULL);

    page_text(&screen->fob, 0, text, sizeof(text));
    ink_fact(canvas, 2, 40, INK_W - 4, "UID", text);

    if(screen->info.has_em4100) {
        snprintf(text, sizeof(text), "%010lX", (unsigned long)screen->info.em4100);
        ink_fact(canvas, 2, 49, INK_W - 4, "As EM4100", text);
    }
    draw_keys(canvas, &screen->keys);
}

static void draw_memory(Canvas* canvas, const PaxtonScreen* screen) {
    static const char* const name[PAXTON_PAGES] = {
        "0 UID",
        "1 Password",
        "2 Key",
        "3 Settings",
        "4 Data",
        "5 Data",
        "6 Data",
        "7 Data",
    };

    ink_header(canvas, "Fob memory", screen->info.number);
    for(uint8_t slot = 0; slot < INK_ROWS; slot++) {
        const uint8_t page = screen->list.offset + slot;
        char value[12];
        page_text(&screen->fob, page, value, sizeof(value));
        ink_row(
            canvas,
            slot,
            page == screen->list.selected,
            paxton_fob_knows(&screen->fob, page) ? InkGlyphNone : InkGlyphUnknown,
            name[page],
            value,
            true);
    }
    ink_scrollbar(canvas, &screen->list, PAXTON_PAGES, INK_ROWS);
}

static void draw_message(Canvas* canvas, const PaxtonScreen* screen) {
    // A line has room for about 100 pixels
    static const struct {
        const char* header;
        InkGlyph glyph;
        const char* title;
        const char* line1;
        const char* line2;
    } text[] = {
        [PaxtonMessageTalksFirst] =
            {"Read", InkGlyphCross, "Not a Paxton fob", "Read this tag with", "the 125 kHz app"},
        [PaxtonMessageNoMemory] =
            {"Read", InkGlyphCross, "Not enough memory", "Restart the Flipper", "and try again"},
        [PaxtonMessageNoNumber] =
            {"Fob",
             InkGlyphUnknown,
             "No number found",
             "Its pages are in More,",
             "under Fob Memory"},
        [PaxtonMessageSaved] = {"Save", InkGlyphCheck, "Fob saved", "Find it in Saved", NULL},
        [PaxtonMessageExported] =
            {"Export",
             InkGlyphCheck,
             "Number exported",
             "To the 125 kHz app.",
             "Needs EM4100 reader"},
        [PaxtonMessageExportedBefore] =
            {"Export", InkGlyphCheck, "Already exported", "It is in Saved, in", "the 125 kHz app"},
    };

    const size_t i = screen->message;
    ink_header(canvas, text[i].header, NULL);
    ink_verdict(canvas, text[i].glyph, text[i].title, text[i].line1, text[i].line2);
    draw_keys(canvas, &screen->keys);
}

void paxton_draw(Canvas* canvas, const PaxtonScreen* screen) {
    switch(screen->kind) {
    case PaxtonScreenRead:
        draw_read(canvas, screen);
        break;
    case PaxtonScreenFob:
        draw_fob(canvas, screen);
        break;
    case PaxtonScreenMemory:
        draw_memory(canvas, screen);
        break;
    case PaxtonScreenMessage:
        draw_message(canvas, screen);
        break;
    }
}
