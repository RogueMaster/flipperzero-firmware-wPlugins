#include "uhf_tag_list_view.h"
#include <gui/elements.h>

/*
 *  3 tags | RSSI dBm            One row per EPC: its first and last 2 bytes
 *  │ E280..1234  v  -41 │       and the live RSSI (closer to 0 = closer,
 *  │ E280..5678 TID -63 │       "--" = out of range). In between: a check once
 *  │ 3000..5B6A      -- │       all banks are read, "TID" while only that is.
 *  1/3 read   Save All ▶
 */

// EPC bytes shown at each end of a row; the tail is what tends to differ between tags
#define UHF_TAG_LIST_VIEW_HEAD_BYTES 2
#define UHF_TAG_LIST_VIEW_TAIL_BYTES 2

#define UHF_TAG_LIST_VIEW_ROWS       3
#define UHF_TAG_LIST_VIEW_ROW_HEIGHT 13
#define UHF_TAG_LIST_VIEW_ROWS_Y     12
#define UHF_TAG_LIST_VIEW_ROW_WIDTH  123
#define UHF_TAG_LIST_VIEW_MARK_X     84

struct UHFTagListView {
    View* view;
    UHFTagListViewCallback callback;
    void* ctx;
};

typedef struct {
    UHFTagList* tag_list;
    size_t selected;
    size_t window; // first visible row
    bool show_progress;
} UHFTagListViewModel;

static void uhf_tag_list_view_cat_hex(FuriString* out, const uint8_t* data, size_t size) {
    for(size_t i = 0; i < size; i++) {
        // a space between 16-bit words, matching how EPCs are shown elsewhere
        furi_string_cat_printf(out, (i && i % 2 == 0) ? " %02X" : "%02X", data[i]);
    }
}

static void uhf_tag_list_view_format_epc(FuriString* out, const UHFEpc* epc) {
    furi_string_reset(out);
    if(!epc->size) {
        furi_string_cat_str(out, "(no EPC)");
    } else if(epc->size <= UHF_TAG_LIST_VIEW_HEAD_BYTES + UHF_TAG_LIST_VIEW_TAIL_BYTES) {
        uhf_tag_list_view_cat_hex(out, epc->data, epc->size);
    } else {
        uhf_tag_list_view_cat_hex(out, epc->data, UHF_TAG_LIST_VIEW_HEAD_BYTES);
        furi_string_cat_str(out, "..");
        uhf_tag_list_view_cat_hex(
            out,
            epc->data + epc->size - UHF_TAG_LIST_VIEW_TAIL_BYTES,
            UHF_TAG_LIST_VIEW_TAIL_BYTES);
    }
}

// A check mark with its left end at x, y
static void uhf_tag_list_view_draw_check(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_line(canvas, x, y, x + 2, y + 2);
    canvas_draw_line(canvas, x + 2, y + 2, x + 6, y - 2);
}

static void uhf_tag_list_view_draw_callback(Canvas* canvas, void* _model) {
    UHFTagListViewModel* model = _model;
    size_t count = uhf_tag_list_get_count(model->tag_list);
    FuriString* text = furi_string_alloc();

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    if(count == 0) {
        furi_string_set(text, "Scanning for tags...");
    } else {
        // the rows' numbers are RSSI in dBm; there's no room to say so on each row
        furi_string_printf(
            text,
            "%u tag%s%s | RSSI dBm",
            (unsigned)count,
            count == 1 ? "" : "s",
            count >= UHF_TAG_LIST_MAX ? " max" : "");
    }
    canvas_draw_str(canvas, 2, 9, furi_string_get_cstr(text));

    canvas_set_font(canvas, FontSecondary);
    UHFTagListEntry entry;
    for(size_t row = 0; row < UHF_TAG_LIST_VIEW_ROWS; row++) {
        size_t index = model->window + row;
        if(!uhf_tag_list_get(model->tag_list, index, &entry)) break;

        int32_t y = UHF_TAG_LIST_VIEW_ROWS_Y + row * UHF_TAG_LIST_VIEW_ROW_HEIGHT;
        if(index == model->selected) {
            elements_slightly_rounded_box(
                canvas, 0, y, UHF_TAG_LIST_VIEW_ROW_WIDTH, UHF_TAG_LIST_VIEW_ROW_HEIGHT - 1);
            canvas_set_color(canvas, ColorWhite);
        }
        uhf_tag_list_view_format_epc(text, &entry.epc);
        canvas_draw_str(canvas, 4, y + 9, furi_string_get_cstr(text));
        if(entry.read.banks_done >= UHF_TAG_LIST_BANKS) {
            uhf_tag_list_view_draw_check(canvas, UHF_TAG_LIST_VIEW_MARK_X, y + 6);
        } else if(entry.has_tid) {
            canvas_draw_str_aligned(
                canvas, UHF_TAG_LIST_VIEW_MARK_X + 3, y + 9, AlignCenter, AlignBottom, "TID");
        }
        if(uhf_tag_list_entry_is_live(&entry)) {
            furi_string_printf(text, "%d", entry.rssi);
        } else {
            furi_string_set(text, "--");
        }
        canvas_draw_str_aligned(
            canvas,
            UHF_TAG_LIST_VIEW_ROW_WIDTH - 4,
            y + 9,
            AlignRight,
            AlignBottom,
            furi_string_get_cstr(text));
        canvas_set_color(canvas, ColorBlack);
    }

    if(count > 0) {
        elements_scrollbar_pos(
            canvas,
            canvas_width(canvas),
            UHF_TAG_LIST_VIEW_ROWS_Y,
            UHF_TAG_LIST_VIEW_ROWS * UHF_TAG_LIST_VIEW_ROW_HEIGHT - 1,
            model->selected,
            count);
        elements_button_right(canvas, "Save All");
        if(model->show_progress) {
            furi_string_printf(
                text,
                "%u/%u read",
                (unsigned)uhf_tag_list_get_read_count(model->tag_list),
                (unsigned)count);
            canvas_draw_str(canvas, 4, 62, furi_string_get_cstr(text));
        }
    }
    furi_string_free(text);
}

