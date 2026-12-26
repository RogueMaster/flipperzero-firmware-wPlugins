#include "playlist_draw.h"
#include "ink/ink.h"

#include <stdio.h>

static void draw_overview(Canvas* canvas, const PlaylistScreen* screen) {
    char text[24];

    if(screen->total <= 0) {
        ink_header(canvas, screen->playlist, NULL);
        ink_verdict(
            canvas,
            InkGlyphCross,
            "Nothing to send",
            screen->total < 0 ? "Can't open the playlist" : "No files in the playlist",
            NULL);
        ink_keys(canvas, "Exit", NULL, NULL);
        return;
    }

    snprintf(text, sizeof(text), "%ld file%s", (long)screen->total, screen->total == 1 ? "" : "s");
    ink_header(canvas, screen->playlist, text);

    // Styled like a row of the stock settings list
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 5, 35, "Repeat");
    if(screen->repetitions <= 0) {
        snprintf(text, sizeof(text), "Forever");
    } else if(screen->repetitions == 1) {
        snprintf(text, sizeof(text), "Once");
    } else {
        snprintf(text, sizeof(text), "%ld times", (long)screen->repetitions);
    }
    canvas_draw_str_aligned(canvas, 88, 35, AlignCenter, AlignBottom, text);
    if(screen->repetitions > 0) canvas_draw_str(canvas, 55, 35, "<");
    canvas_draw_str(canvas, 117, 35, ">");
    ink_focus(canvas, 0, 24, INK_W, 15);

    ink_keys(canvas, NULL, "Start", NULL);
}

static void draw_sending(Canvas* canvas, const PlaylistScreen* screen) {
    char text[32];

    snprintf(text, sizeof(text), "%ld/%ld", (long)screen->current, (long)screen->total);
    ink_header(canvas, screen->paused ? "Paused" : "Sending", text);

    canvas_set_font(canvas, FontPrimary);
    ink_str_fit(canvas, 2, 26, screen->file, screen->file_failed ? INK_W - 16 : INK_W - 4);
    if(screen->file_failed) ink_glyph(canvas, INK_W - 11, 18, InkGlyphCross);

    ink_gauge(canvas, 2, 30, INK_W - 4, (float)screen->current / (float)screen->total, -1.f);

    canvas_set_font(canvas, FontSecondary);
    if(screen->repetitions != 1) {
        if(screen->repetitions <= 0) {
            snprintf(text, sizeof(text), "Round %ld", (long)screen->round);
        } else {
            snprintf(
                text,
                sizeof(text),
                "Round %ld of %ld",
                (long)screen->round,
                (long)screen->repetitions);
        }
        canvas_draw_str(canvas, 2, 48, text);
    }
    if(screen->failed) {
        snprintf(text, sizeof(text), "%ld failed", (long)screen->failed);
        canvas_draw_str_aligned(canvas, INK_W - 2, 48, AlignRight, AlignBottom, text);
    }

    ink_keys(canvas, "Prev", screen->paused ? "Send" : "Pause", "Next");
}

static void draw_result(Canvas* canvas, const PlaylistScreen* screen) {
    char counts[32];

    if(screen->failed) {
        snprintf(
            counts,
            sizeof(counts),
            "%ld sent, %ld failed",
            (long)screen->sent,
            (long)screen->failed);
    } else {
        snprintf(counts, sizeof(counts), "%ld sent", (long)screen->sent);
    }
    ink_header(canvas, screen->playlist, NULL);
    if(screen->unsaved_file[0]) {
        ink_verdict(canvas, InkGlyphCross, "Code not saved", counts, screen->unsaved_file);
    } else if(screen->incomplete) {
        ink_verdict(canvas, InkGlyphCross, "Stopped early", counts, "Can't read the playlist");
    } else if(screen->failed) {
        ink_verdict(canvas, InkGlyphCross, "Not all sent", counts, screen->failed_file);
    } else {
        ink_verdict(canvas, InkGlyphCheck, "Done", counts, NULL);
    }
    ink_keys(canvas, "Back", "Again", NULL);
}

void playlist_draw(Canvas* canvas, const PlaylistScreen* screen) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    switch(screen->state) {
    case PlaylistStateOverview:
        draw_overview(canvas, screen);
        break;
    case PlaylistStateSending:
        draw_sending(canvas, screen);
        break;
    case PlaylistStateResult:
        draw_result(canvas, screen);
        break;
    case PlaylistStateNone: // choosing or loading the playlist
        break;
    }
}
