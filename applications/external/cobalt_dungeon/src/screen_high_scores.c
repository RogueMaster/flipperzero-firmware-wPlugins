#include <gui/canvas.h>
#include <stdio.h>
#include <string.h>
#include <storage/storage.h>
#include "screens.h"

#define VISIBLE_ROWS    5
#define SCORE_PAGES     2
#define ROW_START_Y     23
#define ROW_SPACING     9
#define COL_INITIALS    4
#define COL_SCORE       32
#define COL_LEVEL       64
#define COL_CAUSE       96
#define HIGH_SCORE_DIR  "/ext/apps_data/cobalt_dungeon_zero"
#define HIGH_SCORE_FILE HIGH_SCORE_DIR "/highscores.bin"

static const char* const SHORT_CAUSES[DeathCauseCount] = {
    [DeathNone] = "NONE",
    [DeathMushroom] = "MUSH",
    [DeathSkeleton] = "SKEL",
    [DeathEyeball] = "EYE",
    [DeathTrap] = "TRAP",
    [DeathQuit] = "QUIT",
};

static uint8_t score_page;
static bool delete_confirm;

static const char* short_cause(uint8_t cause) {
    if(cause >= DeathCauseCount) return SHORT_CAUSES[DeathNone];
    return SHORT_CAUSES[cause];
}

void screen_high_scores_reset(void) {
    score_page = 0;
    delete_confirm = false;
}

void screen_high_scores_load(AppState* app) {
    high_scores_clear(&app->scores);
    storage_common_mkdir(app->storage, "/ext/apps_data");
    storage_common_mkdir(app->storage, HIGH_SCORE_DIR);

    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, HIGH_SCORE_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint8_t buffer[HIGH_SCORES_SERIALIZED_SIZE];
        size_t length = storage_file_read(file, buffer, sizeof(buffer));
        if(!high_scores_deserialize(&app->scores, buffer, length)) {
            high_scores_clear(&app->scores);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
}

static bool high_scores_save(AppState* app) {
    File* file = storage_file_alloc(app->storage);
    bool ok = false;

    if(storage_file_open(file, HIGH_SCORE_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        uint8_t buffer[HIGH_SCORES_SERIALIZED_SIZE];
        uint16_t length = high_scores_serialize(&app->scores, buffer, sizeof(buffer));
        ok = length > 0 && storage_file_write(file, buffer, length) == length;
        if(ok) ok = storage_file_sync(file);
        storage_file_close(file);
    }

    storage_file_free(file);
    return ok;
}

void screen_high_scores_add(
    AppState* app,
    const char* initials,
    uint32_t score,
    uint16_t level,
    uint8_t cause) {
    if(!high_scores_add(&app->scores, initials, score, level, cause)) return;
    (void)high_scores_save(app);
}

static void delete_high_scores(AppState* app) {
    (void)storage_common_remove(app->storage, HIGH_SCORE_FILE);
    high_scores_clear(&app->scores);
    score_page = 0;
    delete_confirm = false;
}

static void draw_delete_confirm(Canvas* c) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 16, 20, 96, 32);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str_aligned(c, 64, 27, AlignCenter, AlignCenter, "DELETE SCORES?");
    canvas_draw_str_aligned(c, 64, 38, AlignCenter, AlignCenter, "BACK: CANCEL");
    canvas_draw_str_aligned(c, 64, 46, AlignCenter, AlignCenter, "OK: DELETE");
}

static void draw_entry(Canvas* c, const HighScore* entry, int y) {
    char text[16];

    canvas_draw_str(c, COL_INITIALS, y, entry->initials);

    snprintf(text, sizeof(text), "%lu", (unsigned long)entry->score);
    canvas_draw_str(c, COL_SCORE, y, text);

    snprintf(text, sizeof(text), "L%u", entry->level);
    canvas_draw_str(c, COL_LEVEL, y, text);

    canvas_draw_str(c, COL_CAUSE, y, short_cause(entry->cause));
}

void screen_high_scores_draw(Canvas* c, AppState* app, uint32_t now) {
    UNUSED(now);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, SCREEN_TITLE_Y, AlignCenter, AlignCenter, "High Scores");
    canvas_set_font(c, FontSecondary);

    if(app->scores.count == 0) {
        canvas_draw_str_aligned(c, 64, 32, AlignCenter, AlignCenter, "NO SCORES YET");
    } else {
        uint8_t start = (uint8_t)(score_page * VISIBLE_ROWS);
        for(uint8_t row = 0; row < VISIBLE_ROWS; row++) {
            uint8_t index = (uint8_t)(start + row);
            if(index >= app->scores.count) break;

            draw_entry(c, &app->scores.entries[index], ROW_START_Y + (int)row * ROW_SPACING);
        }
    }

    if(delete_confirm) draw_delete_confirm(c);
}

void screen_high_scores_input(AppState* app, const InputEvent* e, uint32_t now) {
    UNUSED(now);

    if(delete_confirm) {
        if(!is_press(e)) return;

        if(e->key == InputKeyBack) {
            delete_confirm = false;
        } else if(e->key == InputKeyOk) {
            delete_high_scores(app);
        }
        return;
    }

    if(is_press(e) && (e->key == InputKeyBack || e->key == InputKeyOk)) {
        app_set_screen(app, ScreenMenu);
        return;
    }

    if(is_press(e) && e->key == InputKeyRight) {
        delete_confirm = true;
        return;
    }

    if(!is_press_or_repeat(e) || app->scores.count == 0) return;

    if(e->key == InputKeyUp && score_page > 0) {
        score_page = 0;
    } else if(
        e->key == InputKeyDown && score_page + 1 < SCORE_PAGES &&
        (score_page + 1) * VISIBLE_ROWS < app->scores.count) {
        score_page++;
    }
}
