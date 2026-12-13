#include "ck42x_lock_view.h"

#include <furi.h>
#include <gui/elements.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <string.h>

#define CK_LOCK_HEADER_LEN 24U
#define CK_LOCK_LIFT_OPEN  5U
#define CK_LOCK_TICK_MS    500U
#define CK_LOCK_DOT_STEP   9

typedef struct {
    CkLockMode mode;
    uint8_t count;
    uint8_t target;
    uint8_t lift;
    int8_t shake;
    bool busy;
    uint32_t cooloff_until;
    char header[CK_LOCK_HEADER_LEN];
} CkLockModel;

/* One click per move position, built once from the combo tone table so the
 * pitch run has a single source of truth. Never mutated after alloc, so the
 * notification thread can play them while the next press comes in. */
typedef struct {
    NotificationMessage note;
    const NotificationMessage* sequence[4];
} CkLockClick;

struct CkLockView {
    View* view;
    NotificationApp* notifications;
    FuriTimer* ticker;
    CkCombo combo;
    CkLockViewCallback callback;
    void* context;
    CkLockClick clicks[CK_COMBO_TONE_COUNT];
};

#define CK_NOTE(name, hz, vol)                  \
    static const NotificationMessage name = {   \
        .type = NotificationMessageTypeSoundOn, \
        .data.sound = {.frequency = (hz), .volume = (vol)}}

CK_NOTE(ck_note_a3, 220.0f, 1.0f);
CK_NOTE(ck_note_c4, 261.63f, 1.0f);
CK_NOTE(ck_note_ds4, 311.13f, 1.0f);
CK_NOTE(ck_note_g3, 196.0f, 1.0f);
CK_NOTE(ck_note_g4, 392.0f, 0.6f);
CK_NOTE(ck_note_c5, 523.25f, 1.0f);
CK_NOTE(ck_note_e5, 659.26f, 1.0f);
CK_NOTE(ck_note_g5, 783.99f, 1.0f);
CK_NOTE(ck_note_c6, 1046.5f, 1.0f);
CK_NOTE(ck_note_e6, 1318.51f, 1.0f);
CK_NOTE(ck_note_g6, 1567.98f, 1.0f);
CK_NOTE(ck_note_ratchet, 2793.83f, 0.35f);

/* Tap: one crisp tick. */
static const NotificationSequence ck_seq_tap = {
    &message_vibro_on,
    &message_delay_25,
    &message_delay_10,
    &message_vibro_off,
    NULL,
};

/* Hold: a double thunk while the key is still down, felt but never heard. */
static const NotificationSequence ck_seq_hold = {
    &message_vibro_on,
    &message_delay_50,
    &message_delay_10,
    &message_vibro_off,
    &message_delay_50,
    &message_vibro_on,
    &message_delay_50,
    &message_delay_10,
    &message_vibro_off,
    NULL,
};

static const NotificationSequence ck_seq_undo = {
    &ck_note_g4,
    &message_delay_25,
    &message_sound_off,
    NULL,
};

static const NotificationSequence ck_seq_deny = {
    &message_vibro_on,
    &ck_note_c4,
    &message_delay_100,
    &message_sound_off,
    &message_vibro_off,
    NULL,
};

/* The dial spinning while the KDF grinds. */
static const NotificationSequence ck_seq_spin = {
    &ck_note_ratchet,
    &message_delay_10,
    &message_sound_off,
    &message_delay_50,
    &message_delay_25,
    &ck_note_ratchet,
    &message_delay_10,
    &message_sound_off,
    &message_delay_50,
    &message_delay_25,
    &ck_note_ratchet,
    &message_delay_10,
    &message_sound_off,
    &message_delay_50,
    &message_delay_25,
    &ck_note_ratchet,
    &message_delay_10,
    &message_sound_off,
    &message_delay_50,
    &message_delay_25,
    &ck_note_ratchet,
    &message_delay_10,
    &message_sound_off,
    &message_delay_50,
    &message_delay_25,
    &ck_note_ratchet,
    &message_delay_10,
    &message_sound_off,
    NULL,
};

static const NotificationSequence ck_seq_open = {
    &message_green_255,
    &message_vibro_on,
    &ck_note_c5,
    &message_delay_50,
    &ck_note_e5,
    &message_delay_50,
    &message_vibro_off,
    &ck_note_g5,
    &message_delay_50,
    &ck_note_c6,
    &message_delay_100,
    &message_delay_50,
    &message_sound_off,
    &message_green_0,
    NULL,
};

static const NotificationSequence ck_seq_fail = {
    &message_red_255,
    &message_vibro_on,
    &ck_note_ds4,
    &message_delay_100,
    &ck_note_a3,
    &message_delay_250,
    &message_sound_off,
    &message_vibro_off,
    &message_red_0,
    NULL,
};

