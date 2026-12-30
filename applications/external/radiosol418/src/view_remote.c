// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#include "radiora_app_i.h"

static int32_t spoof_all_worker_fn(void* context) {
    RadioRaApp* app = context;
    uint8_t pct = 0u;
    with_view_model(app->dim_picker_view, DimPickerViewModel * m, { pct = m->pct; }, false);
    uint8_t level = (uint8_t)(((unsigned)pct * 255u + 50u) / 100u);
    uint8_t house = app->active_house;

    radiora_rx_stop(app);
    for(uint8_t id = 0u; id < RADIORA_MAX_DEVICES && app->scan_running; id++) {
        uint8_t addr = radiora_addr_from_id(id);
        RadioRaDevice tmp = {.house = house, .addr = addr, .is_btn = false};
        uint8_t cmd_hdr[3], cmd_pay[5];
        if(!radiora_device_build_status_spoof(&tmp, level, cmd_hdr, cmd_pay) ||
           !radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay)) {
            continue;
        }
        char lbl[20];
        snprintf(lbl, sizeof(lbl), "All %u/32 (%u%%)", (unsigned)(id + 1u), (unsigned)pct);
        if(!radiora_transmit_buffer_anim(app, TxAnimDimPicker, lbl)) break;
    }
    app->scan_running = false;
    radiora_rx_start(app, RxTargetRemote);
    with_view_model(app->dim_picker_view, DimPickerViewModel * m, { m->toast[0] = '\0'; }, true);
    return 0;
}

bool dim_picker_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;
    if(app->scan_running) {
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            app->scan_running = false;
            return true;
        }
        return false;
    }
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) {
        return false;
    }

    if(event->key == InputKeyUp || event->key == InputKeyRight || event->key == InputKeyDown ||
       event->key == InputKeyLeft) {
        bool inc = (event->key == InputKeyUp || event->key == InputKeyRight);
        uint8_t step = (event->type == InputTypeRepeat) ? 5u : 1u;
        with_view_model(
            app->dim_picker_view,
            DimPickerViewModel * m,
            {
                if(inc) {
                    m->pct = (m->pct + step > 100u) ? 100u : (uint8_t)(m->pct + step);
                } else {
                    m->pct = (m->pct < step) ? 0u : (uint8_t)(m->pct - step);
                }
                m->toast[0] = '\0';
            },
            true);
        return true;
    }

    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        uint8_t pct = 0;
        uint8_t mode = 0;
        with_view_model(
            app->dim_picker_view,
            DimPickerViewModel * m,
            {
                pct = m->pct;
                mode = m->mode;
            },
            false);

        if(mode == 2u) {
            if(!furi_hal_region_is_frequency_allowed(app_get_freq(app))) {
                with_view_model(
                    app->dim_picker_view,
                    DimPickerViewModel * m,
                    { snprintf(m->toast, sizeof(m->toast), "TX blocked: region"); },
                    true);
                notification_message(app->notifications, &sequence_blink_red_100);
                return true;
            }
            radiora_scan_stop(app);
            app->scan_running = true;
            app->scan_thread =
                furi_thread_alloc_ex("RadioRaSpoof", 4096, spoof_all_worker_fn, app);
            furi_thread_start(app->scan_thread);
            return true;
        }

        bool spoof = (mode == 1u);
        uint8_t level = (uint8_t)(((unsigned)pct * 255u + 50u) / 100u);
        uint8_t cmd_hdr[3], cmd_pay[5];
        char lbl[20];
        snprintf(lbl, sizeof(lbl), spoof ? "Spoof %u%%" : "Dim %u%%", (unsigned)pct);

        if(app->dim_from_remote) {
            if(app->remote_selected >= app->devices.count) return true;
            RadioRaDevice* dev = &app->devices.items[app->remote_selected];
            bool built = spoof ? radiora_device_build_status_spoof(dev, level, cmd_hdr, cmd_pay) :
                                 radiora_device_build_command(dev, level, cmd_hdr, cmd_pay);
            if(!built || !radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay)) {
                with_view_model(
                    app->dim_picker_view,
                    DimPickerViewModel * m,
                    { snprintf(m->toast, sizeof(m->toast), "Needs dimmer/switch"); },
                    true);
                return true;
            }
            radiora_rx_stop(app);
            bool ok = radiora_transmit_buffer_anim(app, TxAnimDimPicker, lbl);
            radiora_rx_start(app, RxTargetRemote);
            if(ok && !spoof) {
                dev->last_level = level;
                dev->state_known = true;
                with_view_model(
                    app->remote_list_view,
                    RemoteListViewModel * rm,
                    { rm->devices = app->devices; },
                    true);
                with_view_model(
                    app->remote_detail_view,
                    RemoteDetailViewModel * dm,
                    {
                        if(dm->valid) dm->device = *dev;
                    },
                    true);
            }
            with_view_model(
                app->dim_picker_view,
                DimPickerViewModel * m,
                {
                    if(ok)
                        m->toast[0] = '\0';
                    else
                        snprintf(m->toast, sizeof(m->toast), "%s", app_tx_err_msg(app));
                },
                true);
            return true;
        }

        RadioRaPacket source;
        if(!rx_detail_get_packet(app, &source)) return true;

        if(!radiora_build_dim_command(&source, level, cmd_hdr, cmd_pay) ||
           !radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay)) {
            with_view_model(
                app->dim_picker_view,
                DimPickerViewModel * m,
                { snprintf(m->toast, sizeof(m->toast), "Needs status/45 pkt"); },
                true);
            return true;
        }
        radiora_rx_stop(app);
        bool ok = radiora_transmit_buffer_anim(app, TxAnimDimPicker, lbl);
        radiora_rx_start(app, RxTargetDecode);
        if(ok) rx_detail_set_level(app, level);
        with_view_model(
            app->dim_picker_view,
            DimPickerViewModel * m,
            {
                if(ok)
                    m->toast[0] = '\0';
                else
                    snprintf(m->toast, sizeof(m->toast), "%s", app_tx_err_msg(app));
            },
            true);
        return true;
    }

    return false;
}

