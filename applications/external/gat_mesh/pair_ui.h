#pragma once

static bool pair_equal(PairConfig a, PairConfig b) {
    return a.valid && b.valid && a.mode == b.mode && a.enabled == b.enabled && a.pin == b.pin;
}

static bool pair_local(Model* m) {
    return m->owner && m->r.ready && m->owner == m->r.self &&
           (m->active == ModeMT ||
            (!m->mc.paused && !m->mc.resume && !memcmp(m->mc.self, m->bt.identity, 32)));
}

static void pair_result(Model* m, const char* status) {
    m->bt.step = BtResult;
    m->bt.status = status;
    m->bt.reveal = false;
}

static bool pair_query(App* a, Model* m, uint32_t now) {
    uint8_t frame[MC_TX_CAP];
    if(!a->uart || !pair_local(m)) {
        return false;
    }
    size_t n = mc_pair_config(&m->mc, &m->r, frame, now, NULL);
    if(!n) {
        return false;
    }
    m->r.ble.valid = false;
    furi_hal_serial_tx(a->uart, frame, n);
    return true;
}

static void pair_open(App* a, Model* m) {
    memset(&m->bt, 0, sizeof(m->bt));
    m->page = Pairing;
    m->save = Idle;
    m->rf_error = NULL;
    memcpy(m->bt.identity, m->mc.self, 32);
    if(!a->uart || !pair_local(m)) {
        return pair_result(m, "Radio offline");
    }
    if(m->active == ModeMC) {
        m->bt.started = furi_get_tick();
        m->bt.step = BtRead;
        if(!pair_query(a, m, m->bt.started)) {
            pair_result(m, "Radio busy");
        }
    } else if(m->r.ble.valid) {
        m->bt.before = m->bt.draft = m->r.ble;
    } else {
        pair_result(m, "Unavailable");
    }
}

static void pair_back(Model* m) {
    if(m->bt.step == BtEdit || m->bt.step == BtReview) {
        m->bt.step = BtList;
        m->bt.edit = 0;
        m->bt.reveal = false;
    } else if(m->bt.step == BtResult || m->bt.step == BtList) {
        m->page = m->bt.step == BtResult && m->save != Idle ? Settings :
                  m->active == ModeMC                       ? McDevice :
                                                              MtDevice;
        memset(&m->bt, 0, sizeof(m->bt));
        m->save = Idle;
    }
}

static void pair_apply(App* a, Model* m) {
    uint8_t frame[256];
    uint32_t now = furi_get_tick();
    if(!a->uart || !pair_local(m) || !pair_equal(m->bt.before, m->r.ble)) {
        return pair_result(m, "Reopen to refresh");
    }
    size_t n = m->active == ModeMC ?
                   mc_pair_config(&m->mc, &m->r, frame, now, &m->bt.draft) :
                   mt_pair_write(&m->r, frame, furi_hal_random_get() | 1u, m->bt.draft);
    if(!n) {
        return pair_result(m, "Radio busy");
    }
    m->bt.step = BtWrite;
    m->applied = m->bt.started = now;
    m->save = Applying;
    m->r.ble.valid = false;
    furi_hal_serial_tx(a->uart, frame, n);
}

