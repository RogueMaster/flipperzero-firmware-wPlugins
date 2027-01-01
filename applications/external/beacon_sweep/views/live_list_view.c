#include "live_list_view.h"
#include <gui/elements.h>
#include <stdio.h>
#include <string.h>

#define LIVE_LIST_VISIBLE_ROWS 4
#define LIVE_LIST_ROW_HEIGHT   12
#define LIVE_LIST_HEADER_Y     11
#define LIVE_LIST_START_Y      13

typedef struct {
    char band[6];
    char label[BEACON_LABEL_LEN];
    int8_t rssi;
} LiveListRowSnapshot;

typedef struct {
    ScannerStatus status;
    size_t total_count;
    size_t selected_idx;
    size_t scroll_offset;
    LiveListRowSnapshot rows[LIVE_LIST_VISIBLE_ROWS];
    size_t visible_count;
} LiveListModel;

struct LiveListView {
    View* view;
    LiveListSelectCallback on_select;
    LiveListActionCallback on_open_menu;
    LiveListActionCallback on_toggle_pause;
    LiveListActionCallback on_navigate;
    void* cb_context;
    size_t selected_idx;
    size_t scroll_offset;
};

/**
 * Truncate src into dst so its rendered pixel width in the current canvas font
 * never exceeds max_width_px. Guarantees zero text overlap on any label.
 */
static void fit_string_to_width(
    Canvas* canvas,
    const char* src,
    char* dst,
    size_t dst_size,
    uint16_t max_width_px) {
    if(!dst || dst_size == 0) return;
    strlcpy(dst, src ? src : "", dst_size);

    size_t len = strlen(dst);
    if(canvas_string_width(canvas, dst) <= max_width_px) {
        return;
    }

    while(len > 1) {
        len--;
        dst[len] = '\0';
        if(len >= 2) {
            dst[len - 1] = '.';
        }
        if(canvas_string_width(canvas, dst) <= max_width_px) {
            return;
        }
    }
}

static void live_list_draw_cb(Canvas* canvas, void* model_ptr) {
    LiveListModel* m = model_ptr;
    canvas_clear(canvas);

    /* Clean light header bar with sharp 1px bottom divider (visually distinct from selected row) */
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    char header_left[36];
    if(m->status.state == ScanStateRunning) {
        snprintf(
            header_left,
            sizeof(header_left),
            "%s [%us]",
            scan_target_short_name(m->status.current_target),
            (unsigned)m->status.dwell_remaining_sec);
    } else if(m->status.state == ScanStatePaused) {
        strlcpy(header_left, "PAUSED", sizeof(header_left));
    } else {
        strlcpy(header_left, "STOPPED", sizeof(header_left));
    }

    char header_right[16];
    snprintf(header_right, sizeof(header_right), "#%u", (unsigned)m->total_count);

    canvas_draw_str(canvas, 1, 8, header_left);
    canvas_draw_str_aligned(canvas, 126, 8, AlignRight, AlignBottom, header_right);
    canvas_draw_line(canvas, 0, LIVE_LIST_HEADER_Y, 127, LIVE_LIST_HEADER_Y);

    /* Empty state with live RSSI bar */
    if(m->total_count == 0) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas,
            64,
            24,
            AlignCenter,
            AlignCenter,
            (m->status.state == ScanStateRunning) ? "Sweeping..." : "No Signals");

        canvas_set_font(canvas, FontSecondary);
        if(m->status.state == ScanStateRunning) {
            char rssi_line[24];
            snprintf(rssi_line, sizeof(rssi_line), "Live RSSI: %d dBm", (int)m->status.live_rssi);
            canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignCenter, rssi_line);

            int clamped = m->status.live_rssi;
            if(clamped < -110) clamped = -110;
            if(clamped > -40) clamped = -40;
            uint8_t fill_w = (uint8_t)(((clamped + 110) * 80) / 70);
            canvas_draw_frame(canvas, 24, 43, 80, 5);
            if(fill_w > 0) {
                canvas_draw_box(canvas, 24, 43, fill_w, 5);
            }
        }
        canvas_draw_str_aligned(canvas, 64, 57, AlignCenter, AlignCenter, "< Menu   > Pause");
        return;
    }

    /* Scrollable findings list */
    canvas_set_font(canvas, FontSecondary);
    bool has_scrollbar = (m->total_count > LIVE_LIST_VISIBLE_ROWS);
    uint8_t row_w = has_scrollbar ? 123 : 128;

    for(size_t i = 0; i < m->visible_count; i++) {
        size_t abs_idx = m->scroll_offset + i;
        bool is_sel = (abs_idx == m->selected_idx);
        uint8_t y_top = (uint8_t)(LIVE_LIST_START_Y + i * LIVE_LIST_ROW_HEIGHT);
        uint8_t y_text = (uint8_t)(y_top + 9);

        if(is_sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rbox(canvas, 0, y_top, row_w, LIVE_LIST_ROW_HEIGHT, 2);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }

        const LiveListRowSnapshot* row = &m->rows[i];

        /* Column 1: 3-digit band tag (e.g. "433") at x=2..17 */
        canvas_draw_str(canvas, 2, y_text, row->band);

        /* Column 3: RSSI right-aligned at row_w - 2 */
        char rssi_str[10];
        snprintf(rssi_str, sizeof(rssi_str), "%d", (int)row->rssi);
        uint16_t rssi_w = canvas_string_width(canvas, rssi_str);
        canvas_draw_str_aligned(canvas, row_w - 2, y_text, AlignRight, AlignBottom, rssi_str);

        /* Column 2: Label at x=23, pixel-fitted so it never collides with band or RSSI */
        uint8_t label_x = 23;
        uint16_t avail_w = 0;
        if(row_w > (uint16_t)(label_x + rssi_w + 6)) {
            avail_w = (uint16_t)(row_w - label_x - rssi_w - 6);
        }
        char fitted[BEACON_LABEL_LEN];
        fit_string_to_width(canvas, row->label, fitted, sizeof(fitted), avail_w);
        canvas_draw_str(canvas, label_x, y_text, fitted);
    }

    if(has_scrollbar) {
        canvas_set_color(canvas, ColorBlack);
        elements_scrollbar_pos(
            canvas,
            127,
            LIVE_LIST_START_Y,
            64 - LIVE_LIST_START_Y,
            m->selected_idx,
            m->total_count);
    }
}

