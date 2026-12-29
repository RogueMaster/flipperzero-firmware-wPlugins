#include "receiver.h"
#include "screens.h"
#include "gps_answer.h"
#include "../ink/ink.h"

#include <input/input.h>
#include <assets_icons.h>
#include <subghz_wardriving_icons.h>

#define UNLOCK_COUNT 3

#define SHOW_TIME_MS    500
#define SHOW_MESSAGE_MS 2000
#define HOLD_FRAME_MS   50

#define RSSI_MIN (-90.0f)

#define ROW_NAME_SIZE 44
#define ROW_NAME_X    15

// Fixed size, so that filling the list never needs memory a full history does not have
typedef struct {
    uint16_t id;
    uint16_t repeats;
    SubGhzGeoPoint heard;
    uint8_t type;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
    char name[ROW_NAME_SIZE];
} SubGhzReceiverRow;

static const Icon* type_icon(uint8_t type) {
    switch(type) {
    case SubGhzProtocolTypeStatic:
        return &I_Static_9x7;
    case SubGhzProtocolTypeDynamic:
        return &I_Dynamic_9x7;
    case SubGhzProtocolTypeBinRAW:
        return &I_Raw_9x7;
    default:
        return &I_Quest_7x8;
    }
}

typedef enum {
    LockHintNone,
    LockHintLocked,
    LockHintHowTo,
    LockHintUnlocked,
} LockHint;

struct SubGhzViewReceiver {
    View* view;
    FuriTimer* lock_timer;
    FuriTimer* hold_timer;
    bool lock;
    uint8_t lock_count;
    SubGhzViewReceiverCallback callback;
    void* context;
};

typedef struct {
    SubGhzReceiverStatus status;
    SubGhzReceiverRow rows[SUBGHZ_HISTORY_MAX];
    InkList list;
    uint16_t count;

    InkHold hold; // of Right
    uint16_t picked;
    bool pinned; // OK or Right is down, so the cursor stays where it is
    bool sending;
    uint32_t time_at; // since when the row under the cursor shows its time
    LockHint lock_hint;
    uint8_t rssi;

    const char* message_title;
    const char* message_info;
    uint32_t message_at;
    bool message_failure;
    bool message_waits; // for this view to be seen
} SubGhzViewReceiverModel;

void subghz_view_receiver_set_rows(SubGhzViewReceiver* subghz_receiver, SubGhzHistory* history) {
    furi_assert(subghz_receiver);
    with_view_model(
        subghz_receiver->view,
        SubGhzViewReceiverModel * model,
        {
            // The cursor stays on its signal, wherever that went. On the last one it stays last,
            // to show what comes in
            const uint16_t id = model->count ? model->rows[model->list.selected].id : 0;
            const bool last = !model->pinned && (model->list.selected + 1 >= model->count);

            model->count = subghz_wardriving_history_get_count(history);
            for(uint16_t i = 0; i < model->count; i++) {
                SubGhzReceiverRow* row = &model->rows[i];
                const DateTime at = subghz_wardriving_history_get_datetime(history, i);
                row->id = subghz_wardriving_history_get_id(history, i);
                row->repeats = subghz_wardriving_history_get_repeats(history, i);
                row->heard = subghz_wardriving_history_get_point(history, i);
                row->type = subghz_wardriving_history_get_type_protocol(history, i);
                row->hour = at.hour;
                row->minute = at.minute;
                row->second = at.second;
                strlcpy(
                    row->name,
                    subghz_wardriving_history_get_row_text(history, i),
                    sizeof(row->name));
            }

            uint16_t idx;
            if(last) {
                model->list.selected = UINT16_MAX;
            } else if(subghz_wardriving_history_find(history, id, &idx)) {
                model->list.selected = idx;
            }
            ink_list_move(&model->list, 0, model->count, INK_ROWS_KEYS);
            if(model->count && (model->rows[model->list.selected].id != id)) {
                model->time_at = furi_get_tick();
            }
        },
        true);
}

void subghz_view_receiver_set_status(
    SubGhzViewReceiver* subghz_receiver,
    const SubGhzReceiverStatus* status) {
    furi_assert(subghz_receiver);
    with_view_model(
        subghz_receiver->view, SubGhzViewReceiverModel * model, { model->status = *status; }, true);
}

