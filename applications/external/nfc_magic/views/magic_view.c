#include "magic_view.h"

#include <furi.h>

#define FRAME_HOLD_MS (50)
#define FRAME_BUSY_MS (100)

// An event is the tag of its screen above the event itself
#define EVENT_BITS (8)
#define EVENT_MASK ((1u << EVENT_BITS) - 1)

struct MagicView {
    View* view;
    FuriTimer* timer;
    FuriString* text;
    MagicViewCallback callback;
    void* context;
    uint8_t pressed; // a bit for each key that went down on this screen
    uint16_t tag; // of the screen that is shown, never 0
};

static void magic_view_draw_callback(Canvas* canvas, void* model) {
    magic_draw(canvas, model, furi_get_tick());
}

// Moves the busy bar and the bar of a hold, and ends the hold once it is long enough
static void magic_view_timer_callback(void* context) {
    MagicView* instance = context;
    bool held = false;
    uint32_t tag = 0;
    with_view_model(
        instance->view,
        MagicModel * model,
        {
            tag = instance->tag;
            model->phase++;
            held = ink_hold_progress(&model->hold, furi_get_tick()) >= 1.f;
            if(held) ink_hold_set(&model->hold, false, 0);
        },
        true);
    if(held) instance->callback(instance->context, (tag << EVENT_BITS) | MagicViewEventHeld);
}

static void magic_view_set_hold(MagicView* instance, bool down) {
    with_view_model(
        instance->view,
        MagicModel * model,
        { ink_hold_set(&model->hold, down, furi_get_tick()); },
        true);
    if(down) {
        furi_timer_start(instance->timer, FRAME_HOLD_MS);
    } else {
        furi_timer_stop(instance->timer);
    }
}

// Not for a screen without a hold: the timer moves its busy bar
static void magic_view_stop_hold(MagicView* instance) {
    bool holds = false;
    with_view_model(
        instance->view, MagicModel * model, { holds = model->hold_action != NULL; }, false);
    if(holds) magic_view_set_hold(instance, false);
}

// Up and Down. True when there is something on the screen for them to move.
static bool magic_view_move(MagicModel* model, int32_t delta) {
    const uint8_t rows = magic_draw_get_rows(model);
    if(model->screen == MagicScreenList) {
        ink_list_move(&model->list.position, delta, model->list.count, rows);
        return true;
    }
    if(model->screen == MagicScreenText) {
        // No cursor here, and no wrapping around: the end of the text should feel like one
        InkList* position = &model->text.position;
        const int32_t last = model->text.count > rows ? model->text.count - rows : 0;
        position->offset = CLAMP((int32_t)position->offset + delta, last, 0);
        return true;
    }
    return false;
}

// The event a short press stands for, or false when nothing on the screen names that key
static bool magic_view_get_event(const MagicModel* model, InputKey key, uint32_t* event) {
    if(key == InputKeyOk && model->screen == MagicScreenList && model->list.count) {
        *event = model->list.items[model->list.position.selected].id;
        return true;
    }
    if(key == InputKeyLeft && (model->left || model->hold_action)) {
        *event = MagicViewEventLeft;
        return true;
    }
    if(key == InputKeyOk && model->ok) {
        *event = MagicViewEventOk;
        return true;
    }
    if(key == InputKeyRight && model->right) {
        *event = MagicViewEventRight;
        return true;
    }
    return false;
}

static bool magic_view_input_callback(InputEvent* input, void* context) {
    MagicView* instance = context;
    if(input->key == InputKeyBack) {
        // It leaves once it is let go, so the hold has to end before that
        if(input->type == InputTypePress) magic_view_stop_hold(instance);
        return false;
    }

    // The rest of a press that began on the screen before says nothing here
    const uint8_t key = 1u << input->key;
    if(input->type == InputTypePress) instance->pressed |= key;
    if(!(instance->pressed & key)) return true;
    if(input->type == InputTypeRelease) instance->pressed &= ~key;

    const bool is_short = (input->type == InputTypeShort);
    const bool is_step = is_short || (input->type == InputTypeRepeat);
    bool holds = false;
    bool hold_key = false;
    bool moved = false;
    bool named = false;
    uint32_t event = 0;
    with_view_model(
        instance->view,
        MagicModel * model,
        {
            holds = model->hold_action != NULL;
            hold_key = holds && (model->hold_key == input->key);
            if(is_step && (input->key == InputKeyUp || input->key == InputKeyDown)) {
                moved = magic_view_move(model, (input->key == InputKeyUp) ? -1 : 1);
            }
            if(is_short) named = magic_view_get_event(model, input->key, &event);
        },
        moved);

    // Letting go stops the hold, and so does any other key
    if(holds && (input->type == InputTypePress || input->type == InputTypeRelease)) {
        magic_view_set_hold(instance, hold_key && input->type == InputTypePress);
    }
    if(named) {
        instance->callback(instance->context, ((uint32_t)instance->tag << EVENT_BITS) | event);
    }
    return true;
}