static void open_timed_picker(RadioRaApp* app, bool from_remote, uint8_t default_mode) {
    app->dim_from_remote = from_remote;
    with_view_model(
        app->timed_picker_view,
        TimedPickerViewModel * tm,
        {
            tm->seconds = 10u;
            tm->mode = default_mode & 3u;
            tm->focus = 0u;
            tm->tx_active = false;
            tm->tx_frame = 0;
            tm->toast[0] = '\0';
        },
        true);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewTimedPicker);
}

void timed_picker_view_draw(Canvas* canvas, void* model) {
    static const char* const kModeLabels[] = {
        "Fade OFF",
        "Fade ON",
        "Delay OFF",
        "Delay ON",
    };
    TimedPickerViewModel* m = model;
    char val[24];

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Timed Fade / Delay");
    canvas_draw_line(canvas, 0, 12, 127, 12);

    canvas_set_font(canvas, FontSecondary);

    // Row 0: Mode
    bool sel0 = (m->focus == 0u);
    snprintf(val, sizeof(val), "< %s >", kModeLabels[m->mode & 3u]);
    if(sel0) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 0, 16, 128, 12);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_str(canvas, 4, 25, "Mode");
    canvas_draw_str_aligned(canvas, 124, 25, AlignRight, AlignBottom, val);
    canvas_set_color(canvas, ColorBlack);

    // Row 1: Time
    bool sel1 = (m->focus == 1u);
    snprintf(val, sizeof(val), "< %u sec >", (unsigned)m->seconds);
    if(sel1) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 0, 31, 128, 12);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_str(canvas, 4, 40, "Time");
    canvas_draw_str_aligned(canvas, 124, 40, AlignRight, AlignBottom, val);
    canvas_set_color(canvas, ColorBlack);

    if(m->toast[0] != '\0') {
        canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, m->toast);
    } else {
        elements_button_center(canvas, "Send");
    }

    if(m->tx_active) {
        draw_tx_animation(canvas, m->tx_frame, m->tx_label);
    }
}

bool timed_picker_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) {
        return false;
    }

    if((event->key == InputKeyUp || event->key == InputKeyDown) && event->type == InputTypeShort) {
        with_view_model(
            app->timed_picker_view,
            TimedPickerViewModel * m,
            {
                m->focus = (event->key == InputKeyDown) ? 1u : 0u;
                m->toast[0] = '\0';
            },
            true);
        return true;
    }

    if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        bool inc = (event->key == InputKeyRight);
        uint8_t step = (event->type == InputTypeRepeat) ? 5u : 1u;
        with_view_model(
            app->timed_picker_view,
            TimedPickerViewModel * m,
            {
                if(m->focus == 0u) {
                    if(event->type == InputTypeShort) {
                        m->mode = inc ? (uint8_t)((m->mode + 1u) & 3u) :
                                        (uint8_t)((m->mode + 3u) & 3u);
                    }
                } else {
                    if(inc) {
                        m->seconds = (m->seconds + step > 240u) ? 240u :
                                                                  (uint8_t)(m->seconds + step);
                    } else {
                        m->seconds = (m->seconds <= step + 1u) ? 1u : (uint8_t)(m->seconds - step);
                    }
                }
                m->toast[0] = '\0';
            },
            true);
        return true;
    }

    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        uint8_t sec = 10u, mode = 0u;
        with_view_model(
            app->timed_picker_view,
            TimedPickerViewModel * m,
            {
                sec = m->seconds;
                mode = m->mode & 3u;
            },
            false);
        bool is_delay = (mode >= 2u);
        bool turn_on = (mode == 1u || mode == 3u);
        uint8_t level = turn_on ? 0xFFu : 0x00u;
        uint8_t cmd_hdr[3], cmd_pay[5];
        char lbl[20];
        snprintf(
            lbl,
            sizeof(lbl),
            "%s %us %s",
            is_delay ? "Dly" : "Fade",
            (unsigned)sec,
            turn_on ? "ON" : "OFF");

        bool built = false;
        if(app->dim_from_remote) {
            if(app->remote_selected < app->devices.count) {
                built = radiora_device_build_timed_command(
                    &app->devices.items[app->remote_selected],
                    is_delay,
                    sec,
                    level,
                    cmd_hdr,
                    cmd_pay);
            }
        } else {
            RadioRaPacket source;
            if(rx_detail_get_packet(app, &source)) {
                built =
                    radiora_build_timed_command(&source, is_delay, sec, level, cmd_hdr, cmd_pay);
            }
        }

        if(!built || !radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay)) {
            with_view_model(
                app->timed_picker_view,
                TimedPickerViewModel * m,
                { snprintf(m->toast, sizeof(m->toast), "Needs dimmer/switch"); },
                true);
            return true;
        }

        radiora_rx_stop(app);
        bool ok = radiora_transmit_buffer_anim(app, TxAnimTimedPicker, lbl);
        radiora_rx_start(app, app->dim_from_remote ? RxTargetRemote : RxTargetDecode);
        if(ok) {
            if(app->dim_from_remote && app->remote_selected < app->devices.count) {
                app->devices.items[app->remote_selected].last_level = level;
                app->devices.items[app->remote_selected].state_known = true;
                with_view_model(
                    app->remote_list_view,
                    RemoteListViewModel * rm,
                    { rm->devices = app->devices; },
                    true);
            } else {
                rx_detail_set_level(app, level);
            }
        }
        with_view_model(
            app->timed_picker_view,
            TimedPickerViewModel * m,
            {
                if(ok)
                    m->toast[0] = '\0';
                else
                    snprintf(m->toast, sizeof(m->toast), "%s", app_tx_err_msg(app));
            },
            true);
        return true;
    }

    return false;
}

void sync_remote_list_model(RadioRaApp* app, const char* toast) {
    with_view_model(
        app->remote_list_view,
        RemoteListViewModel * m,
        {
            m->devices = app->devices;
            m->house = app->active_house;
            m->tx_allowed = app_tx_allowed(app);
            m->house_count = 0u;
            for(uint8_t i = 0u; i < app->devices.count && m->house_count < RADIORA_MAX_DEVICES;
                i++) {
                if(app->devices.items[i].house == app->active_house) {
                    m->house_indices[m->house_count++] = i;
                }
            }
            // Row 0 = House Actions, rows 1..house_count = devices in active_house
            if(m->selected > m->house_count) {
                m->selected = m->house_count;
            }
            if(m->selected >= 1u && m->selected <= m->house_count) {
                app->remote_selected = m->house_indices[m->selected - 1u];
            } else if(m->house_count > 0u) {
                app->remote_selected = m->house_indices[0];
            } else {
                app->remote_selected = 0u;
            }
            if(toast) {
                snprintf(m->toast, sizeof(m->toast), "%s", toast);
            }
        },
        true);
}

