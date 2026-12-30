#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <storage/storage.h>

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME_MS  40U
#define SCREEN_W  128
#define SCREEN_H  64
#define HUD_H     13
#define GROUND_Y  61
#define BIRD_X    27
#define BIRD_W    12
#define BIRD_H    10
#define PIPE_W    13
#define GAP_H     25
#define SAVE_PATH APP_DATA_PATH("flappy_tag.sav")

typedef enum {
    ScreenMenu,
    ScreenPlaying,
    ScreenPaused,
    ScreenGameOver,
    ScreenTags,
    ScreenHighScore,
} GameScreen;

typedef enum {
    GameEventFrame,
    GameEventExit,
} GameEventType;

typedef struct {
    GameEventType type;
} GameEvent;

typedef struct {
    FuriMessageQueue* events;
    FuriMutex* mutex;
    FuriTimer* timer;
    ViewPort* view_port;
    Gui* gui;
    Storage* storage;
    GameScreen screen;
    bool running;
    bool new_record;
    uint32_t score;
    uint32_t high_score;
    uint32_t last_tick;
    uint32_t frame_remainder;
    uint32_t animation_frame;
    uint32_t random_state;
    uint32_t unlocked_tags;
    uint8_t menu_selection;
    uint8_t tag_selection;
    uint8_t equipped_tag;
    float bird_y;
    float bird_velocity;
    float pipe_x;
    uint8_t gap_center;
    float pipe_speed;
    uint8_t ground_offset;
} FlappyTagApp;

typedef struct {
    const char* name;
    uint32_t score_to_unlock;
} TagInfo;

static const TagInfo tag_info[] = {
    {"FLAPPY", 0},
    {"GHOST", 5},
    {"ROBOT", 15},
    {"CROWN", 30},
};

#define TAG_COUNT COUNT_OF(tag_info)

static bool flappy_tag_save(FlappyTagApp* app);
static void flappy_tag_start_run(FlappyTagApp* app);

static uint32_t flappy_tag_random(FlappyTagApp* app) {
    uint32_t value = app->random_state;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    app->random_state = value ? value : 0xA341316CU;
    return app->random_state;
}

static void flappy_tag_timer_callback(void* context) {
    FlappyTagApp* app = context;
    GameEvent event = {.type = GameEventFrame};
    furi_message_queue_put(app->events, &event, 0);
}

static void flappy_tag_post_exit(FlappyTagApp* app) {
    GameEvent event = {.type = GameEventExit};
    if(furi_message_queue_put(app->events, &event, furi_ms_to_ticks(50)) != FuriStatusOk) {
        FURI_LOG_W("FlappyTag", "Could not queue exit event");
    }
}

static void flappy_tag_draw_bird(Canvas* canvas, int32_t y, uint8_t skin, uint32_t frame) {
    canvas_set_color(canvas, ColorBlack);
    if(skin == 1) {
        canvas_draw_disc(canvas, BIRD_X + 6, y + 5, 5);
        canvas_draw_triangle(canvas, BIRD_X + 2, y + 7, 7, 4, CanvasDirectionBottomToTop);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, BIRD_X + 8, y + 3, 2);
    } else if(skin == 2) {
        canvas_draw_box(canvas, BIRD_X + 1, y + 2, 10, 7);
        canvas_draw_box(canvas, BIRD_X + 4, y, 5, 3);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, BIRD_X + 7, y + 3, 2, 2);
    } else {
        canvas_draw_disc(canvas, BIRD_X + 6, y + 5, 5);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, BIRD_X + 8, y + 3, 2);
        canvas_set_color(canvas, ColorBlack);
        if(skin == 3) {
            canvas_draw_triangle(canvas, BIRD_X + 2, y, 4, 4, CanvasDirectionTopToBottom);
            canvas_draw_triangle(canvas, BIRD_X + 9, y, 4, 4, CanvasDirectionTopToBottom);
        }
        if((frame & 1U) == 0U) {
            canvas_draw_line(canvas, BIRD_X + 3, y + 6, BIRD_X, y + 8);
            canvas_draw_line(canvas, BIRD_X + 4, y + 7, BIRD_X + 1, y + 10);
        } else {
            canvas_draw_line(canvas, BIRD_X + 4, y + 6, BIRD_X, y + 5);
            canvas_draw_line(canvas, BIRD_X + 4, y + 7, BIRD_X + 1, y + 9);
        }
    }

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_triangle(canvas, BIRD_X + 10, y + 5, 5, 3, CanvasDirectionRightToLeft);
    canvas_draw_dot(canvas, BIRD_X + 8, y + 3);
}

