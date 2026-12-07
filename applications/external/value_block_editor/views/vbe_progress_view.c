#include "vbe_progress_view.h"

#include <furi.h>
#include <gui/canvas.h>
#include <stdio.h>
#include <string.h>

struct VbeProgressView {
    View* view;
};

typedef enum {
    ModeRead, // waiting for the card, then the reading progress (waiting flag)
    ModeTap,
    ModeWrite,
} Mode;

typedef struct {
    Mode mode;
    bool verifying;
    uint8_t index;
    uint8_t total;
    char label[32];
    bool waiting;
    char uid[21];
    char key_file[32];
    uint8_t sector;
    uint8_t keys_found;
} VbeProgressModel;

static void draw_card_icon(Canvas* canvas, int x, int y) {
    canvas_draw_frame(canvas, x, y, 30, 19);
    canvas_draw_box(canvas, x + 4, y + 5, 8, 6);
    canvas_draw_line(canvas, x + 4, y + 14, x + 21, y + 14);
    for(int k = 0; k < 3; k++) {
        canvas_draw_line(canvas, x + 34 + k * 4, y + 5 - k * 2, x + 34 + k * 4, y + 13 + k * 2);
    }
}

static void vbe_progress_draw(Canvas* canvas, void* _model) {
    VbeProgressModel* m = _model;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);

    if(m->mode == ModeTap) {
        canvas_draw_str(canvas, 2, 9, "Write to card");
        canvas_draw_line(canvas, 0, 11, 127, 11);
        draw_card_icon(canvas, 44, 16);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 48, AlignCenter, AlignBottom, "Apply the same card");
        char line[32];
        snprintf(line, sizeof(line), "UID %s", m->uid);
        canvas_draw_str_aligned(canvas, 64, 58, AlignCenter, AlignBottom, line);
        return;
    }
    if(m->mode == ModeWrite) {
        canvas_draw_str(canvas, 2, 9, m->verifying ? "Verifying" : "Writing");
        canvas_draw_line(canvas, 0, 11, 127, 11);
        canvas_set_font(canvas, FontSecondary);
        char line[32];
        snprintf(line, sizeof(line), "Block %d of %d", m->index, m->total);
        canvas_draw_str_aligned(canvas, 64, 24, AlignCenter, AlignBottom, line);
        canvas_draw_str_aligned(canvas, 64, 35, AlignCenter, AlignBottom, m->label);
        canvas_draw_frame(canvas, 8, 40, 112, 8);
        const uint8_t done = m->index > 0 ? m->index - 1 : 0;
        canvas_draw_box(
            canvas, 10, 42, m->total ? (108 * (m->verifying ? m->index : done)) / m->total : 0, 4);
        canvas_draw_str_aligned(canvas, 64, 61, AlignCenter, AlignBottom, "Hold card still");
        return;
    }

    if(m->waiting) {
        canvas_draw_str(canvas, 2, 9, "Read card");
        canvas_draw_line(canvas, 0, 11, 127, 11);
        draw_card_icon(canvas, 44, 18);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, 64, 50, AlignCenter, AlignBottom, "Apply card to the back");
        return;
    }

    char head[32];
    snprintf(head, sizeof(head), "Reading %s", m->uid);
    canvas_draw_str(canvas, 2, 9, head);
    canvas_draw_line(canvas, 0, 11, 127, 11);

    canvas_set_font(canvas, FontSecondary);
    char line[32];
    snprintf(line, sizeof(line), "Sector %d/16", m->sector + 1 > 16 ? 16 : m->sector + 1);
    canvas_draw_str(canvas, 4, 24, line);
    snprintf(line, sizeof(line), "Keys %d/32", m->keys_found);
    canvas_draw_str_aligned(canvas, 124, 24, AlignRight, AlignBottom, line);

    char kf[40];
    snprintf(kf, sizeof(kf), "Keys: %s", m->key_file);
    while(strlen(kf) > 4 && canvas_string_width(canvas, kf) > 120) {
        kf[strlen(kf) - 2] = '.';
        kf[strlen(kf) - 1] = '\0';
    }
    canvas_draw_str(canvas, 4, 35, kf);

    canvas_draw_frame(canvas, 8, 40, 112, 8);
    canvas_draw_box(canvas, 10, 42, (108 * m->sector) / 16, 4);
    canvas_draw_str_aligned(canvas, 64, 61, AlignCenter, AlignBottom, "Don't move the card");
}

VbeProgressView* vbe_progress_view_alloc(void) {
    VbeProgressView* v = malloc(sizeof(VbeProgressView));
    v->view = view_alloc();
    view_set_context(v->view, v);
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(VbeProgressModel));
    view_set_draw_callback(v->view, vbe_progress_draw);
    return v;
}

void vbe_progress_view_free(VbeProgressView* v) {
    furi_assert(v);
    view_free(v->view);
    free(v);
}

View* vbe_progress_view_get_view(VbeProgressView* v) {
    furi_assert(v);
    return v->view;
}

void vbe_progress_view_reset(VbeProgressView* v, const char* key_file) {
    furi_assert(v);
    with_view_model(
        v->view,
        VbeProgressModel * m,
        {
            memset(m, 0, sizeof(*m));
            m->waiting = true;
            snprintf(m->key_file, sizeof(m->key_file), "%s", key_file);
        },
        true);
}

void vbe_progress_view_set_progress(
    VbeProgressView* v,
    const char* uid,
    uint8_t sector,
    uint8_t keys_found) {
    furi_assert(v);
    with_view_model(
        v->view,
        VbeProgressModel * m,
        {
            m->waiting = uid[0] == '\0';
            snprintf(m->uid, sizeof(m->uid), "%s", uid);
            m->sector = sector > 15 ? 15 : sector;
            m->keys_found = keys_found;
        },
        true);
}

void vbe_progress_view_set_tap(VbeProgressView* v, const char* uid) {
    furi_assert(v);
    with_view_model(
        v->view,
        VbeProgressModel * m,
        {
            memset(m, 0, sizeof(*m));
            m->mode = ModeTap;
            snprintf(m->uid, sizeof(m->uid), "%s", uid);
        },
        true);
}

void vbe_progress_view_set_write(
    VbeProgressView* v,
    uint8_t index,
    uint8_t total,
    bool verifying,
    const char* label) {
    furi_assert(v);
    with_view_model(
        v->view,
        VbeProgressModel * m,
        {
            m->mode = ModeWrite;
            m->index = index;
            m->total = total;
            m->verifying = verifying;
            snprintf(m->label, sizeof(m->label), "%s", label);
        },
        true);
}
