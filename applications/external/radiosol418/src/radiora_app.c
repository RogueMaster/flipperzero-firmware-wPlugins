// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#include "radiora_app_i.h"

static bool app_save_settings(RadioRaApp* app) {
    RadioRaSettings s;
    memcpy(s.header, app->header, 3);
    memcpy(s.payload, app->payload, 5);
    s.freq_idx = 1u; // 418.000 MHz
    s.observed_sequence = app->observed_sequence;
    app->settings_dirty = true;
    if(radiora_settings_save(&s)) {
        app->settings_dirty = false;
        return true;
    }
    notification_message(app->notifications, &sequence_blink_red_100);
    return false;
}

// ============================================================================
// SubGHz TX helper
// ============================================================================

static LevelDuration tx_async_callback(void* context) {
    RadioRaApp* app = context;
    if(app->tx_index >= app->tx_buf.count) {
        return level_duration_reset();
    }
    int32_t v = app->tx_buf.timings[app->tx_index++];
    if(v > 0) {
        return level_duration_make(true, (uint32_t)v);
    } else {
        return level_duration_make(false, (uint32_t)(-v));
    }
}

void draw_tx_animation(Canvas* canvas, uint8_t frame, const char* label) {
    // Classic Flipper SubGHz-style modal overlay with animated radiating RF waves
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rbox(canvas, 10, 10, 108, 44, 4);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 10, 10, 108, 44, 4);

    // Antenna mast + tip centered at (30, 34)
    const int cx = 30;
    const int cy = 26;
    canvas_draw_line(canvas, cx, cy, cx, cy + 16);
    canvas_draw_line(canvas, cx - 3, cy + 16, cx + 3, cy + 16);
    canvas_draw_disc(canvas, cx, cy, 2);

    // Expanding RF rings (0..3 waves)
    uint8_t waves = (uint8_t)(frame % 4u);
    for(uint8_t w = 1u; w <= waves; w++) {
        int r = (int)(w * 4u + 1u);
        canvas_draw_circle(canvas, cx, cy, (size_t)r);
    }

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 50, 29, "Sending RF");
    canvas_set_font(canvas, FontSecondary);
    char clipped[13];
    snprintf(clipped, sizeof(clipped), "%.11s", (label && label[0]) ? label : "418 MHz...");
    canvas_draw_str(canvas, 50, 42, clipped);
}

uint32_t g_text_input_back_view = ViewRxDetail;

static void tx_anim_set(RadioRaApp* app, TxAnimTarget target, bool active, const char* label) {
    if(target == TxAnimDetail) {
        with_view_model(
            app->rx_detail_view,
            RxDetailViewModel * m,
            {
                m->tx_active = active;
                if(active) {
                    m->tx_frame = 1;
                    snprintf(m->tx_label, sizeof(m->tx_label), "%s", label ? label : "");
                }
            },
            true);
    } else if(target == TxAnimRawTx) {
        with_view_model(
            app->raw_tx_view,
            RawTxViewModel * m,
            {
                m->tx_active = active;
                if(active) {
                    m->tx_frame = 1;
                    snprintf(m->tx_label, sizeof(m->tx_label), "%s", label ? label : "");
                }
            },
            true);
    } else if(target == TxAnimDimPicker) {
        with_view_model(
            app->dim_picker_view,
            DimPickerViewModel * m,
            {
                m->tx_active = active;
                if(active) {
                    m->tx_frame = 1;
                    snprintf(m->tx_label, sizeof(m->tx_label), "%s", label ? label : "");
                }
            },
            true);
    } else if(target == TxAnimTimedPicker) {
        with_view_model(
            app->timed_picker_view,
            TimedPickerViewModel * m,
            {
                m->tx_active = active;
                if(active) {
                    m->tx_frame = 1;
                    snprintf(m->tx_label, sizeof(m->tx_label), "%s", label ? label : "");
                }
            },
            true);
    } else if(target == TxAnimRemote) {
        with_view_model(
            app->remote_list_view,
            RemoteListViewModel * m,
            {
                m->tx_active = active;
                if(active) {
                    m->tx_frame = 1;
                    snprintf(m->tx_label, sizeof(m->tx_label), "%s", label ? label : "");
                }
            },
            true);
    } else if(target == TxAnimRemoteDetail) {
        with_view_model(
            app->remote_detail_view,
            RemoteDetailViewModel * m,
            {
                m->tx_active = active;
                if(active) {
                    m->tx_frame = 1;
                    snprintf(m->tx_label, sizeof(m->tx_label), "%s", label ? label : "");
                }
            },
            true);
    } else if(target == TxAnimMasterBtn) {
        with_view_model(
            app->master_btn_view,
            MasterBtnViewModel * m,
            {
                m->tx_active = active;
                if(active) {
                    m->tx_frame = 1;
                    snprintf(m->tx_label, sizeof(m->tx_label), "%s", label ? label : "");
                }
            },
            true);
    }
}

static void tx_anim_tick(RadioRaApp* app, TxAnimTarget target) {
    if(target == TxAnimDetail) {
        with_view_model(app->rx_detail_view, RxDetailViewModel * m, { m->tx_frame++; }, true);
    } else if(target == TxAnimRawTx) {
        with_view_model(app->raw_tx_view, RawTxViewModel * m, { m->tx_frame++; }, true);
    } else if(target == TxAnimDimPicker) {
        with_view_model(app->dim_picker_view, DimPickerViewModel * m, { m->tx_frame++; }, true);
    } else if(target == TxAnimTimedPicker) {
        with_view_model(
            app->timed_picker_view, TimedPickerViewModel * m, { m->tx_frame++; }, true);
    } else if(target == TxAnimRemote) {
        with_view_model(app->remote_list_view, RemoteListViewModel * m, { m->tx_frame++; }, true);
    } else if(target == TxAnimRemoteDetail) {
        with_view_model(
            app->remote_detail_view, RemoteDetailViewModel * m, { m->tx_frame++; }, true);
    } else if(target == TxAnimMasterBtn) {
        with_view_model(app->master_btn_view, MasterBtnViewModel * m, { m->tx_frame++; }, true);
    }
}

bool radiora_transmit_buffer_anim(RadioRaApp* app, TxAnimTarget target, const char* tx_label) {
    uint32_t freq = app_get_freq(app);
    if(!furi_hal_region_is_frequency_allowed(freq)) {
        return false;
    }

    app->tx_index = 0;
    tx_anim_set(app, target, true, tx_label);

    furi_hal_subghz_reset();
    furi_hal_subghz_idle();
    furi_hal_subghz_load_custom_preset(radiora_cc1101_preset);
    furi_hal_subghz_set_frequency_and_path(freq);

    notification_message(app->notifications, &sequence_set_only_red_255);

    bool started = furi_hal_subghz_start_async_tx(tx_async_callback, app);
    if(started) {
        uint32_t ticks = 0;
        while(!furi_hal_subghz_is_async_tx_complete()) {
            furi_delay_ms(10);
            ticks++;
            if(ticks % 8u == 0u) {
                tx_anim_tick(app, target);
            }
        }
        furi_hal_subghz_stop_async_tx();
    }

    furi_hal_subghz_idle();
    furi_hal_subghz_sleep();

    notification_message(app->notifications, &sequence_reset_red);
    tx_anim_set(app, target, false, NULL);
    return started;
}

// ============================================================================
// SubGHz RX Sniffer (ISR + Worker Thread)
// ============================================================================

static void rx_capture_isr(bool level, uint32_t duration, void* context) {
    RadioRaApp* app = context;
    uint32_t wr = app->rx_wr;
    uint32_t next = (wr + 1u) & RX_RING_MASK;
    if(next != app->rx_rd) {
        app->rx_ring[wr].level = level;
        app->rx_ring[wr].duration = duration;
        app->rx_wr = next;
    }
}

