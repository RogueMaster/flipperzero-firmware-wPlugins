#include "scout_scan.h"
#include "scout_draw.h"
#include "../scout_kb.h"

#include <furi.h>

#define SCOUT_CHIP_TOP    (52)
#define SCOUT_CHIP_GAP    (1)
#define SCOUT_CHIP_HEIGHT (12)
#define SCOUT_DIVIDER_X   (58)
#define SCOUT_TEXT_X      (63)

struct ScoutScan {
    View* view;
    ScoutScanCallback callback;
    void* context;
};

typedef struct {
    char file[SCOUT_DUMP_FILE_MAX];
    char tag[SCOUT_DUMP_NAME_MAX];
    uint32_t filters; // the reader's: one chip each
    ScoutScanStatus status;
    uint8_t waves;
} ScoutScanModel;

// A ")" of radius r centred on cx, cy: about a quarter of a circle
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

// Fast while talking, slow while waiting so it looks alive, one wave when quiet, none when done
static uint8_t scout_scan_waves(ScoutScanState state, uint8_t phase) {
    switch(state) {
    case ScoutScanStateTalking:
        return 1 + (phase / 3) % 3;
    case ScoutScanStateWaiting:
        return 1 + (phase / 10) % 3;
    case ScoutScanStateQuiet:
        break;
    case ScoutScanStateDone:
        return 0;
    }
    return 1;
}

// A check in a disc where the waves were: the reader is done
static void scout_scan_draw_done_badge(Canvas* canvas) {
    const int32_t cx = 42;
    const int32_t cy = 33;
    canvas_draw_disc(canvas, cx, cy, 7);
    canvas_set_color(canvas, ColorWhite);
    scout_draw_glyph(canvas, ScoutGlyphCheck, cx - 4, cy - 4);
    canvas_set_color(canvas, ColorBlack);
}

// "[OK] Results": a key in an inverted box, then what it does. key is NULL for Left's arrow
static void scout_scan_draw_hint(Canvas* canvas, int32_t y, const char* key, const char* what) {
    canvas_draw_rbox(canvas, SCOUT_TEXT_X, y - 8, 15, 10, 2);
    canvas_set_color(canvas, ColorWhite);
    if(key) {
        canvas_draw_str(canvas, SCOUT_TEXT_X + 2, y, key);
    } else {
        scout_draw_arrow(canvas, SCOUT_TEXT_X + 6, y - 7, true);
    }
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str(canvas, SCOUT_TEXT_X + 18, y, what);
}

static void scout_scan_draw_reader(Canvas* canvas, uint8_t waves) {
    // Reader with a display and a keypad
    canvas_draw_rframe(canvas, 4, 17, 22, 32, 3);
    canvas_draw_rframe(canvas, 8, 21, 14, 7, 1);
    for(int32_t row = 0; row < 3; row++) {
        for(int32_t col = 0; col < 3; col++) {
            canvas_draw_box(canvas, 9 + col * 5, 32 + row * 5, 2, 2);
        }
    }
    for(uint8_t i = 0; i < waves; i++) {
        scout_scan_draw_wave(canvas, 22, 33, 10 + i * 8);
    }
}

// Filled once the reader ran the filter, "?" while the firmware can't see it. No count: three
// 42 px chips leave no room for one, and Results has it
static void scout_scan_draw_chip(
    Canvas* canvas,
    int32_t x,
    int32_t width,
    const ScoutFilterInfo* info,
    bool hit,
    bool watched) {
    char label[8];
    snprintf(label, sizeof(label), "%s%s", info->chip, hit || watched ? "" : "?");
    if(hit) {
        canvas_draw_rbox(canvas, x, SCOUT_CHIP_TOP, width, SCOUT_CHIP_HEIGHT, 3);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, x, SCOUT_CHIP_TOP, width, SCOUT_CHIP_HEIGHT, 3);
    }
    canvas_draw_str_aligned(
        canvas, x + width / 2, SCOUT_CHIP_TOP + 9, AlignCenter, AlignBottom, label);
    canvas_set_color(canvas, ColorBlack);
}