static void magic_view_enter_callback(void* context) {
    MagicView* instance = context;
    bool animated = false;
    with_view_model(
        instance->view,
        MagicModel * model,
        {
            animated = (model->screen == MagicScreenCard) ||
                       (model->screen == MagicScreenProgress && !model->progress.total);
        },
        false);
    if(animated) furi_timer_start(instance->timer, FRAME_BUSY_MS);
}

// Also called when the next screen is another one of this view
static void magic_view_exit_callback(void* context) {
    MagicView* instance = context;
    instance->pressed = 0;
    with_view_model(
        instance->view,
        MagicModel * model,
        {
            UNUSED(model);
            if(++instance->tag == 0) instance->tag = 1;
        },
        false);
    magic_view_set_hold(instance, false);
}

MagicView* magic_view_alloc(MagicViewCallback callback, void* context) {
    furi_assert(callback);

    MagicView* instance = malloc(sizeof(MagicView));
    instance->callback = callback;
    instance->context = context;
    instance->tag = 1;
    instance->text = furi_string_alloc();
    instance->timer = furi_timer_alloc(magic_view_timer_callback, FuriTimerTypePeriodic, instance);
    instance->view = view_alloc();
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(MagicModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, magic_view_draw_callback);
    view_set_input_callback(instance->view, magic_view_input_callback);
    view_set_enter_callback(instance->view, magic_view_enter_callback);
    view_set_exit_callback(instance->view, magic_view_exit_callback);
    return instance;
}

void magic_view_free(MagicView* instance) {
    furi_assert(instance);

    furi_timer_free(instance->timer);
    view_free(instance->view);
    furi_string_free(instance->text);
    free(instance);
}

View* magic_view_get_view(MagicView* instance) {
    furi_assert(instance);
    return instance->view;
}

bool magic_view_take_event(MagicView* instance, uint32_t* event) {
    furi_assert(instance);
    furi_assert(event);

    const uint32_t tag = *event >> EVENT_BITS;
    *event &= EVENT_MASK;
    return tag == 0 || tag == instance->tag;
}

MagicModel*
    magic_view_open(MagicView* instance, MagicScreen screen, const char* title, const char* info) {
    MagicModel* model = magic_view_lock(instance);
    memset(model, 0, sizeof(MagicModel));
    furi_string_reset(instance->text);
    model->screen = screen;
    model->title = title;
    if(info) strlcpy(model->info, info, sizeof(model->info));
    return model;
}

MagicModel* magic_view_lock(MagicView* instance) {
    furi_assert(instance);
    return view_get_model(instance->view);
}

void magic_view_set_progress(MagicView* instance, uint16_t done, uint16_t total) {
    furi_assert(instance);

    bool changed = false;
    bool counts = false; // from now on
    with_view_model(
        instance->view,
        MagicModel * model,
        {
            changed = model->progress.done != done || model->progress.total != total;
            counts = !model->progress.total && total;
            model->progress.done = done;
            model->progress.total = total;
        },
        changed);
    // The busy bar has made way for the count, so nothing is left for the timer to move
    if(counts) furi_timer_stop(instance->timer);
}

MagicScreen magic_view_get_screen(MagicView* instance) {
    furi_assert(instance);

    MagicScreen screen;
    with_view_model(instance->view, MagicModel * model, { screen = model->screen; }, false);
    return screen;
}

FuriString* magic_view_get_text(MagicView* instance) {
    furi_assert(instance);
    return instance->text;
}

void magic_view_commit(MagicView* instance) {
    furi_assert(instance);

    MagicModel* model = view_get_model(instance->view);
    if(model->screen == MagicScreenText) {
        model->text.lines = furi_string_get_cstr(instance->text);
        model->text.count = 0;
        for(const char* line = model->text.lines; line && *line; model->text.count++) {
            line = strchr(line, '\n');
            if(line) line++;
        }
    }
    // Once for the lock above and once for the caller's
    view_commit_model(instance->view, false);
    view_commit_model(instance->view, true);
}