static void pair_input(App* a, Model* m, InputEvent* e) {
    bool ok = e->key == InputKeyOk, up = e->key == InputKeyUp, down = e->key == InputKeyDown;
    bool left = e->key == InputKeyLeft, right = e->key == InputKeyRight;
    if(m->bt.step == BtResult) {
        if(ok) {
            pair_back(m);
        }
    } else if(m->bt.step == BtEdit) {
        if(left || right) {
            m->bt.digit = rf_cycle(m->bt.digit, 0, 5, right);
        } else if(up || down) {
            static const uint32_t places[] = {100000, 10000, 1000, 100, 10, 1};
            uint32_t p = places[m->bt.digit], digit = m->bt.edit / p % 10;
            m->bt.edit = m->bt.edit - digit * p + rf_cycle(digit, !m->bt.digit, 9, up) * p;
        } else if(ok) {
            m->bt.draft.pin = m->bt.edit;
            m->bt.draft.mode = 1;
            pair_back(m);
            m->bt.status = "Pending";
        }
    } else if(m->bt.step == BtReview) {
        if(left || right) {
            m->bt.yes = right;
        } else if(ok && m->bt.yes) {
            pair_apply(a, m);
        } else if(ok) {
            pair_back(m);
        }
    } else if(m->bt.step == BtList) {
        bool was_shown = m->bt.reveal;
        m->bt.reveal = false;
        m->bt.status = NULL;
        if(up || down) {
            m->bt.row = rf_cycle(m->bt.row, 0, 4, down);
        } else if(ok) {
            switch(m->bt.row) {
            case 0:
                m->bt.draft.enabled = !m->bt.draft.enabled;
                break;
            case 1:
                m->bt.reveal = !was_shown && m->bt.before.mode == 1;
                m->bt.shown = furi_get_tick();
                break;
            case 2:
                m->bt.step = BtEdit;
                m->bt.digit = 0;
                m->bt.edit = m->bt.draft.mode == 1 && m->bt.draft.pin >= 100000 ? m->bt.draft.pin :
                                                                                  100000;
                break;
            case 3:
                m->bt.draft.mode = 1;
                m->bt.draft.pin = 123456;
                m->bt.status = "Default";
                break;
            case 4:
                if(pair_equal(m->bt.draft, m->bt.before)) {
                    m->bt.status = "Unchanged";
                } else {
                    m->bt.step = BtReview;
                    m->bt.yes = false;
                }
                break;
            }
        }
    }
}

static bool pair_tick(App* a, Model* m, uint32_t now) {
    uint32_t age = now - m->bt.started;
    if(m->bt.step == BtResult) {
        return false;
    }
    if(m->bt.step == BtWrite && m->active == ModeMT) {
        if(m->save == Applying || m->save == Verifying) {
            return false;
        }
        pair_result(m, m->save == Saved ? "Settings verified" : "Not confirmed");
    } else if(m->bt.step == BtWrite) {
        if(age < furi_ms_to_ticks(2800)) {
            return false;
        }
        // Keep only the pending verification across a full Companion handshake.
        __typeof__(m->bt) pending = m->bt;
        uint32_t owner = m->owner;
        if(!connect_protocol(a, m, ModeMC)) {
            m->save = Unconfirmed;
            pair_result(m, "Not confirmed");
            return true;
        }
        m->page = Pairing;
        m->bt = pending;
        m->owner = owner;
        m->save = Verifying;
        m->bt.step = BtRestart;
    } else if(m->bt.step == BtRestart) {
        if(age > furi_ms_to_ticks(30000) || (m->r.ready && !pair_local(m))) {
            m->save = Unconfirmed;
            pair_result(m, "Not confirmed");
        } else if(pair_query(a, m, now)) {
            m->bt.step = BtCheck;
            m->bt.started = now;
        } else {
            return false;
        }
    } else if(!pair_local(m)) {
        pair_result(m, "Radio offline");
    } else if(m->bt.step == BtRead || m->bt.step == BtCheck) {
        if(!m->mc.result && age < furi_ms_to_ticks(6000)) {
            return false;
        }
        bool received = m->mc.result > 0 && m->r.ble.valid;
        if(m->bt.step == BtCheck) {
            m->save = received && pair_equal(m->bt.draft, m->r.ble) ? Saved : Unconfirmed;
            pair_result(m, m->save == Saved ? "Settings verified" : "Not confirmed");
        } else if(received) {
            m->bt.before = m->bt.draft = m->r.ble;
            m->bt.step = BtList;
        } else {
            pair_result(m, "Unavailable");
        }
    } else if(m->bt.reveal && now - m->bt.shown >= furi_ms_to_ticks(10000)) {
        m->bt.reveal = false;
    } else {
        return false;
    }
    return true;
}
