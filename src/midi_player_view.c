#include "midi_player_view.h"

#include <furi.h>
#include <gui/elements.h>

#include <stdio.h>
#include <stdlib.h>

#define KEYBOARD_X            (2)
#define KEYBOARD_Y            (14)
#define KEYBOARD_OCTAVES      (2U)
#define KEYBOARD_WHITE_KEYS   (7U * KEYBOARD_OCTAVES)
#define KEYBOARD_KEY_WIDTH    (7)
#define KEYBOARD_KEY_HEIGHT   (16)
#define KEYBOARD_BLACK_WIDTH  (5)
#define KEYBOARD_BLACK_HEIGHT (9)
#define KEYBOARD_FIRST_NOTE   (60U)

#define TITLE_SCROLL_UPDATES (4U) // View updates per scrolled character

struct MidiPlayerView {
    View* view;
    MidiPlayerViewInputCallback input_callback;
    void* input_context;
};

typedef struct {
    MidiPlayerState state;
    FuriString* title;
    size_t title_scroll;
} MidiPlayerViewModel;

static const char* const note_names[12] =
    {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

// Position of each semitone on the keyboard. Black keys sit after the given white key.
static const uint8_t semitone_white_key[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
static const bool semitone_is_black[12] =
    {false, true, false, true, false, false, true, false, true, false, true, false};

/** Move a note by whole octaves until it is on the drawn keyboard. */
static uint8_t midi_player_view_fold_note(uint8_t note) {
    while(note < KEYBOARD_FIRST_NOTE) {
        note += 12U;
    }
    while(note >= KEYBOARD_FIRST_NOTE + 12U * KEYBOARD_OCTAVES) {
        note -= 12U;
    }
    return note - KEYBOARD_FIRST_NOTE;
}

static void midi_player_view_draw_keyboard(Canvas* canvas, const MidiPlayerState* state) {
    const uint8_t pressed = state->has_note ? midi_player_view_fold_note(state->note) : 0xFFU;

    canvas_draw_frame(
        canvas,
        KEYBOARD_X,
        KEYBOARD_Y,
        KEYBOARD_WHITE_KEYS * KEYBOARD_KEY_WIDTH + 1,
        KEYBOARD_KEY_HEIGHT);
    for(size_t i = 1U; i < KEYBOARD_WHITE_KEYS; i++) {
        const int32_t x = KEYBOARD_X + (int32_t)i * KEYBOARD_KEY_WIDTH;
        canvas_draw_line(canvas, x, KEYBOARD_Y, x, KEYBOARD_Y + KEYBOARD_KEY_HEIGHT - 1);
    }

    for(uint8_t key = 0U; key < 12U * KEYBOARD_OCTAVES; key++) {
        const uint8_t semitone = key % 12U;
        const int32_t x =
            KEYBOARD_X + KEYBOARD_KEY_WIDTH * (semitone_white_key[semitone] + 7 * (key / 12U));
        if(!semitone_is_black[semitone]) {
            if(key == pressed) {
                canvas_draw_box(
                    canvas,
                    x + 2,
                    KEYBOARD_Y + KEYBOARD_BLACK_HEIGHT + 1,
                    KEYBOARD_KEY_WIDTH - 3,
                    KEYBOARD_KEY_HEIGHT - KEYBOARD_BLACK_HEIGHT - 3);
            }
            continue;
        }

        const int32_t black_x = x + KEYBOARD_KEY_WIDTH - KEYBOARD_BLACK_WIDTH / 2;
        canvas_draw_box(canvas, black_x, KEYBOARD_Y, KEYBOARD_BLACK_WIDTH, KEYBOARD_BLACK_HEIGHT);
        if(key == pressed) {
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_box(
                canvas,
                black_x + 1,
                KEYBOARD_Y + 1,
                KEYBOARD_BLACK_WIDTH - 2,
                KEYBOARD_BLACK_HEIGHT - 2);
            canvas_set_color(canvas, ColorBlack);
        }
    }
}

static void
    midi_player_view_draw_time(Canvas* canvas, int32_t x, int32_t y, Align align, uint32_t time_ms) {
    char text[16];
    const uint32_t seconds = time_ms / 1000U;
    snprintf(text, sizeof(text), "%lu:%02lu", seconds / 60U, seconds % 60U);
    canvas_draw_str_aligned(canvas, x, y, align, AlignBottom, text);
}

static void midi_player_view_draw_progress(Canvas* canvas, const MidiPlayerState* state) {
    const int32_t bar_x = 30;
    const int32_t bar_y = 43;
    const int32_t bar_width = 68;

    midi_player_view_draw_time(canvas, 2, 50, AlignLeft, state->position_ms);
    midi_player_view_draw_time(canvas, 126, 50, AlignRight, state->duration_ms);

    canvas_draw_frame(canvas, bar_x, bar_y, bar_width, 6);
    if(state->duration_ms > 0U) {
        const uint64_t filled =
            (uint64_t)(bar_width - 4) * state->position_ms / state->duration_ms;
        canvas_draw_box(canvas, bar_x + 2, bar_y + 2, (size_t)filled, 2);
    }
}

static void midi_player_view_draw_song(Canvas* canvas, const MidiPlayerState* state) {
    char text[16];

    midi_player_view_draw_keyboard(canvas, state);
    if(state->has_note) {
        canvas_set_font(canvas, FontPrimary);
        snprintf(text, sizeof(text), "%s%d", note_names[state->note % 12U], state->note / 12 - 1);
        canvas_draw_str_aligned(canvas, 126, 26, AlignRight, AlignBottom, text);
        canvas_set_font(canvas, FontSecondary);
    }

    const char* status = state->mode == MidiPlayerModeArpeggio ? "Arpeggio" : "Melody";
    if(state->status == MidiPlayerStatusPaused) {
        status = "Paused";
    } else if(state->status == MidiPlayerStatusDone) {
        status = "Finished";
    }
    canvas_draw_str(canvas, 2, 40, status);

    snprintf(text, sizeof(text), "Vol %u%%", state->volume_percent);
    canvas_draw_str_aligned(canvas, 126, 40, AlignRight, AlignBottom, text);

    midi_player_view_draw_progress(canvas, state);
}

static void midi_player_view_draw_callback(Canvas* canvas, void* context) {
    MidiPlayerViewModel* model = context;
    const MidiPlayerState* state = &model->state;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    elements_scrollable_text_line(
        canvas, 2, 10, 124, model->title, model->title_scroll / TITLE_SCROLL_UPDATES, false);
    canvas_set_font(canvas, FontSecondary);

    switch(state->status) {
    case MidiPlayerStatusStopped:
    case MidiPlayerStatusLoading:
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, "Loading...");
        break;
    case MidiPlayerStatusError:
        canvas_draw_str_aligned(canvas, 64, 25, AlignCenter, AlignCenter, "Cannot play song:");
        canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignCenter, state->error);
        elements_button_center(canvas, "Retry");
        break;
    case MidiPlayerStatusDone:
        midi_player_view_draw_song(canvas, state);
        elements_button_center(canvas, "Replay");
        break;
    case MidiPlayerStatusPlaying:
    case MidiPlayerStatusPaused:
        midi_player_view_draw_song(canvas, state);
        elements_button_left(canvas, "-5s");
        elements_button_center(canvas, state->status == MidiPlayerStatusPaused ? "Play" : "Pause");
        elements_button_right(canvas, "+5s");
        break;
    }
}