/* Shackle drops, then the bolt lands: a short tick and a heavy clunk. */
static const NotificationSequence ck_seq_close = {
    &message_blue_255,
    &ck_note_g4,
    &message_delay_25,
    &message_sound_off,
    &message_delay_100,
    &message_vibro_on,
    &ck_note_c4,
    &message_delay_50,
    &ck_note_g3,
    &message_delay_100,
    &message_sound_off,
    &message_vibro_off,
    &message_blue_0,
    NULL,
};

static const NotificationSequence ck_seq_chime = {
    &message_blue_255,
    &ck_note_g5,
    &message_delay_50,
    &ck_note_c6,
    &message_delay_50,
    &ck_note_e6,
    &message_delay_50,
    &ck_note_g6,
    &message_delay_100,
    &message_sound_off,
    &message_vibro_on,
    &message_delay_50,
    &message_vibro_off,
    &message_blue_0,
    NULL,
};

static void ck_lock_play(CkLockView* lock, const NotificationSequence* sequence) {
    notification_message(lock->notifications, sequence);
}

static void ck_lock_play_click(CkLockView* lock, uint8_t position) {
    if(position >= CK_COMBO_TONE_COUNT) position = CK_COMBO_TONE_COUNT - 1U;
    notification_message(
        lock->notifications, (const NotificationSequence*)&lock->clicks[position].sequence);
}

static bool ck_lock_cooling(uint32_t until) {
    return until && (int32_t)(until - furi_get_tick()) > 0;
}

static void ck_lock_draw_padlock(Canvas* canvas, int x, uint8_t lift) {
    int top = 15 - (int)lift;
    canvas_draw_rframe(canvas, x - 7, top, 14, 16, 5);
    canvas_draw_rframe(canvas, x - 6, top + 1, 12, 14, 4);
    canvas_draw_rbox(canvas, x - 11, 25, 22, 15, 2);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_disc(canvas, x, 30, 2);
    canvas_draw_box(canvas, x - 1, 31, 3, 5);
    canvas_set_color(canvas, ColorBlack);
}

static void ck_lock_draw_dots(Canvas* canvas, const CkLockModel* m) {
    uint8_t slots = m->target;
    if(!slots) slots = m->count < CK_COMBO_MIN_LEN ? CK_COMBO_MIN_LEN : m->count;
    if(slots > CK_COMBO_MAX_LEN) slots = CK_COMBO_MAX_LEN;
    int x = 64 - ((int)slots - 1) * CK_LOCK_DOT_STEP / 2;
    for(uint8_t i = 0; i < slots; i++, x += CK_LOCK_DOT_STEP) {
        if(i < m->count)
            canvas_draw_disc(canvas, x, 48, 3);
        else
            canvas_draw_circle(canvas, x, 48, 2);
    }
}

static const char* ck_lock_hint(const CkLockModel* m) {
    if(m->busy) return "";
    if(m->mode == CkLockModeSet)
        return m->count < CK_COMBO_MIN_LEN ? "Tap/hold arrows+OK, 8-12" : "Hold Back to set it";
    if(m->mode == CkLockModeConfirm) return "Repeat the combo";
    return "Tap or hold: arrows + OK";
}

static void ck_lock_draw(Canvas* canvas, void* model) {
    CkLockModel* m = model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    char hint[28];
    const char* header = m->header;
    if(ck_lock_cooling(m->cooloff_until)) {
        uint32_t left = (m->cooloff_until - furi_get_tick() + 999U) / 1000U;
        header = "Cooling off";
        snprintf(
            hint,
            sizeof(hint),
            "Try again in %lu:%02lu",
            (unsigned long)(left / 60U),
            (unsigned long)(left % 60U));
    } else {
        snprintf(hint, sizeof(hint), "%s", ck_lock_hint(m));
    }

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 0, AlignCenter, AlignTop, header);
    ck_lock_draw_padlock(canvas, 64 + m->shake, m->lift);
    ck_lock_draw_dots(canvas, m);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 64, AlignCenter, AlignBottom, hint);
}

static void ck_lock_emit(CkLockView* lock, CkLockEvent event) {
    if(lock->callback) lock->callback(event, lock->context);
}

static void ck_lock_set_header(CkLockView* lock, const char* header) {
    with_view_model(
        lock->view,
        CkLockModel * m,
        { snprintf(m->header, sizeof(m->header), "%s", header ? header : ""); },
        true);
}

static bool ck_lock_button(InputKey key, CkComboButton* out) {
    switch(key) {
    case InputKeyUp:
        *out = CkComboUp;
        return true;
    case InputKeyDown:
        *out = CkComboDown;
        return true;
    case InputKeyLeft:
        *out = CkComboLeft;
        return true;
    case InputKeyRight:
        *out = CkComboRight;
        return true;
    case InputKeyOk:
        *out = CkComboOk;
        return true;
    default:
        return false;
    }
}