static void send_remote_device_level(
    RadioRaApp* app,
    uint8_t index,
    uint8_t level,
    const char* lbl,
    TxAnimTarget anim_target) {
    if(index >= app->devices.count) return;
    RadioRaDevice* dev = &app->devices.items[index];
    uint8_t cmd_hdr[3], cmd_pay[5];
    if(!radiora_device_build_command(dev, level, cmd_hdr, cmd_pay) ||
       !radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay)) {
        sync_remote_list_model(app, "Encode failed!");
        return;
    }
    radiora_rx_stop(app);
    bool ok = radiora_transmit_buffer_anim(app, anim_target, lbl);
    radiora_rx_start(app, RxTargetRemote);
    if(ok) {
        dev->last_level = level;
        dev->state_known = true;
    }
    const char* msg = ok ? "" : app_tx_err_msg(app);
    sync_remote_list_model(app, msg);
    if(anim_target == TxAnimRemoteDetail) {
        with_view_model(
            app->remote_detail_view,
            RemoteDetailViewModel * dm,
            {
                dm->device = *dev;
                snprintf(dm->toast, sizeof(dm->toast), "%s", msg);
            },
            true);
    }
}

static void draw_tiny_icon(Canvas* canvas, uint8_t x, uint8_t y, uint8_t kind) {
    // 7x7 crisp 1-bit icons: 0=House, 1=Dimmer(sun), 2=Switch(rocker), 3=Keypad, 4=Repeater(tower)
    static const uint8_t kIcons[5][7] = {
        {0x08, 0x1C, 0x3E, 0x7F, 0x36, 0x36, 0x3E}, // House
        {0x08, 0x49, 0x1C, 0x7F, 0x1C, 0x49, 0x08}, // Dimmer (sun)
        {0x3E, 0x41, 0x4D, 0x4D, 0x41, 0x3E, 0x00}, // Switch (rocker)
        {0x7F, 0x41, 0x5D, 0x41, 0x5D, 0x41, 0x7F}, // Keypad / Master
        {0x49, 0x2A, 0x49, 0x08, 0x08, 0x1C, 0x3E}, // Repeater (antenna tower)
    };
    const uint8_t* rows = kIcons[kind < 5u ? kind : 0u];
    for(uint8_t r = 0; r < 7u; r++) {
        uint8_t bits = rows[r];
        for(uint8_t c = 0; c < 7u; c++) {
            if(bits & (1u << (6u - c))) {
                canvas_draw_dot(canvas, (int32_t)(x + c), (int32_t)(y + r));
            }
        }
    }
}

void remote_list_view_draw(Canvas* canvas, void* model) {
    RemoteListViewModel* m = model;
    char buf[48];
    char hname[RADIORA_DEVICE_NAME_MAX];
    radiora_house_get_name(&m->devices, m->house, hname, sizeof(hname));

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    snprintf(buf, sizeof(buf), "%.10s (%u) %ddB", hname, (unsigned)m->house_count, (int)m->rssi);
    canvas_draw_str(canvas, 2, 10, buf);
    canvas_draw_line(canvas, 0, 12, 127, 12);

    canvas_set_font(canvas, FontSecondary);
    if(m->devices.count == 0u && m->devices.house_count == 0u) {
        canvas_draw_str_aligned(canvas, 64, 27, AlignCenter, AlignCenter, "No saved houses yet");
        canvas_draw_str_aligned(
            canvas,
            64,
            39,
            AlignCenter,
            AlignCenter,
            m->tx_allowed ? "Scan or sniff to begin" : "Sniff 418 MHz to begin");
        if(m->tx_allowed) {
            elements_button_center(canvas, "Scan");
            elements_button_right(canvas, "RX");
        } else {
            elements_button_center(canvas, "RX");
        }
        return;
    }

    const uint8_t total_rows = (uint8_t)(m->house_count + 1u);
    const uint8_t visible = 4u;
    uint8_t first = 0u;
    if(m->selected >= visible) {
        first = (uint8_t)(m->selected - visible + 1u);
    }

    for(uint8_t row = 0; row < visible; row++) {
        uint8_t row_idx = (uint8_t)(first + row);
        if(row_idx >= total_rows) break;
        uint8_t y_top = (uint8_t)(14u + row * 9u);
        bool is_sel = (row_idx == m->selected);

        char state[8] = "";
        uint8_t icon_kind = 0u;
        if(row_idx == 0u) {
            icon_kind = 0u;
            snprintf(buf, sizeof(buf), "%.14s Actions", hname);
        } else {
            const RadioRaDevice* d = &m->devices.items[m->house_indices[row_idx - 1u]];
            icon_kind = d->is_repeater ?
                            4u :
                            ((d->is_btn || d->is_master) ? 3u : (d->is_switch ? 2u : 1u));
            if(d->is_repeater) {
                snprintf(state, sizeof(state), "R%02X", (unsigned)d->addr);
            } else if(d->is_master) {
                snprintf(state, sizeof(state), "M%02X", (unsigned)d->addr);
            } else if(!d->state_known) {
                snprintf(state, sizeof(state), "0x%02X", (unsigned)d->addr);
            } else if(d->last_level == 0u) {
                snprintf(state, sizeof(state), "OFF");
            } else if(d->is_switch || d->last_level == 0xFFu) {
                snprintf(state, sizeof(state), "ON");
            } else {
                unsigned pct = ((unsigned)d->last_level * 100u + 127u) / 255u;
                snprintf(state, sizeof(state), "%u%%", pct);
            }
            snprintf(buf, sizeof(buf), "%.15s", d->name);
        }

        uint8_t box_w = (total_rows > visible) ? 123u : 128u;
        uint8_t right_x = (total_rows > visible) ? 121u : 125u;
        if(is_sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, 0, y_top - 1, box_w, 9);
            canvas_set_color(canvas, ColorWhite);
            draw_tiny_icon(canvas, 2, (uint8_t)(y_top), icon_kind);
            canvas_draw_str(canvas, 12, y_top + 7, buf);
            if(state[0] != '\0') {
                canvas_draw_str_aligned(
                    canvas, right_x, y_top + 7, AlignRight, AlignBottom, state);
            }
            canvas_set_color(canvas, ColorBlack);
        } else {
            draw_tiny_icon(canvas, 2, (uint8_t)(y_top), icon_kind);
            canvas_draw_str(canvas, 12, y_top + 7, buf);
            if(state[0] != '\0') {
                canvas_draw_str_aligned(
                    canvas, right_x, y_top + 7, AlignRight, AlignBottom, state);
            }
        }
    }
    if(total_rows > visible) {
        elements_scrollbar_pos(canvas, 125, 13, 36, m->selected, total_rows);
    }

    if(m->toast[0] != '\0') {
        canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, m->toast);
    } else if(m->selected == 0u) {
        elements_button_center(canvas, "Actions");
    } else {
        const RadioRaDevice* sel_d = &m->devices.items[m->house_indices[m->selected - 1u]];
        elements_button_left(canvas, "Edit");
        if(m->tx_allowed) {
            elements_button_center(
                canvas, (sel_d->is_repeater || sel_d->is_master) ? "Open" : "Toggle");
            if(!sel_d->is_repeater && !sel_d->is_master && !sel_d->is_btn) {
                elements_button_right(canvas, sel_d->is_switch ? "Delay" : "Dim");
            }
        } else if(!sel_d->is_repeater && !sel_d->is_master) {
            elements_button_center(canvas, "Details");
        }
    }

    if(m->tx_active) {
        draw_tx_animation(canvas, m->tx_frame, m->tx_label);
    }
}