static void format_event_summary(
    const RadioRaPacket* pkt,
    const RadioRaDeviceList* devices,
    bool grouped,
    char* out,
    size_t out_sz) {
    if(radiora_packet_is_status_map(pkt)) {
        uint32_t mask = radiora_status_map_on_mask(pkt) | radiora_status_map_off_mask(pkt);
        uint8_t n = 0;
        for(uint8_t i = 0; i < 32u; i++) {
            if(mask & (1u << i)) n++;
        }
        snprintf(out, out_sz, "Map %02X (%usw)", (unsigned)pkt->bytes[1], (unsigned)n);
        return;
    }
    if(pkt->len == 10u) {
        uint8_t op = pkt->bytes[3];
        const RadioRaDevice* known = radiora_devices_find_for_packet(devices, pkt);

        if(op == 0x01u || op == 0x21u) {
            uint8_t lvl = radiora_level_from_wire(pkt->bytes[4]);
            if(known) {
                if(lvl == 0xFFu) {
                    snprintf(out, out_sz, "%.10s ON", known->name);
                } else {
                    unsigned pct = ((unsigned)lvl * 100u + 127u) / 255u;
                    snprintf(out, out_sz, "%.9s %u%%", known->name, pct);
                }
                return;
            }
            const char* kind = (op == 0x01u) ? "Stat" : "Resp";
            if(lvl == 0xFFu) {
                snprintf(out, out_sz, "%s %02X ON", kind, pkt->bytes[7]);
            } else {
                unsigned pct = ((unsigned)lvl * 100u + 127u) / 255u;
                snprintf(out, out_sz, "%s %02X %u%%", kind, pkt->bytes[7], pct);
            }
            return;
        }
        if(op == 0x11u || op == 0x31u) {
            if(known) {
                snprintf(out, out_sz, "%.9s OFF", known->name);
                return;
            }
            const char* kind = (op == 0x11u) ? "Stat" : "Resp";
            snprintf(out, out_sz, "%s %02X OFF", kind, pkt->bytes[7]);
            return;
        }
        if(op == 0x45u) {
            uint8_t lvl = radiora_level_from_wire(pkt->bytes[5]);
            if(known) {
                if(lvl == 0xFFu) {
                    snprintf(out, out_sz, "%.10s ON", known->name);
                } else {
                    unsigned pct = ((unsigned)lvl * 100u + 127u) / 255u;
                    snprintf(out, out_sz, "%.9s %u%%", known->name, pct);
                }
                return;
            }
            if(lvl == 0xFFu) {
                snprintf(out, out_sz, "Dim %02X ON", pkt->bytes[4]);
            } else {
                unsigned pct = ((unsigned)lvl * 100u + 127u) / 255u;
                snprintf(out, out_sz, "Dim %02X %u%%", pkt->bytes[4], pct);
            }
            return;
        }
        if(op == 0x55u) {
            if(known) {
                snprintf(out, out_sz, "%.9s OFF", known->name);
                return;
            }
            snprintf(out, out_sz, "Dim %02X OFF", pkt->bytes[4]);
            return;
        }
        if(op == 0x99u) {
            bool is_delay = (pkt->bytes[4] & 0x04u) != 0u;
            uint8_t sec = radiora_level_from_wire(pkt->bytes[5]);
            uint8_t lvl = radiora_level_from_wire(pkt->bytes[7]);
            char tag = is_delay ? 'D' : 'F';
            if(known) {
                if(lvl == 0u) {
                    snprintf(out, out_sz, "%.6s %c%us 0", known->name, tag, (unsigned)sec);
                } else {
                    snprintf(out, out_sz, "%.6s %c%us", known->name, tag, (unsigned)sec);
                }
                return;
            }
            snprintf(
                out,
                out_sz,
                "%s %02X %us",
                is_delay ? "Dly" : "Fade",
                (unsigned)(pkt->bytes[4] & 0xF3u),
                (unsigned)sec);
            return;
        }
        if(op == 0x71u || op == 0x81u) {
            snprintf(out, out_sz, "%s (%02X)", op == 0x71u ? "ALL ON" : "ALL OFF", pkt->bytes[1]);
            return;
        }
        if(op == 0x06u || op == 0x16u || op == 0x26u || op == 0x36u) {
            const char* lbl = (op == 0x06u) ? "SecSld ON" :
                              (op == 0x16u) ? "SecSld OFF" :
                              (op == 0x26u) ? "SecFsh ON" :
                                              "SecFsh OFF";
            snprintf(out, out_sz, "%s (%02X)", lbl, pkt->bytes[1]);
            return;
        }
        if(op == 0x62u || op == 0x72u) {
            snprintf(
                out, out_sz, "%s (%02X)", op == 0x62u ? "Flash ON" : "Flash OFF", pkt->bytes[1]);
            return;
        }
        if(op == 0xA0u || op == 0xF0u) {
            snprintf(
                out, out_sz, "%s (%02X)", op == 0xA0u ? "Prg Lock" : "Prg Unlk", pkt->bytes[1]);
            return;
        }
        if(op == 0x91u || op == 0xA1u) {
            uint8_t flg = (uint8_t)(pkt->bytes[4] & 0x0Cu);
            if(known) {
                if(flg != 0u) {
                    uint8_t sec = radiora_level_from_wire(pkt->bytes[5]);
                    snprintf(
                        out,
                        out_sz,
                        "%.7s %c%us",
                        known->name,
                        flg == 0x04u ? 'D' : 'F',
                        (unsigned)sec);
                } else {
                    snprintf(out, out_sz, "%.9s %s", known->name, op == 0x91u ? "ON" : "OFF");
                }
                return;
            }
            uint8_t bnum = (uint8_t)((pkt->bytes[4] >> 4) + 1u);
            if(flg != 0u) {
                uint8_t sec = radiora_level_from_wire(pkt->bytes[5]);
                snprintf(
                    out,
                    out_sz,
                    "M%02X B%u %c%u",
                    (unsigned)pkt->bytes[7],
                    (unsigned)bnum,
                    flg == 0x04u ? 'D' : 'F',
                    (unsigned)sec);
            } else {
                snprintf(
                    out,
                    out_sz,
                    "M%02X B%u %s",
                    (unsigned)pkt->bytes[7],
                    (unsigned)bnum,
                    op == 0x91u ? "ON" : "OFF");
            }
            return;
        }
        if(op == 0x02u) {
            int8_t delta = (int8_t)radiora_level_from_wire(pkt->bytes[5]);
            const char* dir = (delta >= 0) ? "Raise" : "Lower";
            uint8_t bnum = (uint8_t)((pkt->bytes[4] >> 4) + 1u);
            snprintf(out, out_sz, "M%02X B%u %s", (unsigned)pkt->bytes[7], (unsigned)bnum, dir);
            return;
        }
        if(op == 0x69u) {
            uint8_t bnum = (uint8_t)((pkt->bytes[5] >> 4) + 1u);
            bool led_on = (pkt->bytes[5] & 0x02u) != 0u;
            snprintf(
                out,
                out_sz,
                "M%02X B%u L%s",
                (unsigned)pkt->bytes[4],
                (unsigned)bnum,
                led_on ? "ON" : "OF");
            return;
        }
    }
    if(grouped && pkt->len == 10u) {
        snprintf(
            out,
            out_sz,
            "T%X %02X:%X P%02X",
            pkt->pkt_type,
            pkt->bytes[1],
            pkt->bytes[2] & 0x0Fu,
            pkt->bytes[3]);
    } else {
        snprintf(out, out_sz, "T%X %02X %02X", pkt->pkt_type, pkt->bytes[1], pkt->bytes[2]);
    }
}

static uint8_t packet_initial_level(const RadioRaPacket* pkt) {
    if(pkt->len != 10u) return 0u;
    uint8_t op = pkt->bytes[3];
    if(op == 0x01u || op == 0x21u) return radiora_level_from_wire(pkt->bytes[4]);
    if(op == 0x45u) return radiora_level_from_wire(pkt->bytes[5]);
    if(op == 0x99u) return radiora_level_from_wire(pkt->bytes[7]);
    if(op == 0x91u) return 0xFFu;
    return 0u;
}

uint8_t step_dim_level(uint8_t cur, bool up) {
    static const uint8_t kSteps[] = {0x00u, 0x40u, 0x80u, 0xBFu, 0xFFu};
    if(up) {
        for(size_t i = 0; i < sizeof(kSteps); i++) {
            if(kSteps[i] > cur) return kSteps[i];
        }
        return 0xFFu;
    } else {
        for(size_t i = sizeof(kSteps); i > 0; i--) {
            if(kSteps[i - 1] < cur) return kSteps[i - 1];
        }
        return 0x00u;
    }
}

static void handle_rx_packet_decode(RadioRaApp* app, const RadioRaPacket* pkt, uint32_t now) {
    with_view_model(
        app->rx_list_view,
        RxListViewModel * m,
        {
            bool added =
                radiora_capture_feed(&m->capture, pkt, now, furi_ms_to_ticks(RX_DEDUP_MS));
            if(added && m->selected > 0 && m->selected + 1u < m->capture.count) {
                m->selected++;
            }
        },
        true);
}