static void
    ck_lock_input_back(CkLockView* lock, const InputEvent* event, CkLockMode mode, bool cooling) {
    if(event->type == InputTypeLong) {
        if(mode != CkLockModeSet || cooling) {
            ck_lock_emit(lock, CkLockEventExit);
        } else if(ck_combo_string_ok_for_new(lock->combo.moves)) {
            with_view_model(lock->view, CkLockModel * m, { m->busy = true; }, true);
            ck_lock_play(lock, &ck_seq_tap);
            ck_lock_emit(lock, CkLockEventSubmit);
        } else {
            ck_lock_play(lock, &ck_seq_deny);
            ck_lock_set_header(lock, "Needs 8+ moves");
        }
    } else if(event->type == InputTypeShort) {
        if(ck_combo_pop(&lock->combo)) {
            uint8_t count = lock->combo.length;
            ck_lock_play(lock, &ck_seq_undo);
            with_view_model(lock->view, CkLockModel * m, { m->count = count; }, true);
        } else {
            ck_lock_emit(lock, CkLockEventExit);
        }
    }
}

static bool ck_lock_input(InputEvent* event, void* context) {
    CkLockView* lock = context;
    CkLockMode mode = CkLockModeUnlock;
    uint8_t target = 0;
    bool busy = false;
    uint32_t until = 0;
    with_view_model(
        lock->view,
        CkLockModel * m,
        {
            mode = m->mode;
            target = m->target;
            busy = m->busy;
            until = m->cooloff_until;
        },
        false);
    if(busy) return true;
    bool cooling = ck_lock_cooling(until);

    if(event->key == InputKeyBack) {
        ck_lock_input_back(lock, event, mode, cooling);
        return true;
    }

    CkComboButton button;
    if(!ck_lock_button(event->key, &button)) return true;
    uint8_t limit = target ? target : CK_COMBO_MAX_LEN;

    if(event->type == InputTypePress) {
        if(cooling || lock->combo.length >= limit)
            ck_lock_play(lock, &ck_seq_deny);
        else
            ck_lock_play_click(lock, lock->combo.length);
        return true;
    }
    if(event->type != InputTypeShort && event->type != InputTypeLong) return true;
    if(cooling || lock->combo.length >= limit) return true;

    bool held = event->type == InputTypeLong;
    if(!ck_combo_push(&lock->combo, button, held)) return true;
    ck_lock_play(
        lock,
        held ? (const NotificationSequence*)&ck_seq_hold :
               (const NotificationSequence*)&ck_seq_tap);

    uint8_t count = lock->combo.length;
    bool submit = target && count == target;
    with_view_model(
        lock->view,
        CkLockModel * m,
        {
            m->count = count;
            if(submit) m->busy = true;
            if(mode == CkLockModeSet && count == 1)
                snprintf(m->header, sizeof(m->header), "New Combo");
        },
        true);
    if(submit) ck_lock_emit(lock, CkLockEventSubmit);
    return true;
}

static void ck_lock_tick(void* context) {
    CkLockView* lock = context;
    bool cooling = false;
    with_view_model(
        lock->view,
        CkLockModel * m,
        {
            cooling = m->cooloff_until != 0;
            if(cooling && !ck_lock_cooling(m->cooloff_until)) m->cooloff_until = 0;
        },
        false);
    if(cooling) with_view_model(lock->view, CkLockModel * m, { UNUSED(m); }, true);
}

static void ck_lock_enter(void* context) {
    CkLockView* lock = context;
    furi_timer_start(lock->ticker, furi_ms_to_ticks(CK_LOCK_TICK_MS));
}

static void ck_lock_exit(void* context) {
    CkLockView* lock = context;
    furi_timer_stop(lock->ticker);
}

CkLockView* ck_lock_view_alloc(void) {
    CkLockView* lock = malloc(sizeof(CkLockView));
    memset(lock, 0, sizeof(CkLockView));
    lock->notifications = furi_record_open(RECORD_NOTIFICATION);
    lock->view = view_alloc();
    lock->ticker = furi_timer_alloc(ck_lock_tick, FuriTimerTypePeriodic, lock);

    for(uint8_t i = 0; i < CK_COMBO_TONE_COUNT; i++) {
        CkLockClick* click = &lock->clicks[i];
        click->note.type = NotificationMessageTypeSoundOn;
        click->note.data.sound.frequency = (float)ck_combo_tone_hz(i);
        click->note.data.sound.volume = 0.6f;
        click->sequence[0] = &click->note;
        click->sequence[1] = &message_delay_10;
        click->sequence[2] = &message_sound_off;
        click->sequence[3] = NULL;
    }

    view_allocate_model(lock->view, ViewModelTypeLocking, sizeof(CkLockModel));
    view_set_context(lock->view, lock);
    view_set_draw_callback(lock->view, ck_lock_draw);
    view_set_input_callback(lock->view, ck_lock_input);
    view_set_enter_callback(lock->view, ck_lock_enter);
    view_set_exit_callback(lock->view, ck_lock_exit);
    return lock;
}

