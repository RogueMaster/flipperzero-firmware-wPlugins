#include "scout_scan.h"
#include "scout_draw.h"
#include "../scout_kb.h"

#include <furi.h>

#define SCOUT_CHIP_TOP    (52)
#define SCOUT_CHIP_WIDTH  (42)
#define SCOUT_CHIP_STEP   (SCOUT_CHIP_WIDTH + 1)
#define SCOUT_CHIP_HEIGHT (12)
#define SCOUT_DIVIDER_X   (58)
#define SCOUT_TEXT_X      (63)

#define SCOUT_CHIPS_WIDTH (SCOUT_CHIP_STEP * ScoutFilterCount - 1)
_Static_assert(SCOUT_CHIPS_WIDTH <= 128, "the filter chips fit the 128 px row");

struct ScoutScan {
    View* view;
    ScoutScanCallback callback;
    void* context;
};

typedef struct {
    char file[SCOUT_DUMP_FILE_MAX];
    char tag[SCOUT_DUMP_NAME_MAX];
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

// Fast while talking, slow while waiting so it looks alive, one wave when quiet
static uint8_t scout_scan_waves(ScoutScanState state, uint8_t phase) {
    switch(state) {
    case ScoutScanStateTalking:
        return 1 + (phase / 3) % 3;
    case ScoutScanStateWaiting:
        return 1 + (phase / 10) % 3;
    case ScoutScanStateQuiet:
        break;
    }
    return 1;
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
// chips leave no room for one, and Results has it
static void scout_scan_draw_chip(
    Canvas* canvas,
    int32_t x,
    const ScoutFilterInfo* info,
    bool hit,
    bool watched) {
    char label[8];
    snprintf(label, sizeof(label), "%s%s", info->chip, hit || watched ? "" : "?");
    if(hit) {
        canvas_draw_rbox(canvas, x, SCOUT_CHIP_TOP, SCOUT_CHIP_WIDTH, SCOUT_CHIP_HEIGHT, 3);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, x, SCOUT_CHIP_TOP, SCOUT_CHIP_WIDTH, SCOUT_CHIP_HEIGHT, 3);
    }
    canvas_draw_str_aligned(
        canvas, x + SCOUT_CHIP_WIDTH / 2, SCOUT_CHIP_TOP + 9, AlignCenter, AlignBottom, label);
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
    canvas_draw_line(canvas, SCOUT_DIVIDER_X, 17, SCOUT_DIVIDER_X, 48);

    static const char* const states[] = {
        [ScoutScanStateWaiting] = "WAITING",
        [ScoutScanStateTalking] = "TALKING",
        [ScoutScanStateQuiet] = "QUIET",
    };
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, SCOUT_TEXT_X, 26, states[status->state]);

    canvas_set_font(canvas, FontSecondary);
    if(status->state == ScoutScanStateWaiting) {
        canvas_draw_str(canvas, SCOUT_TEXT_X, 37, "Hold Flipper");
        canvas_draw_str(canvas, SCOUT_TEXT_X, 46, "to the reader");
    } else {
        snprintf(line, sizeof(line), "Polls: %u", status->polls);
        canvas_draw_str(canvas, SCOUT_TEXT_X, 37, line);
        snprintf(line, sizeof(line), "Frames: %lu", status->frames);
        canvas_draw_str(canvas, SCOUT_TEXT_X, 46, line);
    }

    for(size_t i = 0; i < ScoutFilterCount; i++) {
        scout_scan_draw_chip(
            canvas,
            (int32_t)i * SCOUT_CHIP_STEP,
            &scout_kb_filters[i],
            status->hits[i],
            status->watched & SCOUT_FILTER_BIT(i));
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

void scout_scan_set_dump(ScoutScan* scan, const ScoutDump* dump) {
    furi_check(scan);
    furi_check(dump);
    with_view_model(
        scan->view,
        ScoutScanModel * model,
        {
            strlcpy(model->file, dump->file, sizeof(model->file));
            strlcpy(model->tag, dump->name, sizeof(model->tag));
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
