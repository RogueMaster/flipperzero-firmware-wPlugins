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

/* https://shauntsung.github.io/lbj_receiver/ as a QR code, version 3-L, one row
 * per word with the leftmost module in bit 0 */
#define QR_MODULES     29
#define QR_MODULE_SIZE 2
static const uint32_t qr_sync_page[QR_MODULES] = {
    0x1FCEC47F, 0x104BE241, 0x1745895D, 0x175CD25D, 0x1748F25D, 0x105FBC41, 0x1FD5557F, 0x000FE900,
    0x047B31F7, 0x12737B29, 0x1DA73D6E, 0x087236B1, 0x1AF62C40, 0x12512FA8, 0x1BF20363, 0x0AB36FAC,
    0x1A7AB273, 0x1641FB1A, 0x19457A65, 0x0BD6319E, 0x01F3EF65, 0x1D190B00, 0x1B5B257F, 0x1B166B41,
    0x01F7575D, 0x1D99385D, 0x13AB5F5D, 0x091FB741, 0x1B7BD97F,
};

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

void lbj_format_date(char* text, size_t size, uint32_t date) {
    snprintf(
        text,
        size,
        "%04lu-%02lu-%02lu",
        (unsigned long)(date / 10000),
        (unsigned long)(date / 100 % 100),
        (unsigned long)(date % 100));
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

static void lbj_draw_glyphs(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    const uint8_t (*glyphs)[LBJ_GLYPH_BYTES],
    uint8_t cells) {
    canvas_set_bitmap_mode(canvas, true);
    for(uint8_t i = 0; i < cells; i++) {
        canvas_draw_xbm(
            canvas, x + i * LBJ_GLYPH_SIZE, y, LBJ_GLYPH_SIZE, LBJ_GLYPH_SIZE, glyphs[i]);
    }
    canvas_set_bitmap_mode(canvas, false);
}

#define ENDS_ARROW_WIDTH 8

/* To the right, y is its middle */
static void lbj_draw_ends_arrow(Canvas* canvas, int32_t x, int32_t y) {
    const int32_t tip = x + ENDS_ARROW_WIDTH - 2;
    canvas_draw_line(canvas, x, y, tip, y);
    canvas_draw_line(canvas, tip - 2, y - 2, tip, y);
    canvas_draw_line(canvas, tip - 2, y + 2, tip, y);
}

/* Origin -> destination. Two names of the greatest length and the arrow fill the
 * width of the screen exactly */
static void lbj_draw_ends(Canvas* canvas, int32_t y, const LbjDetailModel* model) {
    const int32_t arrow = ENDS_ARROW_WIDTH;
    int32_t names = (model->origin_cells + model->destination_cells) * LBJ_GLYPH_SIZE;
    int32_t gap = (names + arrow + 4 <= SCREEN_WIDTH) ? 2 : 0;

    int32_t x = 0;
    lbj_draw_glyphs(canvas, x, y, model->origin_glyphs, model->origin_cells);
    x += model->origin_cells * LBJ_GLYPH_SIZE + gap;
    lbj_draw_ends_arrow(canvas, x, y + LBJ_GLYPH_SIZE / 2);
    x += arrow + gap;
    lbj_draw_glyphs(canvas, x, y, model->destination_glyphs, model->destination_cells);
}

/* The same in English, on a second line if they do not fit on one. Returns the
 * number of lines */
static uint8_t lbj_draw_ends_text(Canvas* canvas, const LbjDetailModel* model) {
    const int32_t gap = 3;
    canvas_set_font(canvas, FontSecondary);
    int32_t x = 1 + canvas_string_width(canvas, model->origin_text) + gap;
    int32_t width = canvas_string_width(canvas, model->destination_text);
    if(x + ENDS_ARROW_WIDTH + gap + width <= SCREEN_WIDTH) {
        canvas_draw_str(canvas, 1, 24, model->origin_text);
        lbj_draw_ends_arrow(canvas, x, 20);
        canvas_draw_str(canvas, x + ENDS_ARROW_WIDTH + gap, 24, model->destination_text);
        return 1;
    }
    canvas_draw_str(canvas, 1, 22, model->origin_text);
    lbj_draw_ends_arrow(canvas, 1, 27);
    canvas_draw_str(canvas, 1 + ENDS_ARROW_WIDTH + gap, 30, model->destination_text);
    return 2;
}

/* Right aligned at the top, without its last words if there is no room for them */
static void lbj_draw_route_text(Canvas* canvas, const char* route, int32_t room) {
    char text[LBJ_ENGLISH_SIZE];
    snprintf(text, sizeof(text), "%s", route);
    canvas_set_font(canvas, FontSecondary);
    while(text[0] && canvas_string_width(canvas, text) > room) {
        char* space = strrchr(text, ' ');
        if(space) {
            *space = '\0';
        } else {
            text[strlen(text) - 1] = '\0';
        }
    }
    lbj_draw_right(canvas, SCREEN_WIDTH - 1, 10, text);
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
    int32_t room = SCREEN_WIDTH - name_end - 3;
    uint8_t cells = model->route_cells;
    if(cells > room / LBJ_GLYPH_SIZE) cells = (uint8_t)(room / LBJ_GLYPH_SIZE);
    lbj_draw_route_text(canvas, model->route_text, room);
    lbj_draw_glyphs(canvas, SCREEN_WIDTH - cells * LBJ_GLYPH_SIZE, 0, model->route_glyphs, cells);
    canvas_draw_line(canvas, 0, 13, SCREEN_WIDTH - 1, 13);

    /* The ends of its run take one line of text, the two lines about reception
     * become one */
    bool ends = true;
    int32_t line1 = 35;
    int32_t line2 = 44;
    int32_t line3 = 53;
    if(model->origin_text[0] && model->destination_text[0]) {
        if(lbj_draw_ends_text(canvas, model) == 2) {
            line1 = 39;
            line2 = 47;
            line3 = 55;
        }
    } else if(model->origin_cells && model->destination_cells) {
        lbj_draw_ends(canvas, 15, model);
    } else {
        ends = false;
        line1 = 23;
        line2 = 33;
        line3 = 43;
    }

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
    canvas_draw_str(canvas, 1, line1, direction);
    if(train->flags & LbjHasSpeed) {
        snprintf(text, sizeof(text), "%u km/h", train->speed);
    } else {
        snprintf(text, sizeof(text), "-- km/h");
    }
    canvas_draw_str(canvas, 32, line1, text);
    if(train->flags & LbjHasKm) {
        lbj_format_km(part, sizeof(part), train->km_x10);
        snprintf(text, sizeof(text), "%s km", part);
    } else {
        snprintf(text, sizeof(text), "-- km");
    }
    lbj_draw_right(canvas, SCREEN_WIDTH - 1, line1, text);

    /* Locomotive */
    if(train->flags & LbjHasLoco) {
        lbj_loco_format(train->loco, part, sizeof(part));
        snprintf(text, sizeof(text), "Loco %s", part);
    } else {
        snprintf(text, sizeof(text), "Loco --");
    }
    canvas_draw_str(canvas, 1, line2, text);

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
    canvas_draw_str(canvas, 1, line3, text);

    /* Reception */
    lbj_format_age(part, sizeof(part), model->now - train->last_seen);
    if(ends) {
        snprintf(text, sizeof(text), "%d dBm  %ux  %s ago", train->rssi, train->count, part);
        canvas_draw_str(canvas, 1, 63, text);
    } else {
        snprintf(text, sizeof(text), "%s ago", part);
        lbj_draw_right(canvas, SCREEN_WIDTH - 1, 53, text);
        snprintf(text, sizeof(text), "%d dBm", train->rssi);
        canvas_draw_str(canvas, 1, 53, text);

        if(train->count > 1) {
            lbj_format_age(part, sizeof(part), model->now - train->first_seen);
            snprintf(text, sizeof(text), "Heard %ux over %s", train->count, part);
        } else {
            snprintf(text, sizeof(text), "Heard once");
        }
        canvas_draw_str(canvas, 1, 63, text);
    }
    if(model->position) {
        snprintf(text, sizeof(text), "%u/%u", model->position, model->total);
        lbj_draw_right(canvas, SCREEN_WIDTH - 1, 63, text);
    }
}

void lbj_draw_sync(Canvas* canvas, const LbjTimetableInfo* info) {
    const int32_t left = 3;
    const int32_t top = (64 - QR_MODULES * QR_MODULE_SIZE) / 2;
    const int32_t column = left + QR_MODULES * QR_MODULE_SIZE + 8;
    char text[24];

    canvas_set_color(canvas, ColorBlack);
    for(int32_t row = 0; row < QR_MODULES; row++) {
        for(int32_t module = 0; module < QR_MODULES; module++) {
            if((qr_sync_page[row] >> module) & 1) {
                canvas_draw_box(
                    canvas,
                    left + module * QR_MODULE_SIZE,
                    top + row * QR_MODULE_SIZE,
                    QR_MODULE_SIZE,
                    QR_MODULE_SIZE);
            }
        }
    }

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, column, 12, "Timetable");
    canvas_set_font(canvas, FontSecondary);
    if(info->date) {
        lbj_format_date(text, sizeof(text), info->date);
        canvas_draw_str(canvas, column, 24, text);
        snprintf(text, sizeof(text), "%u trains", info->trains);
        canvas_draw_str(canvas, column, 34, text);
        canvas_draw_str(canvas, column, 44, info->synced ? "synced" : "built in");
    } else {
        canvas_draw_str(canvas, column, 24, "none found");
    }
    canvas_draw_str(canvas, column, 60, "Scan to sync");
}