void subghz_receiver_rssi(SubGhzViewReceiver* subghz_receiver, float rssi) {
    furi_assert(subghz_receiver);
    with_view_model(
        subghz_receiver->view,
        SubGhzViewReceiverModel * model,
        { model->rssi = (rssi < RSSI_MIN) ? 0 : (uint8_t)(rssi - RSSI_MIN); },
        false);
}

void subghz_view_receiver_set_sending(SubGhzViewReceiver* subghz_receiver, bool sending) {
    furi_assert(subghz_receiver);
    with_view_model(
        subghz_receiver->view,
        SubGhzViewReceiverModel * model,
        { model->sending = sending; },
        sending);
}

// A message is over by itself, nothing has to take it away
static bool has_message(const SubGhzViewReceiverModel* model) {
    return model->message_title && (furi_get_tick() - model->message_at < SHOW_MESSAGE_MS) &&
           (model->message_failure || (model->status.room == SubGhzHistoryRoomLeft));
}

void subghz_view_receiver_show_message(
    SubGhzViewReceiver* subghz_receiver,
    const char* title,
    const char* info,
    bool failure) {
    furi_assert(subghz_receiver);
    // Without a redraw: ignored signals come by the dozen, and the next tick draws anyway
    with_view_model(
        subghz_receiver->view,
        SubGhzViewReceiverModel * model,
        {
            const bool failure_shows = model->message_waits ||
                                       (model->message_failure && has_message(model));
            if(failure || !failure_shows) {
                model->message_title = title;
                model->message_info = info;
                model->message_at = furi_get_tick();
                model->message_failure = failure;
                model->message_waits = failure;
            }
        },
        false);
}

void subghz_view_receiver_drop_message(SubGhzViewReceiver* subghz_receiver) {
    furi_assert(subghz_receiver);
    with_view_model(
        subghz_receiver->view,
        SubGhzViewReceiverModel * model,
        {
            model->message_title = NULL;
            model->message_waits = false;
        },
        false);
}

static void
    subghz_view_receiver_set_lock_hint(SubGhzViewReceiver* subghz_receiver, LockHint hint) {
    with_view_model(
        subghz_receiver->view, SubGhzViewReceiverModel * model, { model->lock_hint = hint; }, true);
}

void subghz_view_receiver_set_lock(SubGhzViewReceiver* subghz_receiver, bool lock) {
    furi_assert(subghz_receiver);
    subghz_receiver->lock_count = 0;
    subghz_receiver->lock = lock;
    subghz_view_receiver_set_lock_hint(subghz_receiver, lock ? LockHintLocked : LockHintNone);
    if(lock) furi_timer_start(subghz_receiver->lock_timer, 1000);
}

void subghz_view_receiver_set_callback(
    SubGhzViewReceiver* subghz_receiver,
    SubGhzViewReceiverCallback callback,
    void* context) {
    furi_assert(subghz_receiver);
    furi_assert(callback);
    subghz_receiver->callback = callback;
    subghz_receiver->context = context;
}

// The meter of the firmware's Read, cut off before end
static void draw_rssi(Canvas* canvas, uint8_t rssi, int32_t y, int32_t end) {
    for(uint8_t i = 1; (i < rssi) && (48 + i < end); i++) {
        if(i % 5) {
            canvas_draw_dot(canvas, 46 + i, y);
            canvas_draw_dot(canvas, 47 + i, y + 1);
            canvas_draw_dot(canvas, 46 + i, y + 2);
        }
    }
}

// Next to Config. Returns false if the lock has nothing to say
static bool draw_lock(Canvas* canvas, const SubGhzViewReceiverModel* model, int32_t base) {
    const bool locked = model->lock_hint == LockHintLocked;
    if(!locked && (model->lock_hint != LockHintUnlocked)) return false;
    canvas_draw_icon(canvas, 64, base - 7, locked ? &I_Lock_7x8 : &I_Unlock_7x8);
    canvas_draw_str(canvas, 74, base, locked ? "Locked" : "Unlocked");
    return true;
}