static bool handle_rx_packet_remote(RadioRaApp* app, const RadioRaPacket* pkt) {
    if(!radiora_devices_update_from_packet(&app->devices, pkt)) return false;
    with_view_model(
        app->remote_list_view, RemoteListViewModel * m, { m->devices = app->devices; }, true);
    uint8_t sel = app->remote_selected;
    if(sel < app->devices.count) {
        with_view_model(
            app->remote_detail_view,
            RemoteDetailViewModel * dm,
            {
                if(dm->valid) dm->device = app->devices.items[sel];
            },
            true);
    }
    return true;
}

static void app_record_house_stats(RadioRaApp* app, const RadioRaPacket* pkt) {
    if(!pkt || pkt->len < 3u) return;
    uint8_t h = pkt->bytes[1];
    RadioRaHouseStats* st = NULL;
    for(uint8_t i = 0u; i < RADIORA_MAX_HOUSES; i++) {
        if(app->house_stats[i].used && app->house_stats[i].house == h) {
            st = &app->house_stats[i];
            break;
        }
    }
    if(!st) {
        for(uint8_t i = 0u; i < RADIORA_MAX_HOUSES; i++) {
            if(!app->house_stats[i].used) {
                st = &app->house_stats[i];
                memset(st, 0, sizeof(*st));
                st->used = true;
                st->house = h;
                break;
            }
        }
    }
    if(!st) return;

    st->pkt_count++;
    st->last_rssi = (int8_t)furi_hal_subghz_get_rssi();

    uint8_t b0 = pkt->bytes[0];
    uint8_t slot_hi = (uint8_t)(pkt->bytes[2] >> 4);
    if(slot_hi > 0u &&
       (b0 == 0x09u || b0 == 0x19u || b0 == 0x29u || b0 == 0x39u || b0 == 0x59u || b0 == 0x79u)) {
        st->rptr_slot_mask |= (uint8_t)(1u << ((slot_hi - 1u) & 3u));
    }

    if(radiora_packet_is_status_map(pkt)) {
        st->seen_switches_mask |=
            (radiora_status_map_on_mask(pkt) | radiora_status_map_off_mask(pkt));
    } else if(pkt->len == 10u) {
        uint8_t op = pkt->bytes[3];
        if(op == 0x01u || op == 0x11u || op == 0x21u || op == 0x31u) {
            uint8_t addr = pkt->bytes[7];
            if((addr & 0x0Eu) == 0u) {
                uint8_t id = (uint8_t)(((addr & 1u) << 4) | (addr >> 4));
                st->seen_switches_mask |= (1u << id);
            }
        } else if(op == 0x45u || op == 0x55u || op == 0x99u) {
            uint8_t addr = (uint8_t)(pkt->bytes[4] & 0xF1u);
            uint8_t id = (uint8_t)(((addr & 1u) << 4) | (addr >> 4));
            st->seen_switches_mask |= (1u << id);
        } else if(op == 0x69u) {
            if((pkt->bytes[4] & 0x0Fu) == 0x06u) {
                st->master_mask |= (uint16_t)(1u << (pkt->bytes[4] >> 4));
            }
            if((pkt->bytes[7] & 0x0Fu) == 0x06u) {
                st->master_mask |= (uint16_t)(1u << (pkt->bytes[7] >> 4));
            }
        } else if(
            (op == 0x02u || op == 0x91u || op == 0xA1u || op == 0x71u || op == 0x81u ||
             op == 0xA0u || op == 0xF0u || op == 0x06u || op == 0x16u || op == 0x26u ||
             op == 0x36u) &&
            (pkt->bytes[7] & 0x0Fu) == 0x06u) {
            st->master_mask |= (uint16_t)(1u << (pkt->bytes[7] >> 4));
        }
    }

    if(h == app->active_house) {
        sync_house_detail_model(app, h);
    }
}

static int32_t rx_worker_fn(void* context) {
    RadioRaApp* app = context;
    radiora_decoder_reset(&app->decoder);
    uint32_t last_rssi_tick = 0;

    while(app->rx_running) {
        bool processed = false;
        while(app->rx_running && app->rx_rd != app->rx_wr) {
            uint32_t rd = app->rx_rd;
            bool level = app->rx_ring[rd].level;
            uint32_t dur = app->rx_ring[rd].duration;
            app->rx_rd = (rd + 1u) & RX_RING_MASK;
            processed = true;

            RadioRaPacket pkt;
            if(radiora_decoder_feed(&app->decoder, level, dur, &pkt)) {
                app_record_house_stats(app, &pkt);
                if(pkt.len == 10u) {
                    FURI_LOG_D(
                        TAG,
                        "RX10 %02X %02X %02X | %02X %02X %02X %02X %02X | %02X %02X",
                        pkt.bytes[0],
                        pkt.bytes[1],
                        pkt.bytes[2],
                        pkt.bytes[3],
                        pkt.bytes[4],
                        pkt.bytes[5],
                        pkt.bytes[6],
                        pkt.bytes[7],
                        pkt.bytes[8],
                        pkt.bytes[9]);
                } else if(radiora_packet_is_status_map(&pkt)) {
                    FURI_LOG_D(
                        TAG,
                        "RXMAP H:%02X ON:%08lX OFF:%08lX",
                        (unsigned)pkt.bytes[1],
                        (unsigned long)radiora_status_map_on_mask(&pkt),
                        (unsigned long)radiora_status_map_off_mask(&pkt));
                } else {
                    FURI_LOG_D(
                        TAG, "RX3 %02X %02X %02X", pkt.bytes[0], pkt.bytes[1], pkt.bytes[2]);
                }
                uint32_t now = furi_get_tick();
                if(app->rx_target == RxTargetDecode) {
                    handle_rx_packet_decode(app, &pkt, now);
                    notification_message(app->notifications, &sequence_blink_cyan_10);
                } else if(app->rx_target == RxTargetRemote) {
                    if(handle_rx_packet_remote(app, &pkt)) {
                        notification_message(app->notifications, &sequence_blink_cyan_10);
                    }
                } else if(app->rx_target == RxTargetScan) {
                    if(app->scan_all_mode && radiora_packet_is_status_map(&pkt) &&
                       pkt.bytes[1] == app->scan_probe_house) {
                        uint32_t on_m = radiora_status_map_on_mask(&pkt);
                        uint32_t off_m = radiora_status_map_off_mask(&pkt);
                        with_view_model(
                            app->scan_view,
                            ScanViewModel * m,
                            {
                                for(uint8_t id = 0; id < 32u; id++) {
                                    bool is_on = (on_m & (1u << id)) != 0u;
                                    bool is_off = (off_m & (1u << id)) != 0u;
                                    if(!is_on && !is_off) continue;
                                    uint8_t addr = radiora_addr_from_id(id);
                                    uint8_t lvl = is_on ? 0xFFu : 0x00u;
                                    bool dup = false;
                                    for(uint8_t i = 0; i < m->found_count; i++) {
                                        if(m->found_addrs[i] == addr) {
                                            m->found_levels[i] = lvl;
                                            dup = true;
                                            break;
                                        }
                                    }
                                    if(!dup && m->found_count < RADIORA_MAX_DEVICES) {
                                        m->found_addrs[m->found_count] = addr;
                                        m->found_levels[m->found_count] = lvl;
                                        m->found_count++;
                                    }
                                }
                            },
                            true);
                        notification_message(app->notifications, &sequence_blink_green_100);
                    } else if(radiora_is_status_packet(&pkt) && pkt.bytes[1] == app->scan_probe_house) {
                        uint8_t addr = pkt.bytes[7];
                        uint8_t lvl = (pkt.bytes[3] == 0x01u || pkt.bytes[3] == 0x21u) ?
                                          radiora_level_from_wire(pkt.bytes[4]) :
                                          0u;
                        if(app->scan_all_mode) {
                            with_view_model(
                                app->scan_view,
                                ScanViewModel * m,
                                {
                                    bool dup = false;
                                    for(uint8_t i = 0; i < m->found_count; i++) {
                                        if(m->found_addrs[i] == addr) {
                                            m->found_levels[i] = lvl;
                                            dup = true;
                                            break;
                                        }
                                    }
                                    if(!dup && m->found_count < RADIORA_MAX_DEVICES) {
                                        m->found_addrs[m->found_count] = addr;
                                        m->found_levels[m->found_count] = lvl;
                                        m->found_count++;
                                    }
                                },
                                true);
                            notification_message(app->notifications, &sequence_blink_green_100);
                        } else if(addr == app->scan_probe_addr) {
                            app->scan_reply_level = lvl;
                            app->scan_replied = true;
                            notification_message(app->notifications, &sequence_blink_green_100);
                        }
                    }
                } else if(app->rx_target == RxTargetHouseScan) {
                    if(pkt.bytes[1] == app->scan_probe_house) {
                        if((pkt.len == 3u && pkt.bytes[0] == 0x09u &&
                            (pkt.bytes[2] & 0xF0u) != 0u) ||
                           (pkt.len == 10u && (pkt.bytes[3] == 0x21u || pkt.bytes[3] == 0x31u)) ||
                           radiora_packet_is_status_map(&pkt)) {
                            app->scan_replied = true;
                            notification_message(app->notifications, &sequence_blink_green_100);
                        }
                    }
                }
            }
        }

        uint32_t now = furi_get_tick();
        if(app->rx_running && (now - last_rssi_tick >= 200u)) {
            last_rssi_tick = now;
            int16_t rssi = (int16_t)furi_hal_subghz_get_rssi();
            if(app->rx_target == RxTargetDecode) {
                with_view_model(app->rx_list_view, RxListViewModel * m, { m->rssi = rssi; }, true);
            } else if(app->rx_target == RxTargetRemote) {
                with_view_model(
                    app->remote_list_view, RemoteListViewModel * m, { m->rssi = rssi; }, true);
            }
        }

        if(!processed && app->rx_running) {
            furi_delay_ms(5);
        }
    }
    return 0;
}

