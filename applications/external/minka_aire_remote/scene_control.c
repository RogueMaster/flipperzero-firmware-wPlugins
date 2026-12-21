#include "minka_aire.h"

#include <gui/elements.h>

typedef enum {
    RowLight,
    RowFan,
    RowRoom,
    RowCount,
} Row;

typedef enum {
    ControlEventManageRooms,
    ControlEventPress,
    ControlEventRelease,
} ControlEvent;

typedef struct {
    const char* name;
    MinkaButton button;
} Option;

static const Option lights[] = {
    {"Lower", MinkaButtonLowerLight},
    {"Upper", MinkaButtonUpperLight},
};

static const Option fans[] = {
    {"Off", MinkaButtonFanOff},
    {"Low", MinkaButtonFanLow},
    {"Medium", MinkaButtonFanMedium},
    {"High", MinkaButtonFanHigh},
};

typedef struct {
    MinkaRooms* rooms;
    uint8_t row;
    uint8_t light;
    uint8_t fan;
} ControlModel;

// ---- View ----
//
// Looks like the firmware's VariableItemList, which can't be used because it has a narrow
// fixed width for values, doesn't wrap around, and doesn't report how long OK is held. The
// title is drawn like a Submenu's header.

#define TITLE         "Minka-Aire Remote"
#define TITLE_HEIGHT  16
#define ROW_HEIGHT    16
#define ROW_WIDTH     128
#define LABEL_X       6
#define LEFT_ARROW_X  36
#define RIGHT_ARROW_X 121
#define VALUE_CENTER  ((LEFT_ARROW_X + RIGHT_ARROW_X) / 2 + 2)
#define VALUE_WIDTH   (RIGHT_ARROW_X - LEFT_ARROW_X - 8)

static void control_draw_row(
    Canvas* canvas,
    uint8_t row,
    bool selected,
    const char* label,
    const char* value,
    bool arrows) {
    int32_t top = TITLE_HEIGHT + row * ROW_HEIGHT;
    int32_t baseline = top + ROW_HEIGHT - 4;

    canvas_set_color(canvas, ColorBlack);
    if(selected) {
        elements_slightly_rounded_box(canvas, 0, top + 1, ROW_WIDTH, ROW_HEIGHT - 2);
        canvas_set_color(canvas, ColorWhite);
    }

    canvas_draw_str(canvas, LABEL_X, baseline, label);
    if(arrows) {
        canvas_draw_str(canvas, LEFT_ARROW_X, baseline, "<");
        canvas_draw_str(canvas, RIGHT_ARROW_X, baseline, ">");
    }

    FuriString* text = furi_string_alloc_set_str(value);
    elements_string_fit_width(canvas, text, VALUE_WIDTH);
    canvas_draw_str_aligned(
        canvas, VALUE_CENTER, baseline, AlignCenter, AlignBottom, furi_string_get_cstr(text));
    furi_string_free(text);
}

static void control_draw(Canvas* canvas, void* _model) {
    const ControlModel* model = _model;
    const MinkaRooms* rooms = model->rooms;
    uint8_t row = model->row;

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 4, 11, TITLE);
    canvas_set_font(canvas, FontSecondary);
    control_draw_row(canvas, RowLight, row == RowLight, "Light", lights[model->light].name, true);
    control_draw_row(canvas, RowFan, row == RowFan, "Fan", fans[model->fan].name, true);
    control_draw_row(
        canvas,
        RowRoom,
        row == RowRoom,
        "Room",
        rooms->items[rooms->selected].name,
        rooms->count > 1);
}

static uint8_t control_step(uint8_t index, int8_t step, uint8_t count) {
    return (index + count + step) % count;
}

static void control_change_value(MinkaApp* app, ControlModel* model, int8_t step) {
    switch(model->row) {
    case RowLight:
        model->light = control_step(model->light, step, COUNT_OF(lights));
        break;
    case RowFan:
        model->fan = control_step(model->fan, step, COUNT_OF(fans));
        break;
    case RowRoom:
        if(model->rooms->count > 1) {
            model->rooms->selected =
                control_step(model->rooms->selected, step, model->rooms->count);
            app->rooms_changed = true;
        }
        break;
    }
}

static void control_input_ok(MinkaApp* app, const InputEvent* event) {
    uint8_t row;
    MinkaButton button;
    with_view_model(
        app->control_view,
        ControlModel * model,
        {
            row = model->row;
            button = row == RowLight ? lights[model->light].button : fans[model->fan].button;
        },
        false);

    // The row can change while OK is held, so the press decides who gets the rest of it
    if(event->type == InputTypePress) {
        app->ok_held = row != RowRoom;
        app->pressed_button = button;
    }

    if(app->ok_held) {
        if(event->type == InputTypePress) {
            view_dispatcher_send_custom_event(app->view_dispatcher, ControlEventPress);
        } else if(event->type == InputTypeRelease) {
            app->ok_held = false;
            view_dispatcher_send_custom_event(app->view_dispatcher, ControlEventRelease);
        }
    } else if(event->type == InputTypeShort && row == RowRoom) {
        view_dispatcher_send_custom_event(app->view_dispatcher, ControlEventManageRooms);
    }
}

static bool control_input(InputEvent* event, void* context) {
    MinkaApp* app = context;
    if(event->key == InputKeyBack) return false;
    if(event->key == InputKeyOk) {
        control_input_ok(app, event);
        return true;
    }
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return true;

    with_view_model(
        app->control_view,
        ControlModel * model,
        {
            if(event->key == InputKeyUp) {
                model->row = control_step(model->row, -1, RowCount);
            } else if(event->key == InputKeyDown) {
                model->row = control_step(model->row, 1, RowCount);
            } else if(event->key == InputKeyLeft) {
                control_change_value(app, model, -1);
            } else if(event->key == InputKeyRight) {
                control_change_value(app, model, 1);
            }
        },
        true);
    return true;
}

View* minka_control_view_alloc(MinkaApp* app) {
    View* view = view_alloc();
    view_allocate_model(view, ViewModelTypeLocking, sizeof(ControlModel));
    with_view_model(view, ControlModel * model, { model->rooms = &app->rooms; }, false);
    view_set_context(view, app);
    view_set_draw_callback(view, control_draw);
    view_set_input_callback(view, control_input);
    return view;
}

// ---- Scene ----

void minka_scene_control_on_enter(void* context) {
    MinkaApp* app = context;
    minka_app_save_rooms(app); // may be coming back from editing them
    view_dispatcher_switch_to_view(app->view_dispatcher, MinkaViewControl);
}

static void control_press(MinkaApp* app) {
    const MinkaRoom* room = &app->rooms.items[app->rooms.selected];
    if(minka_app_press(app, room, app->pressed_button)) {
        notification_message(app->notifications, &sequence_blink_start_magenta);
    }
}

static void control_release(MinkaApp* app) {
    minka_radio_release(app->radio);
    notification_message(app->notifications, &sequence_blink_stop);
}

bool minka_scene_control_on_event(void* context, SceneManagerEvent event) {
    MinkaApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    switch(event.event) {
    case ControlEventManageRooms:
        scene_manager_set_scene_state(app->scene_manager, MinkaSceneRooms, app->rooms.selected);
        scene_manager_next_scene(app->scene_manager, MinkaSceneRooms);
        return true;
    case ControlEventPress:
        control_press(app);
        return true;
    case ControlEventRelease:
        control_release(app);
        return true;
    default:
        return false;
    }
}

void minka_scene_control_on_exit(void* context) {
    MinkaApp* app = context;
    app->ok_held = false;
    control_release(app);
}