static void flappy_tag_draw_pipe(Canvas* canvas, int32_t x, int32_t gap_center) {
    int32_t gap_top = gap_center - GAP_H / 2;
    int32_t gap_bottom = gap_center + GAP_H / 2;

    canvas_set_color(canvas, ColorBlack);
    if(gap_top > HUD_H) {
        canvas_draw_box(canvas, x + 2, HUD_H, PIPE_W - 4, gap_top - HUD_H);
        canvas_draw_box(canvas, x, gap_top - 4, PIPE_W, 4);
        for(int32_t y = HUD_H + 3; y + 3 < gap_top - 4; y += 8) {
            canvas_draw_line(canvas, x + 4, y, x + PIPE_W - 5, y);
        }
    }
    if(gap_bottom < GROUND_Y) {
        canvas_draw_box(canvas, x + 2, gap_bottom, PIPE_W - 4, GROUND_Y - gap_bottom);
        canvas_draw_box(canvas, x, gap_bottom, PIPE_W, 4);
        for(int32_t y = gap_bottom + 7; y + 3 < GROUND_Y; y += 8) {
            canvas_draw_line(canvas, x + 4, y, x + PIPE_W - 5, y);
        }
    }
}

static void flappy_tag_draw_sky(Canvas* canvas, uint32_t frame) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_circle(canvas, 104, 23, 6);
    canvas_draw_line(canvas, 104, 13, 104, 11);
    canvas_draw_line(canvas, 94, 23, 91, 23);
    canvas_draw_line(canvas, 114, 23, 117, 23);
    canvas_draw_dot(canvas, 14, 24);
    canvas_draw_dot(canvas, 55, 31);
    canvas_draw_dot(canvas, 77, 19);
    canvas_draw_dot(canvas, 121, 36);

    int32_t cloud_x = 44 - (int32_t)((frame / 4U) % 156U);
    canvas_draw_line(canvas, cloud_x, 22, cloud_x + 9, 22);
    canvas_draw_line(canvas, cloud_x + 2, 19, cloud_x + 8, 19);
    canvas_draw_dot(canvas, cloud_x + 1, 21);
    canvas_draw_dot(canvas, cloud_x + 9, 21);
}

static void flappy_tag_draw_ground(Canvas* canvas, uint8_t offset) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 0, GROUND_Y - 1, SCREEN_W - 1, GROUND_Y - 1);
    canvas_draw_box(canvas, 0, GROUND_Y, SCREEN_W, SCREEN_H - GROUND_Y);
    canvas_set_color(canvas, ColorWhite);
    for(int32_t x = -(int32_t)offset; x < SCREEN_W; x += 14) {
        canvas_draw_line(canvas, x, GROUND_Y + 2, x + 5, GROUND_Y + 2);
    }
}