void radiora_rx_start(RadioRaApp* app, RxTarget target) {
    if(app->rx_running) {
        app->rx_target = target;
        return;
    }
    app->rx_wr = 0;
    app->rx_rd = 0;
    app->rx_target = target;
    app->rx_running = true;

    furi_hal_subghz_reset();
    furi_hal_subghz_idle();
    furi_hal_subghz_load_custom_preset(radiora_cc1101_rx_preset);
    furi_hal_subghz_set_frequency_and_path(app_get_freq(app));
    furi_hal_subghz_flush_rx();
    furi_hal_subghz_start_async_rx(rx_capture_isr, app);

    app->rx_thread = furi_thread_alloc_ex("RadioRaRx", 4096, rx_worker_fn, app);
    furi_thread_start(app->rx_thread);
}

void radiora_rx_stop(RadioRaApp* app) {
    if(!app->rx_running) return;
    // Stop TIM2/GPIO capture ISR first so no more callbacks fire during teardown
    furi_hal_subghz_stop_async_rx();
    app->rx_running = false;
    if(app->rx_thread) {
        furi_thread_join(app->rx_thread);
        furi_thread_free(app->rx_thread);
        app->rx_thread = NULL;
    }
    app->rx_target = RxTargetNone;
    furi_hal_subghz_idle();
    furi_hal_subghz_sleep();
}

// ============================================================================
// Sync helpers
// ============================================================================

static void sync_raw_tx_model(RadioRaApp* app, const char* status_msg) {
    with_view_model(
        app->raw_tx_view,
        RawTxViewModel * m,
        {
            memcpy(m->header, app->header, 3);
            memcpy(m->payload, app->payload, 5);
            m->observed_sequence = app->observed_sequence;
            if(status_msg) {
                snprintf(m->status_msg, sizeof(m->status_msg), "%s", status_msg);
            }
        },
        true);
}

// ============================================================================
// Raw Packet TX View
// ============================================================================

static void byte_input_done_cb(void* context) {
    RadioRaApp* app = context;
    if(app->editing_header) {
        if((app->edit_header[0] & 0x0Fu) != 9u) {
            byte_input_set_header_text(app->byte_input, "Byte 0 must end in 9");
            notification_message(app->notifications, &sequence_blink_red_100);
            return;
        }
        memcpy(app->header, app->edit_header, 3);
        if(app->header[0] != 0x19u) app->observed_sequence = false;
    } else {
        memcpy(app->payload, app->edit_payload, 5);
    }
    app_save_settings(app);
    sync_raw_tx_model(app, "");
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewRawTx);
}

static void raw_tx_view_draw(Canvas* canvas, void* model) {
    RawTxViewModel* m = model;
    char buf[48];

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 11, "RadioSol418 Raw TX");
    canvas_draw_line(canvas, 0, 14, 127, 14);

    canvas_set_font(canvas, FontSecondary);
    snprintf(buf, sizeof(buf), "Hdr: %02X %02X %02X", m->header[0], m->header[1], m->header[2]);
    canvas_draw_str(canvas, 2, 26, buf);
    snprintf(
        buf,
        sizeof(buf),
        "Pay: %02X %02X %02X %02X %02X",
        m->payload[0],
        m->payload[1],
        m->payload[2],
        m->payload[3],
        m->payload[4]);
    canvas_draw_str(canvas, 2, 37, buf);

    // Status message
    if(m->status_msg[0] != '\0') {
        canvas_draw_str(canvas, 2, 48, m->status_msg);
    } else {
        canvas_draw_str(
            canvas,
            2,
            48,
            m->observed_sequence ? "Mode: 4-frame (Hold OK:.sub)" : "Mode: Single (Hold OK:.sub)");
    }

    elements_button_left(canvas, "Hdr");
    elements_button_center(canvas, "Send");
    elements_button_right(canvas, "Pay");

    if(m->tx_active) {
        draw_tx_animation(canvas, m->tx_frame, m->tx_label);
    }
}

static bool app_encode_template(RadioRaApp* app) {
    if(app->observed_sequence) {
        return radiora_encode_observed_sequence(&app->tx_buf, app->header, app->payload);
    }
    RadioRaPacket pkt = {.len = 10u};
    radiora_build_packet(pkt.bytes, app->header, app->payload);
    return radiora_encode_packet(&app->tx_buf, &pkt);
}

static bool raw_tx_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;
    if(event->key == InputKeyOk && event->type == InputTypeLong) {
        if(!app_encode_template(app)) {
            sync_raw_tx_model(app, "Invalid header / mode");
            return true;
        }
        char path[96];
        snprintf(
            path,
            sizeof(path),
            "%s/RadioRA_%02X%02X%02X_%02X%02X%02X%02X%02X_%s.sub",
            RADIORA_SUB_DIR,
            app->header[0],
            app->header[1],
            app->header[2],
            app->payload[0],
            app->payload[1],
            app->payload[2],
            app->payload[3],
            app->payload[4],
            app->observed_sequence ? "pair" : "single");
        bool ok = radiora_save_sub_file(path, &app->tx_buf, app_get_freq(app));
        sync_raw_tx_model(app, ok ? "Saved .sub!" : "SD save failed!");
        if(ok) notification_message(app->notifications, &sequence_blink_green_100);
        return true;
    }
    if(event->type != InputTypeShort) return false;

    if(event->key == InputKeyLeft) {
        app->editing_header = true;
        memcpy(app->edit_header, app->header, 3);
        byte_input_set_header_text(app->byte_input, "Raw header (3 bytes)");
        byte_input_set_result_callback(
            app->byte_input, byte_input_done_cb, NULL, app, app->edit_header, 3);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewByteInput);
        return true;
    } else if(event->key == InputKeyRight) {
        app->editing_header = false;
        memcpy(app->edit_payload, app->payload, 5);
        byte_input_set_header_text(app->byte_input, "Raw payload (5 bytes)");
        byte_input_set_result_callback(
            app->byte_input, byte_input_done_cb, NULL, app, app->edit_payload, 5);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewByteInput);
        return true;
    } else if(event->key == InputKeyUp || event->key == InputKeyDown) {
        if(!app->observed_sequence && app->header[0] != 0x19u) {
            sync_raw_tx_model(app, "4-frame needs Hdr[0]=19");
            notification_message(app->notifications, &sequence_blink_red_100);
            return true;
        }
        app->observed_sequence = !app->observed_sequence;
        app_save_settings(app);
        sync_raw_tx_model(app, "");
        return true;
    } else if(event->key == InputKeyOk) {
        if(!app_encode_template(app)) {
            sync_raw_tx_model(app, "Invalid header / mode");
            return true;
        }
        bool ok = radiora_transmit_buffer_anim(app, TxAnimRawTx, "Raw Packet");
        sync_raw_tx_model(app, ok ? "Sent!" : app_tx_err_msg(app));
        return true;
    }
    return false;
}

// ============================================================================
// RX Decode High-Level Command List View
// ============================================================================

static const RadioRaEvent* rx_list_get_item(const RxListViewModel* m, uint8_t offset) {
    return radiora_capture_get(&m->capture, offset);
}

