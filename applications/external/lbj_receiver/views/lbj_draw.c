#include "lbj_draw.h"

#include "../protocol/loco_types.h"

#include <stdio.h>

#define SCREEN_WIDTH 128

#define HEADER_HEIGHT 11
#define ROW_HEIGHT    13
/* List columns: the name starts at COLUMN_NAME, the others end at their column.
 * Sized for "350", "1234.5" and "99m" */
#define COLUMN_NAME   9
#define COLUMN_SPEED  66
#define COLUMN_KM     100
#define COLUMN_AGE    123

#define ARROW_WIDTH  5
#define ARROW_HEIGHT 7
static const uint8_t arrow_up[ARROW_HEIGHT] = {0x04, 0x0E, 0x1F, 0x04, 0x04, 0x04, 0x04};
static const uint8_t arrow_down[ARROW_HEIGHT] = {0x04, 0x04, 0x04, 0x04, 0x1F, 0x0E, 0x04};

static void lbj_draw_right(Canvas* canvas, int32_t x, int32_t y, const char* text) {
    canvas_draw_str_aligned(canvas, x, y, AlignRight, AlignBottom, text);
}

static void lbj_draw_center(Canvas* canvas, int32_t y, const char* text) {
    canvas_draw_str_aligned(canvas, SCREEN_WIDTH / 2, y, AlignCenter, AlignBottom, text);
}

/* Up (shangxing) and down (xiaxing) as the railway uses them, not compass directions */
static void lbj_draw_arrow(Canvas* canvas, int32_t x, int32_t y, const LbjTrain* train) {
    if(!(train->flags & LbjHasDirection)) return;

    canvas_set_bitmap_mode(canvas, true);
    if(train->function == LBJ_FUNC_UP) {
        canvas_draw_xbm(canvas, x, y, ARROW_WIDTH, ARROW_HEIGHT, arrow_up);
    } else if(train->function == LBJ_FUNC_DOWN) {
        canvas_draw_xbm(canvas, x, y, ARROW_WIDTH, ARROW_HEIGHT, arrow_down);
    } else {
        canvas_draw_line(canvas, x, y + 3, x + ARROW_WIDTH - 1, y + 3);
    }
    canvas_set_bitmap_mode(canvas, false);
}

static void lbj_format_age(char* text, size_t size, uint32_t age_ms) {
    uint32_t seconds = age_ms / 1000;
    if(seconds < 100) {
        snprintf(text, size, "%lus", (unsigned long)seconds);
    } else if(seconds < 100 * 60) {
        snprintf(text, size, "%lum", (unsigned long)(seconds / 60));
    } else {
        snprintf(text, size, "%luh", (unsigned long)(seconds / 3600));
    }
}

static void lbj_format_km(char* text, size_t size, uint32_t km_x10) {
    snprintf(text, size, "%lu.%lu", (unsigned long)(km_x10 / 10), (unsigned long)(km_x10 % 10));
}

static void lbj_draw_header(Canvas* canvas, const LbjStatus* status) {
    char text[16];

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 1, 8, status->external ? "LBJ 821.2375 ext" : "LBJ 821.2375");
    if(!status->error) {
        snprintf(text, sizeof(text), "%d dBm", status->rssi);
        lbj_draw_right(canvas, SCREEN_WIDTH - 1, 8, text);
    }
    canvas_draw_line(canvas, 0, HEADER_HEIGHT - 2, SCREEN_WIDTH - 1, HEADER_HEIGHT - 2);
}

static void lbj_draw_listening(Canvas* canvas, const LbjStatus* status) {
    char text[40];

    canvas_set_font(canvas, FontPrimary);
    lbj_draw_center(canvas, 25, status->error ? status->error : "Listening...");

    canvas_set_font(canvas, FontSecondary);
    snprintf(
        text,
        sizeof(text),
        "Sync %lu  CW %lu",
        (unsigned long)status->sync_count,
        (unsigned long)status->codewords);
    lbj_draw_center(canvas, 38, text);

    if(status->have_time) {
        snprintf(text, sizeof(text), "Time broadcast %02u:%02u", status->hour, status->minute);
        lbj_draw_center(canvas, 49, text);
    }

    canvas_draw_str(canvas, 1, 62, "< Settings");
}

static void lbj_draw_scrollbar(Canvas* canvas, uint8_t top, uint8_t count) {
    const int32_t x = SCREEN_WIDTH - 2;
    const int32_t y = HEADER_HEIGHT;
    const int32_t height = LBJ_MAIN_ROWS * ROW_HEIGHT;

    for(int32_t i = y; i < y + height; i += 2)
        canvas_draw_dot(canvas, x, i);

    int32_t thumb = height * LBJ_MAIN_ROWS / count;
    int32_t offset = (height - thumb) * top / (count - LBJ_MAIN_ROWS);
    canvas_draw_box(canvas, x - 1, y + offset, 3, thumb);
}