// Nothing received yet: the screen of the firmware's Read
static void draw_scanning(Canvas* canvas, const SubGhzViewReceiverModel* model) {
    const SubGhzReceiverStatus* status = &model->status;
    // What failed takes the whole line for its two seconds, or it would be cut short
    const bool failure = model->message_failure && has_message(model) &&
                         (model->lock_hint == LockHintNone);
    if(!failure) ink_keys(canvas, "Config", NULL, NULL);
    canvas_draw_icon(canvas, 0, 0, status->external ? &I_Fishing_123x52 : &I_Scanning_123x52);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(
        canvas,
        59,
        46,
        (status->repeater != SubGhzRepeaterStateOff) ? "Repeater..." :
        status->hopping                              ? "Hopper scan..." :
                                                       "Fixed scan...");
    if(status->bin_raw) canvas_draw_icon(canvas, 118, 17, &I_Cos_9x7);
    draw_rssi(canvas, model->rssi, 50, INK_W);

    canvas_set_font(canvas, FontSecondary);
    char text[48];
    snprintf(
        text, sizeof(text), "%s        Mod: %s", status->external ? "Ext" : "Int", status->preset);
    canvas_draw_str_aligned(canvas, 125, 7, AlignRight, AlignBottom, text);

    if(draw_lock(canvas, model, 62)) return;
    if(has_message(model)) {
        snprintf(text, sizeof(text), "%s: %s", model->message_title, model->message_info);
        const int32_t x = failure ? 2 : 44;
        ink_str_fit(canvas, x, 62, text, INK_W - x);
        return;
    }
    if(status->room != SubGhzHistoryRoomLeft) {
        canvas_draw_str(canvas, 44, 62, "Memory full");
        return;
    }

    snprintf(text, sizeof(text), "%s MHz", status->frequency);
    canvas_draw_str(canvas, 44, 62, text);
    // The pin of the map: with a number it is ready, blinking it searches, with a mark it failed
    const SubGhzGpsState gps = status->gps.state;
    if(gps == SubGhzGpsStateOff) return;
    const bool waiting = subghz_gps_answer_is_waiting(gps);
    if(!waiting || ((furi_get_tick() / 500) % 2)) canvas_draw_icon(canvas, 118, 54, &I_Sats_6x9);
    if(waiting) return;
    text[0] = '\0';
    if(gps != SubGhzGpsStateReady) {
        strlcpy(text, "!", sizeof(text));
    } else if(status->gps.satellites > 0) {
        snprintf(text, sizeof(text), "%d", status->gps.satellites);
    }
    canvas_draw_str_aligned(canvas, 114, 62, AlignRight, AlignBottom, text);
}

// "x3 Nice FloR-S 4B7C9/1". What tells two remotes apart is the serial number, so everything else
// gives way to it: the button first, then the end of the name
static void draw_row_name(
    Canvas* canvas,
    const SubGhzReceiverRow* row,
    int32_t y,
    int32_t width,
    bool with_button) {
    char repeats[8] = "";
    if(row->repeats) {
        snprintf(repeats, sizeof(repeats), "x%u ", MIN(row->repeats + 1u, 9999u));
    }

    const char* name = row->name;
    size_t length = strcspn(name, "\t\v");
    const bool can_cut = name[length] == '\t'; // others say nothing when they are cut
    const char* serial = &name[length];
    if(*serial) serial++;
    const size_t button = strcspn(serial, "/");
    size_t serial_length = with_button ? strlen(serial) : button;

    char text[sizeof(repeats) + ROW_NAME_SIZE + 4];
    size_t shown = length;
    while(true) {
        snprintf(
            text,
            sizeof(text),
            "%s%.*s%s%s%.*s",
            repeats,
            (int)shown,
            name,
            (shown < length) ? ".." : "",
            (*serial && shown) ? " " : "",
            (int)serial_length,
            serial);
        if(canvas_string_width(canvas, text) <= width) break;
        if(serial_length > button) {
            serial_length = button;
        } else if(!*serial || !shown) {
            break; // cut at its end
        } else if(!can_cut || (shown <= 2)) {
            // Not even a piece of the name fits
            length = shown = 0;
        } else if((shown == length) && !strncmp(name, "KL ", 3)) {
            // Only says that it is a KeeLoq, and the maker says more
            name += 3;
            length -= 3;
            shown = length;
        } else {
            do {
                shown--;
            } while((shown > 2) && strchr(" .-_", name[shown - 1]));
        }
    }
    ink_str_fit(canvas, ROW_NAME_X, y, text, width);
}