static void rx_list_view_draw(Canvas* canvas, void* model) {
    RxListViewModel* m = model;
    char buf[48];

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    snprintf(
        buf,
        sizeof(buf),
        "%s (%u) %ddBm",
        m->capture.raw ? "RAW" : "RX",
        (unsigned)m->capture.count,
        (int)m->rssi);
    canvas_draw_str(canvas, 2, 10, buf);
    canvas_draw_line(canvas, 0, 12, 127, 12);

    canvas_set_font(canvas, FontSecondary);
    if(m->capture.count == 0) {
        canvas_draw_str(canvas, 2, 26, "Listening 418 MHz...");
        canvas_draw_str(canvas, 2, 38, "Press a RadioRA button");
        return;
    }

    const uint8_t visible = 4u;
    uint8_t first = 0u;
    if(m->selected >= visible) {
        first = (uint8_t)(m->selected - visible + 1u);
    }

    for(uint8_t row = 0; row < visible; row++) {
        uint8_t item_idx = (uint8_t)(first + row);
        const RadioRaEvent* ev = rx_list_get_item(m, item_idx);
        if(!ev) break;

        uint8_t y_top = (uint8_t)(14u + row * 9u);
        bool is_sel = (item_idx == m->selected);

        char summary[28];
        format_event_summary(&ev->pkt, m->devices, !m->capture.raw, summary, sizeof(summary));
        snprintf(buf, sizeof(buf), "%-14s x%u", summary, (unsigned)ev->seen_count);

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
    if(m->capture.count > visible) {
        elements_scrollbar_pos(canvas, 125, 13, 36, m->selected, m->capture.count);
    }

    elements_button_left(canvas, "Clear");
    elements_button_center(canvas, "Open");
}

static bool rx_list_view_input(InputEvent* event, void* context) {
    RadioRaApp* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) {
        return false;
    }

    if(event->key == InputKeyUp) {
        with_view_model(
            app->rx_list_view,
            RxListViewModel * m,
            {
                if(m->selected > 0) m->selected--;
            },
            true);
        return true;
    } else if(event->key == InputKeyDown) {
        with_view_model(
            app->rx_list_view,
            RxListViewModel * m,
            {
                if(m->capture.count > 0 && m->selected + 1u < m->capture.count) m->selected++;
            },
            true);
        return true;
    } else if(event->key == InputKeyLeft) {
        with_view_model(
            app->rx_list_view,
            RxListViewModel * m,
            {
                bool raw = m->capture.raw;
                memset(&m->capture, 0, sizeof(m->capture));
                m->capture.raw = raw;
                m->selected = 0;
            },
            true);
        return true;
    } else if(event->key == InputKeyOk) {
        RadioRaEvent chosen;
        bool has_item = false;
        with_view_model(
            app->rx_list_view,
            RxListViewModel * m,
            {
                const RadioRaEvent* ev = rx_list_get_item(m, m->selected);
                if(ev) {
                    chosen = *ev;
                    has_item = true;
                }
            },
            false);
        if(has_item) {
            with_view_model(
                app->rx_detail_view,
                RxDetailViewModel * dm,
                {
                    dm->event = chosen;
                    dm->variant = 0;
                    dm->valid = true;
                    dm->cur_level = packet_initial_level(&chosen.variants[0]);
                    dm->tx_allowed = app_tx_allowed(app);
                    dm->tx_active = false;
                    dm->tx_frame = 0;
                    dm->toast[0] = '\0';
                },
                true);
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxDetail);
        }
        return true;
    }

    return false;
}

// ============================================================================
// RX Decode Drill-In Detail View
// ============================================================================

void rx_detail_view_draw(Canvas* canvas, void* model) {
    RxDetailViewModel* m = model;
    char buf[48];

    canvas_clear(canvas);
    if(!m->valid) return;

    const RadioRaEvent* ev = &m->event;
    const RadioRaPacket* pkt = &ev->variants[m->variant];

    char summary[28];
    format_event_summary(pkt, m->devices, false, summary, sizeof(summary));
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, summary);
    canvas_draw_line(canvas, 0, 12, 127, 12);

    canvas_set_font(canvas, FontSecondary);

    unsigned pct = ((unsigned)m->cur_level * 100u + 127u) / 255u;
    snprintf(buf, sizeof(buf), "Lvl:%u%%  Seen:x%u", pct, (unsigned)ev->seen_count);
    canvas_draw_str(canvas, 2, 22, buf);

    snprintf(buf, sizeof(buf), "Hdr:%02X %02X %02X", pkt->bytes[0], pkt->bytes[1], pkt->bytes[2]);
    canvas_draw_str(canvas, 2, 32, buf);

    if(pkt->len == 10u) {
        snprintf(
            buf,
            sizeof(buf),
            "Pay:%02X %02X %02X %02X %02X",
            pkt->bytes[3],
            pkt->bytes[4],
            pkt->bytes[5],
            pkt->bytes[6],
            pkt->bytes[7]);
    } else {
        snprintf(buf, sizeof(buf), "Short packet; no checksum");
    }
    canvas_draw_str(canvas, 2, 42, buf);

    if(m->toast[0] != '\0') {
        canvas_draw_str(canvas, 2, 49, m->toast);
    } else if(pkt->len == 10u) {
        snprintf(
            buf,
            sizeof(buf),
            "Chk:%02X %02X %s",
            pkt->bytes[8],
            pkt->bytes[9],
            pkt->checksum_ok ? "OK" : "BAD");
        canvas_draw_str(canvas, 2, 49, buf);
    }

    if(m->tx_allowed) {
        elements_button_left(canvas, "Tx");
        elements_button_center(canvas, "Toggle");
    }
    elements_button_right(canvas, "More");

    if(m->tx_active) {
        draw_tx_animation(canvas, m->tx_frame, m->tx_label);
    }
}

bool rx_detail_get_packet(RadioRaApp* app, RadioRaPacket* pkt) {
    bool valid = false;
    with_view_model(
        app->rx_detail_view,
        RxDetailViewModel * m,
        {
            if(m->valid) {
                *pkt = m->event.variants[m->variant];
                valid = true;
            }
        },
        false);
    return valid;
}

void rx_detail_toast(RadioRaApp* app, const char* text) {
    with_view_model(
        app->rx_detail_view,
        RxDetailViewModel * m,
        { snprintf(m->toast, sizeof(m->toast), "%s", text); },
        true);
}

void rx_detail_set_level(RadioRaApp* app, uint8_t level) {
    with_view_model(app->rx_detail_view, RxDetailViewModel * m, { m->cur_level = level; }, true);
}

void send_captured_action(RadioRaApp* app, bool turn_on) {
    RadioRaPacket source;
    if(!rx_detail_get_packet(app, &source)) return;

    uint8_t cmd_hdr[3], cmd_pay[5];
    if(!radiora_build_command_variant(&source, turn_on, cmd_hdr, cmd_pay)) {
        rx_detail_toast(app, "Unsupported pkt for ON/OFF");
        return;
    }
    if(!radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay)) {
        rx_detail_toast(app, "Encode failed!");
        return;
    }
    bool is_direct = radiora_is_status_packet(&source) || source.bytes[3] == 0x45u ||
                     source.bytes[3] == 0x55u || source.bytes[3] == 0x99u;
    const char* anim_lbl = is_direct ? (turn_on ? "Direct ON" : "Direct OFF") :
                                       (turn_on ? "Cmd ON" : "Cmd OFF");

    radiora_rx_stop(app);
    bool ok = radiora_transmit_buffer_anim(app, TxAnimDetail, anim_lbl);
    radiora_rx_start(app, RxTargetDecode);
    if(ok) rx_detail_set_level(app, turn_on ? 0xFFu : 0x00u);
    rx_detail_toast(app, ok ? "" : app_tx_err_msg(app));
}

void send_dim_action(RadioRaApp* app, uint8_t level, const char* label) {
    RadioRaPacket source;
    if(!rx_detail_get_packet(app, &source)) return;

    uint8_t cmd_hdr[3], cmd_pay[5];
    if(!radiora_build_dim_command(&source, level, cmd_hdr, cmd_pay)) {
        // Fallback for 91/A1 panel buttons: Up -> ON, Down -> OFF
        if(source.len == 10u && (source.bytes[3] == 0x91u || source.bytes[3] == 0xA1u)) {
            send_captured_action(app, level > 0u);
            return;
        }
        rx_detail_toast(app, "Dim needs status/45 pkt");
        return;
    }
    if(!radiora_encode_observed_sequence(&app->tx_buf, cmd_hdr, cmd_pay)) {
        rx_detail_toast(app, "Encode failed!");
        return;
    }
    char anim_lbl[20];
    snprintf(anim_lbl, sizeof(anim_lbl), "Dim %s", label);
    radiora_rx_stop(app);
    bool ok = radiora_transmit_buffer_anim(app, TxAnimDetail, anim_lbl);
    radiora_rx_start(app, RxTargetDecode);
    if(ok) rx_detail_set_level(app, level);
    rx_detail_toast(app, ok ? "" : app_tx_err_msg(app));
}

