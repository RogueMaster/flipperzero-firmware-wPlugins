// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#include "radiora_app_i.h"

void radiora_scan_stop(RadioRaApp* app) {
    if(!app->scan_thread) return;
    app->scan_running = false;
    furi_thread_join(app->scan_thread);
    furi_thread_free(app->scan_thread);
    app->scan_thread = NULL;
}

static int32_t scan_worker_fn(void* context) {
    RadioRaApp* app = context;
    uint8_t house = 0x00u;
    uint8_t mode = 0u;
    with_view_model(
        app->scan_view,
        ScanViewModel * m,
        {
            house = m->house;
            mode = m->mode;
            m->scanning = true;
            m->done = false;
            m->cur_id = 0u;
            m->found_count = 0u;
            m->selected = 0u;
            m->toast[0] = '\0';
        },
        true);

    app->scan_probe_house = house;

    if(mode == 0u) {
        // Passive discovery: listen continuously until user presses Stop (zero TX)
        app->scan_all_mode = true;
        radiora_rx_start(app, RxTargetScan);
        while(app->scan_running) {
            furi_delay_ms(50);
        }
        radiora_rx_stop(app);
        app->scan_all_mode = false;
    } else if(mode >= 3u) {
        // Fast All OFF / All ON scan: one broadcast + 3.5s RX window
        app->scan_all_mode = true;
        uint8_t cmd_hdr[3], cmd_pay[5];
        radiora_build_all_command(house, mode == 4u, cmd_hdr, cmd_pay);
        if(radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay)) {
            radiora_rx_stop(app);
            bool tx_ok = radiora_transmit_buffer_anim(app, TxAnimNone, NULL);
            if(tx_ok && app->scan_running) {
                radiora_rx_start(app, RxTargetScan);
                uint32_t start = furi_get_tick();
                uint32_t total = furi_ms_to_ticks(3500u);
                while(app->scan_running && (furi_get_tick() - start) < total) {
                    uint8_t prog = (uint8_t)(((furi_get_tick() - start) * 31u) / total);
                    with_view_model(
                        app->scan_view, ScanViewModel * m, { m->cur_id = prog; }, true);
                    furi_delay_ms(50);
                }
                radiora_rx_stop(app);
            }
        }
        app->scan_all_mode = false;
    } else {
        app->scan_all_mode = false;
        bool probe_on = (mode == 2u);
        for(uint8_t id = 0u; id < RADIORA_MAX_DEVICES && app->scan_running; id++) {
            uint8_t addr = radiora_addr_from_id(id);
            with_view_model(app->scan_view, ScanViewModel * m, { m->cur_id = id; }, true);

            RadioRaDevice tmp = {.house = house, .addr = addr, .is_btn = false};
            uint8_t cmd_hdr[3], cmd_pay[5];
            radiora_device_build_command(&tmp, probe_on ? 0xFFu : 0x00u, cmd_hdr, cmd_pay);
            if(!radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay)) continue;

            app->scan_probe_addr = addr;
            app->scan_replied = false;
            app->scan_reply_level = 0u;

            radiora_rx_stop(app);
            bool tx_ok = radiora_transmit_buffer_anim(app, TxAnimNone, NULL);
            if(!tx_ok || !app->scan_running) break;

            radiora_rx_start(app, RxTargetScan);
            uint32_t wait_until = furi_get_tick() + furi_ms_to_ticks(900u);
            while(app->scan_running && !app->scan_replied &&
                  (int32_t)(wait_until - furi_get_tick()) > 0) {
                furi_delay_ms(20);
            }
            radiora_rx_stop(app);

            if(app->scan_replied) {
                uint8_t lvl = app->scan_reply_level;
                with_view_model(
                    app->scan_view,
                    ScanViewModel * m,
                    {
                        if(m->found_count < RADIORA_MAX_DEVICES) {
                            m->found_addrs[m->found_count] = addr;
                            m->found_levels[m->found_count] = lvl;
                            m->found_count++;
                        }
                    },
                    true);
            }
        }
    }

    radiora_rx_stop(app);
    app->scan_running = false;
    with_view_model(
        app->scan_view,
        ScanViewModel * m,
        {
            m->scanning = false;
            m->done = true;
        },
        true);
    return 0;
}

void scan_view_draw(Canvas* canvas, void* model) {
    static const char* const kScanModes[5] = {
        "Passive (Listen)",
        "Probe OFF",
        "Probe ON",
        "All OFF (Fast)",
        "All ON (Fast)",
    };
    ScanViewModel* m = model;
    char buf[48];

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    if(m->scanning) {
        if(m->mode == 0u || m->mode >= 3u) {
            snprintf(buf, sizeof(buf), "Listening... (%u)", (unsigned)m->found_count);
        } else {
            snprintf(
                buf,
                sizeof(buf),
                "Scanning %u/32  (%u)",
                (unsigned)(m->cur_id + 1u),
                (unsigned)m->found_count);
        }
    } else if(m->done) {
        snprintf(
            buf, sizeof(buf), "Found %u (H:%02X)", (unsigned)m->found_count, (unsigned)m->house);
    } else {
        snprintf(buf, sizeof(buf), "Discover Sw (H:%02X)", (unsigned)m->house);
    }
    canvas_draw_str(canvas, 2, 10, buf);
    canvas_draw_line(canvas, 0, 12, 127, 12);

    canvas_set_font(canvas, FontSecondary);
    if(!m->scanning && !m->done) {
        snprintf(buf, sizeof(buf), m->tx_allowed ? "< %s >" : "%s", kScanModes[m->mode % 5u]);
        canvas_draw_str_aligned(canvas, 64, 23, AlignCenter, AlignCenter, buf);
        if(m->mode == 0u) {
            canvas_draw_str(canvas, 2, 35, "Listens for switch traffic.");
            canvas_draw_str(canvas, 2, 46, "Zero RF transmit.");
        } else if(m->mode >= 3u) {
            canvas_draw_str(canvas, 2, 35, "1 broadcast + repeater map.");
            canvas_draw_str(canvas, 2, 46, "Finds all 32 sw in ~3.5s!");
        } else {
            canvas_draw_str(canvas, 2, 35, "Probes all 32 addrs.");
            canvas_draw_str(canvas, 2, 46, "Will toggle matching loads!");
        }
        if(m->toast[0] != '\0') {
            canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, m->toast);
        } else {
            elements_button_center(canvas, m->mode == 0u ? "Listen" : "Scan");
        }
        return;
    }

    if(m->scanning) {
        if(m->mode == 0u) {
            canvas_draw_str(canvas, 2, 24, "Tap switches or wait for");
            canvas_draw_str(canvas, 2, 34, "normal RadioRA traffic...");
            snprintf(buf, sizeof(buf), "Discovered: %u", (unsigned)m->found_count);
            canvas_draw_str(canvas, 2, 46, buf);
            elements_button_center(canvas, "Stop");
            return;
        }
        if(m->mode >= 3u) {
            snprintf(
                buf, sizeof(buf), "Sent %s; collecting...", m->mode == 4u ? "All ON" : "All OFF");
        } else {
            uint8_t addr = radiora_addr_from_id(m->cur_id);
            snprintf(
                buf,
                sizeof(buf),
                "Probing addr 0x%02X (%s)...",
                (unsigned)addr,
                m->mode == 2u ? "ON" : "OFF");
        }
        canvas_draw_str(canvas, 2, 23, buf);
        elements_progress_bar(canvas, 14, 28, 100, (float)(m->cur_id + 1u) / 32.0f);
        snprintf(buf, sizeof(buf), "Responding: %u", (unsigned)m->found_count);
        canvas_draw_str(canvas, 2, 47, buf);
        elements_button_center(canvas, "Stop");
        return;
    }

    if(m->found_count == 0u) {
        canvas_draw_str_aligned(
            canvas, 64, 32, AlignCenter, AlignCenter, "No switches responded.");
        elements_button_center(canvas, "Rescan");
        return;
    }

    const uint8_t visible = 4u;
    uint8_t first = 0u;
    if(m->selected >= visible) first = (uint8_t)(m->selected - visible + 1u);
    for(uint8_t row = 0; row < visible; row++) {
        uint8_t idx = (uint8_t)(first + row);
        if(idx >= m->found_count) break;
        uint8_t addr = m->found_addrs[idx];
        uint8_t y_top = (uint8_t)(14u + row * 9u);
        bool is_sel = (idx == m->selected);

        const char* known_name = NULL;
        if(m->devices) {
            for(uint8_t i = 0; i < m->devices->count; i++) {
                if(!m->devices->items[i].is_btn && m->devices->items[i].house == m->house &&
                   m->devices->items[i].addr == addr) {
                    known_name = m->devices->items[i].name;
                    break;
                }
            }
        }
        if(known_name) {
            snprintf(buf, sizeof(buf), "0x%02X %-11.11s [Saved]", (unsigned)addr, known_name);
        } else {
            snprintf(
                buf, sizeof(buf), "0x%02X Dim %02X      [New]", (unsigned)addr, (unsigned)addr);
        }
        if(is_sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, 0, y_top - 1, 123, 9);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str(canvas, 2, y_top + 7, buf);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_str(canvas, 2, y_top + 7, buf);
        }
    }
    if(m->found_count > visible) {
        elements_scrollbar_pos(canvas, 125, 13, 36, m->selected, m->found_count);
    }

    if(m->toast[0] != '\0') {
        canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, m->toast);
    } else {
        elements_button_left(canvas, "All");
        elements_button_center(canvas, "Save");
        elements_button_right(canvas, "Scan");
    }
}

