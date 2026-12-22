// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the screen calibration's steps, a part of calibration.c. Four steps, each by Left/Right and OK, saved to lcd.conf:
 *   1. the stripe the LCD's scan draws (gray_sync.c) is stopped: the rate
 *   2. it is put on the marks: the phase, counted from the LCD's restart
 *   3. a gray box is hidden on a checkerboard (a true half): the ratio of the
 *      pixel's times to darken and to lighten
 *   4. the brightness, on the Doom logo
 */
static void gray_config_save(Storage* storage, const GrayConfig* config) {
    storage_simply_mkdir(storage, CONFIG_DIR);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, LCD_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char text[96];
        const int n = snprintf(
            text,
            sizeof(text),
            "rate1000=%lu restart_us=%ld rise_us=%d fall_us=%d gamma=%d\n",
            config->rate1000,
            config->restart_us,
            (int)(config->rise * 1000),
            (int)(config->fall * 1000),
            (int)(config->gamma * 100 + 0.5f));
        storage_file_write(f, text, n);
    }
    storage_file_free(f);
}

enum {
    StepStop,
    StepPlace,
    StepHide,
    StepBright,
    StepCount
};

#define BOX_X 44 // the gray box of step 3
#define BOX_Y 24
#define BOX_H 16

// the same on every step: what to do above, the three keys below
static void step_overlay(Canvas* c, void* context) {
    static const char* const words[StepCount][3] = {
        {"1/4 Stop the stripe", "slower", "faster"},
        {"2/4 Put it on the marks", "up", "down"},
        {"3/4 Hide the box", "darker", "lighter"},
    };
    const int step = *(const volatile int*)context;
    canvas_set_color(c, ColorBlack);
    if(step == StepBright) { // (the logo at the left)
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, PANEL_X, 12, "4/4");
        canvas_draw_str(c, PANEL_X, 23, "Brightness");
        canvas_draw_triangle(c, PANEL_X + 4, 36, 7, 4, CanvasDirectionRightToLeft);
        canvas_draw_triangle(c, PANEL_X + 10, 36, 7, 4, CanvasDirectionLeftToRight);
        canvas_draw_str(c, PANEL_X + 18, 40, "tune");
        canvas_draw_str(c, PANEL_X, 54, "OK: save");
        return;
    }
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 1, AlignCenter, AlignTop, words[step][0]);
    canvas_set_font(c, FontSecondary);
    canvas_draw_triangle(c, 5, 59, 7, 4, CanvasDirectionRightToLeft);
    canvas_draw_triangle(c, 122, 59, 7, 4, CanvasDirectionLeftToRight);
    canvas_draw_str(c, 9, 63, words[step][1]);
    canvas_draw_str_aligned(c, 118, 63, AlignRight, AlignBottom, words[step][2]);
    canvas_draw_rbox(c, 53, 53, 22, 11, 2);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str_aligned(c, 64, 62, AlignCenter, AlignBottom, "OK");
    canvas_set_color(c, ColorBlack);
    if(step == StepPlace)
        for(int i = 0; i < 5; i++) { // where the stripe's ends should be
            canvas_draw_line(c, i, 27 + i, i, 36 - i);
            canvas_draw_line(c, 127 - i, 27 + i, 127 - i, 36 - i);
        }
}

// what is under the words, in grays
static void step_picture(uint8_t* frame, const GrayConfig* config, int step, Storage* storage) {
    if(step == StepBright) {
        calibration_picture(frame, config, storage);
        return;
    }
    memset(frame, 0, GRAY_FRAME_SIZE);
    if(step != StepHide) return;
    Tone t = {.scale = 16, .period = config->period};
    GrayConfig even = *config;
    even.gamma = 1; // (a half is a half)
    gray_build_lut(t.lut, &even);
    const int half = (t.lut[31] + t.lut[32]) / 2;
    for(int y = 14; y < 50; y++)
        for(int x = 0; x < 128; x++) {
            const bool box = x >= BOX_X && x < 128 - BOX_X && y >= BOX_Y && y < BOX_Y + BOX_H;
            fz_frame_put(
                frame,
                x,
                y,
                box           ? fz_level(half, 16, bayer4[y & 3][x & 3]) :
                ((x ^ y) & 1) ? config->period :
                                0);
        }
}

bool calibration_run(
    GrayDisplay* display,
    uint8_t* frame,
    GrayConfig* config,
    FuriMessageQueue* input,
    Storage* storage) {
    GrayConfig c = *config;
    int step = StepStop, shown = -1;
    int by = c.restart_us < 0 ? 100 : 8, last = 0, same = 0; // step 1: 0.001 Hz a press
    while(step >= 0 && step < StepCount) {
        if(step != shown) {
            if(step == StepPlace) {
                c.restart_us = MAX(c.restart_us, 0);
                gray_display_set_config(display, c);
                gray_display_restart(display);
            }
            gray_display_set_stripe(display, step <= StepPlace);
            gray_display_set_overlay(display, NULL, NULL);
            step_picture(frame, &c, step, storage);
            shown = step;
            gray_display_set_overlay(display, step_overlay, &shown);
        }
        InputEvent e;
        if(furi_message_queue_get(input, &e, FuriWaitForever) != FuriStatusOk) continue;
        // on the press, as the menu: the release of the OK that opened the
        // calibration from the menu must not count as a step
        if(e.type != InputTypePress && e.type != InputTypeRepeat) continue;
        const int side = e.key == InputKeyRight ? 1 : e.key == InputKeyLeft ? -1 : 0;
        if(!side) {
            if(e.type == InputTypePress && e.key == InputKeyOk) step++;
            if(e.type == InputTypePress && e.key == InputKeyBack) step--;
            continue;
        }
        if(step == StepStop) {
            // back and forth halves the change: it closes in by itself
            if(last && side != last)
                by = MAX(by / 2, 1), same = 0;
            else if(++same > 3 && by < 200)
                by *= 2, same = 0;
            last = side;
            c.rate1000 = CLAMP((int)c.rate1000 + side * by, 120000, 50000);
        } else if(step == StepPlace) { // a line of the scan
            const int32_t length = 1000000000 / c.rate1000, line = length / SCAN_LINES;
            gray_display_shift(display, side * line);
            c.restart_us = (c.restart_us + side * line + length) % length;
        } else if(step == StepHide) { // the ratio of the two times; their middle stays
            const float k = side > 0 ? 1.05f : 1 / 1.05f, ratio = c.fall / c.rise * k * k;
            if(ratio < 0.2f || ratio > 5) continue;
            c.rise /= k;
            c.fall *= k;
        } else // (right is brighter: less of the darkness)
            c.gamma = CLAMP(c.gamma + side * 0.1f, 4.0f, 0.2f);
        gray_display_set_config(display, c);
        if(step >= StepHide) step_picture(frame, &c, step, storage);
    }
    gray_display_set_overlay(display, NULL, NULL);
    gray_display_set_stripe(display, false);
    const bool done = step == StepCount;
    if(done) {
        *config = c;
        gray_config_save(storage, config);
    } else { // back out: as it was
        gray_display_set_config(display, *config);
        gray_display_restart(display);
    }
    return done;
}