static bool live_list_input_cb(InputEvent* event, void* context) {
    LiveListView* instance = context;
    if(!instance || !event) return false;

    if(event->type != InputTypeShort && event->type != InputTypeRepeat) {
        return false;
    }

    if(event->key == InputKeyUp) {
        if(instance->selected_idx > 0) {
            instance->selected_idx--;
            if(instance->selected_idx < instance->scroll_offset) {
                instance->scroll_offset = instance->selected_idx;
            }
            if(instance->on_navigate) {
                instance->on_navigate(instance->cb_context);
            }
        }
        return true;
    } else if(event->key == InputKeyDown) {
        size_t total = 0;
        with_view_model(instance->view, LiveListModel * m, { total = m->total_count; }, false);
        if(total > 0 && (instance->selected_idx + 1) < total) {
            instance->selected_idx++;
            if(instance->selected_idx >= instance->scroll_offset + LIVE_LIST_VISIBLE_ROWS) {
                instance->scroll_offset = instance->selected_idx - LIVE_LIST_VISIBLE_ROWS + 1;
            }
            if(instance->on_navigate) {
                instance->on_navigate(instance->cb_context);
            }
        }
        return true;
    } else if(event->key == InputKeyOk && event->type == InputTypeShort) {
        size_t total = 0;
        with_view_model(instance->view, LiveListModel * m, { total = m->total_count; }, false);
        if(total > 0 && instance->on_select) {
            instance->on_select(instance->selected_idx, instance->cb_context);
        }
        return true;
    } else if(event->key == InputKeyLeft && event->type == InputTypeShort) {
        if(instance->on_open_menu) {
            instance->on_open_menu(instance->cb_context);
        }
        return true;
    } else if(event->key == InputKeyRight && event->type == InputTypeShort) {
        if(instance->on_toggle_pause) {
            instance->on_toggle_pause(instance->cb_context);
        }
        return true;
    }

    return false;
}

LiveListView* live_list_view_alloc(void) {
    LiveListView* instance = malloc(sizeof(LiveListView));
    furi_check(instance != NULL);
    memset(instance, 0, sizeof(LiveListView));

    instance->view = view_alloc();
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(LiveListModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, live_list_draw_cb);
    view_set_input_callback(instance->view, live_list_input_cb);

    return instance;
}

void live_list_view_free(LiveListView* instance) {
    if(!instance) return;
    view_free(instance->view);
    free(instance);
}

View* live_list_view_get_view(LiveListView* instance) {
    return instance->view;
}

void live_list_view_set_callbacks(
    LiveListView* instance,
    LiveListSelectCallback on_select,
    LiveListActionCallback on_open_menu,
    LiveListActionCallback on_toggle_pause,
    LiveListActionCallback on_navigate,
    void* context) {
    instance->on_select = on_select;
    instance->on_open_menu = on_open_menu;
    instance->on_toggle_pause = on_toggle_pause;
    instance->on_navigate = on_navigate;
    instance->cb_context = context;
}

void live_list_view_refresh(
    LiveListView* instance,
    BeaconStore* store,
    const ScannerStatus* status) {
    if(!instance || !store || !status) return;

    furi_mutex_acquire(store->mutex, FuriWaitForever);

    size_t total = store->count;
    if(total == 0) {
        instance->selected_idx = 0;
        instance->scroll_offset = 0;
    } else {
        if(instance->selected_idx >= total) {
            instance->selected_idx = total - 1;
        }
        if(instance->scroll_offset > instance->selected_idx) {
            instance->scroll_offset = instance->selected_idx;
        }
        if(instance->selected_idx >= instance->scroll_offset + LIVE_LIST_VISIBLE_ROWS) {
            instance->scroll_offset = instance->selected_idx - LIVE_LIST_VISIBLE_ROWS + 1;
        }
    }

    with_view_model(
        instance->view,
        LiveListModel * m,
        {
            m->status = *status;
            m->total_count = total;
            m->selected_idx = instance->selected_idx;
            m->scroll_offset = instance->scroll_offset;
            m->visible_count = 0;

            for(size_t i = 0; i < LIVE_LIST_VISIBLE_ROWS; i++) {
                size_t idx = instance->scroll_offset + i;
                if(idx >= total) break;
                const BeaconFinding* f = &store->items[idx];
                strlcpy(
                    m->rows[i].band, frequency_band_tag(f->frequency_hz), sizeof(m->rows[i].band));
                m->rows[i].rssi = f->rssi_last;
                strlcpy(m->rows[i].label, f->label, sizeof(m->rows[i].label));
                m->visible_count++;
            }
        },
        true);

    furi_mutex_release(store->mutex);
}