bool scan_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;
    bool scanning = false, done = false;
    uint8_t found_count = 0u, selected = 0u, house = 0x00u;
    with_view_model(
        app->scan_view,
        ScanViewModel * m,
        {
            scanning = m->scanning;
            done = m->done;
            found_count = m->found_count;
            selected = m->selected;
            house = m->house;
        },
        false);

    if(scanning) {
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            app->scan_running = false;
            return true;
        }
        return false;
    }

    if(!done) {
        if(event->type != InputTypeShort) return false;
        if(event->key == InputKeyLeft || event->key == InputKeyRight) {
            if(!app_tx_allowed(app)) return true;
            with_view_model(
                app->scan_view,
                ScanViewModel * m,
                {
                    m->mode = (event->key == InputKeyRight) ? (uint8_t)((m->mode + 1u) % 5u) :
                                                              (uint8_t)((m->mode + 4u) % 5u);
                    m->toast[0] = '\0';
                },
                true);
            return true;
        }
        if(event->key == InputKeyOk) {
            uint8_t mode = 0u;
            with_view_model(app->scan_view, ScanViewModel * m, { mode = m->mode; }, false);
            if(mode != 0u && !furi_hal_region_is_frequency_allowed(app_get_freq(app))) {
                with_view_model(
                    app->scan_view,
                    ScanViewModel * m,
                    { snprintf(m->toast, sizeof(m->toast), "TX blocked: region"); },
                    true);
                notification_message(app->notifications, &sequence_blink_red_100);
                return true;
            }
            radiora_scan_stop(app);
            app->scan_running = true;
            app->scan_thread = furi_thread_alloc_ex("RadioRaScan", 4096, scan_worker_fn, app);
            furi_thread_start(app->scan_thread);
            return true;
        }
        return false;
    }

    // Done state: if 0 found, OK immediately rescans
    if(event->key == InputKeyOk && found_count == 0u && event->type == InputTypeShort) {
        radiora_scan_stop(app);
        app->scan_running = true;
        app->scan_thread = furi_thread_alloc_ex("RadioRaScan", 4096, scan_worker_fn, app);
        furi_thread_start(app->scan_thread);
        return true;
    }

    // Done state: browse and save found switches (Left or Hold OK = Save All)
    if(((event->key == InputKeyOk && event->type == InputTypeLong) ||
        (event->key == InputKeyLeft && event->type == InputTypeShort)) &&
       found_count > 0u) {
        uint8_t added = 0u;
        for(uint8_t i = 0; i < found_count; i++) {
            uint8_t addr = 0u, lvl = 0u;
            with_view_model(
                app->scan_view,
                ScanViewModel * m,
                {
                    addr = m->found_addrs[i];
                    lvl = m->found_levels[i];
                },
                false);
            bool exists = false;
            for(uint8_t j = 0; j < app->devices.count; j++) {
                if(!app->devices.items[j].is_btn && app->devices.items[j].house == house &&
                   app->devices.items[j].addr == addr) {
                    exists = true;
                    break;
                }
            }
            if(!exists) {
                RadioRaDevice dev = {
                    .house = house,
                    .addr = addr,
                    .is_btn = false,
                    .last_level = lvl,
                    .state_known = true,
                };
                snprintf(dev.name, sizeof(dev.name), "Dim %02X", (unsigned)addr);
                if(radiora_devices_upsert(&app->devices, &dev)) added++;
            }
        }
        bool ok = radiora_devices_save(&app->devices);
        with_view_model(
            app->scan_view,
            ScanViewModel * m,
            {
                snprintf(
                    m->toast,
                    sizeof(m->toast),
                    ok ? "Saved %u new!" : "Save failed!",
                    (unsigned)added);
            },
            true);
        if(ok) notification_message(app->notifications, &sequence_blink_green_100);
        return true;
    }

    if(event->key == InputKeyOk && found_count > 0u) {
        if(event->type == InputTypeShort) {
            uint8_t addr = 0u, lvl = 0u;
            with_view_model(
                app->scan_view,
                ScanViewModel * m,
                {
                    addr = m->found_addrs[selected];
                    lvl = m->found_levels[selected];
                },
                false);
            RadioRaDevice dev = {
                .house = house,
                .addr = addr,
                .is_btn = false,
                .last_level = lvl,
                .state_known = true,
            };
            snprintf(dev.name, sizeof(dev.name), "Dim %02X", (unsigned)addr);
            bool ok = radiora_devices_upsert(&app->devices, &dev) &&
                      radiora_devices_save(&app->devices);
            with_view_model(
                app->scan_view,
                ScanViewModel * m,
                {
                    snprintf(
                        m->toast,
                        sizeof(m->toast),
                        ok ? "Saved 0x%02X!" : "Save failed!",
                        (unsigned)addr);
                },
                true);
            if(ok) notification_message(app->notifications, &sequence_blink_green_100);
            return true;
        }
        return false;
    }

    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    if(event->key == InputKeyUp && selected > 0u) {
        with_view_model(
            app->scan_view,
            ScanViewModel * m,
            {
                m->selected--;
                m->toast[0] = '\0';
            },
            true);
        return true;
    } else if(event->key == InputKeyDown && selected + 1u < found_count) {
        with_view_model(
            app->scan_view,
            ScanViewModel * m,
            {
                m->selected++;
                m->toast[0] = '\0';
            },
            true);
        return true;
    } else if(event->key == InputKeyRight && event->type == InputTypeShort) {
        with_view_model(
            app->scan_view,
            ScanViewModel * m,
            {
                m->done = false;
                m->toast[0] = '\0';
            },
            true);
        return true;
    }
    return false;
}

