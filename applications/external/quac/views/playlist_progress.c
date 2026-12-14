#include "playlist_progress.h"

#include <gui/elements.h>

#define PLAYLIST_HISTORY_ROWS  3
#define PLAYLIST_HISTORY_WIDTH 128
#define PLAYLIST_LABEL_MAX     255U

struct PlaylistProgress {
    View* view;
};

typedef struct {
    FuriString* playlist;
    FuriString* current;
    FuriString* position;
    char history[PLAYLIST_HISTORY_ROWS][PLAYLIST_HISTORY_WIDTH];
    uint32_t index;
    uint32_t total;
    size_t scroll;
    size_t current_scroll;
    bool stopping;
    bool scrolling;
} PlaylistProgressModel;

static bool
    playlist_draw_label(Canvas* canvas, int x, int y, size_t width, FuriString* text, size_t ticks) {
    const char* label = furi_string_get_cstr(text);
    if(canvas_string_width(canvas, label) <= width) {
        canvas_draw_str(canvas, x, y, label);
        return false;
    }
    size_t scroll = ticks > 10 ? (ticks - 10) / 2 : 0;
    elements_scrollable_text_line(canvas, x, y, width, text, scroll, false);
    return true;
}

static void playlist_progress_draw(Canvas* canvas, void* context) {
    PlaylistProgressModel* model = context;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    model->scrolling = playlist_draw_label(canvas, 1, 8, 126, model->playlist, model->scroll);

    canvas_draw_rbox(canvas, 1, 12, 126, 12, 2);
    canvas_set_color(canvas, ColorWhite);
    model->scrolling |=
        playlist_draw_label(canvas, 3, 21, 122, model->current, model->current_scroll);
    canvas_set_color(canvas, ColorBlack);
    for(size_t i = 0; i < PLAYLIST_HISTORY_ROWS; ++i) {
        canvas_draw_str(canvas, 3, 33 + i * 9, model->history[PLAYLIST_HISTORY_ROWS - 1 - i]);
    }
    if(model->stopping) {
        canvas_draw_str(canvas, 1, 63, "Stopping after this entry...");
    } else {
        elements_string_fit_width(canvas, model->position, 46);
        const char* position = furi_string_get_cstr(model->position);
        canvas_draw_str(canvas, 1, 63, position);
        size_t start = canvas_string_width(canvas, position) + 5;
        size_t width = 98 - start;
        canvas_draw_box(canvas, start, 59, width, 1);
        if(model->total) {
            size_t offset = (uint64_t)MIN(model->index, model->total) * (width - 2) / model->total;
            canvas_draw_box(canvas, start + offset, 57, 2, 5);
        }
        canvas_draw_str(canvas, 105, 63, "Back");
    }
}

PlaylistProgress* playlist_progress_alloc(void) {
    PlaylistProgress* progress = malloc(sizeof(PlaylistProgress));
    progress->view = view_alloc();
    view_allocate_model(progress->view, ViewModelTypeLocking, sizeof(PlaylistProgressModel));
    view_set_draw_callback(progress->view, playlist_progress_draw);
    with_view_model(
        progress->view,
        PlaylistProgressModel * model,
        {
            model->playlist = furi_string_alloc();
            model->current = furi_string_alloc();
            model->position = furi_string_alloc();
        },
        false);
    return progress;
}

void playlist_progress_free(PlaylistProgress* progress) {
    with_view_model(
        progress->view,
        PlaylistProgressModel * model,
        {
            furi_string_free(model->playlist);
            furi_string_free(model->current);
            furi_string_free(model->position);
        },
        false);
    view_free(progress->view);
    free(progress);
}

View* playlist_progress_get_view(PlaylistProgress* progress) {
    return progress->view;
}

void playlist_progress_reset(PlaylistProgress* progress, const char* playlist) {
    with_view_model(
        progress->view,
        PlaylistProgressModel * model,
        {
            furi_string_set_strn(
                model->playlist, playlist, MIN(strlen(playlist), PLAYLIST_LABEL_MAX));
            furi_string_set_str(model->current, "Starting...");
            furi_string_set_str(model->position, "[0/0]");
            memset(model->history, 0, sizeof(model->history));
            model->index = 0;
            model->total = 0;
            model->scroll = 0;
            model->current_scroll = 0;
            model->stopping = false;
            model->scrolling = false;
        },
        true);
}

void playlist_progress_report(
    void* context,
    PlaylistPlaybackEvent event,
    const char* entry,
    uint32_t index,
    uint32_t total) {
    PlaylistProgress* progress = context;
    with_view_model(
        progress->view,
        PlaylistProgressModel * model,
        {
            if(event == PlaylistPlaybackEntryDone) {
                memmove(
                    model->history[0],
                    model->history[1],
                    sizeof(model->history) - PLAYLIST_HISTORY_WIDTH);
                strlcpy(
                    model->history[PLAYLIST_HISTORY_ROWS - 1],
                    furi_string_get_cstr(model->current),
                    PLAYLIST_HISTORY_WIDTH);
            } else {
                model->index = index;
                model->total = total;
                furi_string_printf(
                    model->position, "[%lu/%lu]", (unsigned long)index, (unsigned long)total);
            }
            if(event == PlaylistPlaybackEntry) {
                const char* slash = strrchr(entry, '/');
                const char* label = slash ? slash + 1 : entry;
                furi_string_set_strn(
                    model->current, label, MIN(strlen(label), PLAYLIST_LABEL_MAX));
                model->current_scroll = 0;
            }
        },
        true);
}

void playlist_progress_stop(PlaylistProgress* progress) {
    with_view_model(
        progress->view, PlaylistProgressModel * model, { model->stopping = true; }, true);
}

void playlist_progress_tick(PlaylistProgress* progress) {
    bool redraw;
    with_view_model(
        progress->view,
        PlaylistProgressModel * model,
        {
            ++model->scroll;
            ++model->current_scroll;
            redraw = model->scrolling;
        },
        redraw);
}