static void flappy_tag_draw_game(Canvas* canvas, const FlappyTagApp* app) {
    flappy_tag_draw_sky(canvas, app->animation_frame);
    flappy_tag_draw_pipe(canvas, (int32_t)app->pipe_x, app->gap_center);
    flappy_tag_draw_ground(canvas, app->ground_offset);
    flappy_tag_draw_bird(canvas, (int32_t)app->bird_y, app->equipped_tag, app->animation_frame);

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, SCREEN_W, HUD_H);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);

    char score_text[12];
    snprintf(score_text, sizeof(score_text), "%lu", (unsigned long)app->score);
    canvas_draw_str(canvas, 5, 10, "SCORE");
    canvas_draw_str(canvas, 37, 10, score_text);
    canvas_draw_str(canvas, 80, 10, "BEST");
    snprintf(score_text, sizeof(score_text), "%lu", (unsigned long)app->high_score);
    canvas_draw_str(canvas, 105, 10, score_text);
}

static void flappy_tag_draw_menu(Canvas* canvas, const FlappyTagApp* app) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, SCREEN_W, 13);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 5, 9, "FLAPPY TAG");

    canvas_set_color(canvas, ColorBlack);
    flappy_tag_draw_sky(canvas, app->animation_frame);
    canvas_draw_frame(canvas, 6, 16, 116, 23);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 27, AlignCenter, AlignCenter, "FLAPPY TAG");
    flappy_tag_draw_bird(canvas, 29, app->equipped_tag, app->animation_frame);
    canvas_draw_str(canvas, 48, 43, tag_info[app->equipped_tag].name);

    static const char* const menu_items[] = {"PLAY", "NAMETAGS", "HIGH SCORE"};
    for(uint8_t i = 0; i < COUNT_OF(menu_items); i++) {
        int32_t x = 7 + i * 42;
        if(i == app->menu_selection) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, x - 2, 48, 41, 12);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, x + 18, 56, AlignCenter, AlignCenter, menu_items[i]);
    }

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignCenter, "UP/DN SELECT   OK OPEN");
}

static void flappy_tag_draw_pause(Canvas* canvas, const FlappyTagApp* app) {
    flappy_tag_draw_game(canvas, app);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 20, 19, 88, 30);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 20, 19, 88, 30);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 29, AlignCenter, AlignCenter, "PAUSED");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 41, AlignCenter, AlignCenter, "OK RESUME  BACK MENU");
}

static void flappy_tag_draw_game_over(Canvas* canvas, const FlappyTagApp* app) {
    flappy_tag_draw_game(canvas, app);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 18, 17, 92, 36);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 18, 17, 92, 36);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignCenter, "GAME OVER");

    char text[24];
    snprintf(text, sizeof(text), "SCORE %lu", (unsigned long)app->score);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignCenter, text);
    snprintf(text, sizeof(text), "BEST %lu", (unsigned long)app->high_score);
    canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignCenter, text);
    if(app->new_record) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 39, 53, 50, 9);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 64, 60, AlignCenter, AlignCenter, "NEW RECORD!");
    }
}

static void flappy_tag_draw_tags(Canvas* canvas, const FlappyTagApp* app) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, SCREEN_W, 13);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 5, 9, "NAMETAGS");

    for(uint8_t i = 0; i < TAG_COUNT; i++) {
        int32_t y = 17 + i * 11;
        bool unlocked = (app->unlocked_tags & (1U << i)) != 0;
        bool selected = i == app->tag_selection;
        if(selected) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, 5, y - 1, 118, 10);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }

        char label[24];
        if(!unlocked) {
            snprintf(
                label,
                sizeof(label),
                "%s  UNLOCK %lu",
                tag_info[i].name,
                (unsigned long)tag_info[i].score_to_unlock);
        } else if(app->equipped_tag == i) {
            snprintf(label, sizeof(label), "%s  EQUIPPED", tag_info[i].name);
        } else {
            snprintf(label, sizeof(label), "%s", tag_info[i].name);
        }
        canvas_draw_str(canvas, 10, y + 7, label);
    }
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str_aligned(
        canvas, 64, 63, AlignCenter, AlignCenter, "OK EQUIP/UNLOCK  BACK MENU");
}