static void draw_row(Canvas* canvas, const SubGhzViewReceiverModel* model, uint8_t slot) {
    const uint16_t idx = model->list.offset + slot;
    const SubGhzReceiverRow* row = &model->rows[idx];
    const bool selected = idx == model->list.selected;
    const int32_t y = INK_BODY_Y + slot * INK_ROW_H;
    const int32_t width = (model->count > INK_ROWS_KEYS) ? INK_W - 5 : INK_W;
    int32_t right = width - 2;

    canvas_draw_icon(canvas, 3, y + 2, type_icon(row->type));
    canvas_set_font(canvas, FontSecondary);

    const bool has_distance = (model->status.gps.state == SubGhzGpsStateReady) &&
                              subghz_geo_is_known(row->heard);
    if(has_distance) {
        char number[8];
        char distance[12];
        const char* unit = subghz_geo_format_distance(
            number, sizeof(number), subghz_geo_way(model->status.gps.here, row->heard).meters);
        snprintf(distance, sizeof(distance), "%s%s", number, unit);
        right -= canvas_string_width(canvas, distance);
        canvas_draw_str(canvas, right, y + 9, distance);
        right -= 3;
    }

    if(selected && (furi_get_tick() - model->time_at < SHOW_TIME_MS)) {
        char time[12];
        snprintf(time, sizeof(time), "%02u:%02u:%02u", row->hour, row->minute, row->second);
        canvas_draw_str(canvas, ROW_NAME_X, y + 9, time);
    } else {
        draw_row_name(canvas, row, y + 9, right - ROW_NAME_X, !has_distance);
    }
    if(selected) ink_focus(canvas, 0, y, width, INK_ROW_H);
}

static void draw_list_header(Canvas* canvas, const SubGhzViewReceiverModel* model) {
    const SubGhzReceiverStatus* status = &model->status;
    if(has_message(model)) {
        ink_header(canvas, model->message_title, model->message_info);
        return;
    }
    if(status->room != SubGhzHistoryRoomLeft) {
        ink_header(
            canvas,
            (status->room == SubGhzHistoryRoomNoRow) ? "List full" : "Memory full",
            "New ones lost");
        return;
    }

    char title[20];
    if(status->repeater != SubGhzRepeaterStateOff) {
        strlcpy(title, "Repeater", sizeof(title));
    } else if(status->hopping) {
        strlcpy(title, "Hopping", sizeof(title));
    } else {
        snprintf(title, sizeof(title), "%s %.2s", status->frequency, status->preset);
    }
    char info[16];
    subghz_gps_answer_brief(&status->gps, info, sizeof(info));
    ink_header(canvas, title, info);
    if(status->gps.state == SubGhzGpsStateReady) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_icon(
            canvas, INK_W - 2 - canvas_string_width(canvas, info) - 9, 2, &I_Sats_6x9);
    }
}

static void draw_list_bottom(Canvas* canvas, const SubGhzViewReceiverModel* model) {
    if(model->sending) {
        subghz_screen_draw_sending(canvas);
        return;
    }
    if(model->hold.down) {
        ink_keys_hold(canvas, "Delete", ink_hold_progress(&model->hold, furi_get_tick()));
        return;
    }
    if(model->status.room != SubGhzHistoryRoomLeft) {
        ink_keys(canvas, "Config", NULL, "Delete");
        canvas_draw_str(canvas, 58, 61, "Hold");
        return;
    }

    ink_keys(canvas, "Config", NULL, NULL);
    if(draw_lock(canvas, model, 61)) return;

    char count[8];
    snprintf(count, sizeof(count), "#%u", model->count);
    const int32_t x = 126 - canvas_string_width(canvas, count);
    canvas_draw_str(canvas, x, 61, count);
    draw_rssi(canvas, model->rssi, 57, x - 3);
}

static void draw_how_to_unlock(Canvas* canvas) {
    const int32_t top = ink_sheet(canvas, 108, 46);
    canvas_draw_icon(canvas, 13, top + 3, &I_WarningDolphin_45x42);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 62, top + 13, "Locked");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 62, top + 24, "To unlock:");
    for(int32_t i = 0; i < UNLOCK_COUNT; i++) {
        canvas_draw_icon(canvas, 62 + i * 14, top + 30, &I_Pin_back_arrow_10x8);
    }
}