static void uhf_tag_list_view_move(UHFTagListView* list_view, bool down) {
    with_view_model(
        list_view->view,
        UHFTagListViewModel * model,
        {
            size_t count = uhf_tag_list_get_count(model->tag_list);
            if(count > 0) {
                // wraps around at both ends, like a submenu
                model->selected = (model->selected + (down ? 1 : count - 1)) % count;
                if(model->selected < model->window) {
                    model->window = model->selected;
                } else if(model->selected >= model->window + UHF_TAG_LIST_VIEW_ROWS) {
                    model->window = model->selected - UHF_TAG_LIST_VIEW_ROWS + 1;
                }
            }
        },
        true);
}

static bool uhf_tag_list_view_input_callback(InputEvent* event, void* ctx) {
    UHFTagListView* list_view = ctx;

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
        uhf_tag_list_view_move(list_view, event->key == InputKeyDown);
        return true;
    }

    if(event->type != InputTypeShort) return false;
    if(event->key != InputKeyOk && event->key != InputKeyRight) return false;

    size_t count = 0;
    size_t selected = 0;
    with_view_model(
        list_view->view,
        UHFTagListViewModel * model,
        {
            count = uhf_tag_list_get_count(model->tag_list);
            selected = model->selected;
        },
        false);
    if(count > 0 && list_view->callback) {
        list_view->callback(
            event->key == InputKeyOk ? UHFTagListViewEventSelect : UHFTagListViewEventSave,
            selected,
            list_view->ctx);
    }
    return true;
}

UHFTagListView* uhf_tag_list_view_alloc(UHFTagList* tag_list) {
    UHFTagListView* list_view = malloc(sizeof(UHFTagListView));
    list_view->callback = NULL;
    list_view->ctx = NULL;
    list_view->view = view_alloc();
    view_set_context(list_view->view, list_view);
    view_allocate_model(list_view->view, ViewModelTypeLocking, sizeof(UHFTagListViewModel));
    view_set_draw_callback(list_view->view, uhf_tag_list_view_draw_callback);
    view_set_input_callback(list_view->view, uhf_tag_list_view_input_callback);
    with_view_model(
        list_view->view,
        UHFTagListViewModel * model,
        {
            model->tag_list = tag_list;
            model->show_progress = false;
        },
        false);
    uhf_tag_list_view_reset(list_view);
    return list_view;
}

void uhf_tag_list_view_free(UHFTagListView* list_view) {
    view_free(list_view->view);
    free(list_view);
}

View* uhf_tag_list_view_get_view(UHFTagListView* list_view) {
    return list_view->view;
}

void uhf_tag_list_view_set_callback(
    UHFTagListView* list_view,
    UHFTagListViewCallback callback,
    void* ctx) {
    list_view->callback = callback;
    list_view->ctx = ctx;
}

void uhf_tag_list_view_set_show_progress(UHFTagListView* list_view, bool show_progress) {
    with_view_model(
        list_view->view,
        UHFTagListViewModel * model,
        { model->show_progress = show_progress; },
        true);
}

void uhf_tag_list_view_reset(UHFTagListView* list_view) {
    with_view_model(
        list_view->view,
        UHFTagListViewModel * model,
        {
            model->selected = 0;
            model->window = 0;
        },
        true);
}

void uhf_tag_list_view_refresh(UHFTagListView* list_view) {
    with_view_model(list_view->view, UHFTagListViewModel * model, { UNUSED(model); }, true);
}