void ck_lock_view_free(CkLockView* lock) {
    if(!lock) return;
    furi_timer_stop(lock->ticker);
    furi_timer_free(lock->ticker);
    view_free(lock->view);
    furi_record_close(RECORD_NOTIFICATION);
    ck_combo_clear(&lock->combo);
    free(lock);
}

View* ck_lock_view_get_view(CkLockView* lock) {
    return lock->view;
}

void ck_lock_view_set_callback(CkLockView* lock, CkLockViewCallback callback, void* context) {
    lock->callback = callback;
    lock->context = context;
}

void ck_lock_view_reset(CkLockView* lock, CkLockMode mode, uint8_t target, const char* header) {
    ck_combo_clear(&lock->combo);
    if(target > CK_COMBO_MAX_LEN) target = CK_COMBO_MAX_LEN;
    with_view_model(
        lock->view,
        CkLockModel * m,
        {
            m->mode = mode;
            m->target = mode == CkLockModeSet ? 0 : target;
            m->count = 0;
            m->lift = 0;
            m->shake = 0;
            m->busy = false;
            snprintf(m->header, sizeof(m->header), "%s", header ? header : "");
        },
        true);
}

void ck_lock_view_take(CkLockView* lock, char* out, size_t out_size) {
    if(out && out_size) snprintf(out, out_size, "%s", lock->combo.moves);
    ck_combo_clear(&lock->combo);
}

void ck_lock_view_set_cooloff(CkLockView* lock, uint32_t until_tick) {
    with_view_model(lock->view, CkLockModel * m, { m->cooloff_until = until_tick; }, true);
}

void ck_lock_view_spin(CkLockView* lock) {
    with_view_model(
        lock->view,
        CkLockModel * m,
        {
            m->busy = true;
            snprintf(m->header, sizeof(m->header), "Turning...");
        },
        true);
    ck_lock_play(lock, &ck_seq_spin);
}

static void ck_lock_set_lift(CkLockView* lock, uint8_t lift) {
    with_view_model(lock->view, CkLockModel * m, { m->lift = lift; }, true);
}

void ck_lock_view_open(CkLockView* lock) {
    ck_lock_set_header(lock, "Open");
    ck_lock_play(lock, &ck_seq_open);
    for(uint8_t lift = 1; lift <= CK_LOCK_LIFT_OPEN; lift++) {
        ck_lock_set_lift(lock, lift);
        furi_delay_ms(40);
    }
    furi_delay_ms(260);
}

void ck_lock_view_fail(CkLockView* lock, const char* header) {
    static const int8_t shakes[] = {4, -4, 3, -3, 2, -2, 1, 0};
    ck_combo_clear(&lock->combo);
    ck_lock_play(lock, &ck_seq_fail);
    with_view_model(
        lock->view,
        CkLockModel * m,
        {
            m->count = 0;
            snprintf(m->header, sizeof(m->header), "%s", header ? header : "");
        },
        true);
    for(size_t i = 0; i < COUNT_OF(shakes); i++) {
        with_view_model(lock->view, CkLockModel * m, { m->shake = shakes[i]; }, true);
        furi_delay_ms(35);
    }
    with_view_model(lock->view, CkLockModel * m, { m->busy = false; }, true);
}

void ck_lock_view_close(CkLockView* lock) {
    ck_lock_set_lift(lock, CK_LOCK_LIFT_OPEN);
    furi_delay_ms(120);
    ck_lock_play(lock, &ck_seq_close);
    furi_delay_ms(60);
    for(int lift = CK_LOCK_LIFT_OPEN - 1; lift >= 0; lift -= 2) {
        ck_lock_set_lift(lock, (uint8_t)lift);
        furi_delay_ms(25);
    }
    ck_lock_set_lift(lock, 0);
    with_view_model(lock->view, CkLockModel * m, { m->shake = 1; }, true);
    furi_delay_ms(40);
    with_view_model(lock->view, CkLockModel * m, { m->shake = 0; }, true);
}

void ck_lock_view_chime(CkLockView* lock) {
    ck_lock_set_header(lock, "Combo Set");
    ck_lock_play(lock, &ck_seq_chime);
    for(uint8_t lift = 1; lift <= CK_LOCK_LIFT_OPEN; lift++) {
        ck_lock_set_lift(lock, lift);
        furi_delay_ms(40);
    }
    furi_delay_ms(300);
}