void open_remote_for_house(RadioRaApp* app, uint8_t house) {
    app->active_house = house;
    with_view_model(
        app->remote_list_view,
        RemoteListViewModel * m,
        { m->selected = (app->devices.count > 0u) ? 1u : 0u; },
        false);
    sync_remote_list_model(app, "");
    radiora_rx_start(app, RxTargetRemote);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteList);
}

void houses_menu_cb(void* context, uint32_t index) {
    RadioRaApp* app = context;
    open_remote_for_house(app, (uint8_t)index);
}

static int32_t house_scan_worker_fn(void* context) {
    RadioRaApp* app = context;
    uint8_t mode = 0u;
    uint8_t dev_id = 0u;
    with_view_model(
        app->house_scan_view,
        HouseScanViewModel * m,
        {
            mode = m->mode;
            dev_id = m->dev_id;
            m->scanning = true;
            m->done = false;
            m->cur_house = 0u;
            m->found_count = 0u;
            m->selected = 0u;
            m->toast[0] = '\0';
        },
        true);

    uint8_t addr = radiora_addr_from_id(dev_id);

    for(uint16_t h = 0u; h < 256u && app->scan_running; h++) {
        uint8_t house = (uint8_t)h;
        with_view_model(app->house_scan_view, HouseScanViewModel * m, { m->cur_house = h; }, true);

        bool encoded = false;
        uint32_t listen_ms = 90u;
        if(mode == 0u) {
            // Silent repeater ping: 3-byte link claim (09 <H> 04) with short trailing gap
            RadioRaPacket lc = {
                .bytes = {0x09u, house, 0x04u}, .len = 3u, .pkt_type = 0u, .checksum_ok = true};
            encoded = radiora_encode_packet(&app->tx_buf, &lc);
            if(encoded && app->tx_buf.count > 0u) {
                app->tx_buf.timings[app->tx_buf.count - 1u] = -500;
            }
            listen_ms = 80u;
        } else if(mode == 3u || mode == 4u) {
            uint8_t cmd_hdr[3], cmd_pay[5];
            radiora_build_all_command(house, mode == 4u, cmd_hdr, cmd_pay);
            encoded = radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay);
            listen_ms = 650u;
        } else {
            RadioRaDevice tmp = {.house = house, .addr = addr, .is_btn = false};
            uint8_t cmd_hdr[3], cmd_pay[5];
            radiora_device_build_command(&tmp, mode == 2u ? 0xFFu : 0x00u, cmd_hdr, cmd_pay);
            encoded = radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay);
            listen_ms = 650u;
        }
        if(!encoded) continue;

        app->scan_probe_house = house;
        app->scan_probe_addr = addr;
        app->scan_replied = false;

        radiora_rx_stop(app);
        bool tx_ok = radiora_transmit_buffer_anim(app, TxAnimNone, NULL);
        if(!tx_ok || !app->scan_running) break;

        radiora_rx_start(app, RxTargetHouseScan);
        uint32_t wait_until = furi_get_tick() + furi_ms_to_ticks(listen_ms);
        while(app->scan_running && !app->scan_replied &&
              (int32_t)(wait_until - furi_get_tick()) > 0) {
            furi_delay_ms(10);
        }
        radiora_rx_stop(app);

        if(app->scan_replied) {
            with_view_model(
                app->house_scan_view,
                HouseScanViewModel * m,
                {
                    if(m->found_count < RADIORA_MAX_DEVICES) {
                        m->found_houses[m->found_count++] = house;
                    }
                },
                true);
        }
    }

    radiora_rx_stop(app);
    app->scan_running = false;
    with_view_model(
        app->house_scan_view,
        HouseScanViewModel * m,
        {
            m->scanning = false;
            m->done = true;
        },
        true);
    return 0;
}

