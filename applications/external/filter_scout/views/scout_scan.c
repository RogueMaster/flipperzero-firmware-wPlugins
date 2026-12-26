#include "scout_scan.h"
#include "../ink/ink.h"
#include "scout_draw.h"
#include "../scout_kb.h"

#include <furi.h>

#define SCOUT_CHIP_TOP    (52)
#define SCOUT_CHIP_GAP    (1)
#define SCOUT_CHIP_HEIGHT (12)
// Each side of the label in the frame, at least: the chips share out the rest of the row
#define SCOUT_CHIP_PAD    (1)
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
    bool tag_test; // Test tag: file is the reader's name, tag the UID
    uint32_t filters; // the reader's: one chip each
    ScoutScanStatus status;
    uint8_t waves;
    const char* tp_note; // its header: covers the screen until OK or Back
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

// A glyph in a disc where the waves were: the check once done, the lock on TP's note
static void scout_scan_draw_badge(Canvas* canvas, ScoutGlyph glyph) {
    const int32_t cx = 42;
    const int32_t cy = 33;
    canvas_draw_disc(canvas, cx, cy, 7);
    canvas_set_color(canvas, ColorWhite);
    scout_draw_glyph(canvas, glyph, cx - 4, cy - 4);
    canvas_set_color(canvas, ColorBlack);
}

static void
    scout_scan_draw_text(Canvas* canvas, const char* title, const char* line1, const char* line2) {
    ink_verdict_text(canvas, SCOUT_TEXT_X, INK_W - SCOUT_TEXT_X, title, line1, line2);
    canvas_set_font(canvas, FontSecondary); // for the hints and the chips
}

// "[OK] Results": a key in an inverted box, then what it does. key is NULL for Right's arrow
static void scout_scan_draw_hint(Canvas* canvas, int32_t y, const char* key, const char* what) {
    canvas_draw_rbox(canvas, SCOUT_TEXT_X, y - 8, 15, 10, 2);
    canvas_set_color(canvas, ColorWhite);
    if(key) {
        canvas_draw_str(canvas, SCOUT_TEXT_X + 2, y, key);
    } else {
        // An arrow to the right, 3 px deep
        for(int32_t i = 0; i < 3; i++) {
            const int32_t x = SCOUT_TEXT_X + 6 + i;
            canvas_draw_line(canvas, x, y - 7 + i, x, y - 1 - i);
        }
    }
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_str(canvas, SCOUT_TEXT_X + 18, y, what);
}