void dim_picker_view_draw(Canvas* canvas, void* model) {
    DimPickerViewModel* m = model;
    char buf[24];

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(
        canvas,
        2,
        10,
        m->mode == 2u ? "Spoof All 32 Level" :
                        (m->mode == 1u ? "Spoof Status Level" : "Set Dim Level"));
    canvas_draw_line(canvas, 0, 12, 127, 12);

    // Big centered percentage readout
    snprintf(buf, sizeof(buf), "%u%%", (unsigned)m->pct);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, 64, 27, AlignCenter, AlignCenter, buf);

    // Native Flipper progress bar (0..100%)
    elements_progress_bar(canvas, 14, 38, 100, (float)m->pct / 100.0f);

    canvas_set_font(canvas, FontSecondary);
    if(m->toast[0] != '\0') {
        canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, m->toast);
    } else {
        elements_button_left(canvas, "-");
        elements_button_center(canvas, m->mode == 0u ? "Send" : "Spoof");
        elements_button_right(canvas, "+");
    }

    if(m->tx_active) {
        draw_tx_animation(canvas, m->tx_frame, m->tx_label);
    }
}

static void submenu_cb(void* context, uint32_t index) {
    RadioRaApp* app = context;
    if(index == MenuRemote) {
        // Discover distinct house codes from both explicit houses[] and saved devices[]
        uint8_t houses[RADIORA_MAX_DEVICES];
        uint8_t counts[RADIORA_MAX_DEVICES];
        uint8_t n_houses = 0u;
        for(uint8_t i = 0u; i < app->devices.house_count && n_houses < RADIORA_MAX_DEVICES; i++) {
            uint8_t h = app->devices.houses[i].house;
            bool found = false;
            for(uint8_t j = 0u; j < n_houses; j++) {
                if(houses[j] == h) {
                    found = true;
                    break;
                }
            }
            if(!found) {
                houses[n_houses] = h;
                counts[n_houses] = 0u;
                n_houses++;
            }
        }
        for(uint8_t i = 0u; i < app->devices.count; i++) {
            uint8_t h = app->devices.items[i].house;
            bool found = false;
            for(uint8_t j = 0u; j < n_houses; j++) {
                if(houses[j] == h) {
                    counts[j]++;
                    found = true;
                    break;
                }
            }
            if(!found && n_houses < RADIORA_MAX_DEVICES) {
                houses[n_houses] = h;
                counts[n_houses] = 1u;
                n_houses++;
            }
        }
        if(n_houses > 1u) {
            app->remote_from_houses = true;
            submenu_reset(app->houses_menu);
            submenu_set_header(app->houses_menu, "Select House");
            for(uint8_t j = 0u; j < n_houses; j++) {
                char hname[RADIORA_DEVICE_NAME_MAX];
                radiora_house_get_name(&app->devices, houses[j], hname, sizeof(hname));
                snprintf(
                    app->house_labels[j],
                    sizeof(app->house_labels[j]),
                    "%.18s (%u)",
                    hname,
                    (unsigned)counts[j]);
                submenu_add_item(
                    app->houses_menu, app->house_labels[j], houses[j], houses_menu_cb, app);
            }
            view_dispatcher_switch_to_view(app->view_dispatcher, ViewHousesMenu);
        } else {
            app->remote_from_houses = false;
            uint8_t house = (n_houses == 1u) ? houses[0] : app->header[1];
            open_remote_for_house(app, house);
        }
    } else if(index == MenuHouseScan) {
        with_view_model(
            app->house_scan_view,
            HouseScanViewModel * m,
            {
                memset(m, 0, sizeof(*m));
                m->devices = &app->devices;
            },
            true);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewHouseScan);
    } else if(index == MenuRawTx) {
        sync_raw_tx_model(app, "");
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRawTx);
    } else if(index == MenuRxDecode || index == MenuRxRaw) {
        bool want_raw = (index == MenuRxRaw);
        with_view_model(
            app->rx_list_view,
            RxListViewModel * m,
            {
                if(m->capture.raw != want_raw) {
                    memset(&m->capture, 0, sizeof(m->capture));
                    m->capture.raw = want_raw;
                    m->selected = 0;
                }
            },
            true);
        radiora_rx_start(app, RxTargetDecode);
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewRxList);
    } else if(index == MenuExportSub) {
        export_sub_view_open(app);
    } else if(index == MenuAbout) {
        view_dispatcher_switch_to_view(app->view_dispatcher, ViewAbout);
    }
}

static uint32_t nav_remote_list_back_cb(void* context) {
    RadioRaApp* app = context;
    radiora_rx_stop(app);
    return app->remote_from_houses ? ViewHousesMenu : ViewMenu;
}

static uint32_t nav_scan_back_cb(void* context) {
    RadioRaApp* app = context;
    radiora_scan_stop(app);
    sync_remote_list_model(app, "");
    radiora_rx_start(app, RxTargetRemote);
    return ViewRemoteList;
}