void lbj_draw_main(Canvas* canvas, const LbjMainModel* model) {
    char text[LBJ_TRAIN_NAME_SIZE];

    canvas_set_color(canvas, ColorBlack);
    lbj_draw_header(canvas, &model->status);

    if(model->count == 0) {
        lbj_draw_listening(canvas, &model->status);
        return;
    }

    for(uint8_t row = 0; row < LBJ_MAIN_ROWS; row++) {
        uint8_t index = model->top + row;
        if(index >= model->count) break;
        const LbjTrain* train = &model->trains[index];
        int32_t y = HEADER_HEIGHT + row * ROW_HEIGHT;
        int32_t baseline = y + 10;

        if(index == model->selected) {
            canvas_draw_box(canvas, 0, y, COLUMN_AGE + 2, ROW_HEIGHT);
            canvas_set_color(canvas, ColorWhite);
        }

        lbj_draw_arrow(canvas, 2, y + 3, train);

        canvas_set_font(canvas, FontPrimary);
        lbj_train_name(train, text, sizeof(text));
        canvas_draw_str(canvas, COLUMN_NAME, baseline, text);
        int32_t name_end = COLUMN_NAME + canvas_string_width(canvas, text);

        canvas_set_font(canvas, FontSecondary);
        if(train->flags & LbjHasSpeed) {
            /* A train shown by its locomotive has a long name: that wins */
            snprintf(text, sizeof(text), "%u", train->speed);
            if(COLUMN_SPEED - canvas_string_width(canvas, text) > name_end) {
                lbj_draw_right(canvas, COLUMN_SPEED, baseline, text);
            }
        }
        if(train->flags & LbjHasKm) {
            lbj_format_km(text, sizeof(text), train->km_x10);
            lbj_draw_right(canvas, COLUMN_KM, baseline, text);
        }
        lbj_format_age(text, sizeof(text), model->status.now - train->last_seen);
        lbj_draw_right(canvas, COLUMN_AGE, baseline, text);

        canvas_set_color(canvas, ColorBlack);
    }

    if(model->count > LBJ_MAIN_ROWS) lbj_draw_scrollbar(canvas, model->top, model->count);
}

void lbj_draw_detail(Canvas* canvas, const LbjDetailModel* model) {
    const LbjTrain* train = &model->train;
    char text[40];
    char part[16];

    canvas_set_color(canvas, ColorBlack);

    /* Train and the line it runs on */
    lbj_draw_arrow(canvas, 2, 3, train);
    canvas_set_font(canvas, FontPrimary);
    lbj_train_name(train, text, sizeof(text));
    canvas_draw_str(canvas, COLUMN_NAME, 10, text);
    int32_t name_end = COLUMN_NAME + canvas_string_width(canvas, text);

    /* As much of the route name as there is room for next to the train */
    uint8_t cells = model->route_cells;
    uint8_t room = (uint8_t)((SCREEN_WIDTH - name_end - 3) / LBJ_GLYPH_SIZE);
    if(cells > room) cells = room;
    canvas_set_bitmap_mode(canvas, true);
    int32_t x = SCREEN_WIDTH - cells * LBJ_GLYPH_SIZE;
    for(uint8_t i = 0; i < cells; i++) {
        canvas_draw_xbm(
            canvas,
            x + i * LBJ_GLYPH_SIZE,
            0,
            LBJ_GLYPH_SIZE,
            LBJ_GLYPH_SIZE,
            model->route_glyphs[i]);
    }
    canvas_set_bitmap_mode(canvas, false);
    canvas_draw_line(canvas, 0, 13, SCREEN_WIDTH - 1, 13);

    canvas_set_font(canvas, FontSecondary);

    /* Direction, speed, kilometre mark */
    const char* direction = "Dir ?";
    if(train->flags & LbjHasDirection) {
        if(train->function == LBJ_FUNC_UP) {
            direction = "Up";
        } else if(train->function == LBJ_FUNC_DOWN) {
            direction = "Down";
        }
    }
    canvas_draw_str(canvas, 1, 23, direction);
    if(train->flags & LbjHasSpeed) {
        snprintf(text, sizeof(text), "%u km/h", train->speed);
    } else {
        snprintf(text, sizeof(text), "-- km/h");
    }
    canvas_draw_str(canvas, 32, 23, text);
    if(train->flags & LbjHasKm) {
        lbj_format_km(part, sizeof(part), train->km_x10);
        snprintf(text, sizeof(text), "%s km", part);
    } else {
        snprintf(text, sizeof(text), "-- km");
    }
    lbj_draw_right(canvas, SCREEN_WIDTH - 1, 23, text);

    /* Locomotive */
    if(train->flags & LbjHasLoco) {
        lbj_loco_format(train->loco, part, sizeof(part));
        snprintf(text, sizeof(text), "Loco %s", part);
    } else {
        snprintf(text, sizeof(text), "Loco --");
    }
    canvas_draw_str(canvas, 1, 33, text);

    /* Position in degrees */
    if(train->flags & LbjHasPosition) {
        uint32_t latitude = lbj_position_e5(train->latitude, 2);
        uint32_t longitude = lbj_position_e5(train->longitude, 3);
        snprintf(
            text,
            sizeof(text),
            "N%lu.%05lu E%lu.%05lu",
            (unsigned long)(latitude / 100000),
            (unsigned long)(latitude % 100000),
            (unsigned long)(longitude / 100000),
            (unsigned long)(longitude % 100000));
    } else {
        snprintf(text, sizeof(text), "No position");
    }
    canvas_draw_str(canvas, 1, 43, text);

    /* Reception */
    snprintf(text, sizeof(text), "%d dBm", train->rssi);
    canvas_draw_str(canvas, 1, 53, text);
    lbj_format_age(part, sizeof(part), model->now - train->last_seen);
    snprintf(text, sizeof(text), "%s ago", part);
    lbj_draw_right(canvas, SCREEN_WIDTH - 1, 53, text);

    if(train->count > 1) {
        lbj_format_age(part, sizeof(part), model->now - train->first_seen);
        snprintf(text, sizeof(text), "Heard %ux over %s", train->count, part);
    } else {
        snprintf(text, sizeof(text), "Heard once");
    }
    canvas_draw_str(canvas, 1, 63, text);
    if(model->position) {
        snprintf(text, sizeof(text), "%u/%u", model->position, model->total);
        lbj_draw_right(canvas, SCREEN_WIDTH - 1, 63, text);
    }
}