void house_scan_view_draw(Canvas* canvas, void* model) {
    static const char* const kModes[] = {
        "Silent (Rptr)",
        "Addr OFF",
        "Addr ON",
        "All OFF",
        "All ON",
    };
    HouseScanViewModel* m = model;
    char buf[48];

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    if(m->scanning) {
        snprintf(
            buf,
            sizeof(buf),
            "Houses %u/256 (%u)",
            (unsigned)(m->cur_house + 1u),
            (unsigned)m->found_count);
    } else if(m->done) {
        snprintf(buf, sizeof(buf), "Found %u House(s)", (unsigned)m->found_count);
    } else {
        canvas_draw_str(canvas, 2, 10, "Scan Houses (00-FF)");
    }
    if(m->scanning || m->done) canvas_draw_str(canvas, 2, 10, buf);
    canvas_draw_line(canvas, 0, 12, 127, 12);

    canvas_set_font(canvas, FontSecondary);
    if(!m->scanning && !m->done) {
        snprintf(buf, sizeof(buf), "< %s >", kModes[m->mode % 5u]);
        canvas_draw_str_aligned(canvas, 64, 23, AlignCenter, AlignCenter, buf);
        if(m->mode == 0u) {
            canvas_draw_str(canvas, 2, 35, "Pings repeaters (~25s).");
            canvas_draw_str(canvas, 2, 46, "Does not toggle lights.");
        } else if(m->mode == 3u || m->mode == 4u) {
            canvas_draw_str(canvas, 2, 35, "Sends All OFF/ON per house.");
            canvas_draw_str(canvas, 2, 46, "Very noisy, high reliability!");
        } else {
            uint8_t addr = radiora_addr_from_id(m->dev_id);
            snprintf(
                buf,
                sizeof(buf),
                "Switch #: %u (0x%02X)",
                (unsigned)(m->dev_id + 1u),
                (unsigned)addr);
            canvas_draw_str(canvas, 2, 35, buf);
            canvas_draw_str(canvas, 2, 46, "Up/Down: Addr (toggles!)");
        }
        if(m->toast[0] != '\0') {
            canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, m->toast);
        } else {
            elements_button_center(canvas, "Scan");
        }
        return;
    }

    if(m->scanning) {
        snprintf(buf, sizeof(buf), "Probing House 0x%02X...", (unsigned)m->cur_house);
        canvas_draw_str(canvas, 2, 23, buf);
        elements_progress_bar(canvas, 14, 28, 100, (float)(m->cur_house + 1u) / 256.0f);
        snprintf(buf, sizeof(buf), "Found: %u", (unsigned)m->found_count);
        canvas_draw_str(canvas, 2, 47, buf);
        elements_button_center(canvas, "Stop");
        return;
    }

    if(m->found_count == 0u) {
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, "No houses responded.");
        elements_button_center(canvas, "Rescan");
        return;
    }

    const uint8_t visible = 4u;
    uint8_t first = 0u;
    if(m->selected >= visible) first = (uint8_t)(m->selected - visible + 1u);
    for(uint8_t row = 0; row < visible; row++) {
        uint8_t idx = (uint8_t)(first + row);
        if(idx >= m->found_count) break;
        uint8_t h = m->found_houses[idx];
        uint8_t y_top = (uint8_t)(14u + row * 9u);
        bool is_sel = (idx == m->selected);
        char hname[RADIORA_DEVICE_NAME_MAX];
        radiora_house_get_name(m->devices, h, hname, sizeof(hname));
        snprintf(buf, sizeof(buf), "0x%02X  %.14s", (unsigned)h, hname);
        if(is_sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, 0, y_top - 1, 123, 9);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str(canvas, 2, y_top + 7, buf);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_str(canvas, 2, y_top + 7, buf);
        }
    }
    if(m->found_count > visible) {
        elements_scrollbar_pos(canvas, 125, 13, 36, m->selected, m->found_count);
    }

    if(m->toast[0] != '\0') {
        canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, m->toast);
    } else {
        elements_button_center(canvas, "Open");
        elements_button_right(canvas, "Rescan");
    }
}

bool house_scan_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;
    bool scanning = false, done = false;
    uint8_t mode = 0u, dev_id = 0u, found_count = 0u, selected = 0u;
    with_view_model(
        app->house_scan_view,
        HouseScanViewModel * m,
        {
            scanning = m->scanning;
            done = m->done;
            mode = m->mode;
            dev_id = m->dev_id;
            found_count = m->found_count;
            selected = m->selected;
        },
        false);

    if(scanning) {
        if(event->type == InputTypeShort && event->key == InputKeyOk) {
            app->scan_running = false;
            return true;
        }
        return false;
    }

    if(!done) {
        if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
        if((event->key == InputKeyLeft || event->key == InputKeyRight) &&
           event->type == InputTypeShort) {
            with_view_model(
                app->house_scan_view,
                HouseScanViewModel * m,
                {
                    m->mode = (event->key == InputKeyRight) ? (uint8_t)((m->mode + 1u) % 5u) :
                                                              (uint8_t)((m->mode + 4u) % 5u);
                },
                true);
            return true;
        }
        if((mode == 1u || mode == 2u) &&
           (event->key == InputKeyUp || event->key == InputKeyDown)) {
            with_view_model(
                app->house_scan_view,
                HouseScanViewModel * m,
                {
                    if(event->key == InputKeyUp) {
                        m->dev_id = (uint8_t)((m->dev_id + 1u) % RADIORA_MAX_DEVICES);
                    } else {
                        m->dev_id = (uint8_t)((m->dev_id + RADIORA_MAX_DEVICES - 1u) %
                                              RADIORA_MAX_DEVICES);
                    }
                },
                true);
            return true;
        }
        if(event->key == InputKeyOk && event->type == InputTypeShort) {
            if(!furi_hal_region_is_frequency_allowed(app_get_freq(app))) {
                with_view_model(
                    app->house_scan_view,
                    HouseScanViewModel * m,
                    { snprintf(m->toast, sizeof(m->toast), "TX blocked: region"); },
                    true);
                notification_message(app->notifications, &sequence_blink_red_100);
                return true;
            }
            radiora_scan_stop(app);
            app->scan_running = true;
            app->scan_thread =
                furi_thread_alloc_ex("RadioRaHScan", 4096, house_scan_worker_fn, app);
            furi_thread_start(app->scan_thread);
            return true;
        }
        return false;
    }

    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    if(event->key == InputKeyUp && selected > 0u) {
        with_view_model(app->house_scan_view, HouseScanViewModel * m, { m->selected--; }, true);
        return true;
    } else if(event->key == InputKeyDown && selected + 1u < found_count) {
        with_view_model(app->house_scan_view, HouseScanViewModel * m, { m->selected++; }, true);
        return true;
    } else if(event->key == InputKeyRight && event->type == InputTypeShort) {
        with_view_model(
            app->house_scan_view,
            HouseScanViewModel * m,
            {
                m->done = false;
                m->toast[0] = '\0';
            },
            true);
        return true;
    } else if(event->key == InputKeyOk && event->type == InputTypeShort && found_count == 0u) {
        // Immediately rescan when no houses were found
        radiora_scan_stop(app);
        app->scan_running = true;
        app->scan_thread = furi_thread_alloc_ex("RadioRaHScan", 4096, house_scan_worker_fn, app);
        furi_thread_start(app->scan_thread);
        return true;
    } else if(event->key == InputKeyOk && event->type == InputTypeShort && found_count > 0u) {
        uint8_t h = 0u;
        with_view_model(
            app->house_scan_view,
            HouseScanViewModel * m,
            { h = m->found_houses[selected]; },
            false);
        // Persist the discovered house (even as a naked house with 0 switches)
        char existing[RADIORA_DEVICE_NAME_MAX];
        radiora_house_get_name(&app->devices, h, existing, sizeof(existing));
        radiora_house_set_name(&app->devices, h, existing);
        if(mode == 1u || mode == 2u) {
            uint8_t addr = radiora_addr_from_id(dev_id);
            RadioRaDevice dev = {
                .house = h,
                .addr = addr,
                .is_btn = false,
                .last_level = mode == 2u ? 0xFFu : 0x00u,
                .state_known = true,
            };
            snprintf(dev.name, sizeof(dev.name), "Dim %02X", (unsigned)addr);
            radiora_devices_upsert(&app->devices, &dev);
        }
        radiora_devices_save(&app->devices);
        app->remote_from_houses = false;
        open_remote_for_house(app, h);
        return true;
    }
    return false;
}