void open_dim_picker_for_remote(RadioRaApp* app, uint8_t idx, uint8_t mode) {
    if(mode != 2u && idx >= app->devices.count) return;
    app->dim_from_remote = true;
    app->remote_selected = idx;
    uint8_t cur_pct =
        (mode == 2u) ?
            100u :
            (uint8_t)(((unsigned)app->devices.items[idx].last_level * 100u + 127u) / 255u);
    with_view_model(
        app->dim_picker_view,
        DimPickerViewModel * dm,
        {
            dm->pct = cur_pct;
            dm->mode = mode;
            dm->tx_active = false;
            dm->tx_frame = 0;
            dm->toast[0] = '\0';
        },
        true);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewDimPicker);
}

void remote_detail_view_draw(Canvas* canvas, void* model) {
    RemoteDetailViewModel* m = model;
    char buf[48];

    canvas_clear(canvas);
    if(!m->valid) return;

    const RadioRaDevice* d = &m->device;
    if(d->is_repeater) {
        canvas_set_font(canvas, FontPrimary);
        snprintf(buf, sizeof(buf), "%.14s", d->name);
        canvas_draw_str(canvas, 2, 10, buf);
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "R%02X", (unsigned)d->addr);
        canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, buf);
        canvas_draw_line(canvas, 0, 12, 127, 12);

        static const char* const kRptrOps[2] = {"Flash ON", "Flash OFF"};
        for(uint8_t r = 0u; r < 2u; r++) {
            int y_top = 18 + (int)r * 15;
            bool sel = (r == m->rptr_row);
            if(sel) {
                canvas_set_color(canvas, ColorBlack);
                canvas_draw_rbox(canvas, 0, y_top, 128, 11, 2);
                canvas_set_color(canvas, ColorWhite);
            } else {
                canvas_set_color(canvas, ColorBlack);
            }
            canvas_draw_str(canvas, 4, y_top + 9, kRptrOps[r]);
            canvas_set_color(canvas, ColorBlack);
        }

        if(m->toast[0] != '\0') {
            canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, m->toast);
        } else {
            elements_button_center(canvas, "Send");
        }
        if(m->tx_active) {
            draw_tx_animation(canvas, m->tx_frame, m->tx_label);
        }
        return;
    }

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, d->name);
    canvas_draw_line(canvas, 0, 12, 127, 12);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(
        canvas,
        2,
        22,
        d->is_btn ? "Type: Panel Button" :
                    (d->is_switch ? "Type: Relay Switch" : "Type: Direct Dimmer"));

    snprintf(
        buf, sizeof(buf), "House: 0x%02X  Addr: 0x%02X", (unsigned)d->house, (unsigned)d->addr);
    canvas_draw_str(canvas, 2, 32, buf);

    if(d->is_btn) {
        snprintf(
            buf,
            sizeof(buf),
            "Pay: %02X %02X %02X %02X",
            (unsigned)d->btn_pay[0],
            (unsigned)d->btn_pay[1],
            (unsigned)d->btn_pay[2],
            (unsigned)d->btn_pay[3]);
    } else if(!d->state_known) {
        snprintf(buf, sizeof(buf), "Level: Unknown (no RX yet)");
    } else if(d->last_level == 0u) {
        snprintf(buf, sizeof(buf), "Level: OFF (0%%)");
    } else if(d->last_level == 0xFFu) {
        snprintf(buf, sizeof(buf), "Level: ON (100%%)");
    } else {
        unsigned pct = ((unsigned)d->last_level * 100u + 127u) / 255u;
        snprintf(buf, sizeof(buf), "Level: %u%% (0x%02X)", pct, (unsigned)d->last_level);
    }
    canvas_draw_str(canvas, 2, 42, buf);

    if(m->toast[0] != '\0') {
        canvas_draw_str(canvas, 2, 49, m->toast);
    } else {
        canvas_draw_str(canvas, 2, 49, "Live RX status active");
    }

    elements_button_left(canvas, "Edit");
    if(m->tx_allowed) {
        elements_button_center(canvas, "Toggle");
        elements_button_right(canvas, d->is_switch ? "Delay" : "Dim");
    }

    if(m->tx_active) {
        draw_tx_animation(canvas, m->tx_frame, m->tx_label);
    }
}