static void scout_scan_draw(Canvas* canvas, void* data) {
    const ScoutScanModel* model = data;
    const ScoutScanStatus* status = &model->status;
    canvas_clear(canvas);

    // The file as title (the state word says it is scanning); lost frames replace the type
    char line[24];
    const char* info = model->tag;
    if(status->dropped) {
        snprintf(line, sizeof(line), "missed %lu", status->dropped);
        info = line;
    }
    scout_draw_header_info(canvas, model->file, info);

    scout_scan_draw_reader(canvas, model->waves);
    if(status->state == ScoutScanStateDone) scout_scan_draw_done_badge(canvas);
    canvas_draw_line(canvas, SCOUT_DIVIDER_X, 17, SCOUT_DIVIDER_X, 48);

    static const char* const states[] = {
        [ScoutScanStateWaiting] = "WAITING",
        [ScoutScanStateTalking] = "TALKING",
        [ScoutScanStateQuiet] = "QUIET",
        [ScoutScanStateDone] = "DONE",
    };
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, SCOUT_TEXT_X, 26, states[status->state]);

    canvas_set_font(canvas, FontSecondary);
    if(status->state == ScoutScanStateWaiting) {
        canvas_draw_str(canvas, SCOUT_TEXT_X, 37, "Hold Flipper");
        canvas_draw_str(canvas, SCOUT_TEXT_X, 46, "to the reader");
    } else if(status->state == ScoutScanStateDone) {
        // Results has the counts
        scout_scan_draw_hint(canvas, 37, NULL, "Again");
        scout_scan_draw_hint(canvas, 48, "OK", "Results");
    } else {
        snprintf(line, sizeof(line), "Polls: %u", status->polls);
        canvas_draw_str(canvas, SCOUT_TEXT_X, 37, line);
        snprintf(line, sizeof(line), "Frames: %lu", status->frames);
        canvas_draw_str(canvas, SCOUT_TEXT_X, 46, line);
    }

    // The chips share the row
    const int32_t chips = __builtin_popcount(model->filters);
    if(!chips) return;
    const int32_t width = (128 + SCOUT_CHIP_GAP) / chips - SCOUT_CHIP_GAP;
    int32_t x = 0;
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(model->filters & SCOUT_FILTER_BIT(i))) continue;
        scout_scan_draw_chip(
            canvas,
            x,
            width,
            &scout_kb_filters[i],
            status->hits[i],
            status->watched & SCOUT_FILTER_BIT(i));
        x += width + SCOUT_CHIP_GAP;
    }
}

static bool scout_scan_input(InputEvent* event, void* context) {
    ScoutScan* scan = context;
    if(event->type != InputTypeShort || !scan->callback) return false;
    if(event->key == InputKeyOk) {
        scan->callback(scan->context, SCOUT_SCAN_EVENT_DONE);
        return true;
    }
    if(event->key == InputKeyLeft) {
        scan->callback(scan->context, SCOUT_SCAN_EVENT_AGAIN);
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

void scout_scan_set_dump(ScoutScan* scan, const ScoutDump* dump) {
    furi_check(scan);
    furi_check(dump);
    with_view_model(
        scan->view,
        ScoutScanModel * model,
        {
            strlcpy(model->file, dump->file, sizeof(model->file));
            strlcpy(model->tag, dump->name, sizeof(model->tag));
            model->filters = scout_rules_reader_filters(dump->reader);
        },
        true);
}

// Field by field: memcmp would also compare padding
static bool scout_scan_status_equal(const ScoutScanStatus* a, const ScoutScanStatus* b) {
    return a->state == b->state && a->polls == b->polls && a->frames == b->frames &&
           a->dropped == b->dropped && a->watched == b->watched &&
           memcmp(a->hits, b->hits, sizeof(a->hits)) == 0;
}

void scout_scan_update(ScoutScan* scan, const ScoutScanStatus* status, uint8_t phase) {
    furi_check(scan);
    furi_check(status);
    const uint8_t waves = scout_scan_waves(status->state, phase);
    // Most ticks change nothing on screen, and a redraw costs ~4 ms of drawing and SPI
    bool changed = false;
    with_view_model(
        scan->view,
        ScoutScanModel * model,
        {
            changed = model->waves != waves || !scout_scan_status_equal(&model->status, status);
            model->status = *status;
            model->waves = waves;
        },
        changed);
}
