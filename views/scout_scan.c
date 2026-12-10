#include "scout_scan.h"
#include "scout_draw.h"
#include "../scout_kb.h"

#include <furi.h>

#define SCOUT_CHIP_TOP    (52)
#define SCOUT_CHIP_WIDTH  (62)
#define SCOUT_CHIP_HEIGHT (12)
#define SCOUT_DIVIDER_X   (58)
#define SCOUT_TEXT_X      (63)

struct ScoutScan {
    View* view;
    ScoutScanCallback callback;
    void* context;
};

// A ")" of radius r centred on cx, cy: the right third of a circle
static void scout_scan_draw_wave(Canvas* canvas, int32_t cx, int32_t cy, int32_t r) {
    const int32_t reach = r * 2 / 3;
    for(int32_t dy = -reach; dy <= reach; dy++) {
        int32_t dx = r;
        while(dx > 0 && dx * dx + dy * dy > r * r) {
            dx--;
        }
        canvas_draw_dot(canvas, cx + dx, cy + dy);
    }
}

static void scout_scan_draw_reader(Canvas* canvas, const ScoutScanModel* model) {
    // Reader with a display and a keypad
    canvas_draw_rframe(canvas, 4, 17, 22, 32, 3);
    canvas_draw_rframe(canvas, 8, 21, 14, 7, 1);
    for(int32_t row = 0; row < 3; row++) {
        for(int32_t col = 0; col < 3; col++) {
            canvas_draw_box(canvas, 9 + col * 5, 32 + row * 5, 2, 2);
        }
    }

    // Waves roll outwards while the reader talks, one stays lit otherwise
    uint8_t waves = 1;
    if(model->state == ScoutScanStateTalking) waves = 1 + (model->phase / 3) % 3;
    for(uint8_t i = 0; i < waves; i++) {
        scout_scan_draw_wave(canvas, 22, 33, 10 + i * 8);
    }
}

static void scout_scan_draw_chip(
    Canvas* canvas,
    int32_t x,
    const ScoutFilterInfo* info,
    uint16_t hits,
    uint8_t phase) {
    char count[8] = "";
    if(hits) {
        canvas_draw_rbox(canvas, x, SCOUT_CHIP_TOP, SCOUT_CHIP_WIDTH, SCOUT_CHIP_HEIGHT, 3);
        canvas_set_color(canvas, ColorWhite);
        snprintf(count, sizeof(count), "x%u", hits);
    } else {
        canvas_draw_rframe(canvas, x, SCOUT_CHIP_TOP, SCOUT_CHIP_WIDTH, SCOUT_CHIP_HEIGHT, 3);
        // Not seen yet: a dot runs along the bottom edge, under the text, while listening
        canvas_draw_dot(canvas, x + 4 + (phase % 18) * 3, SCOUT_CHIP_TOP + SCOUT_CHIP_HEIGHT - 2);
    }
    scout_draw_glyph(canvas, hits ? ScoutGlyphCheck : ScoutGlyphDash, x + 3, SCOUT_CHIP_TOP + 1);
    canvas_draw_str(canvas, x + 15, SCOUT_CHIP_TOP + 9, info->chip);
    canvas_draw_str_aligned(
        canvas, x + SCOUT_CHIP_WIDTH - 4, SCOUT_CHIP_TOP + 9, AlignRight, AlignBottom, count);
    canvas_set_color(canvas, ColorBlack);
}

static void scout_scan_draw(Canvas* canvas, void* data) {
    ScoutScanModel* model = data;
    canvas_clear(canvas);
    scout_draw_header(canvas, "Scanning", NULL);

    canvas_set_font(canvas, FontSecondary);
    char line[24];
    if(model->dropped) {
        snprintf(line, sizeof(line), "missed %lu", model->dropped);
        canvas_draw_str_aligned(canvas, 127, 10, AlignRight, AlignBottom, line);
    } else {
        canvas_draw_str_aligned(canvas, 127, 10, AlignRight, AlignBottom, model->tag);
    }

    scout_scan_draw_reader(canvas, model);
    canvas_draw_line(canvas, SCOUT_DIVIDER_X, 17, SCOUT_DIVIDER_X, 48);

    static const char* const states[] = {
        [ScoutScanStateWaiting] = "WAITING",
        [ScoutScanStateTalking] = "TALKING",
        [ScoutScanStateQuiet] = "QUIET",
    };
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, SCOUT_TEXT_X, 26, states[model->state]);

    canvas_set_font(canvas, FontSecondary);
    if(model->state == ScoutScanStateWaiting) {
        canvas_draw_str(canvas, SCOUT_TEXT_X, 37, "Hold Flipper");
        canvas_draw_str(canvas, SCOUT_TEXT_X, 46, "to the reader");
    } else {
        snprintf(line, sizeof(line), "Polls: %u", model->polls);
        canvas_draw_str(canvas, SCOUT_TEXT_X, 37, line);
        snprintf(line, sizeof(line), "Frames: %lu", model->frames);
        canvas_draw_str(canvas, SCOUT_TEXT_X, 46, line);
    }

    for(size_t i = 0; i < ScoutFilterCount; i++) {
        scout_scan_draw_chip(
            canvas,
            (int32_t)i * (SCOUT_CHIP_WIDTH + 4),
            &scout_kb_filters[i],
            model->hits[i],
            model->phase);
    }
}

static bool scout_scan_input(InputEvent* event, void* context) {
    ScoutScan* scan = context;
    if(event->type == InputTypeShort && event->key == InputKeyOk && scan->callback) {
        scan->callback(scan->context, SCOUT_SCAN_EVENT_DONE);
        return true;
    }
    return false;
}

ScoutScan* scout_scan_alloc(void) {
    ScoutScan* scan = malloc(sizeof(ScoutScan));
    scan->callback = NULL;
    scan->context = NULL;
    scan->view = view_alloc();
    view_allocate_model(scan->view, ViewModelTypeLocking, sizeof(ScoutScanModel));
    view_set_context(scan->view, scan);
    view_set_draw_callback(scan->view, scout_scan_draw);
    view_set_input_callback(scan->view, scout_scan_input);
    return scan;
}

void scout_scan_free(ScoutScan* scan) {
    furi_check(scan);
    view_free(scan->view);
    free(scan);
}

View* scout_scan_get_view(ScoutScan* scan) {
    furi_check(scan);
    return scan->view;
}

void scout_scan_set_callback(ScoutScan* scan, ScoutScanCallback callback, void* context) {
    furi_check(scan);
    scan->callback = callback;
    scan->context = context;
}

void scout_scan_update(ScoutScan* scan, const ScoutScanModel* model) {
    furi_check(scan);
    furi_check(model);
    with_view_model(scan->view, ScoutScanModel * shown, { *shown = *model; }, true);
}