static void open_remote_actions_menu(RadioRaApp* app);

bool remote_detail_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;
    if(event->type != InputTypeShort) return false;
    uint8_t sel = app->remote_selected;
    if(sel >= app->devices.count) return false;

    if(app->devices.items[sel].is_repeater) {
        if(event->key == InputKeyUp || event->key == InputKeyDown) {
            with_view_model(
                app->remote_detail_view,
                RemoteDetailViewModel * m,
                {
                    m->rptr_row = (uint8_t)(m->rptr_row ^ 1u);
                    m->toast[0] = '\0';
                },
                true);
            return true;
        }
        if(event->key == InputKeyOk) {
            uint8_t row = 0u;
            with_view_model(
                app->remote_detail_view, RemoteDetailViewModel * m, { row = m->rptr_row; }, false);
            uint8_t house = app->devices.items[sel].house;
            bool on = (row == 0u);
            bool ok = false;
            uint8_t hdr[3], pay[5];
            radiora_rx_stop(app);
            if(radiora_build_flash_command(house, on, hdr, pay) &&
               radiora_encode_observed_sequence(&app->tx_buf, hdr, pay)) {
                ok = radiora_transmit_buffer_anim(
                    app, TxAnimRemoteDetail, on ? "Flash ON" : "Flash OFF");
            }
            radiora_rx_start(app, RxTargetRemote);
            with_view_model(
                app->remote_detail_view,
                RemoteDetailViewModel * m,
                {
                    if(ok)
                        m->toast[0] = '\0';
                    else
                        snprintf(m->toast, sizeof(m->toast), "%s", app_tx_err_msg(app));
                },
                true);
            notification_message(
                app->notifications, ok ? &sequence_blink_green_100 : &sequence_blink_red_100);
            return true;
        }
        return false;
    }

    if(event->key == InputKeyOk) {
        if(!app_tx_allowed(app)) return true;
        bool turn_on = (app->devices.items[sel].last_level == 0u);
        send_remote_device_level(
            app, sel, turn_on ? 0xFFu : 0x00u, turn_on ? "ON" : "OFF", TxAnimRemoteDetail);
        return true;
    } else if(event->key == InputKeyRight) {
        if(!app_tx_allowed(app)) return true;
        if(app->devices.items[sel].is_btn) {
            open_remote_actions_menu(app);
        } else if(app->devices.items[sel].is_switch) {
            open_timed_picker(app, true, 2u); // Delay OFF
        } else {
            open_dim_picker_for_remote(app, sel, 0u);
        }
        return true;
    } else if(event->key == InputKeyLeft) {
        open_remote_actions_menu(app);
        return true;
    }
    return false;
}

static void open_house_actions_menu(RadioRaApp* app) {
    char hname[RADIORA_DEVICE_NAME_MAX];
    radiora_house_get_name(&app->devices, app->active_house, hname, sizeof(hname));
    snprintf(app->house_header, sizeof(app->house_header), "%.20s", hname);
    submenu_set_header(app->house_actions_menu, app->house_header);
    submenu_set_selected_item(
        app->house_actions_menu, app_tx_allowed(app) ? HouseActionAllOn : HouseActionScan);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewHouseActions);
}

bool remote_list_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;
    if(app->devices.count == 0u && app->devices.house_count == 0u) {
        if(event->type != InputTypeShort) return false;
        if(event->key == InputKeyOk) {
            if(!app_tx_allowed(app)) {
                radiora_rx_start(app, RxTargetDecode);
                view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxList);
                return true;
            }
            radiora_rx_stop(app);
            with_view_model(
                app->house_scan_view,
                HouseScanViewModel * m,
                {
                    memset(m, 0, sizeof(*m));
                    m->devices = &app->devices;
                },
                true);
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewHouseScan);
            return true;
        } else if(event->key == InputKeyRight) {
            radiora_rx_start(app, RxTargetDecode);
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxList);
            return true;
        }
        return false;
    }

    uint8_t row_sel = 0u, house_count = 0u;
    with_view_model(
        app->remote_list_view,
        RemoteListViewModel * m,
        {
            row_sel = m->selected;
            house_count = m->house_count;
        },
        false);

    if(event->key == InputKeyOk) {
        if(row_sel == 0u) {
            if(event->type == InputTypeShort) {
                open_house_actions_menu(app);
                return true;
            }
            return false;
        }
        uint8_t sel = app->remote_selected;
        if(sel >= app->devices.count) return false;
        if(event->type == InputTypeLong) {
            with_view_model(
                app->remote_detail_view,
                RemoteDetailViewModel * dm,
                {
                    dm->device = app->devices.items[sel];
                    dm->valid = true;
                    dm->tx_allowed = app_tx_allowed(app);
                    dm->tx_active = false;
                    dm->tx_frame = 0;
                    dm->toast[0] = '\0';
                },
                true);
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteDetail);
            return true;
        }
        if(event->type == InputTypeRepeat) return true;
        if(event->type == InputTypeShort) {
            if(!app_tx_allowed(app)) {
                if(app->devices.items[sel].is_repeater || app->devices.items[sel].is_master) {
                    open_remote_actions_menu(app);
                } else {
                    with_view_model(
                        app->remote_detail_view,
                        RemoteDetailViewModel * dm,
                        {
                            dm->device = app->devices.items[sel];
                            dm->valid = true;
                            dm->tx_allowed = false;
                            dm->tx_active = false;
                            dm->tx_frame = 0;
                            dm->toast[0] = '\0';
                        },
                        true);
                    view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteDetail);
                }
                return true;
            }
            if(app->devices.items[sel].is_repeater) {
                with_view_model(
                    app->remote_detail_view,
                    RemoteDetailViewModel * dm,
                    {
                        dm->device = app->devices.items[sel];
                        dm->valid = true;
                        dm->rptr_row = 0u;
                        dm->tx_active = false;
                        dm->tx_frame = 0;
                        dm->toast[0] = '\0';
                    },
                    true);
                view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteDetail);
                return true;
            }
            if(app->devices.items[sel].is_master) {
                open_master_btn_view(
                    app,
                    app->devices.items[sel].house,
                    app->devices.items[sel].addr,
                    app->devices.items[sel].name,
                    true);
                return true;
            }
            bool turn_on = (app->devices.items[sel].last_level == 0u);
            send_remote_device_level(
                app, sel, turn_on ? 0xFFu : 0x00u, turn_on ? "ON" : "OFF", TxAnimRemote);
            return true;
        }
        return false;
    }

    if(event->type != InputTypeShort && event->type != InputTypeRepeat) {
        return false;
    }

    if(event->key == InputKeyUp) {
        with_view_model(
            app->remote_list_view,
            RemoteListViewModel * m,
            {
                if(m->selected > 0u)
                    m->selected--;
                else
                    m->selected = m->house_count;
                if(m->selected >= 1u && m->selected <= m->house_count) {
                    app->remote_selected = m->house_indices[m->selected - 1u];
                }
                m->toast[0] = '\0';
            },
            true);
        return true;
    } else if(event->key == InputKeyDown) {
        with_view_model(
            app->remote_list_view,
            RemoteListViewModel * m,
            {
                if(m->selected < m->house_count)
                    m->selected++;
                else
                    m->selected = 0u;
                if(m->selected >= 1u && m->selected <= m->house_count) {
                    app->remote_selected = m->house_indices[m->selected - 1u];
                }
                m->toast[0] = '\0';
            },
            true);
        return true;
    }
    if(event->type != InputTypeShort) return false;

    if(row_sel == 0u) {
        if(event->key == InputKeyRight) {
            open_house_actions_menu(app);
            return true;
        }
        return false;
    }

    if(house_count == 0u) return false;
    uint8_t sel = app->remote_selected;
    if(sel >= app->devices.count) return false;

    if(event->key == InputKeyRight) {
        if(!app_tx_allowed(app)) return true;
        if(app->devices.items[sel].is_master) {
            open_master_btn_view(
                app,
                app->devices.items[sel].house,
                app->devices.items[sel].addr,
                app->devices.items[sel].name,
                true);
        } else if(app->devices.items[sel].is_btn) {
            open_remote_actions_menu(app);
        } else if(app->devices.items[sel].is_switch) {
            open_timed_picker(app, true, 2u); // Delay OFF
        } else {
            open_dim_picker_for_remote(app, sel, 0u);
        }
        return true;
    } else if(event->key == InputKeyLeft) {
        open_remote_actions_menu(app);
        return true;
    }
    return false;
}

