#pragma once
#include "mc_presets.h"
// All values stay in the draft until a separate affirmative confirmation.
static RfValues rf_current(const Model* m) {
    if(m->active == ModeMC) {
        return (RfValues){m->mc.frequency_khz, m->mc.bandwidth_hz, m->mc.sf, m->mc.cr};
    }
    return (RfValues){m->r.freq_khz, m->r.bw_hz, m->r.sf, m->r.cr};
}
static bool rf_same_modem(RfValues a, RfValues b) {
    return a.bw == b.bw && a.sf == b.sf && a.cr == b.cr;
}
static bool rf_preset(const Model* m) {
    return m->restore_preset || (m->was_preset && rf_same_modem(m->original, m->rf));
}
static bool rf_verified(const Model* m) {
    RfValues v = rf_current(m);
    return m->owner == m->r.self && m->r.lora_valid && m->r.preset == rf_preset(m) &&
           v.freq == m->rf.freq && rf_same_modem(v, m->rf);
}
static void rf_begin(Model* m) {
    m->name_edit = m->page == McDevice;
    if(m->name_edit) {
        memcpy(m->name_owner, m->mc.self, 32);
        strcpy(m->name_before, m->mc.node_name);
        strcpy(m->name_draft, m->name_before);
    }
    m->power_edit = m->page == RfPower;
    m->power_before = m->power_draft = m->mc.power;
    m->mc_region = COUNT_OF(mc_presets);
    m->rf = m->original = rf_current(m);
    m->was_preset = m->active == ModeMT && m->r.preset;
    m->restore_preset = false;
    m->rf_error = NULL;
    if(m->save == Applying || m->save == Verifying) {
        m->page = Settings;
        return;
    }
    m->save = Idle;
    if(m->power_edit && m->r.ready && (m->mc.max_power <= 0 || m->mc.power > m->mc.max_power)) {
        m->page = RfResult;
        m->rf_error = "Unknown power limit";
    } else if(
        !m->r.ready || !m->owner ||
        (!m->name_edit && (m->active == ModeMT ? !m->r.lora_valid : !m->rf.freq))) {
        m->page = RfResult;
        m->rf_error = m->mc.paused ? "Disconnect BLE" :
                      m->r.ready   ? "No LoRa config" :
                                     "Radio offline";
    }
}
static void rf_apply(App* a, Model* m) {
    Radio* r = &m->r;
    uint8_t frame[256];
    RfValues d = m->rf, v = rf_current(m);
    bool mc = m->active == ModeMC;
    m->page = RfResult;
    m->save = Unconfirmed;
    if(!a->uart || !r->ready || r->self != m->owner || v.freq != m->original.freq ||
       (m->name_edit && (!mc || memcmp(m->name_owner, m->mc.self, 32) ||
                         strcmp(m->name_before, m->mc.node_name))) ||
       (m->power_edit && (!mc || m->mc.power != m->power_before)) ||
       !rf_same_modem(v, m->original) || (!mc && (!r->lora_valid || r->preset != m->was_preset))) {
        m->rf_error = "Reopen settings";
        return;
    }
    uint32_t now = furi_get_tick();
    size_t n = m->name_edit  ? mc_set_name(&m->mc, r, frame, now, m->name_draft) :
               m->power_edit ? mc_set_power(&m->mc, r, frame, now, m->power_draft) :
               mc            ? mc_set_radio(&m->mc, r, frame, now, d.freq, d.bw, d.sf, d.cr) :
               m->restore_preset ?
                    write_lora_preset(r, frame, furi_hal_random_get() | 1, d.freq) :
                    write_lora(r, frame, furi_hal_random_get() | 1, d.freq, d.bw, d.sf, d.cr);
    if(!n) {
        m->rf_error = mc ? "Busy or invalid" : "Check LoRa config";
        return;
    }
    m->save = mc ? Verifying : Applying;
    m->activity = m->applied = now;
    if(!mc) {
        r->ready = false;
    }
    furi_hal_serial_tx(a->uart, frame, n);
}
static unsigned rf_cycle(unsigned n, unsigned min, unsigned max, bool up) {
    return up ? (n >= max || n < min ? min : n + 1) : (n <= min || n > max ? max : n - 1);
}
static void mc_name_done(void* ctx) {
    App* a = ctx;
    Model* m = view_get_model(a->view);
    m->editing = false;
    char* s = m->mt_input;
    while(*s == ' ') {
        s++;
    }
    size_t len = strlen(s);
    while(len && s[len - 1] == ' ') {
        len--;
    }
    memmove(m->mt_input, s, len);
    m->mt_input[len] = 0;
    if(m->page == McDevice && m->active == ModeMC) {
        if(!owner_name_ok((Slice){(const uint8_t*)m->mt_input, len}, 31)) {
            m->rf_error = "Invalid name";
        } else {
            strcpy(m->name_draft, m->mt_input);
        }
    }
    view_commit_model(a->view, true);
    view_dispatcher_switch_to_view(a->vd, 0);
}
static void rf_input(App* a, Model* m, InputEvent* e) {
    bool ok = e->key == InputKeyOk, right = e->key == InputKeyRight, up = e->key == InputKeyUp,
         vertical = up || e->key == InputKeyDown;
    bool mc = m->active == ModeMC;
    RfValues* d = &m->rf;
    if(m->page == RfResult) {
        if(ok && m->save != Applying && m->save != Verifying) {
            m->page = Settings;
            m->save = Idle;
        }
        return;
    }
    m->rf_error = NULL;
    if(m->page == RfClock) {
        if(vertical || right || e->key == InputKeyLeft) {
            int z = m->zone_draft;
            if(!z)
                z = right || up ? 49 : 81;
            else
                z += vertical ? (up ? 4 : -4) : (right ? 1 : -1);
            m->zone_draft = z < 1 || z > 105 ? 0 : z;
        } else if(ok) {
            if(!mc_idle(&m->mc, &m->r))
                m->rf_error = "Busy";
            else if(
                m->zone_draft != m->clock_zone &&
                !option_byte(&m->zone_draft, true, APP_DATA_PATH("zone.bin"))) {
                m->rf_error = "SD error";
            } else {
                m->mc.zone = m->clock_zone = m->zone_draft;
                mc_check_clock(&m->mc, &m->r, !m->clock_zone);
            }
        }
    } else if(m->page == McDevice) {
        if(vertical) {
            m->menu = rf_cycle(m->menu, 0, 3, !up);
        } else if(ok && m->menu == 3) {
            m->page = RfClock;
            m->zone_draft = m->clock_zone;
            if(!mc_check_clock(&m->mc, &m->r, true)) {
                m->rf_error = "Busy";
            }
        } else if(ok && m->menu) {
            if(!strcmp(m->name_draft, m->name_before)) {
                m->rf_error = "No changes";
            } else {
                m->page = RfConfirm;
                m->remove_yes = false;
            }
        } else if(ok) {
            m->editing = true;
            strcpy(m->mt_input, m->name_draft);
            text_input_reset(a->keyboard);
            text_input_set_header_text(a->keyboard, "Name (31 bytes)");
            text_input_set_result_callback(a->keyboard, mc_name_done, a, m->mt_input, 32, true);
        }
    } else if(m->page == RfPower) {
        if(ok) {
            if(m->power_draft == m->power_before) {
                m->rf_error = "No changes";
            } else {
                m->page = RfConfirm;
                m->remove_yes = false;
            }
        } else if(right || up) {
            if(m->power_draft < MIN(22, m->mc.max_power)) {
                m->power_draft++;
            }
        } else if(m->power_draft > -9) {
            m->power_draft--;
        }
    } else if(m->page == RfRegions) {
        if(ok) {
            m->mc_region = m->region_cursor;
            *d = mc_presets[m->mc_region].rf;
            m->page = RfEdit;
            m->menu = 5;
        } else {
            m->region_cursor = rf_cycle(
                m->region_cursor, 0, COUNT_OF(mc_presets) - 1, right || e->key == InputKeyDown);
        }
    } else if(m->page == RfFrequency) {
        static const uint32_t place[] = {100000, 10000, 1000, 100, 10, 1};
        if(ok) {
            if(m->digits < 150000 || m->digits > 960000) {
                m->rf_error = "150-960 MHz";
                return;
            }
            d->freq = m->digits;
            m->mc_region = COUNT_OF(mc_presets);
            m->page = RfEdit;
        } else if(vertical) {
            unsigned scale = place[m->cursor], old = (m->digits / scale) % 10;
            m->digits = m->digits - old * scale + rf_cycle(old, 0, 9, up) * scale;
        } else {
            m->cursor = rf_cycle(m->cursor, 0, 5, right);
        }
    } else if(m->page == RfConfirm) {
        if(ok) {
            if(m->remove_yes) {
                rf_apply(a, m);
            } else {
                m->page = m->name_edit ? McDevice : m->power_edit ? RfPower : RfEdit;
            }
        } else if(e->type == InputTypeShort) {
            m->remove_yes = !m->remove_yes;
        }
    } else if(vertical) {
        m->menu = rf_cycle(m->menu, 0, mc ? 5 : 6, !up);
    } else if(mc && !m->menu) {
        m->page = RfRegions;
        m->region_cursor = m->mc_region;
        if(m->region_cursor >= COUNT_OF(mc_presets)) {
            m->region_cursor = 0;
            for(unsigned i = 0; i < COUNT_OF(mc_presets); i++) {
                RfValues p = mc_presets[i].rf;
                if(d->freq == p.freq && rf_same_modem(*d, p)) {
                    m->region_cursor = i;
                    break;
                }
            }
        }
    } else if(m->menu == (unsigned)mc) {
        m->cursor = 0;
        m->digits = d->freq;
        m->page = RfFrequency;
    } else if(m->menu <= 3 + (unsigned)mc) {
        bool plus = ok || right;
        unsigned field_index = m->menu - (unsigned)mc;
        m->mc_region = COUNT_OF(mc_presets);
        m->restore_preset = false;
        if(field_index == 1) {
            static const uint32_t bw[] = {
                7800, 10400, 15600, 20800, 31250, 41700, 62500, 125000, 250000, 500000};
            unsigned i = 0;
            while(i < COUNT_OF(bw) && bw[i] != d->bw) {
                i++;
            }
            d->bw = bw[rf_cycle(i, 0, COUNT_OF(bw) - 1, plus)];
        } else if(field_index == 2) {
            d->sf = rf_cycle(d->sf, 5, 12, plus);
        } else {
            d->cr = rf_cycle(d->cr, 5, 8, plus);
        }
    } else if(!mc && m->menu == 4) {
        if(ok) {
            d->freq = 0;
        }
    } else if(!mc && m->menu == 5) {
        if(ok) {
            RfValues p = *d;
            if(lora_preset_values(&m->r, &p.bw, &p.sf, &p.cr)) {
                *d = p;
                m->restore_preset = !m->was_preset || !rf_same_modem(p, m->original);
            } else {
                m->rf_error = "No preset";
            }
        }
    } else if(ok) {
        if(d->freq == m->original.freq && rf_same_modem(*d, m->original) && !m->restore_preset) {
            m->rf_error = "No changes";
        } else if(!mc && !m->r.region) {
            m->rf_error = "Set region first";
        } else {
            m->page = RfConfirm;
            m->remove_yes = false;
        }
    }
}
#ifndef MESHTALK_NO_RF_DRAW
static void rf_draw(Canvas* c, Model* m) {
    char s[48], freq[24], bw[24];
    RfValues d = m->rf;
    bool mc = m->active == ModeMC;
    snprintf(
        freq,
        sizeof(freq),
        "%lu.%03lu MHz",
        (unsigned long)d.freq / 1000,
        (unsigned long)d.freq % 1000);
    if(!d.freq) {
        strcpy(freq, "Auto");
    }
    snprintf(bw, sizeof(bw), "%lu.%03lu", (unsigned long)d.bw / 1000, (unsigned long)d.bw % 1000);
    size_t len = strlen(bw);
    while(len && bw[len - 1] == '0') {
        bw[--len] = 0;
    }
    if(len && bw[len - 1] == '.') {
        bw[len - 1] = 0;
    }
    const char* mode = mc ? "MeshCore" : rf_preset(m) ? "MT preset" : "MT custom";
    if(m->page == RfRegions) {
        snprintf(s, sizeof(s), "%u/%u", m->region_cursor + 1, (unsigned)COUNT_OF(mc_presets));
        header(c, "Presets", s);
        unsigned first = list_start(m->region_cursor, COUNT_OF(mc_presets), 5);
        for(unsigned i = first; i < first + 5; i++) {
            unsigned long khz = mc_presets[i].rf.freq;
            snprintf(s, sizeof(s), "%lu.%03lu", khz / 1000, khz % 1000);
            list_columns(c, i - first, 5, mc_presets[i].name, s, i == m->region_cursor);
        }
        scroll_track(c, COUNT_OF(mc_presets), 5, first);
    } else if(m->page == RfResult) {
        bool pending = m->save == Applying || m->save == Verifying;
        header(
            c,
            m->name_edit  ? "Device" :
            m->power_edit ? "TX power" :
                            "LoRa",
            mc ? "MeshCore" : "Meshtastic");
        line(
            c,
            29,
            m->rf_error      ? m->rf_error :
            pending          ? "Checking radio..." :
            m->save == Saved ? "Settings verified" :
                               "Not confirmed",
            false);
        if(!pending) {
            elements_button_center(c, "Back");
        }
    } else if(m->page == RfClock) {
        const MC* mc = &m->mc;
        bool pending = (mc->wait >= McReadTime && mc->wait <= McVerifyTime) ||
                       (mc->next >= McReadTime && mc->next <= McVerifyTime);
        bool online = m->r.ready && !mc->paused && !mc->failed;
        bool valid = online && !pending && !m->rf_error && mc->clock_sample;
        int offset = m->zone_draft ? (m->zone_draft - 49) * 900 : 0;
        unsigned minutes = (unsigned)(offset < 0 ? -offset : offset) / 60;
        header(
            c,
            "RTC Time",
            !online                        ? "Offline" :
            pending                        ? "Checking..." :
            m->rf_error                    ? m->rf_error :
            m->zone_draft != m->clock_zone ? "Unsaved" :
            mc->clock_status               ? mc->clock_status :
                                             "Check RTC");
        for(unsigned i = 0; i < 2; i++) {
            uint32_t sec = i ? (mc->clock_radio % 86400u + 86400u + offset) % 86400u :
                               mc->clock_local % 86400u;
            snprintf(
                s,
                sizeof(s),
                "%02u:%02u:%02u",
                (unsigned)(sec / 3600),
                (unsigned)(sec / 60 % 60),
                (unsigned)(sec % 60));
            list_columns(
                c,
                i,
                5,
                i ? (m->zone_draft ? "Radio" : "Radio UTC") : "Flipper",
                valid ? s : "--:--:--",
                false);
        }
        uint32_t utc = mc->clock_local - offset;
        bool fast = mc->clock_radio > utc;
        uint32_t gap = fast ? mc->clock_radio - utc : utc - mc->clock_radio;
        snprintf(
            s,
            sizeof(s),
            "%lu s%s",
            (unsigned long)gap,
            !gap ? "" :
            fast ? " fast" :
                   " slow");
        list_columns(
            c,
            2,
            5,
            "Drift",
            !valid || !m->zone_draft                ? "--" :
            utc < 1767225600u || utc >= 2145916800u ? "Check date" :
                                                      s,
            false);
        snprintf(
            s, sizeof(s), "< %c%02u:%02u >", offset < 0 ? '-' : '+', minutes / 60, minutes % 60);
        list_columns(c, 3, 5, "UTC offset", m->zone_draft ? s : "< Off >", true);
        list_row(
            c,
            4,
            5,
            pending       ? "Reading..." :
            !online       ? "Offline" :
            m->zone_draft ? "OK: Save & sync" :
                            "OK: Save (sync off)",
            false);
    } else if(m->name_edit) {
        bool confirm = m->page == RfConfirm;
        const char* status = !confirm && m->mc.clock_status ? m->mc.clock_status : "MC";
        header(c, confirm ? "Save name?" : "Device", m->rf_error ? m->rf_error : status);
        const char* name = *m->name_draft ? m->name_draft : "(unset)";
        if(!confirm) {
            snprintf(s, sizeof(s), "Name: %s", name);
            list_row(c, 0, 4, s, !m->menu);
            list_row(c, 1, 4, "Review & save", m->menu == 1);
            list_row(c, 2, 4, "Bluetooth", m->menu == 2);
            list_columns(c, 3, 4, "RTC Time", m->clock_zone ? "Auto" : "Off", m->menu == 3);
            return;
        }
        canvas_set_font(c, FontSecondary);
        for(int y = 24; *name && y <= 46; y += 11) {
            size_t len = strlen(name);
            strcpy(s, name);
            while(len && canvas_string_width(c, s) > 122) {
                do {
                    len--;
                } while(len && ((uint8_t)s[len] & 0xc0) == 0x80);
                s[len] = 0;
            }
            canvas_draw_str(c, 3, y, s);
            name += len;
        }
        elements_button_center(c, m->remove_yes ? "< Apply >" : "< Cancel >");
    } else if(m->power_edit) {
        bool confirm = m->page == RfConfirm;
        header(c, confirm ? "Apply TX?" : "TX power", m->rf_error ? m->rf_error : "MeshCore");
        snprintf(s, sizeof(s), "%d dBm", m->power_before);
        list_columns(c, 0, 4, "Current", s, false);
        snprintf(s, sizeof(s), "%d dBm", m->mc.max_power);
        list_columns(c, 1, 4, "Radio max", s, false);
        snprintf(s, sizeof(s), confirm ? "%d dBm" : "< %d dBm >", m->power_draft);
        list_columns(c, 2, 4, "New TX", s, !confirm);
        list_row(
            c,
            3,
            4,
            confirm ? (m->remove_yes ? "< Apply >" : "< Cancel >") : "OK to review",
            confirm);
    } else if(m->page == RfFrequency) {
        header(c, "Frequency", m->rf_error ? m->rf_error : "MHz");
        snprintf(
            s,
            sizeof(s),
            "%03lu%03lu",
            (unsigned long)m->digits / 1000,
            (unsigned long)m->digits % 1000);
        canvas_set_font(c, FontPrimary);
        for(unsigned i = 0; i < 6; i++) {
            int x = 20 + i * 14 + (i >= 3 ? 9 : 0);
            char digit[] = {s[i], 0};
            if(m->cursor == i) {
                canvas_draw_box(c, x - 3, 18, 13, 17);
                canvas_set_color(c, ColorWhite);
            }
            canvas_draw_str(c, x, 31, digit);
            canvas_set_color(c, ColorBlack);
        }
        canvas_draw_str(c, 61, 31, ".");
        canvas_set_font(c, FontSecondary);
        elements_button_left(c, "Digit");
        elements_button_center(c, "Set");
        elements_button_right(c, "Digit");
    } else if(m->page == RfConfirm) {
        header(c, "Apply?", mode);
        compact_row(c, 0, freq, false);
        snprintf(s, sizeof(s), "%s kHz  SF%u  4/%u", bw, d.sf, d.cr);
        compact_row(c, 1, s, false);
        compact_row(
            c,
            2,
            !mc                                 ? "Radio may restart" :
            m->mc_region < COUNT_OF(mc_presets) ? mc_presets[m->mc_region].name :
                                                  "Changes local radio",
            false);
        elements_button_center(c, m->remove_yes ? "< Apply >" : "< Cancel >");
    } else if(mc) {
        header(c, "LoRa", m->rf_error ? m->rf_error : mode);
        const char* labels[] = {"Region preset", "Freq", "BW", "SF", "CR", "Review & save"};
        unsigned first = list_start(m->menu, COUNT_OF(labels), 5);
        for(unsigned i = first; i < first + 5; i++) {
            if(i == 1) {
                snprintf(s, sizeof(s), "%s", freq);
            } else if(i == 2) {
                snprintf(s, sizeof(s), "< %s kHz >", bw);
            } else if(i == 3) {
                snprintf(s, sizeof(s), "< %u >", d.sf);
            } else if(i == 4) {
                snprintf(s, sizeof(s), "< 4/%u >", d.cr);
            } else {
                strcpy(s, ">");
            }
            list_columns(c, i - first, 5, labels[i], s, m->menu == i);
        }
        scroll_track(c, COUNT_OF(labels), 5, first);
    } else {
        header(c, "LoRa", m->rf_error ? m->rf_error : mode);
        unsigned first = m->menu > 2 ? m->menu - 2 : 0, max = 6;
        if(first > max - 3) {
            first = max - 3;
        }
        for(unsigned i = first; i < first + 4; i++) {
            if(i == 0) {
                snprintf(s, sizeof(s), "Freq   %s", freq);
            } else if(i == 1) {
                snprintf(s, sizeof(s), "BW     < %s kHz >", bw);
            } else if(i == 2) {
                snprintf(s, sizeof(s), "SF       < %u >", d.sf);
            } else if(i == 3) {
                snprintf(s, sizeof(s), "CR      < 4/%u >", d.cr);
            } else {
                strcpy(
                    s,
                    i == max ? "Review & save" :
                    i == 4   ? "Use auto frequency" :
                               "Use modem preset");
            }
            list_row(c, i - first, 4, s, m->menu == i);
        }
        scroll_track(c, max + 1, 4, first);
    }
}
#endif
