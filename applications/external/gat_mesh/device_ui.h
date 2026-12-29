#pragma once
// Meshtastic local-only configuration. Keep edits separate from the received snapshot.
static uint8_t profile_region(Model* m) {
    return mt_regions[m->region_index].id;
}
static uint8_t profile_mode(Model* m) {
    return mt_presets[m->preset_index].id;
}
static void profile_next(Model* m, bool forward) {
    for(unsigned i = 0; i < COUNT_OF(mt_presets); i++) {
        m->preset_index = rf_cycle(m->preset_index, 0, COUNT_OF(mt_presets) - 1, forward);
        if(mt_allowed(profile_region(m), profile_mode(m))) {
            return;
        }
    }
}
// Browse one sequence of legal pairs. Left/right skip to the next region group.
static void profile_step(Model* m, bool forward, bool jump) {
    if(jump) {
        m->region_index = rf_cycle(m->region_index, 0, COUNT_OF(mt_regions) - 1, forward);
        if(!mt_allowed(profile_region(m), profile_mode(m))) {
            m->preset_index = 0;
            if(!mt_allowed(profile_region(m), profile_mode(m))) {
                profile_next(m, true);
            }
        }
        return;
    }
    do {
        m->preset_index = rf_cycle(m->preset_index, 0, COUNT_OF(mt_presets) - 1, forward);
        if(m->preset_index == (forward ? 0 : COUNT_OF(mt_presets) - 1)) {
            m->region_index = rf_cycle(m->region_index, 0, COUNT_OF(mt_regions) - 1, forward);
        }
    } while(!mt_allowed(profile_region(m), profile_mode(m)));
}
static void mt_begin(Model* m) {
    Radio* r = &m->r;
    if(m->save == Applying || m->save == Verifying) {
        m->page = Settings;
        return;
    }
    m->save = Idle;
    m->mt_action = m->page;
    m->rf_error = NULL;
    m->reset_seen = false;
    m->first_region = !r->region;
    memcpy(m->mt_mac, r->local_mac, 6);
    if(!r->ready || !r->self || m->active != ModeMT ||
       (m->page == MtDevice ? !r->owner_valid : !r->lora_valid)) {
        m->rf_error = r->ready ? "Missing config" : "Radio offline";
        m->page = MtResult;
        return;
    }
    if(m->page == MtDevice) {
        strcpy(m->mt_long, r->long_name);
        strcpy(m->mt_short, r->short_name);
        return;
    }
    m->region_index = 0;
    m->preset_index = 0;
    for(unsigned i = 0; i < COUNT_OF(mt_regions); i++) {
        if(mt_regions[i].id == r->region) {
            m->region_index = i;
        }
    }
    for(unsigned i = 0; i < COUNT_OF(mt_presets); i++) {
        if(mt_presets[i].id == mt_preset_id(r)) {
            m->preset_index = i;
        }
    }
    if(!mt_allowed(profile_region(m), profile_mode(m))) {
        profile_next(m, true);
    }
}
static bool mt_verified(Model* m) {
    Radio* r = &m->r;
    // Initial region provisioning can change the node ID. Match the local hardware
    // address from the new owner record in that case. Never persist this address.
    bool same_board = r->owner_valid && memcmp(m->mt_mac, (uint8_t[6]){0}, 6) &&
                      !memcmp(r->local_mac, m->mt_mac, 6);
    if(m->mt_action == MtReset) {
        return (r->self == m->owner || same_board) && m->reset_seen && r->lora_valid && !r->region;
    }
    if(r->self != m->owner && !(m->mt_action == MtProfile && m->first_region && same_board)) {
        return false;
    }
    if(m->mt_action == MtDevice) {
        return r->owner_valid && !strcmp(m->mt_long, r->long_name) &&
               !strcmp(m->mt_short, r->short_name);
    }
    uint32_t bw;
    uint8_t sf, cr;
    return r->lora_valid && r->preset && r->region == profile_region(m) &&
           mt_preset_id(r) == profile_mode(m) && !r->freq_khz &&
           !field((Slice){r->lora, r->lora_len}, 88).num &&
           mt_modem_values(profile_mode(m), &bw, &sf, &cr) && r->bw_hz == bw && r->sf == sf &&
           r->cr == cr;
}
static void mt_apply(App* a, Model* m) {
    Radio* r = &m->r;
    uint8_t frame[256];
    size_t n = 0;
    if(a->uart && r->ready && m->active == ModeMT && r->self == m->owner && m->remove_yes) {
        uint32_t id = furi_hal_random_get() | 1;
        if(m->page == MtReset && m->mt_action == MtReset) {
            n = reset_config(r, frame, id);
        } else if(m->page == MtReview && m->mt_action == MtProfile) {
            n = write_profile(r, frame, id, profile_region(m), profile_mode(m));
        } else if(m->page == MtReview && m->mt_action == MtDevice) {
            n = write_owner(r, frame, id, m->mt_long, m->mt_short);
        }
    }
    m->remove_yes = false;
    m->page = MtResult;
    if(!n) {
        m->rf_error = "Not sent";
        m->save = Unconfirmed;
        return;
    }
    m->save = Applying;
    m->applied = m->activity = furi_get_tick();
    r->ready = false;
    if(m->mt_action != MtDevice) {
        r->refresh = true;
    }
    furi_hal_serial_tx(a->uart, frame, n);
}
static void mt_name_done(void* ctx) {
    App* a = ctx;
    Model* m = view_get_model(a->view);
    m->editing = false;
    const char* s = m->mt_input;
    while(*s == ' ') {
        s++;
    }
    if(!*s || strlen(s) > (m->menu ? 4 : 24)) {
        m->rf_error = "Invalid name";
    } else {
        strcpy(m->menu ? m->mt_short : m->mt_long, s);
    }
    view_commit_model(a->view, true);
    view_dispatcher_switch_to_view(a->vd, 0);
}
static void mt_back(Model* m) {
    if(m->save == Applying || m->save == Verifying) {
        return;
    }
    if(m->page == MtReview) {
        m->page = m->mt_action;
    } else if(m->page == MtReset) {
        m->page = m->mt_action = MtDevice;
    } else {
        m->page = Settings;
        m->save = Idle;
    }
    m->remove_yes = false;
    m->rf_error = NULL;
}
static void mt_open_region(Model* m) {
    m->owner = m->r.self;
    m->menu = 0;
    m->section = 1;
    m->page = MtProfile;
    m->remove_yes = false;
    mt_begin(m);
}
static void mt_input(App* a, Model* m, InputEvent* e) {
    bool ok = e->key == InputKeyOk, right = e->key == InputKeyRight, down = e->key == InputKeyDown;
    if(m->page == MtResult) {
        if(ok && m->mt_action == MtReset && needs_region(m) && m->save != Applying &&
           m->save != Verifying) {
            mt_open_region(m);
        } else if(ok) {
            mt_back(m);
        }
        return;
    }
    m->rf_error = NULL;
    if(m->page == MtReview || m->page == MtReset) {
        if(right || e->key == InputKeyLeft) {
            m->remove_yes = right;
        } else if(ok && !m->remove_yes) {
            mt_back(m);
        } else if(ok && m->page == MtReview) {
            mt_apply(a, m);
        }
        return;
    }
    if(m->page == MtProfile) {
        if(ok) {
            m->remove_yes = false;
            m->page = MtReview;
        } else {
            profile_step(m, down || right, right || e->key == InputKeyLeft);
        }
        return;
    }
    if(down || e->key == InputKeyUp) {
        m->menu = rf_cycle(m->menu, 0, 4, down);
        return;
    }
    if(m->menu == 2 && ok) {
        if(m->page == MtDevice && mt_verified(m)) {
            m->rf_error = "No changes";
            return;
        }
        m->remove_yes = false;
        m->page = MtReview;
        return;
    }
    if(ok && m->menu == 4) {
        m->page = m->mt_action = MtReset;
        m->remove_yes = false;
    } else if(ok && m->menu < 2) {
        const char* name = m->menu ? m->mt_short : m->mt_long;
        size_t cap = m->menu ? 5 : 25;
        strcpy(m->mt_input, strlen(name) < cap ? name : "");
        m->editing = true;
        text_input_reset(a->keyboard);
        text_input_set_header_text(
            a->keyboard, m->menu ? "Short name (4 bytes)" : "Long name (24 bytes)");
        text_input_set_result_callback(a->keyboard, mt_name_done, a, m->mt_input, cap, true);
    }
}
#ifndef MESHTALK_NO_RF_DRAW
static void mt_draw(Canvas* c, Model* m) {
    char s[64];
    if(m->page == MtResult) {
        bool busy = m->save == Applying || m->save == Verifying;
        header(c, "Meshtastic", "");
        line(
            c,
            27,
            m->rf_error             ? m->rf_error :
            busy                    ? "Checking radio..." :
            m->save != Saved        ? "Not confirmed" :
            m->mt_action == MtReset ? "Region reset" :
                                      "Settings verified",
            false);
        if(!busy) {
            if(m->mt_action == MtReset && needs_region(m)) {
                line(c, 41, "LoRa off until set", false);
                elements_button_center(c, "Set preset");
                return;
            }
            if(m->save == Unconfirmed) {
                line(c, 41, "Reconnect to check", false);
            }
            elements_button_center(c, "Back");
        }
        return;
    }
    if(m->page == MtReset) {
        header(c, "Reset config?", "Radio");
        compact_row(c, 0, "Erase settings, nodes,", false);
        compact_row(c, 1, "channels, channel keys", false);
        compact_row(c, 2, "and radio history", false);
        if(m->remove_yes) {
            elements_button_left(c, "");
        } else {
            elements_button_right(c, "");
        }
        elements_button_center(c, m->remove_yes ? "Hold to reset" : "Cancel");
        return;
    }
    bool review = m->page == MtReview;
    if(m->mt_action == MtDevice) {
        header(c, review ? "Save names?" : "Device", m->rf_error ? m->rf_error : "MT");
        if(review) {
            compact_row(c, 0, m->mt_long, false);
            compact_row(c, 1, m->mt_short, false);
            compact_row(c, 2, "May announce name", false);
        } else {
            unsigned first = list_start(m->menu, 5, 3);
            if(!first) {
                snprintf(s, sizeof(s), "Long: %s", m->mt_long);
                list_row(c, 0, 3, s, !m->menu);
            }
            snprintf(s, sizeof(s), "Short: %s", m->mt_short);
            if(first <= 1) {
                list_row(c, 1 - first, 3, s, m->menu == 1);
            }
            list_row(c, 2 - first, 3, "Review & save", m->menu == 2);
            if(first) {
                list_row(c, 3 - first, 3, "Bluetooth", m->menu == 3);
            }
            if(first == 2) {
                list_row(c, 2, 3, "Reset config...", m->menu == 4);
            }
            scroll_track(c, 5, 3, first);
            elements_button_center(c, m->menu == 3 ? "Open" : m->menu < 2 ? "Edit" : "Review");
        }
    } else {
        const char *region = mt_regions[m->region_index].name,
                   *preset = mt_presets[m->preset_index].name;
        header(
            c,
            review ? "Apply preset?" : "LoRa preset",
            !m->r.region ? "Unset" :
            !m->r.preset ? "Custom" :
                           "MT");
        if(review) {
            snprintf(s, sizeof(s), "%s / %s", region, preset);
            compact_row(c, 0, s, false);
            compact_row(c, 1, "Auto freq + auto slot", false);
            compact_row(c, 2, m->r.region ? "Radio may restart" : "TX on, ID may change", false);
        } else {
            snprintf(s, sizeof(s), "%s / %s", region, preset);
            list_row(c, 0, 3, s, true);
            uint32_t bw = 0;
            uint8_t sf = 0, cr = 0;
            mt_modem_values(profile_mode(m), &bw, &sf, &cr);
            if(bw % 1000) {
                snprintf(
                    s,
                    sizeof(s),
                    "%lu.%lu kHz  SF%u  4/%u",
                    (unsigned long)bw / 1000,
                    (unsigned long)(bw % 1000) / 100,
                    sf,
                    cr);
            } else {
                snprintf(s, sizeof(s), "%lu kHz  SF%u  4/%u", (unsigned long)bw / 1000, sf, cr);
            }
            list_row(c, 1, 3, s, false);
            list_row(
                c, 2, 3, m->r.region ? "< Region >   Hold: tune" : "< Region >   Up/Down", false);
            unsigned total = 0, current = 0;
            for(unsigned i = 0; i < COUNT_OF(mt_regions); i++) {
                for(unsigned j = 0; j < COUNT_OF(mt_presets); j++) {
                    if(mt_allowed(mt_regions[i].id, mt_presets[j].id)) {
                        if(i == m->region_index && j == m->preset_index) {
                            current = total;
                        }
                        total++;
                    }
                }
            }
            scroll_track(c, total, 1, current);
            elements_button_center(c, "Review");
        }
    }
    if(review) {
        if(m->remove_yes) {
            elements_button_left(c, "");
        } else {
            elements_button_right(c, "");
        }
        elements_button_center(c, m->remove_yes ? "Apply" : "Cancel");
    }
}
#endif
