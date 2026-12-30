// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#include "radiora_app_i.h"

const uint8_t export_default_dims[EXPORT_DIM_ROW_COUNT] = {
    1u,
    5u,
    25u,
    50u,
    75u,
    0u,
    0u,
};

static const char* const export_row_labels[EXPORT_DIM_ROW_COUNT] = {
    "Dim 1",
    "Dim 2",
    "Dim 3",
    "Dim 4",
    "Dim 5",
    "Dim 6",
    "Dim 7",
};

static uint8_t export_step_pct(uint8_t cur, bool up, bool fast) {
    int step = fast ? 5 : 1;
    int v = (int)cur + (up ? step : -step);
    if(v < 0) v = fast ? 0 : 99;
    if(v > 99) v = fast ? 99 : 0;
    return (uint8_t)v;
}

static size_t export_collect_dims(
    const uint8_t slots[EXPORT_DIM_ROW_COUNT],
    uint8_t out_dims[EXPORT_DIM_ROW_COUNT]) {
    size_t n = 0u;
    for(size_t i = 0u; i < EXPORT_DIM_ROW_COUNT; i++) {
        uint8_t v = slots[i];
        if(v == 0u || v >= 100u) continue;
        bool dup = false;
        for(size_t j = 0u; j < n; j++) {
            if(out_dims[j] == v) {
                dup = true;
                break;
            }
        }
        if(!dup) out_dims[n++] = v;
    }
    return n;
}

static void export_progress_cb(uint32_t done, uint32_t total, void* context) {
    RadioRaApp* app = context;
    with_view_model(
        app->export_sub_view,
        ExportSubViewModel * m,
        {
            m->done_files = done;
            m->total_files = total;
        },
        true);
}

static void export_anim_timer_cb(void* context) {
    RadioRaApp* app = context;
    with_view_model(
        app->export_sub_view,
        ExportSubViewModel * m,
        {
            if(m->phase == ExportPhaseRunning) m->anim_tick++;
        },
        true);
}

static int32_t export_worker_thread_fn(void* context) {
    RadioRaApp* app = context;
    uint8_t dims[EXPORT_DIM_ROW_COUNT];
    size_t dim_cnt = export_collect_dims(app->export_dim_slots, dims);
    uint32_t written = 0u;
    bool ok = radiora_export_sub_tree(
        &app->devices,
        dims,
        dim_cnt,
        app->export_masters_mode,
        app_get_freq(app),
        &app->tx_buf,
        &written,
        export_progress_cb,
        app);
    if(app->export_timer) furi_timer_stop(app->export_timer);
    with_view_model(
        app->export_sub_view,
        ExportSubViewModel * m,
        {
            m->done_files = written;
            m->export_ok = ok;
            m->phase = ExportPhaseDone;
        },
        true);
    notification_message(
        app->notifications, ok ? &sequence_blink_green_100 : &sequence_blink_red_100);
    return 0;
}

void export_sub_join_worker(RadioRaApp* app) {
    if(app->export_thread) {
        furi_thread_join(app->export_thread);
        furi_thread_free(app->export_thread);
        app->export_thread = NULL;
    }
    if(app->export_timer) {
        furi_timer_stop(app->export_timer);
    }
}

uint32_t nav_export_back_cb(void* context) {
    RadioRaApp* app = context;
    ExportPhase phase = ExportPhaseConfig;
    with_view_model(app->export_sub_view, ExportSubViewModel * m, { phase = m->phase; }, false);
    if(phase == ExportPhaseRunning) return ViewExportSub;
    if(phase == ExportPhaseConfirm) {
        with_view_model(
            app->export_sub_view, ExportSubViewModel * m, { m->phase = ExportPhaseConfig; }, true);
        return ViewExportSub;
    }
    export_sub_join_worker(app);
    return ViewMenu;
}

#ifndef RADIORA_HAS_ASSETS_ICONS
// Fallback SD-card + RF wave animation for Official SDK builds (which omit assets_icons.h)
static void draw_export_fallback_art(Canvas* canvas, uint8_t tick, bool done) {
    int y = done ? 10 : ((tick & 1u) ? 9 : 11);
    canvas_draw_rframe(canvas, 12, y, 36, 42, 3);
    canvas_draw_line(canvas, 12, y + 8, 48, y + 8);
    // SD card pins
    for(int i = 0; i < 4; i++) {
        canvas_draw_box(canvas, 17 + i * 7, y + 2, 4, 4);
    }
    if(done) {
        // Checkmark
        canvas_draw_line(canvas, 21, y + 25, 27, y + 31);
        canvas_draw_line(canvas, 27, y + 31, 40, y + 18);
        canvas_draw_line(canvas, 21, y + 26, 27, y + 32);
        canvas_draw_line(canvas, 27, y + 32, 40, y + 19);
    } else {
        // Animated progress dots inside card
        uint8_t step = (uint8_t)(tick % 4u);
        for(uint8_t i = 0u; i < 3u; i++) {
            if(i < step)
                canvas_draw_disc(canvas, 21 + (int)i * 9, y + 25, 3);
            else
                canvas_draw_circle(canvas, 21 + (int)i * 9, y + 25, 3);
        }
    }
}
#endif

