#pragma once
static void pair_draw(Canvas* c, Model* m) {
    char text[32];
    const char* mode = m->active == ModeMC ? "MC" : "MT";
    if(m->bt.step == BtList) {
        PairConfig b = m->bt.before, d = m->bt.draft;
        bool pending = b.pin != d.pin || b.mode != d.mode;
        header(
            c,
            "Bluetooth",
            m->bt.status                      ? m->bt.status :
            pending || b.enabled != d.enabled ? "Pending" :
                                                mode);
        list_columns(c, 0, 5, "Bluetooth", d.enabled ? "On" : "Off", !m->bt.row);
        if(m->bt.reveal) {
            snprintf(text, sizeof(text), "%06lu", (unsigned long)b.pin);
        }
        list_columns(
            c,
            1,
            5,
            "BLE PIN",
            b.mode == 0  ? "Random" :
            b.mode == 2  ? "None" :
            m->bt.reveal ? text :
                           "******",
            m->bt.row == 1);
        list_columns(c, 2, 5, "Change PIN", pending ? "*" : NULL, m->bt.row == 2);
        list_row(c, 3, 5, "Reset PIN", m->bt.row == 3);
        list_row(c, 4, 5, "Apply to radio", m->bt.row == 4);
    } else if(m->bt.step == BtEdit) {
        header(c, "Change PIN", mode);
        snprintf(text, sizeof(text), "%06lu", (unsigned long)m->bt.edit);
        canvas_set_font(c, FontPrimary);
        for(unsigned i = 0; i < 6; i++) {
            char s[] = {text[i], 0};
            canvas_draw_str(c, 20 + 16 * i, 30, s);
        }
        int x = 18 + 16 * m->bt.digit;
        canvas_draw_line(c, x, 32, x + 10, 32);
        canvas_set_font(c, FontSecondary);
        compact_row(c, 2, "L/R move   U/D change", false);
        elements_button_center(c, "Set draft");
    } else if(m->bt.step == BtReview) {
        header(c, "Apply Bluetooth?", mode);
        compact_row(c, 0, m->bt.draft.enabled ? "Bluetooth on" : "Bluetooth off", false);
        bool pin = m->bt.before.pin != m->bt.draft.pin || m->bt.before.mode != m->bt.draft.mode;
        compact_row(
            c,
            1,
            !pin                      ? "PIN unchanged" :
            m->bt.draft.pin == 123456 ? "Default PIN 123456" :
                                        "New fixed PIN",
            false);
        compact_row(c, 2, "Radio will restart", false);
        if(m->bt.yes) {
            elements_button_left(c, "");
        } else {
            elements_button_right(c, "");
        }
        elements_button_center(c, m->bt.yes ? "Apply" : "Cancel");
    } else {
        header(c, "Bluetooth", mode);
        line(
            c,
            28,
            m->bt.step == BtResult ? m->bt.status :
            m->bt.step == BtRead   ? "Reading radio..." :
                                     "Checking radio...",
            false);
        if(m->bt.step == BtResult) {
            elements_button_center(c, "Back");
        }
    }
}