static void flappy_tag_draw_high_score(Canvas* canvas, const FlappyTagApp* app) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 7, 5, 114, 54);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 19, AlignCenter, AlignCenter, "HIGH SCORE");

    char text[16];
    snprintf(text, sizeof(text), "%lu", (unsigned long)app->high_score);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignCenter, text);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 52, AlignCenter, AlignCenter, "OK / BACK: MENU");
}

static void flappy_tag_draw_callback(Canvas* canvas, void* context) {
    FlappyTagApp* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);
    switch(app->screen) {
    case ScreenMenu:
        flappy_tag_draw_menu(canvas, app);
        break;
    case ScreenPlaying:
        flappy_tag_draw_game(canvas, app);
        break;
    case ScreenPaused:
        flappy_tag_draw_pause(canvas, app);
        break;
    case ScreenGameOver:
        flappy_tag_draw_game_over(canvas, app);
        break;
    case ScreenTags:
        flappy_tag_draw_tags(canvas, app);
        break;
    case ScreenHighScore:
        flappy_tag_draw_high_score(canvas, app);
        break;
    }
    furi_mutex_release(app->mutex);
}

static void flappy_tag_start_run(FlappyTagApp* app) {
    app->screen = ScreenPlaying;
    app->score = 0;
    app->new_record = false;
    app->bird_y = 32.0f;
    app->bird_velocity = 0.0f;
    app->pipe_x = (float)SCREEN_W + 12.0f;
    app->gap_center = 35U + (uint8_t)(flappy_tag_random(app) % 13U);
    app->pipe_speed = 2.0f;
    app->ground_offset = 0;
    app->last_tick = furi_get_tick();
    app->frame_remainder = 0;
}

static void flappy_tag_flap(FlappyTagApp* app) {
    app->bird_velocity = -3.0f;
}

static void flappy_tag_finish_run(FlappyTagApp* app) {
    app->screen = ScreenGameOver;
    if(app->score > app->high_score) {
        app->high_score = app->score;
        app->new_record = true;
        flappy_tag_save(app);
    }
}

static void flappy_tag_update_frame(FlappyTagApp* app) {
    app->animation_frame++;
    if(app->screen == ScreenMenu) return;
    if(app->screen != ScreenPlaying) return;

    app->bird_velocity += 0.22f;
    app->bird_y += app->bird_velocity;
    app->pipe_x -= app->pipe_speed;
    app->ground_offset = (app->ground_offset + 2U) % 14U;

    if(app->pipe_x + PIPE_W < BIRD_X) {
        app->score++;
        app->pipe_x = SCREEN_W + 10.0f + (float)(flappy_tag_random(app) % 28U);
        app->gap_center = 34U + (uint8_t)(flappy_tag_random(app) % 15U);
        if(app->score % 5U == 0U && app->pipe_speed < 3.5f) app->pipe_speed += 0.15f;
    }

    int32_t bird_top = (int32_t)app->bird_y + 2;
    int32_t bird_bottom = (int32_t)app->bird_y + BIRD_H - 2;
    int32_t bird_left = BIRD_X + 2;
    int32_t bird_right = BIRD_X + BIRD_W - 1;
    int32_t gap_top = app->gap_center - GAP_H / 2;
    int32_t gap_bottom = app->gap_center + GAP_H / 2;
    int32_t pipe_left = (int32_t)app->pipe_x + 1;
    int32_t pipe_right = (int32_t)app->pipe_x + PIPE_W - 1;

    bool hits_pipe = bird_right > pipe_left && bird_left < pipe_right &&
                     (bird_top < gap_top || bird_bottom > gap_bottom);
    bool hits_edge = app->bird_y < HUD_H || app->bird_y + BIRD_H > GROUND_Y;
    if(hits_pipe || hits_edge) {
        flappy_tag_finish_run(app);
    }
}