void export_sub_view_draw(Canvas* canvas, void* model) {
    ExportSubViewModel* m = model;
    char buf[32];
    canvas_clear(canvas);

    if(m->phase == ExportPhaseRunning) {
#ifdef RADIORA_HAS_ASSETS_ICONS
        int y_bob = (m->anim_tick & 1u) ? 4 : 6;
        canvas_draw_icon(canvas, 2, y_bob, &I_DolphinWait_59x54);
#else
        draw_export_fallback_art(canvas, m->anim_tick, false);
#endif
        canvas_set_font(canvas, FontPrimary);
        static const char* const dots[4] = {
            "Exporting", "Exporting.", "Exporting..", "Exporting..."};
        canvas_draw_str(canvas, 64, 18, dots[m->anim_tick % 4u]);
        canvas_set_font(canvas, FontSecondary);
        snprintf(
            buf,
            sizeof(buf),
            "%lu / %lu files",
            (unsigned long)m->done_files,
            (unsigned long)m->total_files);
        canvas_draw_str(canvas, 64, 31, buf);
        float prog = (m->total_files > 0u) ? ((float)m->done_files / (float)m->total_files) : 0.0f;
        if(prog > 1.0f) prog = 1.0f;
        elements_progress_bar(canvas, 64, 38, 60, prog);
        return;
    }

    if(m->phase == ExportPhaseDone) {
#ifdef RADIORA_HAS_ASSETS_ICONS
        canvas_draw_icon(canvas, 2, 1, &I_DolphinReadingSuccess_59x63);
#else
        draw_export_fallback_art(canvas, 0u, true);
#endif
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 64, 16, m->export_ok ? "Exported!" : "Failed");
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "%lu .sub files", (unsigned long)m->done_files);
        canvas_draw_str(canvas, 64, 29, buf);
        canvas_draw_str(canvas, 64, 40, ".../gen/");
        elements_button_right(canvas, "Done");
        return;
    }

    if(m->phase == ExportPhaseConfirm) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 2, 10, "Replace Generated?");
        canvas_draw_line(canvas, 0, 12, 127, 12);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, 24, "Replaces all existing files in:");
        canvas_draw_str(canvas, 2, 35, "subghz/radiosol418/gen/");
        snprintf(buf, sizeof(buf), "Will write %lu .sub files.", (unsigned long)m->total_files);
        canvas_draw_str(canvas, 2, 46, buf);
        elements_button_left(canvas, "Cancel");
        elements_button_right(canvas, "Export");
        return;
    }

    // ExportPhaseConfig — clean native Flipper list
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Export Remotes");
    canvas_set_font(canvas, FontSecondary);
    if(m->house_count > 0u) {
        snprintf(buf, sizeof(buf), "%lu files", (unsigned long)m->total_files);
        canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, buf);
    }
    canvas_draw_line(canvas, 0, 12, 127, 12);

    if(m->house_count == 0u) {
        canvas_draw_str_aligned(canvas, 64, 30, AlignCenter, AlignCenter, "No saved houses yet.");
        canvas_draw_str_aligned(
            canvas, 64, 42, AlignCenter, AlignCenter, "Scan or save switches first.");
        return;
    }

    static const char* const kMasterModes[4] = {"Off", "ON/OFF", "+LEDs", "Full"};
    const uint8_t total_rows = (uint8_t)(1u + EXPORT_DIM_ROW_COUNT);
    const uint8_t visible = 3u;
    for(uint8_t row = 0u; row < visible; row++) {
        uint8_t idx = (uint8_t)(m->scroll + row);
        if(idx >= total_rows) break;
        int y_top = 14 + (int)row * 12;
        bool sel = (idx == m->cursor);

        if(sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rbox(canvas, 0, y_top, 122, 11, 2);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }

        if(idx == 0u) {
            canvas_draw_str(canvas, 4, y_top + 9, "Masters");
            const char* ml = kMasterModes[m->masters_mode & 3u];
            snprintf(buf, sizeof(buf), sel ? "< %s >" : "%s", ml);
        } else {
            uint8_t slot = (uint8_t)(idx - 1u);
            canvas_draw_str(canvas, 4, y_top + 9, export_row_labels[slot]);
            if(m->dim_slots[slot] == 0u) {
                snprintf(buf, sizeof(buf), sel ? "< Off >" : "Off");
            } else {
                snprintf(
                    buf, sizeof(buf), sel ? "< %u%% >" : "%u%%", (unsigned)m->dim_slots[slot]);
            }
        }
        canvas_draw_str_aligned(canvas, 118, y_top + 9, AlignRight, AlignBottom, buf);
        canvas_set_color(canvas, ColorBlack);
    }

    elements_scrollbar_pos(canvas, 126, 14, 36, m->cursor, total_rows);
    elements_button_center(canvas, "Export");
}