static bool midi_player_view_input_callback(InputEvent* event, void* context) {
    MidiPlayerView* player_view = context;
    if(event->key == InputKeyBack) {
        return false;
    }
    if(player_view->input_callback) {
        player_view->input_callback(event->key, event->type, player_view->input_context);
    }
    return true;
}

MidiPlayerView* midi_player_view_alloc(void) {
    MidiPlayerView* player_view = malloc(sizeof(MidiPlayerView));
    player_view->input_callback = NULL;
    player_view->input_context = NULL;
    player_view->view = view_alloc();
    view_allocate_model(player_view->view, ViewModelTypeLocking, sizeof(MidiPlayerViewModel));
    view_set_context(player_view->view, player_view);
    view_set_draw_callback(player_view->view, midi_player_view_draw_callback);
    view_set_input_callback(player_view->view, midi_player_view_input_callback);
    with_view_model(
        player_view->view,
        MidiPlayerViewModel * model,
        { model->title = furi_string_alloc(); },
        false);
    return player_view;
}

void midi_player_view_free(MidiPlayerView* player_view) {
    with_view_model(
        player_view->view, MidiPlayerViewModel * model, { furi_string_free(model->title); }, false);
    view_free(player_view->view);
    free(player_view);
}

View* midi_player_view_get_view(MidiPlayerView* player_view) {
    return player_view->view;
}

void midi_player_view_set_input_callback(
    MidiPlayerView* player_view,
    MidiPlayerViewInputCallback callback,
    void* context) {
    player_view->input_callback = callback;
    player_view->input_context = context;
}

void midi_player_view_set_title(MidiPlayerView* player_view, const char* title) {
    with_view_model(
        player_view->view,
        MidiPlayerViewModel * model,
        {
            furi_string_set_str(model->title, title);
            model->title_scroll = 0U;
        },
        true);
}

void midi_player_view_update(MidiPlayerView* player_view, const MidiPlayerState* state) {
    with_view_model(
        player_view->view,
        MidiPlayerViewModel * model,
        {
            model->state = *state;
            model->title_scroll++;
        },
        true);
}