void house_detail_view_draw(Canvas* canvas, void* model) {
    HouseDetailViewModel* m = model;
    char buf[48];

    uint8_t mcnt = 0u;
    char mlist[28] = "";
    size_t mpos = 0u;
    for(uint8_t i = 0u; i < 16u; i++) {
        if(m->master_mask & (uint16_t)(1u << i)) {
            mcnt++;
            if(mcnt <= 4u && mpos + 5u < sizeof(mlist)) {
                mpos += (size_t)snprintf(
                    mlist + mpos,
                    sizeof(mlist) - mpos,
                    "%s%02X",
                    mcnt > 1u ? "," : "",
                    (unsigned)((i << 4) | 0x06u));
            }
        }
    }

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    if(m->detail_mode == 1u) {
        canvas_draw_str(canvas, 2, 10, "Discover Masters");
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "0x%02X", (unsigned)m->house);
        canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, buf);
        canvas_draw_line(canvas, 0, 12, 127, 12);

        canvas_draw_str(canvas, 2, 24, "Press any button on each");
        canvas_draw_str(canvas, 2, 34, "Master Control keypad...");
        if(mcnt > 0u) {
            snprintf(
                buf, sizeof(buf), "Found %u: %s%s", (unsigned)mcnt, mlist, mcnt > 4u ? "+" : "");
        } else {
            snprintf(buf, sizeof(buf), "Found: 0 (listening...)");
        }
        canvas_draw_str(canvas, 2, 46, buf);

        if(m->toast[0] != '\0') {
            canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, m->toast);
        } else if(mcnt > 0u) {
            elements_button_center(canvas, "Save All");
        }
        return;
    }

    if(m->detail_mode == 2u) {
        canvas_draw_str(canvas, 2, 10, "Discover Rptrs");
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "0x%02X", (unsigned)m->house);
        canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, buf);
        canvas_draw_line(canvas, 0, 12, 127, 12);

        canvas_draw_str(canvas, 2, 23, "Listening passively...");
        snprintf(buf, sizeof(buf), "Repeaters in range: %u", (unsigned)m->rptr_count);
        canvas_draw_str(canvas, 2, 34, buf);

        char slots[32] = "";
        size_t spos = 0u;
        static const char* const kSlotNames[4] = {"Main", "Aux1", "Aux2", "Aux3"};
        for(uint8_t b = 0u; b < 4u; b++) {
            if(m->rptr_slot_mask & (1u << b)) {
                spos += (size_t)snprintf(
                    slots + spos,
                    sizeof(slots) - spos,
                    "%s%s",
                    spos > 0u ? ", " : "",
                    kSlotNames[b]);
            }
        }
        if(spos > 0u) {
            snprintf(buf, sizeof(buf), "Slots: %s", slots);
        } else {
            snprintf(buf, sizeof(buf), "Waiting for traffic...");
        }
        canvas_draw_str(canvas, 2, 45, buf);

        if(m->toast[0] != '\0') {
            canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, m->toast);
        } else {
            if(m->tx_allowed) {
                elements_button_center(canvas, "Ping");
            }
            if(m->rptr_count > 0u) {
                elements_button_right(canvas, "Save");
            }
        }
        return;
    }

    snprintf(buf, sizeof(buf), "%.14s", m->name);
    canvas_draw_str(canvas, 2, 10, buf);
    canvas_set_font(canvas, FontSecondary);
    snprintf(buf, sizeof(buf), "0x%02X", (unsigned)m->house);
    canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, buf);
    canvas_draw_line(canvas, 0, 12, 127, 12);

    snprintf(
        buf,
        sizeof(buf),
        "Saved: %u (%u ON)  Seen: %u",
        (unsigned)m->total_devices,
        (unsigned)m->on_devices,
        (unsigned)m->seen_switches);
    canvas_draw_str(canvas, 2, 22, buf);

    snprintf(buf, sizeof(buf), "Repeaters seen: %u", (unsigned)m->rptr_count);
    canvas_draw_str(canvas, 2, 31, buf);

    if(mcnt > 0u) {
        snprintf(
            buf, sizeof(buf), "Masters: %u (%s%s)", (unsigned)mcnt, mlist, mcnt > 4u ? "+" : "");
    } else {
        snprintf(buf, sizeof(buf), "Masters seen: 0");
    }
    canvas_draw_str(canvas, 2, 40, buf);

    if(m->pkt_count > 0u) {
        snprintf(
            buf,
            sizeof(buf),
            "RX: %lu pkts  %ddBm",
            (unsigned long)m->pkt_count,
            (int)m->last_rssi);
    } else {
        snprintf(buf, sizeof(buf), "RX: 0 pkts this session");
    }
    canvas_draw_str(canvas, 2, 49, buf);

    elements_button_center(canvas, "Rename");
}

static void open_rename_house(RadioRaApp* app) {
    app->text_purpose = TextPurposeRenameHouse;
    g_text_input_back_view = ViewRemoteList;
    radiora_house_get_name(
        &app->devices, app->active_house, app->save_name, RADIORA_DEVICE_NAME_MAX);
    text_input_reset(app->text_input);
    text_input_set_header_text(app->text_input, "House name");
    text_input_set_result_callback(
        app->text_input, text_input_done_cb, app, app->save_name, RADIORA_DEVICE_NAME_MAX, false);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewTextInput);
}