static uint32_t nav_exit_cb(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static uint32_t nav_submenu_to_menu_cb(void* context) {
    // Submenu owns its view context; it is not RadioRaApp.
    UNUSED(context);
    return ViewMenu;
}

uint32_t nav_to_menu_cb(void* context) {
    RadioRaApp* app = context;
    radiora_scan_stop(app);
    radiora_rx_stop(app);
    return ViewMenu;
}

static uint32_t nav_to_rx_list_cb(void* context) {
    UNUSED(context);
    return ViewRxList;
}

static uint32_t nav_to_rx_detail_cb(void* context) {
    UNUSED(context);
    return ViewRxDetail;
}

static uint32_t nav_to_raw_tx_cb(void* context) {
    UNUSED(context);
    return ViewRawTx;
}

// ============================================================================
// App Lifecycle
// ============================================================================

int32_t radiora_app(void* p) {
    RadioRaApp* app = malloc(sizeof(RadioRaApp));
    if(!app) return -1;
    memset(app, 0, sizeof(RadioRaApp));
    app->force_rx_only = (p != NULL && strcmp((const char*)p, "rx_only") == 0);

    RadioRaSettings loaded;
    radiora_settings_load(&loaded);
    memcpy(app->header, loaded.header, 3);
    memcpy(app->payload, loaded.payload, 5);
    app->observed_sequence = loaded.observed_sequence;
    radiora_devices_load(&app->devices);

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    bool tx_ok = app_tx_allowed(app);

    // Main menu (Remote is first / default; hide TX-only items when region blocks 418 MHz TX)
    app->submenu = submenu_alloc();
    submenu_set_header(app->submenu, "RadioSol418");
    submenu_add_item(app->submenu, "Remote", MenuRemote, submenu_cb, app);
    if(tx_ok) {
        submenu_add_item(app->submenu, "Scan Houses", MenuHouseScan, submenu_cb, app);
    }
    submenu_add_item(app->submenu, "RX Decode", MenuRxDecode, submenu_cb, app);
    submenu_add_item(app->submenu, "RX Raw", MenuRxRaw, submenu_cb, app);
    if(tx_ok) {
        submenu_add_item(app->submenu, "TX Raw", MenuRawTx, submenu_cb, app);
    }
    submenu_add_item(app->submenu, "Export Remotes", MenuExportSub, submenu_cb, app);
    submenu_add_item(app->submenu, "About", MenuAbout, submenu_cb, app);
    view_set_previous_callback(submenu_get_view(app->submenu), nav_exit_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewMenu, submenu_get_view(app->submenu));

#ifndef FAP_VERSION
#define FAP_VERSION "1.0"
#endif

    app->about_widget = widget_alloc();
    widget_add_text_scroll_element(
        app->about_widget,
        0,
        0,
        128,
        64,
        tx_ok ? ("\e#RadioSol418 v" FAP_VERSION "\n"
                 "by Jmaxxz\n\n"
                 "A tool for decoding,\n"
                 "scanning, and\n"
                 "transmitting 418 MHz\n"
                 "OOK RadioRA Classic\n"
                 "packets.\n\n"
                 "\e#About RadioRA\n"
                 "Introduced by Lutron in\n"
                 "1997 and sold into the\n"
                 "late 2000s, RadioRA\n"
                 "Classic was an early\n"
                 "whole-home wireless RF\n"
                 "lighting system (before\n"
                 "RA 2/3 moved to 434\n"
                 "MHz Clear Connect).\n\n"
                 "It uses unencrypted 418\n"
                 "MHz OOK Manchester\n"
                 "packets with 8-bit house\n"
                 "codes, up to 32\n"
                 "dimmers/switches, wall\n"
                 "masters, RS-232\n"
                 "bridges, and RF\n"
                 "repeaters.\n\n"
                 "\e#Notice & Disclaimer\n"
                 "Use ONLY on systems\n"
                 "you own or are\n"
                 "authorized to test.\n"
                 "Scans, raw TX, and\n"
                 "spoofing can toggle\n"
                 "lights/outlets or disrupt\n"
                 "controllers. Use at your\n"
                 "own risk.\n\n"
                 "RadioSol418 is\n"
                 "unaffiliated with Lutron.\n"
                 "Lutron and RadioRA are\n"
                 "trademarks of Lutron\n"
                 "Electronics Co., Inc.") :
                ("\e#RadioSol418 v" FAP_VERSION "\n"
                 "by Jmaxxz\n\n"
                 "A tool for decoding and\n"
                 "monitoring 418 MHz OOK\n"
                 "RadioRA Classic\n"
                 "packets.\n\n"
                 "\e#About RadioRA\n"
                 "Introduced by Lutron in\n"
                 "1997 and sold into the\n"
                 "late 2000s, RadioRA\n"
                 "Classic was an early\n"
                 "whole-home wireless RF\n"
                 "lighting system (before\n"
                 "RA 2/3 moved to 434\n"
                 "MHz Clear Connect).\n\n"
                 "It uses unencrypted 418\n"
                 "MHz OOK Manchester\n"
                 "packets with 8-bit house\n"
                 "codes, up to 32\n"
                 "dimmers/switches, wall\n"
                 "masters, RS-232\n"
                 "bridges, and RF\n"
                 "repeaters.\n\n"
                 "\e#Notice & Disclaimer\n"
                 "RadioSol418 is\n"
                 "unaffiliated with Lutron.\n"
                 "Lutron and RadioRA are\n"
                 "trademarks of Lutron\n"
                 "Electronics Co., Inc."));
    view_set_previous_callback(widget_get_view(app->about_widget), nav_submenu_to_menu_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewAbout, widget_get_view(app->about_widget));

    memcpy(app->export_dim_slots, export_default_dims, sizeof(app->export_dim_slots));
    app->export_sub_view = view_alloc();
    view_allocate_model(app->export_sub_view, ViewModelTypeLocking, sizeof(ExportSubViewModel));
    view_set_context(app->export_sub_view, app);
    view_set_draw_callback(app->export_sub_view, export_sub_view_draw);
    view_set_input_callback(app->export_sub_view, export_sub_view_input);
    view_set_previous_callback(app->export_sub_view, nav_export_back_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewExportSub, app->export_sub_view);

    app->house_scan_view = view_alloc();
    view_allocate_model(app->house_scan_view, ViewModelTypeLocking, sizeof(HouseScanViewModel));
    view_set_context(app->house_scan_view, app);
    view_set_draw_callback(app->house_scan_view, house_scan_view_draw);
    view_set_input_callback(app->house_scan_view, house_scan_view_input);
    view_set_previous_callback(app->house_scan_view, nav_to_menu_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewHouseScan, app->house_scan_view);

    app->houses_menu = submenu_alloc();
    view_set_previous_callback(submenu_get_view(app->houses_menu), nav_submenu_to_menu_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewHousesMenu, submenu_get_view(app->houses_menu));

    app->scan_view = view_alloc();
    view_allocate_model(app->scan_view, ViewModelTypeLocking, sizeof(ScanViewModel));
    view_set_context(app->scan_view, app);
    view_set_draw_callback(app->scan_view, scan_view_draw);
    view_set_input_callback(app->scan_view, scan_view_input);
    view_set_previous_callback(app->scan_view, nav_scan_back_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewScan, app->scan_view);

    app->house_actions_menu = submenu_alloc();
    submenu_set_header(app->house_actions_menu, "House Actions");
    if(tx_ok) {
        submenu_add_item(
            app->house_actions_menu, "All Lights ON", HouseActionAllOn, house_actions_menu_cb, app);
        submenu_add_item(
            app->house_actions_menu,
            "All Lights OFF",
            HouseActionAllOff,
            house_actions_menu_cb,
            app);
        submenu_add_item(
            app->house_actions_menu,
            "Master Button...",
            HouseActionMasterBtn,
            house_actions_menu_cb,
            app);
    }
    submenu_add_item(
        app->house_actions_menu,
        "Discover Switches...",
        HouseActionScan,
        house_actions_menu_cb,
        app);
    submenu_add_item(
        app->house_actions_menu,
        "Discover Masters...",
        HouseActionDiscoverMasters,
        house_actions_menu_cb,
        app);
    submenu_add_item(
        app->house_actions_menu,
        "Discover Repeaters...",
        HouseActionDiscoverRepeaters,
        house_actions_menu_cb,
        app);
    if(tx_ok) {
        submenu_add_item(
            app->house_actions_menu,
            "Special Modes >",
            HouseActionSpecial,
            house_actions_menu_cb,
            app);
    }
    submenu_add_item(
        app->house_actions_menu, "House Details", HouseActionDetails, house_actions_menu_cb, app);
    submenu_add_item(
        app->house_actions_menu, "Rename House...", HouseActionRename, house_actions_menu_cb, app);
    view_set_previous_callback(submenu_get_view(app->house_actions_menu), nav_to_remote_list_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewHouseActions, submenu_get_view(app->house_actions_menu));

    app->house_special_menu = submenu_alloc();
    submenu_set_header(app->house_special_menu, "Special Modes");
    submenu_add_item(
        app->house_special_menu,
        "Sec Solid ON",
        SpecialActionSecSolidOn,
        house_special_menu_cb,
        app);
    submenu_add_item(
        app->house_special_menu,
        "Sec Solid OFF",
        SpecialActionSecSolidOff,
        house_special_menu_cb,
        app);
    submenu_add_item(
        app->house_special_menu,
        "Sec Flash ON",
        SpecialActionSecFlashOn,
        house_special_menu_cb,
        app);
    submenu_add_item(
        app->house_special_menu,
        "Sec Flash OFF",
        SpecialActionSecFlashOff,
        house_special_menu_cb,
        app);
    submenu_add_item(
        app->house_special_menu, "Flash ON", SpecialActionFlashOn, house_special_menu_cb, app);
    submenu_add_item(
        app->house_special_menu, "Flash OFF", SpecialActionFlashOff, house_special_menu_cb, app);
    submenu_add_item(
        app->house_special_menu, "Prg Lock", SpecialActionPrgLock, house_special_menu_cb, app);
    submenu_add_item(
        app->house_special_menu, "Prg Unlock", SpecialActionPrgUnlock, house_special_menu_cb, app);
    submenu_add_item(
        app->house_special_menu,
        "Spoof All 32...",
        SpecialActionSpoofAll,
        house_special_menu_cb,
        app);
    view_set_previous_callback(submenu_get_view(app->house_special_menu), nav_to_house_actions_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewHouseSpecial, submenu_get_view(app->house_special_menu));

    app->house_detail_view = view_alloc();
    view_allocate_model(
        app->house_detail_view, ViewModelTypeLocking, sizeof(HouseDetailViewModel));
    view_set_context(app->house_detail_view, app);
    view_set_draw_callback(app->house_detail_view, house_detail_view_draw);
    view_set_input_callback(app->house_detail_view, house_detail_view_input);
    view_set_previous_callback(app->house_detail_view, nav_to_remote_list_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewHouseDetail, app->house_detail_view);

    app->master_btn_view = view_alloc();
    view_allocate_model(app->master_btn_view, ViewModelTypeLocking, sizeof(MasterBtnViewModel));
    view_set_context(app->master_btn_view, app);
    view_set_draw_callback(app->master_btn_view, master_btn_view_draw);
    view_set_input_callback(app->master_btn_view, master_btn_view_input);
    view_set_previous_callback(app->master_btn_view, nav_master_btn_back_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewMasterBtn, app->master_btn_view);

    // Remote saved-switches view
    app->remote_list_view = view_alloc();
    view_allocate_model(app->remote_list_view, ViewModelTypeLocking, sizeof(RemoteListViewModel));
    view_set_context(app->remote_list_view, app);
    view_set_draw_callback(app->remote_list_view, remote_list_view_draw);
    view_set_input_callback(app->remote_list_view, remote_list_view_input);
    view_set_previous_callback(app->remote_list_view, nav_remote_list_back_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewRemoteList, app->remote_list_view);

    app->remote_detail_view = view_alloc();
    view_allocate_model(
        app->remote_detail_view, ViewModelTypeLocking, sizeof(RemoteDetailViewModel));
    view_set_context(app->remote_detail_view, app);
    view_set_draw_callback(app->remote_detail_view, remote_detail_view_draw);
    view_set_input_callback(app->remote_detail_view, remote_detail_view_input);
    view_set_previous_callback(app->remote_detail_view, nav_to_remote_list_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewRemoteDetail, app->remote_detail_view);

    app->remote_actions_menu = submenu_alloc();
    view_set_previous_callback(submenu_get_view(app->remote_actions_menu), nav_to_remote_list_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewRemoteActions, submenu_get_view(app->remote_actions_menu));

    app->raw_tx_view = view_alloc();
    view_allocate_model(app->raw_tx_view, ViewModelTypeLocking, sizeof(RawTxViewModel));
    view_set_context(app->raw_tx_view, app);
    view_set_draw_callback(app->raw_tx_view, raw_tx_view_draw);
    view_set_input_callback(app->raw_tx_view, raw_tx_view_input);
    view_set_previous_callback(app->raw_tx_view, nav_to_menu_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewRawTx, app->raw_tx_view);

    // RX Decode high-level list view
    app->rx_list_view = view_alloc();
    view_allocate_model(app->rx_list_view, ViewModelTypeLocking, sizeof(RxListViewModel));
    with_view_model(
        app->rx_list_view, RxListViewModel * m, { m->devices = &app->devices; }, false);
    view_set_context(app->rx_list_view, app);
    view_set_draw_callback(app->rx_list_view, rx_list_view_draw);
    view_set_input_callback(app->rx_list_view, rx_list_view_input);
    view_set_previous_callback(app->rx_list_view, nav_to_menu_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewRxList, app->rx_list_view);

    // RX Decode drill-in detail view
    app->rx_detail_view = view_alloc();
    view_allocate_model(app->rx_detail_view, ViewModelTypeLocking, sizeof(RxDetailViewModel));
    with_view_model(
        app->rx_detail_view, RxDetailViewModel * m, { m->devices = &app->devices; }, false);
    view_set_context(app->rx_detail_view, app);
    view_set_draw_callback(app->rx_detail_view, rx_detail_view_draw);
    view_set_input_callback(app->rx_detail_view, rx_detail_view_input);
    view_set_previous_callback(app->rx_detail_view, nav_to_rx_list_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewRxDetail, app->rx_detail_view);

    app->actions_menu = submenu_alloc();
    submenu_set_header(app->actions_menu, "More Actions");
    submenu_add_item(
        app->actions_menu, "Save to Remote...", ActionSaveRemote, actions_menu_cb, app);
    if(tx_ok) {
        submenu_add_item(app->actions_menu, "Send ON (100%)", ActionSendOn, actions_menu_cb, app);
        submenu_add_item(app->actions_menu, "Send OFF (0%)", ActionSendOff, actions_menu_cb, app);
        submenu_add_item(app->actions_menu, "Dim 75%", ActionDim75, actions_menu_cb, app);
        submenu_add_item(app->actions_menu, "Dim 50%", ActionDim50, actions_menu_cb, app);
        submenu_add_item(app->actions_menu, "Dim 25%", ActionDim25, actions_menu_cb, app);
        submenu_add_item(app->actions_menu, "Set Dim %...", ActionDimCustom, actions_menu_cb, app);
        submenu_add_item(app->actions_menu, "Fade / Delay...", ActionTimed, actions_menu_cb, app);
    }
    submenu_add_item(app->actions_menu, "Save .sub...", ActionSaveSub, actions_menu_cb, app);
    view_set_previous_callback(submenu_get_view(app->actions_menu), nav_to_rx_detail_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewRxActions, submenu_get_view(app->actions_menu));

    app->text_input = text_input_alloc();
    view_set_previous_callback(text_input_get_view(app->text_input), nav_text_input_back_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewTextInput, text_input_get_view(app->text_input));

    app->dim_picker_view = view_alloc();
    view_allocate_model(app->dim_picker_view, ViewModelTypeLocking, sizeof(DimPickerViewModel));
    view_set_context(app->dim_picker_view, app);
    view_set_draw_callback(app->dim_picker_view, dim_picker_view_draw);
    view_set_input_callback(app->dim_picker_view, dim_picker_view_input);
    view_set_previous_callback(app->dim_picker_view, nav_dim_picker_back_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewDimPicker, app->dim_picker_view);

    app->timed_picker_view = view_alloc();
    view_allocate_model(
        app->timed_picker_view, ViewModelTypeLocking, sizeof(TimedPickerViewModel));
    view_set_context(app->timed_picker_view, app);
    view_set_draw_callback(app->timed_picker_view, timed_picker_view_draw);
    view_set_input_callback(app->timed_picker_view, timed_picker_view_input);
    view_set_previous_callback(app->timed_picker_view, nav_dim_picker_back_cb);
    view_dispatcher_add_view(app->view_dispatcher, ViewTimedPicker, app->timed_picker_view);

    // One ByteInput registration shared by the Raw TX header and payload editors.
    app->byte_input = byte_input_alloc();
    view_set_previous_callback(byte_input_get_view(app->byte_input), nav_to_raw_tx_cb);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewByteInput, byte_input_get_view(app->byte_input));

    view_dispatcher_switch_to_view(app->view_dispatcher, ViewMenu);
    view_dispatcher_run(app->view_dispatcher);

    // Cleanup
    radiora_scan_stop(app);
    radiora_rx_stop(app);
    if(app->settings_dirty) {
        app_save_settings(app);
    }
    view_dispatcher_remove_view(app->view_dispatcher, ViewAbout);
    view_dispatcher_remove_view(app->view_dispatcher, ViewExportSub);
    view_dispatcher_remove_view(app->view_dispatcher, ViewByteInput);
    view_dispatcher_remove_view(app->view_dispatcher, ViewTimedPicker);
    view_dispatcher_remove_view(app->view_dispatcher, ViewDimPicker);
    view_dispatcher_remove_view(app->view_dispatcher, ViewTextInput);
    view_dispatcher_remove_view(app->view_dispatcher, ViewRxActions);
    view_dispatcher_remove_view(app->view_dispatcher, ViewRxDetail);
    view_dispatcher_remove_view(app->view_dispatcher, ViewRxList);
    view_dispatcher_remove_view(app->view_dispatcher, ViewRawTx);
    view_dispatcher_remove_view(app->view_dispatcher, ViewHouseScan);
    view_dispatcher_remove_view(app->view_dispatcher, ViewScan);
    view_dispatcher_remove_view(app->view_dispatcher, ViewMasterBtn);
    view_dispatcher_remove_view(app->view_dispatcher, ViewHouseDetail);
    view_dispatcher_remove_view(app->view_dispatcher, ViewHouseSpecial);
    view_dispatcher_remove_view(app->view_dispatcher, ViewHouseActions);
    view_dispatcher_remove_view(app->view_dispatcher, ViewRemoteActions);
    view_dispatcher_remove_view(app->view_dispatcher, ViewRemoteDetail);
    view_dispatcher_remove_view(app->view_dispatcher, ViewRemoteList);
    view_dispatcher_remove_view(app->view_dispatcher, ViewHousesMenu);
    view_dispatcher_remove_view(app->view_dispatcher, ViewMenu);

    export_sub_join_worker(app);
    if(app->export_timer) {
        furi_timer_free(app->export_timer);
        app->export_timer = NULL;
    }
    widget_free(app->about_widget);
    view_free(app->export_sub_view);
    byte_input_free(app->byte_input);
    view_free(app->timed_picker_view);
    view_free(app->dim_picker_view);
    text_input_free(app->text_input);
    submenu_free(app->actions_menu);
    view_free(app->rx_detail_view);
    view_free(app->rx_list_view);
    view_free(app->raw_tx_view);
    view_free(app->house_scan_view);
    view_free(app->scan_view);
    view_free(app->house_detail_view);
    view_free(app->master_btn_view);
    submenu_free(app->house_special_menu);
    submenu_free(app->house_actions_menu);
    submenu_free(app->remote_actions_menu);
    view_free(app->remote_detail_view);
    view_free(app->remote_list_view);
    submenu_free(app->houses_menu);
    submenu_free(app->submenu);
    view_dispatcher_free(app->view_dispatcher);

    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