static void subghz_view_receiver_draw(Canvas* canvas, void* context) {
    SubGhzViewReceiverModel* model = context;
    if(model->message_waits) {
        model->message_waits = false;
        model->message_at = furi_get_tick();
    }
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(model->count) {
        draw_list_header(canvas, model);
        for(uint8_t slot = 0; (slot < INK_ROWS_KEYS) && (model->list.offset + slot < model->count);
            slot++) {
            draw_row(canvas, model, slot);
        }
        ink_scrollbar(canvas, &model->list, model->count, INK_ROWS_KEYS);
        draw_list_bottom(canvas, model);
    } else {
        draw_scanning(canvas, model);
    }
    if(model->lock_hint == LockHintHowTo) draw_how_to_unlock(canvas);
}

static void subghz_view_receiver_lock_callback(void* context) {
    SubGhzViewReceiver* subghz_receiver = context;
    subghz_view_receiver_set_lock_hint(subghz_receiver, LockHintNone);
    if(subghz_receiver->lock_count < UNLOCK_COUNT) {
        subghz_receiver->callback(
            SubGhzCustomEventViewReceiverOffDisplay, subghz_receiver->context);
    }
    subghz_receiver->lock_count = 0;
}

// Draws the bar while it fills
static void subghz_view_receiver_hold_callback(void* context) {
    SubGhzViewReceiver* subghz_receiver = context;
    with_view_model(
        subghz_receiver->view, SubGhzViewReceiverModel * model, { UNUSED(model); }, true);
}

static void
    subghz_view_receiver_input_locked(SubGhzViewReceiver* subghz_receiver, InputEvent* event) {
    subghz_view_receiver_set_lock_hint(subghz_receiver, LockHintHowTo);
    if(subghz_receiver->lock_count == 0) furi_timer_start(subghz_receiver->lock_timer, 1000);
    if((event->key == InputKeyBack) && (event->type == InputTypeShort)) {
        subghz_receiver->lock_count++;
    }
    if(subghz_receiver->lock_count >= UNLOCK_COUNT) {
        subghz_receiver->callback(SubGhzCustomEventViewReceiverUnlock, subghz_receiver->context);
        subghz_view_receiver_set_lock_hint(subghz_receiver, LockHintUnlocked);
        subghz_receiver->lock = false;
        furi_timer_start(subghz_receiver->lock_timer, 650);
    }
}

// OK and Right act on the signal that is under the cursor when they go down
static void
    subghz_view_receiver_input_press(SubGhzViewReceiver* subghz_receiver, InputKey key, bool down) {
    bool holds = false;
    with_view_model(
        subghz_receiver->view,
        SubGhzViewReceiverModel * model,
        {
            // Any other key lets go of Right as well
            holds = down && (key == InputKeyRight) && model->count && !model->sending;
            ink_hold_set(&model->hold, holds, furi_get_tick());
            if((key == InputKeyOk) || (key == InputKeyRight)) {
                model->pinned = down;
                if(down) model->picked = model->count ? model->rows[model->list.selected].id : 0;
            }
        },
        true);
    if(holds) {
        furi_timer_start(subghz_receiver->hold_timer, HOLD_FRAME_MS);
    } else {
        furi_timer_stop(subghz_receiver->hold_timer);
    }
}

static bool subghz_view_receiver_input(InputEvent* event, void* context) {
    furi_assert(context);
    SubGhzViewReceiver* subghz_receiver = context;

    if(subghz_receiver->lock) {
        subghz_view_receiver_input_locked(subghz_receiver, event);
        return true;
    }
    if(event->key == InputKeyBack) return false;

    if((event->type == InputTypePress) || (event->type == InputTypeRelease) ||
       ((event->type == InputTypeShort) && (event->key == InputKeyRight))) {
        subghz_view_receiver_input_press(
            subghz_receiver, event->key, event->type == InputTypePress);
    }

    const bool moves = ((event->key == InputKeyUp) || (event->key == InputKeyDown)) &&
                       ((event->type == InputTypeShort) || (event->type == InputTypeRepeat));
    bool signals = false;
    with_view_model(
        subghz_receiver->view,
        SubGhzViewReceiverModel * model,
        {
            signals = model->count > 0;
            if(moves && !model->sending) {
                ink_list_move(
                    &model->list, (event->key == InputKeyUp) ? -1 : 1, model->count, INK_ROWS_KEYS);
            }
            if(moves) model->time_at = furi_get_tick();
        },
        moves);

    if((event->key == InputKeyLeft) && (event->type == InputTypeShort)) {
        subghz_receiver->callback(SubGhzCustomEventViewReceiverConfig, subghz_receiver->context);
    } else if((event->key == InputKeyOk) && signals) {
        if(event->type == InputTypeShort) {
            subghz_receiver->callback(SubGhzCustomEventViewReceiverOK, subghz_receiver->context);
        } else if(event->type == InputTypeLong) {
            subghz_receiver->callback(
                SubGhzCustomEventViewReceiverOKLong, subghz_receiver->context);
        } else if(event->type == InputTypeRelease) {
            subghz_receiver->callback(
                SubGhzCustomEventViewReceiverOKRelease, subghz_receiver->context);
        }
    }
    return true;
}