bool house_detail_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;
    if(event->type != InputTypeShort) return false;

    uint8_t dmode = 0u;
    uint8_t house = 0u;
    uint16_t mmask = 0u;
    with_view_model(
        app->house_detail_view,
        HouseDetailViewModel * m,
        {
            dmode = m->detail_mode;
            house = m->house;
            mmask = m->master_mask;
        },
        false);

    if(dmode == 1u) {
        if(event->key == InputKeyOk && mmask != 0u) {
            uint8_t saved = 0u;
            for(uint8_t i = 0u; i < 16u; i++) {
                if(!(mmask & (uint16_t)(1u << i))) continue;
                uint8_t mid = (uint8_t)((i << 4) | 0x06u);
                RadioRaDevice dev = {0};
                dev.house = house;
                dev.is_master = true;
                dev.addr = mid;
                snprintf(dev.name, sizeof(dev.name), "Master %02X", (unsigned)mid);
                if(radiora_devices_upsert(&app->devices, &dev)) saved++;
            }
            bool ok = (saved > 0u) && radiora_devices_save(&app->devices);
            if(ok) sync_remote_list_model(app, "");
            with_view_model(
                app->house_detail_view,
                HouseDetailViewModel * m,
                {
                    snprintf(
                        m->toast,
                        sizeof(m->toast),
                        ok ? "Saved %u master(s)!" : "Save failed!",
                        (unsigned)saved);
                },
                true);
            notification_message(
                app->notifications, ok ? &sequence_blink_green_100 : &sequence_blink_red_100);
            return true;
        }
        return false;
    }

    if(dmode == 2u) {
        if(event->key == InputKeyRight) {
            uint8_t rmask = 0u;
            with_view_model(
                app->house_detail_view,
                HouseDetailViewModel * m,
                { rmask = m->rptr_slot_mask; },
                false);
            if(rmask == 0u) return true;
            static const char* const kRNames[4] = {
                "Main Rptr", "Aux Rptr 1", "Aux Rptr 2", "Aux Rptr 3"};
            uint8_t saved = 0u;
            for(uint8_t b = 0u; b < 4u; b++) {
                if(!(rmask & (1u << b))) continue;
                RadioRaDevice dev = {0};
                dev.house = house;
                dev.is_repeater = true;
                dev.addr = (uint8_t)((b << 4) | 0x07u);
                snprintf(dev.name, sizeof(dev.name), "%s", kRNames[b]);
                if(radiora_devices_upsert(&app->devices, &dev)) saved++;
            }
            bool ok = (saved > 0u) && radiora_devices_save(&app->devices);
            if(ok) sync_remote_list_model(app, "");
            with_view_model(
                app->house_detail_view,
                HouseDetailViewModel * m,
                {
                    snprintf(
                        m->toast,
                        sizeof(m->toast),
                        ok ? "Saved %u rptr(s)!" : "Save failed!",
                        (unsigned)saved);
                },
                true);
            notification_message(
                app->notifications, ok ? &sequence_blink_green_100 : &sequence_blink_red_100);
            return true;
        }
        if(event->key == InputKeyOk) {
            if(!app_tx_allowed(app)) return true;
            RadioRaPacket ping = {
                .bytes = {0x09u, house, 0x04u}, .len = 3u, .pkt_type = 0u, .checksum_ok = true};
            with_view_model(
                app->house_detail_view,
                HouseDetailViewModel * m,
                { snprintf(m->toast, sizeof(m->toast), "Pinging..."); },
                true);
            radiora_rx_stop(app);
            bool ok = radiora_encode_packet(&app->tx_buf, &ping) &&
                      radiora_transmit_buffer_anim(app, TxAnimNone, NULL);
            radiora_rx_start(app, RxTargetRemote);
            notification_message(
                app->notifications, ok ? &sequence_blink_green_100 : &sequence_blink_red_100);
            if(ok) {
                furi_delay_ms(250);
                with_view_model(
                    app->house_detail_view,
                    HouseDetailViewModel * m,
                    { m->toast[0] = '\0'; },
                    true);
            } else {
                with_view_model(
                    app->house_detail_view,
                    HouseDetailViewModel * m,
                    { snprintf(m->toast, sizeof(m->toast), "%s", app_tx_err_msg(app)); },
                    true);
            }
            return true;
        }
        return false;
    }

    if(event->key == InputKeyOk) {
        open_rename_house(app);
        return true;
    }
    return false;
}

uint32_t nav_to_house_actions_cb(void* context) {
    UNUSED(context);
    return ViewHouseActions;
}

void house_special_menu_cb(void* context, uint32_t index) {
    RadioRaApp* app = context;
    uint8_t house = app->active_house;
    if(index == SpecialActionSpoofAll) {
        open_dim_picker_for_remote(app, 0u, 2u);
        return;
    }

    uint8_t cmd_hdr[3], cmd_pay[5];
    const char* lbl = NULL;
    bool built = false;

    if(index == SpecialActionSecSolidOn || index == SpecialActionSecSolidOff ||
       index == SpecialActionSecFlashOn || index == SpecialActionSecFlashOff) {
        bool flash_mode = (index == SpecialActionSecFlashOn || index == SpecialActionSecFlashOff);
        bool enable = (index == SpecialActionSecSolidOn || index == SpecialActionSecFlashOn);
        lbl = flash_mode ? (enable ? "Sec Flash ON" : "Sec Flash OFF") :
                           (enable ? "Sec Solid ON" : "Sec Solid OFF");
        built = radiora_build_security_command(house, flash_mode, enable, cmd_hdr, cmd_pay);
    } else if(index == SpecialActionFlashOn || index == SpecialActionFlashOff) {
        bool enable = (index == SpecialActionFlashOn);
        lbl = enable ? "Flash ON" : "Flash OFF";
        built = radiora_build_flash_command(house, enable, cmd_hdr, cmd_pay);
    } else if(index == SpecialActionPrgLock || index == SpecialActionPrgUnlock) {
        bool lock = (index == SpecialActionPrgLock);
        lbl = lock ? "Prg Lock" : "Prg Unlock";
        built = radiora_build_lockout_command(house, lock, cmd_hdr, cmd_pay);
    }

    if(built && radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay)) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteList);
        radiora_rx_stop(app);
        bool ok = radiora_transmit_buffer_anim(app, TxAnimRemote, lbl);
        radiora_rx_start(app, RxTargetRemote);
        sync_remote_list_model(app, ok ? "" : app_tx_err_msg(app));
        notification_message(
            app->notifications, ok ? &sequence_blink_green_100 : &sequence_blink_red_100);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewHouseSpecial);
    }
}

void open_master_btn_view(
    RadioRaApp* app,
    uint8_t house,
    uint8_t master_id,
    const char* title,
    bool from_remote) {
    radiora_rx_stop(app);
    app->master_from_remote = from_remote;
    with_view_model(
        app->master_btn_view,
        MasterBtnViewModel * m,
        {
            m->house = house;
            m->locked_master = from_remote;
            m->row = 0u;
            if(m->locked_master && m->action >= 7u) m->action = 0u;
            snprintf(m->title, sizeof(m->title), "%s", title ? title : "");
            if((master_id & 0x0Fu) == 0x06u) {
                m->master_idx = (uint8_t)(master_id >> 4);
            } else if(m->master_idx == 0u && m->btn_idx == 0u && m->toast[0] == '\0') {
                m->master_idx = 1u; // Default 0x16
            }
            m->tx_active = false;
            m->toast[0] = '\0';
        },
        true);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewMasterBtn);
}

uint32_t nav_master_btn_back_cb(void* context) {
    RadioRaApp* app = context;
    if(app->master_from_remote) {
        sync_remote_list_model(app, "");
        radiora_rx_start(app, RxTargetRemote);
        return ViewRemoteList;
    }
    return ViewHouseActions;
}