void text_input_done_cb(void* context) {
    RadioRaApp* app = context;
    if(app->text_purpose == TextPurposeSaveSub) {
        RadioRaPacket pkt;
        if(rx_detail_get_packet(app, &pkt)) {
            const char* name = app->save_name[0] != '\0' ? app->save_name : "RadioRA";
            size_t len = strlen(name);
            bool has_ext = (len >= 4u && strcmp(&name[len - 4u], ".sub") == 0);
            char path[96];
            snprintf(path, sizeof(path), "%s/%s%s", RADIORA_SUB_DIR, name, has_ext ? "" : ".sub");
            bool ok = radiora_encode_packet(&app->tx_buf, &pkt) &&
                      radiora_save_sub_file(path, &app->tx_buf, app_get_freq(app));
            rx_detail_toast(app, ok ? "Saved .sub!" : "SD save failed!");
            if(ok) notification_message(app->notifications, &sequence_blink_green_100);
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxDetail);
    } else if(app->text_purpose == TextPurposeSaveRemote) {
        RadioRaPacket pkt;
        RadioRaDevice dev;
        bool ok = rx_detail_get_packet(app, &pkt) &&
                  radiora_device_from_packet(&pkt, app->save_name, &dev) &&
                  radiora_devices_upsert(&app->devices, &dev) &&
                  radiora_devices_save(&app->devices);
        rx_detail_toast(app, ok ? "Saved to Remote!" : "Save failed!");
        if(ok) notification_message(app->notifications, &sequence_blink_green_100);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxDetail);
    } else if(app->text_purpose == TextPurposeRenameRemote) {
        if(app->remote_selected < app->devices.count) {
            RadioRaDevice updated = app->devices.items[app->remote_selected];
            snprintf(
                updated.name,
                sizeof(updated.name),
                "%.*s",
                (int)(sizeof(updated.name) - 1u),
                app->save_name);
            bool ok = radiora_devices_upsert(&app->devices, &updated) &&
                      radiora_devices_save(&app->devices);
            sync_remote_list_model(app, ok ? "" : "Save failed!");
            if(ok) notification_message(app->notifications, &sequence_blink_green_100);
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteList);
    } else if(app->text_purpose == TextPurposeRenameHouse) {
        bool ok = radiora_house_set_name(&app->devices, app->active_house, app->save_name) &&
                  radiora_devices_save(&app->devices);
        sync_remote_list_model(app, ok ? "" : "Save failed!");
        if(ok) notification_message(app->notifications, &sequence_blink_green_100);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteList);
    }
}

