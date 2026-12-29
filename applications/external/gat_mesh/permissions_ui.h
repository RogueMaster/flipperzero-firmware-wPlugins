#pragma once

static void permissions_open(Model* m, Contact* peer) {
    MC* mc = &m->mc;
    m->page = Permissions;
    m->permissions.personal = peer != NULL;
    m->permissions.row = 0;
    m->permissions.location = mc->advert_location;
    m->permissions.original = peer ? mc->grants[peer - m->r.nodes] : mc->telemetry_modes;
    m->permissions.value = m->permissions.original;
    memcpy(m->permissions.identity, peer ? mc->keys[peer - m->r.nodes] : mc->self, 32);
    m->permissions.state = Idle;
}

static bool permissions_available(Model* m) {
    MC* mc = &m->mc;
    if(m->active != ModeMC || !m->r.ready || m->owner != m->r.self || mc->version < 7 ||
       mc->paused || mc->resume || !mc_modes_valid(mc->telemetry_modes) || mc->advert_location > 1)
        return false;
    if(!m->permissions.personal) return !memcmp(m->permissions.identity, mc->self, 32);
    Contact* p = contact(&m->r, m->selected);
    return p && !mc->ambiguous[p - m->r.nodes] &&
           !memcmp(m->permissions.identity, mc->keys[p - m->r.nodes], 32);
}

static void permissions_draw(Canvas* c, Model* m) {
    static const char* const labels[] = {
        "Base / battery", "Location", "Environment", "Advert GPS"};
    static const char* const modes[] = {"Deny", "By contact", "Allow all"};
    bool personal = m->permissions.personal;
    Contact* p = personal ? contact(&m->r, m->selected) : NULL;
    header(c, p ? p->name : "Permissions", personal ? "My grants" : "Telemetry");
    if(!permissions_available(m)) {
        list_columns(c, 1, 4, "Unavailable", NULL, false);
        return;
    }
    unsigned end = personal ? 3 : 4;
    for(unsigned i = 0; i < end; i++) {
        unsigned v = m->permissions.value;
        const char* text;
        if(personal) {
            unsigned policy = (m->mc.telemetry_modes >> (2 * i)) & 3;
            text = policy == 0     ? "Denied globally" :
                   policy == 2     ? "All globally" :
                   (v & (1u << i)) ? "Allow" :
                                     "Deny";
        } else {
            text = i == 3 ? (m->permissions.location ? "Share" : "Hide") :
                            modes[(v >> (2 * i)) & 3];
        }
        list_columns(c, i, end + 1, labels[i], text, i == m->permissions.row);
    }
    SaveState state = m->permissions.state;
    const char* status = state == Verifying   ? "Checking..." :
                         state == Saved       ? "Saved" :
                         state == Unconfirmed ? "Not verified" :
                                                "OK";
    list_columns(c, end, end + 1, "Save to radio", status, end == m->permissions.row);
}

static const char* permissions_input(App* a, Model* m, InputEvent* e) {
    if(!permissions_available(m) || m->permissions.state != Idle) return NULL;
    bool personal = m->permissions.personal;
    unsigned row = m->permissions.row, end = personal ? 3 : 4;
    if(e->key == InputKeyUp || e->key == InputKeyDown) {
        m->permissions.row = rf_cycle(row, 0, end, e->key == InputKeyDown);
    } else if(row == end) {
        if(e->key != InputKeyOk) return NULL;
        if(m->permissions.value == m->permissions.original &&
           (personal || m->permissions.location == m->mc.advert_location))
            return "No changes";
        uint8_t frame[MC_TX_CAP];
        m->started = furi_get_tick();
        size_t n = a->uart ? mc_permissions(
                                 &m->mc,
                                 &m->r,
                                 frame,
                                 m->started,
                                 personal ? m->selected : 0,
                                 m->permissions.value,
                                 m->permissions.location) :
                             0;
        if(!n) return "Radio busy";
        m->permissions.state = Verifying;
        furi_hal_serial_tx(a->uart, frame, n);
    } else if(personal) {
        if(((m->mc.telemetry_modes >> (2 * row)) & 3) != 1) return "Set By contact first";
        m->permissions.value ^= 1u << row;
    } else if(row == 3) {
        m->permissions.location ^= 1;
    } else {
        unsigned shift = 2 * row, old = m->permissions.value;
        unsigned next = rf_cycle((old >> shift) & 3, 0, 2, e->key != InputKeyLeft);
        m->permissions.value = (old & ~(3u << shift)) | (next << shift);
    }
    return NULL;
}