void master_btn_view_draw(Canvas* canvas, void* model) {
    MasterBtnViewModel* m = model;
    char buf[32];
    uint8_t mid = (uint8_t)((m->master_idx << 4) | 0x06u);

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    if(m->locked_master && m->title[0] != '\0') {
        snprintf(buf, sizeof(buf), "%.14s", m->title);
        canvas_draw_str(canvas, 2, 10, buf);
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "M%02X", (unsigned)mid);
        canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, buf);
    } else {
        snprintf(buf, sizeof(buf), "Master Btn (H:%02X)", (unsigned)m->house);
        canvas_draw_str(canvas, 2, 10, buf);
        canvas_set_font(canvas, FontSecondary);
    }
    canvas_draw_line(canvas, 0, 12, 127, 12);

    static const char* const act_unlocked[8] = {
        "ON (91)",
        "OFF (A1)",
        "Raise (02)",
        "Lower (02)",
        "LED ON (69)",
        "LED OFF (69)",
        "Save Master",
        "Save Button",
    };
    static const char* const act_locked[7] = {
        "ON (91)",
        "OFF (A1)",
        "Raise (02)",
        "Lower (02)",
        "LED ON (69)",
        "LED OFF (69)",
        "Save Button",
    };

    uint8_t num_rows = m->locked_master ? 2u : 3u;
    int y_start = m->locked_master ? 18 : 14;
    int y_step = m->locked_master ? 15 : 12;

    for(uint8_t r = 0u; r < num_rows; r++) {
        int y_top = y_start + (int)r * y_step;
        bool sel = (r == m->row);
        if(sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rbox(canvas, 0, y_top, 128, 11, 2);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }

        uint8_t logical_row = m->locked_master ? (uint8_t)(r + 1u) : r;
        if(logical_row == 0u) {
            canvas_draw_str(canvas, 4, y_top + 9, "Master");
            snprintf(buf, sizeof(buf), sel ? "< 0x%02X >" : "0x%02X", (unsigned)mid);
        } else if(logical_row == 1u) {
            canvas_draw_str(canvas, 4, y_top + 9, "Button");
            snprintf(buf, sizeof(buf), sel ? "< %u >" : "%u", (unsigned)(m->btn_idx + 1u));
        } else {
            canvas_draw_str(canvas, 4, y_top + 9, "Action");
            const char* aname = m->locked_master ? act_locked[m->action % 7u] :
                                                   act_unlocked[m->action % 8u];
            snprintf(buf, sizeof(buf), sel ? "< %s >" : "%s", aname);
        }
        canvas_draw_str_aligned(canvas, 124, y_top + 9, AlignRight, AlignBottom, buf);
        canvas_set_color(canvas, ColorBlack);
    }

    bool is_save = (m->action >= 6u);
    if(m->toast[0] != '\0') {
        canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, m->toast);
    } else {
        elements_button_center(canvas, is_save ? "Save" : "Send");
    }

    if(m->tx_active) {
        draw_tx_animation(canvas, m->tx_frame, m->tx_label);
    }
}