bool export_sub_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    ExportPhase phase = ExportPhaseConfig;
    uint8_t hcount = 0u;
    with_view_model(
        app->export_sub_view,
        ExportSubViewModel * m,
        {
            phase = m->phase;
            hcount = m->house_count;
        },
        false);

    if(phase == ExportPhaseRunning) return true;
    if(event->type == InputTypeRepeat && phase != ExportPhaseConfig) return false;

    if(phase == ExportPhaseDone) {
        if(event->key == InputKeyOk || event->key == InputKeyRight) {
            export_sub_join_worker(app);
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewMenu);
            return true;
        }
        return false;
    }

    if(phase == ExportPhaseConfirm) {
        if(event->key == InputKeyLeft) {
            with_view_model(
                app->export_sub_view,
                ExportSubViewModel * m,
                { m->phase = ExportPhaseConfig; },
                true);
            return true;
        }
        if(event->key == InputKeyOk || event->key == InputKeyRight) {
            export_sub_join_worker(app);
            with_view_model(
                app->export_sub_view,
                ExportSubViewModel * m,
                {
                    memcpy(app->export_dim_slots, m->dim_slots, sizeof(app->export_dim_slots));
                    app->export_masters_mode = m->masters_mode;
                    m->done_files = 0u;
                    m->anim_tick = 0u;
                    m->phase = ExportPhaseRunning;
                },
                true);
            if(!app->export_timer) {
                app->export_timer =
                    furi_timer_alloc(export_anim_timer_cb, FuriTimerTypePeriodic, app);
            }
            if(app->export_timer) furi_timer_start(app->export_timer, 250u);
            app->export_thread =
                furi_thread_alloc_ex("RadioRaExport", 4096u, export_worker_thread_fn, app);
            furi_thread_start(app->export_thread);
            return true;
        }
        return false;
    }

    // ExportPhaseConfig
    if(hcount == 0u) return false;

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        const uint8_t total_rows = (uint8_t)(1u + EXPORT_DIM_ROW_COUNT);
        with_view_model(
            app->export_sub_view,
            ExportSubViewModel * m,
            {
                if(event->key == InputKeyUp) {
                    m->cursor = (m->cursor == 0u) ? (uint8_t)(total_rows - 1u) :
                                                    (uint8_t)(m->cursor - 1u);
                } else {
                    m->cursor = (uint8_t)((m->cursor + 1u) % total_rows);
                }
                if(m->cursor < m->scroll)
                    m->scroll = m->cursor;
                else if(m->cursor >= m->scroll + 3u)
                    m->scroll = (uint8_t)(m->cursor - 2u);
            },
            true);
        return true;
    }

    if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        with_view_model(
            app->export_sub_view,
            ExportSubViewModel * m,
            {
                if(m->cursor == 0u) {
                    if(event->type == InputTypeShort) {
                        uint8_t mm = (uint8_t)m->masters_mode;
                        mm = (event->key == InputKeyRight) ? (uint8_t)((mm + 1u) & 3u) :
                                                             (uint8_t)((mm + 3u) & 3u);
                        m->masters_mode = (RadioRaExportMastersMode)mm;
                        app->export_masters_mode = m->masters_mode;
                    }
                } else {
                    uint8_t slot = (uint8_t)(m->cursor - 1u);
                    if(slot < EXPORT_DIM_ROW_COUNT) {
                        m->dim_slots[slot] = export_step_pct(
                            m->dim_slots[slot],
                            event->key == InputKeyRight,
                            event->type == InputTypeRepeat);
                        app->export_dim_slots[slot] = m->dim_slots[slot];
                    }
                }
                uint8_t dims[EXPORT_DIM_ROW_COUNT];
                size_t dc = export_collect_dims(m->dim_slots, dims);
                m->total_files = radiora_export_sub_tree_count(&app->devices, dc, m->masters_mode);
            },
            true);
        return true;
    }

    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        with_view_model(
            app->export_sub_view, ExportSubViewModel * m, { m->phase = ExportPhaseConfirm; }, true);
        return true;
    }

    return false;
}

void export_sub_view_open(RadioRaApp* app) {
    uint8_t houses[RADIORA_MAX_HOUSES];
    uint8_t hcnt = radiora_devices_list_houses(&app->devices, houses, RADIORA_MAX_HOUSES);
    uint8_t dims[EXPORT_DIM_ROW_COUNT];
    size_t dc = export_collect_dims(app->export_dim_slots, dims);
    uint32_t total = radiora_export_sub_tree_count(&app->devices, dc, app->export_masters_mode);
    with_view_model(
        app->export_sub_view,
        ExportSubViewModel * m,
        {
            m->phase = ExportPhaseConfig;
            memcpy(m->dim_slots, app->export_dim_slots, sizeof(m->dim_slots));
            m->masters_mode = app->export_masters_mode;
            m->cursor = 0u;
            m->scroll = 0u;
            m->house_count = hcnt;
            m->total_files = total;
            m->done_files = 0u;
            m->anim_tick = 0u;
            m->export_ok = false;
        },
        true);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewExportSub);
}