static void remote_actions_menu_cb(void* context, uint32_t index) {
    RadioRaApp* app = context;
    uint8_t sel = app->remote_selected;
    if(sel >= app->devices.count) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteList);
        return;
    }
    if(index == RemoteActionSendOn || index == RemoteActionSendOff) {
        bool on = (index == RemoteActionSendOn);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteList);
        if(app->devices.items[sel].is_repeater) {
            uint8_t hdr[3], pay[5];
            if(radiora_build_flash_command(app->devices.items[sel].house, on, hdr, pay) &&
               radiora_encode_observed_sequence(&app->tx_buf, hdr, pay)) {
                radiora_rx_stop(app);
                bool ok =
                    radiora_transmit_buffer_anim(app, TxAnimRemote, on ? "Flash ON" : "Flash OFF");
                radiora_rx_start(app, RxTargetRemote);
                sync_remote_list_model(app, ok ? "" : app_tx_err_msg(app));
                notification_message(
                    app->notifications, ok ? &sequence_blink_green_100 : &sequence_blink_red_100);
            }
            return;
        }
        send_remote_device_level(app, sel, on ? 0xFFu : 0x00u, on ? "ON" : "OFF", TxAnimRemote);
    } else if(index == RemoteActionDim) {
        if(app->devices.items[sel].is_repeater) {
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteList);
            RadioRaPacket ping = {
                .bytes = {0x09u, app->devices.items[sel].house, 0x04u},
                .len = 3u,
                .pkt_type = 0u,
                .checksum_ok = true,
            };
            radiora_rx_stop(app);
            bool ok = radiora_encode_packet(&app->tx_buf, &ping) &&
                      radiora_transmit_buffer_anim(app, TxAnimRemote, "Ping Rptr");
            radiora_rx_start(app, RxTargetRemote);
            sync_remote_list_model(app, ok ? "" : app_tx_err_msg(app));
            notification_message(
                app->notifications, ok ? &sequence_blink_green_100 : &sequence_blink_red_100);
            return;
        }
        if(app->devices.items[sel].is_switch) {
            sync_remote_list_model(app, "Switch (no dim)");
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteList);
        } else {
            open_dim_picker_for_remote(app, sel, 0u);
        }
    } else if(index == RemoteActionTimed) {
        open_timed_picker(app, true, app->devices.items[sel].is_switch ? 2u : 0u);
    } else if(index == RemoteActionSpoof) {
        open_dim_picker_for_remote(app, sel, 1u);
    } else if(index == RemoteActionDetails) {
        if(app->devices.items[sel].is_master) {
            open_master_btn_view(
                app,
                app->devices.items[sel].house,
                app->devices.items[sel].addr,
                app->devices.items[sel].name,
                true);
            return;
        }
        with_view_model(
            app->remote_detail_view,
            RemoteDetailViewModel * dm,
            {
                dm->device = app->devices.items[sel];
                dm->valid = true;
                dm->tx_active = false;
                dm->tx_frame = 0;
                dm->toast[0] = '\0';
            },
            true);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteDetail);
    } else if(index == RemoteActionToggleType) {
        if(!app->devices.items[sel].is_btn) {
            app->devices.items[sel].is_switch = !app->devices.items[sel].is_switch;
            bool ok = radiora_devices_save(&app->devices);
            sync_remote_list_model(app, ok ? "" : "Save failed!");
            if(ok) notification_message(app->notifications, &sequence_blink_green_100);
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteList);
    } else if(index == RemoteActionRename) {
        app->text_purpose = TextPurposeRenameRemote;
        g_text_input_back_view = ViewRemoteList;
        snprintf(app->save_name, sizeof(app->save_name), "%s", app->devices.items[sel].name);
        text_input_reset(app->text_input);
        text_input_set_header_text(app->text_input, "Switch name");
        text_input_set_result_callback(
            app->text_input,
            text_input_done_cb,
            app,
            app->save_name,
            RADIORA_DEVICE_NAME_MAX,
            false);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
    } else if(index == RemoteActionDelete) {
        bool ok = radiora_devices_remove(&app->devices, sel) &&
                  radiora_devices_save(&app->devices);
        sync_remote_list_model(app, ok ? "" : "Save failed!");
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteList);
    }
}

static void open_remote_actions_menu(RadioRaApp* app) {
    uint8_t sel = app->remote_selected;
    if(sel >= app->devices.count) return;
    const RadioRaDevice* d = &app->devices.items[sel];
    submenu_reset(app->remote_actions_menu);
    submenu_set_header(app->remote_actions_menu, d->name);
    if(d->is_repeater) {
        snprintf(
            app->house_header,
            sizeof(app->house_header),
            "%.15s R%02X",
            d->name,
            (unsigned)d->addr);
        submenu_set_header(app->remote_actions_menu, app->house_header);
        submenu_add_item(
            app->remote_actions_menu, "Rename...", RemoteActionRename, remote_actions_menu_cb, app);
        submenu_add_item(
            app->remote_actions_menu, "Delete", RemoteActionDelete, remote_actions_menu_cb, app);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteActions);
        return;
    }
    bool tx_ok = app_tx_allowed(app);
    if(d->is_master) {
        if(tx_ok) {
            submenu_add_item(
                app->remote_actions_menu,
                "Open Keypad",
                RemoteActionDetails,
                remote_actions_menu_cb,
                app);
        }
        submenu_add_item(
            app->remote_actions_menu, "Rename...", RemoteActionRename, remote_actions_menu_cb, app);
        submenu_add_item(
            app->remote_actions_menu, "Delete", RemoteActionDelete, remote_actions_menu_cb, app);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteActions);
        return;
    }
    if(tx_ok) {
        submenu_add_item(
            app->remote_actions_menu,
            "Send ON (100%)",
            RemoteActionSendOn,
            remote_actions_menu_cb,
            app);
        submenu_add_item(
            app->remote_actions_menu,
            "Send OFF (0%)",
            RemoteActionSendOff,
            remote_actions_menu_cb,
            app);
        if(!d->is_btn && !d->is_switch) {
            submenu_add_item(
                app->remote_actions_menu,
                "Set Dim %...",
                RemoteActionDim,
                remote_actions_menu_cb,
                app);
        }
        if(!d->is_btn) {
            submenu_add_item(
                app->remote_actions_menu,
                "Fade / Delay...",
                RemoteActionTimed,
                remote_actions_menu_cb,
                app);
            submenu_add_item(
                app->remote_actions_menu,
                "Spoof Status...",
                RemoteActionSpoof,
                remote_actions_menu_cb,
                app);
        }
    }
    submenu_add_item(
        app->remote_actions_menu, "Details", RemoteActionDetails, remote_actions_menu_cb, app);
    if(!d->is_btn) {
        submenu_add_item(
            app->remote_actions_menu,
            d->is_switch ? "Set as Dimmer" : "Set as Relay Switch",
            RemoteActionToggleType,
            remote_actions_menu_cb,
            app);
    }
    submenu_add_item(
        app->remote_actions_menu, "Rename...", RemoteActionRename, remote_actions_menu_cb, app);
    submenu_add_item(
        app->remote_actions_menu, "Delete", RemoteActionDelete, remote_actions_menu_cb, app);
    submenu_set_selected_item(
        app->remote_actions_menu, tx_ok ? RemoteActionSendOn : RemoteActionDetails);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteActions);
}