bool master_btn_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;

    // Smooth hold-to-ramp for Raise / Lower (act 2/3): open overlay on Press,
    // step waves without strobing on Repeat, close overlay on Release.
    if(event->key == InputKeyOk) {
        uint8_t house = 0u, midx = 1u, bidx = 0u, act = 0u;
        bool locked = false;
        with_view_model(
            app->master_btn_view,
            MasterBtnViewModel * m,
            {
                house = m->house;
                midx = m->master_idx;
                bidx = m->btn_idx;
                act = m->action;
                locked = m->locked_master;
            },
            false);

        if(act == 2u || act == 3u) {
            if(event->type == InputTypeRelease) {
                with_view_model(
                    app->master_btn_view, MasterBtnViewModel * m, { m->tx_active = false; }, true);
                return true;
            }
            if(event->type != InputTypePress && event->type != InputTypeRepeat) {
                return true;
            }
            bool is_raise = (act == 2u);
            bool is_repeat = (event->type == InputTypeRepeat);
            uint8_t mid = (uint8_t)((midx << 4) | 0x06u);
            uint8_t hdr[3], pay[5];
            char lbl[20];
            snprintf(
                lbl, sizeof(lbl), "Btn %u %s", (unsigned)(bidx + 1u), is_raise ? "Raise" : "Lower");
            with_view_model(
                app->master_btn_view,
                MasterBtnViewModel * m,
                {
                    m->tx_active = true;
                    m->tx_frame = is_repeat ? (uint8_t)(m->tx_frame + 1u) : 1u;
                    snprintf(m->tx_label, sizeof(m->tx_label), "%s", lbl);
                    m->toast[0] = '\0';
                },
                true);
            radiora_rx_stop(app);
            bool ok = false;
            if(radiora_build_master_raise_lower(house, mid, bidx, is_raise, is_repeat, hdr, pay)) {
                RadioRaPacket p = {.len = 10u, .pkt_type = 3u, .checksum_ok = true};
                radiora_build_packet(p.bytes, hdr, pay);
                ok = radiora_encode_packet(&app->tx_buf, &p) &&
                     radiora_transmit_buffer_anim(app, TxAnimNone, NULL);
            }
            if(!ok) {
                with_view_model(
                    app->master_btn_view,
                    MasterBtnViewModel * m,
                    {
                        m->tx_active = false;
                        snprintf(m->toast, sizeof(m->toast), "%s", app_tx_err_msg(app));
                    },
                    true);
                notification_message(app->notifications, &sequence_blink_red_100);
            } else {
                notification_message(app->notifications, &sequence_blink_green_100);
            }
            return true;
        }
        (void)locked;
    }

    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        with_view_model(
            app->master_btn_view,
            MasterBtnViewModel * m,
            {
                uint8_t nr = m->locked_master ? 2u : 3u;
                if(event->key == InputKeyUp) {
                    m->row = (m->row == 0u) ? (uint8_t)(nr - 1u) : (uint8_t)(m->row - 1u);
                } else {
                    m->row = (uint8_t)((m->row + 1u) % nr);
                }
                m->toast[0] = '\0';
            },
            true);
        return true;
    }

    if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        bool right = (event->key == InputKeyRight);
        with_view_model(
            app->master_btn_view,
            MasterBtnViewModel * m,
            {
                uint8_t logical_row = m->locked_master ? (uint8_t)(m->row + 1u) : m->row;
                uint8_t na = m->locked_master ? 7u : 8u;
                if(logical_row == 0u) {
                    m->master_idx = (uint8_t)((m->master_idx + (right ? 1u : 15u)) & 0x0Fu);
                } else if(logical_row == 1u) {
                    m->btn_idx = (uint8_t)((m->btn_idx + (right ? 1u : 15u)) & 0x0Fu);
                } else {
                    m->action = (uint8_t)((m->action + (right ? 1u : (uint8_t)(na - 1u))) % na);
                }
                m->toast[0] = '\0';
            },
            true);
        return true;
    }

    if(event->key == InputKeyOk) {
        uint8_t house = 0u, midx = 1u, bidx = 0u, act = 0u;
        bool locked = false;
        with_view_model(
            app->master_btn_view,
            MasterBtnViewModel * m,
            {
                house = m->house;
                midx = m->master_idx;
                bidx = m->btn_idx;
                act = m->action;
                locked = m->locked_master;
            },
            false);
        // Only Raise/Lower (act 2/3) accept Repeat events for continuous dimming
        if(event->type == InputTypeRepeat && act != 2u && act != 3u) return true;

        uint8_t mid = (uint8_t)((midx << 4) | 0x06u);
        uint8_t hdr[3], pay[5];

        if(act >= 6u) {
            bool save_master = (!locked && act == 6u);
            RadioRaDevice dev = {0};
            dev.house = house;
            if(save_master) {
                dev.is_master = true;
                dev.addr = mid;
                snprintf(dev.name, sizeof(dev.name), "Master %02X", (unsigned)mid);
            } else {
                if(!radiora_build_master_button_command(house, mid, bidx, true, hdr, pay))
                    return true;
                dev.addr = 0x04u;
                dev.is_btn = true;
                memcpy(dev.btn_pay, &pay[1], 4);
                snprintf(
                    dev.name,
                    sizeof(dev.name),
                    "M%02X Btn %u",
                    (unsigned)mid,
                    (unsigned)(bidx + 1u));
            }
            bool ok = radiora_devices_upsert(&app->devices, &dev) &&
                      radiora_devices_save(&app->devices);
            if(ok) sync_remote_list_model(app, "");
            with_view_model(
                app->master_btn_view,
                MasterBtnViewModel * m,
                {
                    snprintf(m->toast, sizeof(m->toast), ok ? "Saved to Remote!" : "Save failed!");
                },
                true);
            notification_message(
                app->notifications, ok ? &sequence_blink_green_100 : &sequence_blink_red_100);
            return true;
        }

        radiora_rx_stop(app);
        bool ok = false;
        char lbl[20];
        if(act == 2u || act == 3u) {
            bool is_raise = (act == 2u);
            bool is_repeat = (event->type == InputTypeRepeat);
            snprintf(
                lbl, sizeof(lbl), "Btn %u %s", (unsigned)(bidx + 1u), is_raise ? "Raise" : "Lower");
            if(radiora_build_master_raise_lower(house, mid, bidx, is_raise, is_repeat, hdr, pay)) {
                RadioRaPacket p = {.len = 10u, .pkt_type = 3u, .checksum_ok = true};
                radiora_build_packet(p.bytes, hdr, pay);
                ok = radiora_encode_packet(&app->tx_buf, &p) &&
                     radiora_transmit_buffer_anim(app, TxAnimMasterBtn, lbl);
                if(ok && !is_repeat) furi_delay_ms(120);
            }
        } else if(act == 4u || act == 5u) {
            bool led_on = (act == 4u);
            snprintf(lbl, sizeof(lbl), "B%u LED %s", (unsigned)(bidx + 1u), led_on ? "ON" : "OFF");
            if(radiora_build_master_led_command(house, mid, bidx, led_on, hdr, pay)) {
                ok = radiora_encode_observed_sequence(&app->tx_buf, hdr, pay) &&
                     radiora_transmit_buffer_anim(app, TxAnimMasterBtn, lbl);
            }
        } else {
            snprintf(
                lbl, sizeof(lbl), "Btn %u %s", (unsigned)(bidx + 1u), act == 0u ? "ON" : "OFF");
            if(radiora_build_master_button_command(house, mid, bidx, act == 0u, hdr, pay)) {
                ok = radiora_encode_observed_sequence(&app->tx_buf, hdr, pay) &&
                     radiora_transmit_buffer_anim(app, TxAnimMasterBtn, lbl);
            }
        }
        with_view_model(
            app->master_btn_view,
            MasterBtnViewModel * m,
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

void sync_house_detail_model(RadioRaApp* app, uint8_t house) {
    uint8_t total = 0u, known = 0u, on = 0u;
    for(uint8_t i = 0u; i < app->devices.count; i++) {
        if(app->devices.items[i].house == house) {
            total++;
            if(app->devices.items[i].state_known) {
                known++;
                if(app->devices.items[i].last_level > 0u) on++;
            }
        }
    }
    const RadioRaHouseStats* hst = NULL;
    for(uint8_t i = 0u; i < RADIORA_MAX_HOUSES; i++) {
        if(app->house_stats[i].used && app->house_stats[i].house == house) {
            hst = &app->house_stats[i];
            break;
        }
    }
    uint8_t rcnt = 0u, sw_seen = 0u;
    if(hst) {
        for(uint8_t b = 0u; b < 4u; b++) {
            if(hst->rptr_slot_mask & (1u << b)) rcnt++;
        }
        for(uint8_t b = 0u; b < 32u; b++) {
            if(hst->seen_switches_mask & (1u << b)) sw_seen++;
        }
    }
    with_view_model(
        app->house_detail_view,
        HouseDetailViewModel * hm,
        {
            hm->house = house;
            radiora_house_get_name(&app->devices, house, hm->name, sizeof(hm->name));
            hm->total_devices = total;
            hm->known_devices = known;
            hm->on_devices = on;
            hm->rptr_count = rcnt;
            hm->rptr_slot_mask = hst ? hst->rptr_slot_mask : 0u;
            hm->seen_switches = sw_seen;
            hm->master_mask = hst ? hst->master_mask : 0u;
            hm->pkt_count = hst ? hst->pkt_count : 0u;
            hm->last_rssi = hst ? hst->last_rssi : 0;
            hm->tx_allowed = app_tx_allowed(app);
        },
        true);
}

void house_actions_menu_cb(void* context, uint32_t index) {
    RadioRaApp* app = context;
    uint8_t house = app->active_house;
    if(index == HouseActionDetails || index == HouseActionDiscoverMasters ||
       index == HouseActionDiscoverRepeaters) {
        uint8_t dmode = 0u;
        if(index == HouseActionDiscoverMasters)
            dmode = 1u;
        else if(index == HouseActionDiscoverRepeaters)
            dmode = 2u;
        with_view_model(
            app->house_detail_view,
            HouseDetailViewModel * hm,
            {
                hm->detail_mode = dmode;
                hm->toast[0] = '\0';
            },
            false);
        sync_house_detail_model(app, house);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewHouseDetail);
        return;
    } else if(index == HouseActionRename) {
        open_rename_house(app);
        return;
    } else if(index == HouseActionScan) {
        radiora_rx_stop(app);
        with_view_model(
            app->scan_view,
            ScanViewModel * m,
            {
                memset(m, 0, sizeof(*m));
                m->house = house;
                m->devices = &app->devices;
                m->tx_allowed = app_tx_allowed(app);
            },
            true);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewScan);
        return;
    } else if(index == HouseActionMasterBtn) {
        open_master_btn_view(app, app->active_house, 0u, NULL, false);
        return;
    } else if(index == HouseActionSpecial) {
        submenu_set_selected_item(app->house_special_menu, SpecialActionSecSolidOn);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewHouseSpecial);
        return;
    }

    if(index != HouseActionAllOn && index != HouseActionAllOff) return;
    bool turn_on = (index == HouseActionAllOn);
    uint8_t cmd_hdr[3], cmd_pay[5];
    if(radiora_build_all_command(house, turn_on, cmd_hdr, cmd_pay) &&
       radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay)) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemoteList);
        radiora_rx_stop(app);
        bool ok = radiora_transmit_buffer_anim(
            app, TxAnimRemote, turn_on ? "All Lights ON" : "All Lights OFF");
        radiora_rx_start(app, RxTargetRemote);
        if(ok) {
            for(uint8_t i = 0; i < app->devices.count; i++) {
                if(!app->devices.items[i].is_btn && app->devices.items[i].house == house) {
                    app->devices.items[i].last_level = turn_on ? 0xFFu : 0x00u;
                    app->devices.items[i].state_known = true;
                }
            }
            sync_remote_list_model(app, "");
            notification_message(app->notifications, &sequence_blink_green_100);
        } else {
            sync_remote_list_model(app, app_tx_err_msg(app));
            notification_message(app->notifications, &sequence_blink_red_100);
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewHouseActions);
    }
}