static void subghz_view_receiver_enter(void* context) {
    SubGhzViewReceiver* subghz_receiver = context;
    with_view_model(
        subghz_receiver->view,
        SubGhzViewReceiverModel * model,
        { model->time_at = furi_get_tick(); },
        true);
}

static void subghz_view_receiver_exit(void* context) {
    SubGhzViewReceiver* subghz_receiver = context;
    furi_timer_stop(subghz_receiver->lock_timer);
    furi_timer_stop(subghz_receiver->hold_timer);
    with_view_model(
        subghz_receiver->view,
        SubGhzViewReceiverModel * model,
        {
            ink_hold_set(&model->hold, false, 0);
            model->pinned = false;
            model->sending = false;
        },
        false);
}

SubGhzViewReceiver* subghz_view_receiver_alloc(void) {
    SubGhzViewReceiver* subghz_receiver = malloc(sizeof(SubGhzViewReceiver));
    subghz_receiver->view = view_alloc();
    view_allocate_model(
        subghz_receiver->view, ViewModelTypeLocking, sizeof(SubGhzViewReceiverModel));
    view_set_context(subghz_receiver->view, subghz_receiver);
    view_set_draw_callback(subghz_receiver->view, subghz_view_receiver_draw);
    view_set_input_callback(subghz_receiver->view, subghz_view_receiver_input);
    view_set_enter_callback(subghz_receiver->view, subghz_view_receiver_enter);
    view_set_exit_callback(subghz_receiver->view, subghz_view_receiver_exit);

    subghz_receiver->lock_timer =
        furi_timer_alloc(subghz_view_receiver_lock_callback, FuriTimerTypeOnce, subghz_receiver);
    subghz_receiver->hold_timer = furi_timer_alloc(
        subghz_view_receiver_hold_callback, FuriTimerTypePeriodic, subghz_receiver);
    return subghz_receiver;
}

void subghz_view_receiver_free(SubGhzViewReceiver* subghz_receiver) {
    furi_assert(subghz_receiver);
    furi_timer_free(subghz_receiver->lock_timer);
    furi_timer_free(subghz_receiver->hold_timer);
    view_free(subghz_receiver->view);
    free(subghz_receiver);
}

View* subghz_view_receiver_get_view(SubGhzViewReceiver* subghz_receiver) {
    furi_assert(subghz_receiver);
    return subghz_receiver->view;
}

uint16_t subghz_view_receiver_get_picked(SubGhzViewReceiver* subghz_receiver) {
    furi_assert(subghz_receiver);
    uint16_t id;
    with_view_model(
        subghz_receiver->view, SubGhzViewReceiverModel * model, { id = model->picked; }, false);
    return id;
}

bool subghz_view_receiver_take_held(SubGhzViewReceiver* subghz_receiver) {
    furi_assert(subghz_receiver);
    bool held;
    with_view_model(
        subghz_receiver->view,
        SubGhzViewReceiverModel * model,
        {
            held = ink_hold_progress(&model->hold, furi_get_tick()) >= 1.0f;
            if(held) ink_hold_set(&model->hold, false, 0);
        },
        held);
    if(held) furi_timer_stop(subghz_receiver->hold_timer);
    return held;
}

void subghz_view_receiver_set_selected(SubGhzViewReceiver* subghz_receiver, uint16_t id) {
    furi_assert(subghz_receiver);
    with_view_model(
        subghz_receiver->view,
        SubGhzViewReceiverModel * model,
        {
            for(uint16_t i = 0; i < model->count; i++) {
                if(model->rows[i].id == id) model->list.selected = i;
            }
            ink_list_move(&model->list, 0, model->count, INK_ROWS_KEYS);
        },
        true);
}