void actions_menu_cb(void* context, uint32_t index) {
    RadioRaApp* app = context;
    if(index == ActionSaveRemote) {
        RadioRaPacket pkt;
        RadioRaDevice tmp;
        if(!rx_detail_get_packet(app, &pkt) || !radiora_device_from_packet(&pkt, NULL, &tmp)) {
            rx_detail_toast(app, "Unsupported pkt");
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxDetail);
            return;
        }
        app->text_purpose = TextPurposeSaveRemote;
        g_text_input_back_view = ViewRxDetail;
        snprintf(app->save_name, sizeof(app->save_name), "%s", tmp.name);
        text_input_reset(app->text_input);
        text_input_set_header_text(app->text_input, "Switch name");
        text_input_set_result_callback(
            app->text_input,
            text_input_done_cb,
            app,
            app->save_name,
            RADIORA_DEVICE_NAME_MAX,
            false);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
    } else if(index == ActionSendOn || index == ActionSendOff) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxDetail);
        send_captured_action(app, index == ActionSendOn);
    } else if(index == ActionDim75) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxDetail);
        send_dim_action(app, 0xBFu, "75%");
    } else if(index == ActionDim50) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxDetail);
        send_dim_action(app, 0x80u, "50%");
    } else if(index == ActionDim25) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxDetail);
        send_dim_action(app, 0x40u, "25%");
    } else if(index == ActionDimCustom) {
        app->dim_from_remote = false;
        uint8_t cur = 0;
        with_view_model(
            app->rx_detail_view, RxDetailViewModel * m, { cur = m->cur_level; }, false);
        uint8_t cur_pct = (uint8_t)(((unsigned)cur * 100u + 127u) / 255u);
        with_view_model(
            app->dim_picker_view,
            DimPickerViewModel * dm,
            {
                dm->pct = cur_pct;
                dm->mode = 0u;
                dm->tx_active = false;
                dm->tx_frame = 0;
                dm->toast[0] = '\0';
            },
            true);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewDimPicker);
    } else if(index == ActionTimed) {
        open_timed_picker(app, false, 0u);
    } else if(index == ActionSaveSub) {
        RadioRaPacket pkt;
        if(!rx_detail_get_packet(app, &pkt)) {
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxDetail);
            return;
        }
        app->text_purpose = TextPurposeSaveSub;
        g_text_input_back_view = ViewRxDetail;
        if(radiora_is_status_packet(&pkt)) {
            snprintf(
                app->save_name, sizeof(app->save_name), "RA_%02X_%02X", pkt.bytes[1], pkt.bytes[7]);
        } else if(pkt.len == 10u && (pkt.bytes[3] == 0x45u || pkt.bytes[3] == 0x55u)) {
            snprintf(
                app->save_name, sizeof(app->save_name), "RA_%02X_%02X", pkt.bytes[1], pkt.bytes[4]);
        } else {
            snprintf(
                app->save_name,
                sizeof(app->save_name),
                "RA_%02X%02X%02X",
                pkt.bytes[0],
                pkt.bytes[1],
                pkt.bytes[2]);
        }
        text_input_reset(app->text_input);
        text_input_set_header_text(app->text_input, "Save .sub filename");
        text_input_set_result_callback(
            app->text_input,
            text_input_done_cb,
            app,
            app->save_name,
            sizeof(app->save_name),
            false);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
    }
}

bool rx_detail_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;
    if(!app_tx_allowed(app)) {
        if(event->type == InputTypeShort && event->key == InputKeyRight) {
            RadioRaPacket pkt;
            if(rx_detail_get_packet(app, &pkt)) {
                submenu_set_selected_item(app->actions_menu, ActionSaveRemote);
                view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxActions);
            }
            return true;
        }
        return false;
    }

    RadioRaDetailInput action = radiora_detail_input(event);
    if(action == RadioRaDetailInputOn || action == RadioRaDetailInputOff) {
        send_captured_action(app, action == RadioRaDetailInputOn);
        return true;
    }
    if(action == RadioRaDetailInputConsume) return true;

    if(action == RadioRaDetailInputPrevious || action == RadioRaDetailInputNext) {
        bool step_up = (action == RadioRaDetailInputPrevious);
        uint8_t cur = 0;
        with_view_model(
            app->rx_detail_view, RxDetailViewModel * m, { cur = m->cur_level; }, false);
        uint8_t next = step_dim_level(cur, step_up);
        char lbl[8];
        unsigned pct = ((unsigned)next * 100u + 127u) / 255u;
        snprintf(lbl, sizeof(lbl), "%u%%", pct);
        send_dim_action(app, next, lbl);
        return true;
    }
    if(event->type != InputTypeShort) return false;

    RadioRaPacket pkt;
    if(!rx_detail_get_packet(app, &pkt)) return false;

    if(event->key == InputKeyRight) {
        submenu_set_selected_item(app->actions_menu, ActionSaveRemote);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxActions);
        return true;
    }

    if(event->key == InputKeyLeft) {
        radiora_rx_stop(app);
        bool ok = radiora_encode_packet(&app->tx_buf, &pkt) &&
                  radiora_transmit_buffer_anim(app, TxAnimDetail, "Replay");
        radiora_rx_start(app, RxTargetDecode);
        with_view_model(
            app->rx_detail_view,
            RxDetailViewModel * m,
            {
                if(ok)
                    m->toast[0] = '\0';
                else
                    snprintf(m->toast, sizeof(m->toast), "%s", app_tx_err_msg(app));
            },
            true);
        return true;
    } else if(event->key == InputKeyOk) {
        uint8_t cur = 0;
        with_view_model(
            app->rx_detail_view, RxDetailViewModel * m, { cur = m->cur_level; }, false);
        send_captured_action(app, cur == 0u);
        return true;
    }

    return false;
}

// ============================================================================
// Navigation & Submenu
// ============================================================================

uint32_t nav_text_input_back_cb(void* context) {
    // TextInput owns its view context; it is not RadioRaApp.
    UNUSED(context);
    return g_text_input_back_view;
}

uint32_t nav_dim_picker_back_cb(void* context) {
    RadioRaApp* app = context;
    radiora_scan_stop(app);
    return app->dim_from_remote ? ViewRemoteList : ViewRxDetail;
}

uint32_t nav_to_remote_list_cb(void* context) {
    UNUSED(context);
    return ViewRemoteList;
}