// A card with its antenna coil and chip, where the reader would be
static void scout_scan_draw_card(Canvas* canvas, uint8_t waves) {
    canvas_draw_rframe(canvas, 4, 17, 22, 32, 3);
    canvas_draw_rframe(canvas, 7, 20, 16, 26, 2);
    canvas_draw_box(canvas, 12, 29, 6, 8);
    for(uint8_t i = 0; i < waves; i++) {
        scout_scan_draw_wave(canvas, 22, 33, 10 + i * 8);
    }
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

// Every other pixel of the frame
static void scout_scan_draw_dotted(Canvas* canvas, int32_t x, int32_t width) {
    const int32_t bottom = SCOUT_CHIP_TOP + SCOUT_CHIP_HEIGHT - 1;
    for(int32_t i = x + 2; i < x + width - 2; i += 2) {
        canvas_draw_dot(canvas, i, SCOUT_CHIP_TOP);
        canvas_draw_dot(canvas, i, bottom);
    }
    for(int32_t j = SCOUT_CHIP_TOP + 2; j < bottom - 1; j += 2) {
        canvas_draw_dot(canvas, x, j);
        canvas_draw_dot(canvas, x + width - 1, j);
    }
}

// Filled once the reader ran the filter, or the filter caught the tag; dotted while it can't
// tell. No count: the chips leave no room, and Results has it
static void scout_scan_draw_chip(
    Canvas* canvas,
    int32_t x,
    int32_t width,
    const ScoutFilterInfo* info,
    bool hit,
    bool watched) {
    if(hit) {
        canvas_draw_rbox(canvas, x, SCOUT_CHIP_TOP, width, SCOUT_CHIP_HEIGHT, 3);
        canvas_set_color(canvas, ColorWhite);
    } else if(!watched) {
        scout_scan_draw_dotted(canvas, x, width);
    } else {
        canvas_draw_rframe(canvas, x, SCOUT_CHIP_TOP, width, SCOUT_CHIP_HEIGHT, 3);
    }
    canvas_draw_str_aligned(
        canvas, x + width / 2, SCOUT_CHIP_TOP + 9, AlignCenter, AlignBottom, info->chip);
    canvas_set_color(canvas, ColorBlack);
}

// Laid out like the DONE screen: the reader's wave stops at a lock where its check goes
static void scout_scan_draw_tp_note(Canvas* canvas, const char* header) {
    ink_header(canvas, header, NULL);
    scout_scan_draw_reader(canvas, 1);
    scout_scan_draw_badge(canvas, ScoutGlyphLock);
    canvas_draw_line(canvas, SCOUT_DIVIDER_X, 17, SCOUT_DIVIDER_X, 48);
    scout_scan_draw_text(canvas, "Tag safe", "Reader wrote", "nothing.");
    scout_scan_draw_hint(canvas, 61, "OK", "Close");
}

static void scout_scan_draw(Canvas* canvas, void* data) {
    const ScoutScanModel* model = data;
    const ScoutScanStatus* status = &model->status;
    canvas_clear(canvas);
    if(model->tp_note) {
        scout_scan_draw_tp_note(canvas, model->tp_note);
        return;
    }

    // The file as title (the state word says it is scanning); lost frames replace the type
    char line[24];
    const char* info = model->tag;
    if(status->dropped) {
        snprintf(line, sizeof(line), "missed %lu", status->dropped);
        info = line;
    }
    canvas_set_font(canvas, FontSecondary);
    const int32_t room = INK_W - 8 - (int32_t)canvas_string_width(canvas, info);
    canvas_set_font(canvas, FontPrimary);
    if(model->tag_test && (int32_t)canvas_string_width(canvas, model->file) > room) {
        // Iron Logic and a 7-byte UID: the chips tell the reader, only the header the UID
        ink_header(canvas, info, NULL);
    } else {
        // The name goes in separately, so a long one is cut and the type stays whole: ink_header
        // would cut the type first
        ink_header(canvas, NULL, info);
        canvas_set_font(canvas, FontPrimary);
        ink_str_fit(canvas, 2, 11, model->file, room);
    }

    if(model->tag_test) {
        scout_scan_draw_card(canvas, model->waves);
    } else {
        scout_scan_draw_reader(canvas, model->waves);
    }
    if(status->state == ScoutScanStateDone) scout_scan_draw_badge(canvas, ScoutGlyphCheck);
    canvas_draw_line(canvas, SCOUT_DIVIDER_X, 17, SCOUT_DIVIDER_X, 48);

    static const char* const states[] = {
        [ScoutScanStateWaiting] = "WAITING",
        [ScoutScanStateTalking] = "TALKING",
        [ScoutScanStateQuiet] = "QUIET",
        [ScoutScanStateDone] = "DONE",
    };
    const bool testing = model->tag_test && status->state == ScoutScanStateTalking;
    const char* title = testing ? "TESTING" : states[status->state];
    if(status->state == ScoutScanStateWaiting) {
        scout_scan_draw_text(
            canvas,
            title,
            model->tag_test ? "Hold a tag" : "Hold Flipper",
            model->tag_test ? "to the back" : "to the reader");
    } else if(testing) {
        scout_scan_draw_text(canvas, title, "Keep the tag", "still");
    } else if(status->state == ScoutScanStateDone) {
        // Results has the counts
        scout_scan_draw_text(canvas, title, NULL, NULL);
        scout_scan_draw_hint(canvas, 37, "OK", "Results");
        scout_scan_draw_hint(canvas, 48, NULL, "Again");
    } else {
        char frames[24];
        snprintf(line, sizeof(line), "Polls: %u", status->polls);
        snprintf(frames, sizeof(frames), "Frames: %lu", status->frames);
        const char* line2 = frames;
        if(status->hold) {
            line2 = "Keep holding";
        } else if(status->state == ScoutScanStateQuiet) {
            // The OK hint goes here: this may be all the reader does, so don't wait for DONE
            line2 = NULL;
        }
        scout_scan_draw_text(canvas, title, line, line2);
        if(!line2) scout_scan_draw_hint(canvas, 48, "OK", "Results");
    }

    // The chips share the row: each gets its label's width and an even share of the rest, the
    // last whatever the division leaves. Iron Logic's five take 114 of 128 px
    const int32_t chips = __builtin_popcount(model->filters);
    if(!chips) return;
    int32_t min_width[ScoutFilterCount];
    int32_t spare = 128 + SCOUT_CHIP_GAP;
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(model->filters & SCOUT_FILTER_BIT(i))) continue;
        min_width[i] =
            canvas_string_width(canvas, scout_kb_filters[i].chip) + 2 * (1 + SCOUT_CHIP_PAD);
        spare -= min_width[i] + SCOUT_CHIP_GAP;
    }
    int32_t x = 0;
    int32_t left = chips;
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(model->filters & SCOUT_FILTER_BIT(i))) continue;
        const int32_t width = --left ? min_width[i] + spare / chips : 128 - x;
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
    bool note = false;
    const bool closes = event->type == InputTypeShort &&
                        (event->key == InputKeyOk || event->key == InputKeyBack);
    with_view_model(
        scan->view,
        ScoutScanModel * model,
        {
            note = model->tp_note != NULL;
            if(note && closes) model->tp_note = NULL;
        },
        note && closes);
    // Every key, so Back can't leave the scan unseen behind it
    if(note) return true;
    if(event->type != InputTypeShort || !scan->callback) return false;
    if(event->key == InputKeyOk) {
        scan->callback(scan->context, SCOUT_SCAN_EVENT_DONE);
        return true;
    }
    if(event->key == InputKeyRight) {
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
            model->tag_test = false;
            model->filters = scout_rules_reader_filters(dump->reader);
        },
        true);
}

void scout_scan_set_tag(ScoutScan* scan, ScoutReader reader, const char* uid) {
    furi_check(scan);
    furi_check(reader < ScoutReaderCount);
    furi_check(uid);
    with_view_model(
        scan->view,
        ScoutScanModel * model,
        {
            strlcpy(model->file, scout_kb_readers[reader].name, sizeof(model->file));
            strlcpy(model->tag, uid, sizeof(model->tag));
            model->tag_test = true;
            model->filters = scout_rules_tag_filters(reader);
        },
        true);
}

// Field by field: memcmp would also compare padding
static bool scout_scan_status_equal(const ScoutScanStatus* a, const ScoutScanStatus* b) {
    return a->state == b->state && a->polls == b->polls && a->frames == b->frames &&
           a->dropped == b->dropped && a->hold == b->hold && a->watched == b->watched &&
           memcmp(a->hits, b->hits, sizeof(a->hits)) == 0;
}

void scout_scan_show_tp_note(ScoutScan* scan, bool seen) {
    furi_check(scan);
    with_view_model(
        scan->view,
        ScoutScanModel * model,
        { model->tp_note = seen ? "TP seen" : "AUTH held"; },
        true);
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