static bool flappy_tag_save(FlappyTagApp* app) {
    char buffer[48];
    int length = snprintf(
        buffer,
        sizeof(buffer),
        "%lu %lu %u %u\n",
        (unsigned long)app->high_score,
        (unsigned long)app->unlocked_tags,
        app->equipped_tag,
        1U);
    if(length <= 0 || (size_t)length >= sizeof(buffer)) return false;

    File* file = storage_file_alloc(app->storage);
    furi_check(file);
    bool opened = storage_file_open(file, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(!opened) {
        storage_file_close(file);
        storage_file_free(file);
        FURI_LOG_E("FlappyTag", "Could not open save file");
        return false;
    }

    bool written = storage_file_write(file, buffer, (size_t)length) == (size_t)length;
    bool synced = written && storage_file_sync(file);
    bool closed = storage_file_close(file);
    storage_file_free(file);
    if(!written || !synced || !closed) {
        FURI_LOG_E("FlappyTag", "Could not write or sync save file");
        return false;
    }
    return true;
}

static void flappy_tag_load(FlappyTagApp* app) {
    FileInfo info;
    FS_Error stat_result = storage_common_stat(app->storage, SAVE_PATH, &info);
    if(stat_result == FSE_NOT_EXIST) return;
    if(stat_result != FSE_OK) {
        FURI_LOG_E(
            "FlappyTag", "Save stat failed: %s", filesystem_api_error_get_desc(stat_result));
        return;
    }

    File* file = storage_file_alloc(app->storage);
    furi_check(file);
    bool opened = storage_file_open(file, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING);
    if(!opened) {
        storage_file_close(file);
        storage_file_free(file);
        FURI_LOG_E("FlappyTag", "Could not open save file");
        return;
    }

    char buffer[48] = {0};
    size_t bytes = storage_file_read(file, buffer, sizeof(buffer) - 1);
    bool closed = storage_file_close(file);
    storage_file_free(file);

    unsigned long high_score = 0;
    unsigned long unlocked = 0;
    unsigned equipped = 0;
    unsigned version = 0;
    char extra = '\0';
    int values =
        sscanf(buffer, "%lu %lu %u %u %c", &high_score, &unlocked, &equipped, &version, &extra);
    if(!closed || bytes == 0 || values != 4 || high_score > UINT32_MAX ||
       unlocked > (1UL << TAG_COUNT) - 1 || equipped >= TAG_COUNT || version != 1 ||
       (unlocked & 1U) == 0) {
        FURI_LOG_W("FlappyTag", "Invalid save; using defaults");
        return;
    }

    app->high_score = (uint32_t)high_score;
    app->unlocked_tags = (uint32_t)unlocked;
    app->equipped_tag = (uint8_t)equipped;
}

static void flappy_tag_handle_input(FlappyTagApp* app, InputEvent* event) {
    if(event->key == InputKeyBack && event->type == InputTypeShort) {
        if(app->screen == ScreenPlaying) {
            app->screen = ScreenPaused;
        } else if(
            app->screen == ScreenPaused || app->screen == ScreenTags ||
            app->screen == ScreenHighScore || app->screen == ScreenGameOver) {
            app->screen = ScreenMenu;
        } else {
            app->running = false;
        }
        view_port_update(app->view_port);
        return;
    }

    if(event->type != InputTypePress && event->type != InputTypeRepeat) return;

    if(app->screen == ScreenMenu) {
        if(event->key == InputKeyUp || event->key == InputKeyDown) {
            app->menu_selection = (uint8_t)((app->menu_selection + 1U) % 3U);
        } else if(event->key == InputKeyOk) {
            if(app->menu_selection == 0) {
                flappy_tag_start_run(app);
                flappy_tag_flap(app);
            } else if(app->menu_selection == 1) {
                app->screen = ScreenTags;
                app->tag_selection = app->equipped_tag;
            } else {
                app->screen = ScreenHighScore;
            }
        }
    } else if(app->screen == ScreenPlaying && event->key == InputKeyOk) {
        flappy_tag_flap(app);
    } else if(app->screen == ScreenPaused && event->key == InputKeyOk) {
        app->screen = ScreenPlaying;
        app->last_tick = furi_get_tick();
    } else if(app->screen == ScreenGameOver && event->key == InputKeyOk) {
        flappy_tag_start_run(app);
        flappy_tag_flap(app);
    } else if(app->screen == ScreenTags) {
        if(event->key == InputKeyUp) {
            app->tag_selection = (uint8_t)((app->tag_selection + TAG_COUNT - 1U) % TAG_COUNT);
        } else if(event->key == InputKeyDown) {
            app->tag_selection = (uint8_t)((app->tag_selection + 1U) % TAG_COUNT);
        } else if(event->key == InputKeyOk) {
            uint32_t bit = 1U << app->tag_selection;
            if((app->unlocked_tags & bit) != 0) {
                app->equipped_tag = app->tag_selection;
                flappy_tag_save(app);
            } else if(app->high_score >= tag_info[app->tag_selection].score_to_unlock) {
                app->unlocked_tags |= bit;
                app->equipped_tag = app->tag_selection;
                flappy_tag_save(app);
            }
        }
    } else if(app->screen == ScreenHighScore && event->key == InputKeyOk) {
        app->screen = ScreenMenu;
    }
    view_port_update(app->view_port);
}

static void flappy_tag_input_callback(InputEvent* event, void* context) {
    FlappyTagApp* app = context;
    if(event->key == InputKeyBack && event->type == InputTypeLong) {
        flappy_tag_post_exit(app);
        return;
    }

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    flappy_tag_handle_input(app, event);
    furi_mutex_release(app->mutex);
}

int32_t flappy_tag_app(void* context) {
    UNUSED(context);

    FlappyTagApp* app = malloc(sizeof(FlappyTagApp));
    furi_check(app);
    memset(app, 0, sizeof(FlappyTagApp));
    app->events = furi_message_queue_alloc(1, sizeof(GameEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->screen = ScreenMenu;
    app->running = true;
    app->unlocked_tags = 1U;
    app->random_state = furi_hal_random_get() | 1U;
    flappy_tag_load(app);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, flappy_tag_draw_callback, app);
    view_port_input_callback_set(app->view_port, flappy_tag_input_callback, app);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    app->timer = furi_timer_alloc(flappy_tag_timer_callback, FuriTimerTypePeriodic, app);
    bool timer_started = furi_timer_start(app->timer, furi_ms_to_ticks(FRAME_MS)) == FuriStatusOk;
    if(!timer_started) {
        FURI_LOG_E("FlappyTag", "Could not start frame timer");
        app->running = false;
    }
    view_port_update(app->view_port);

    while(app->running) {
        GameEvent event;
        if(furi_message_queue_get(app->events, &event, FuriWaitForever) != FuriStatusOk) {
            FURI_LOG_E("FlappyTag", "Frame event wait failed");
            break;
        }
        if(event.type == GameEventExit) {
            app->running = false;
        } else {
            uint32_t now = furi_get_tick();
            uint32_t frame_ticks = furi_ms_to_ticks(FRAME_MS);
            if(frame_ticks == 0) frame_ticks = 1;

            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->frame_remainder += now - app->last_tick;
            app->last_tick = now;
            uint32_t frames = app->frame_remainder / frame_ticks;
            app->frame_remainder %= frame_ticks;
            if(frames > 3) frames = 3;
            for(uint32_t i = 0; i < frames; i++) {
                flappy_tag_update_frame(app);
            }
            bool redraw = frames > 0;
            furi_mutex_release(app->mutex);
            if(redraw) view_port_update(app->view_port);
        }
    }

    furi_timer_stop(app->timer);
    furi_timer_free(app->timer);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->events);
    free(app);
    return timer_started ? 0 : -1;
}
