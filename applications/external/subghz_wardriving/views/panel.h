#pragma once

#include <gui/view.h>
#include <input/input.h>
#include "../ink/ink.h"
#include "../helpers/subghz_wardriving_types.h"
#include "gps_answer.h"

// All Ink screens except the list of signals share this one view. A scene opens it with one of
// the drawings in screens.h, fills in the model and gets the keys as custom events

typedef struct SubGhzPanel SubGhzPanel;
typedef struct SubGhzPanelModel SubGhzPanelModel;

typedef void (*SubGhzPanelDraw)(Canvas* canvas, const SubGhzPanelModel* model);

struct SubGhzPanelModel {
    SubGhzPanelDraw draw;

    // The row under the cursor, or the place of the signal in its list
    InkList list;
    uint16_t count;
    uint8_t rows; // visible at once. Up and Down move the cursor by themselves then

    uint16_t unsaved; // signals
    bool leaves; // Read, and does not only clear its list

    bool can_send;
    bool can_save;
    bool sending;
    bool saving;
    bool external; // radio module
    bool asks_to_hold; // Right only counts when it is held until the bar is full
    InkHold hold;

    char title[64];
    char info[24];
    char text[200]; // lines are wrapped and joined to fit

    SubGhzGeoPoint heard; // where the signal was received
    SubGhzGpsReport gps;
    SubGhzGpsSource source;
};

#define SUBGHZ_PANEL_EVENT 1000

/** The custom event for a key, InputTypePress, Short, Repeat or Release. Back is not one of them,
 * it reaches the scene as SceneManagerEventTypeBack */
#define SUBGHZ_PANEL_KEY(key, type) \
    ((uint32_t)(SUBGHZ_PANEL_EVENT + (key) * InputTypeMAX + (type)))

typedef void (*SubGhzPanelCallback)(void* context, uint32_t event);

SubGhzPanel* subghz_panel_alloc(SubGhzPanelCallback callback, void* context);

void subghz_panel_free(SubGhzPanel* panel);

View* subghz_panel_get_view(SubGhzPanel* panel);

/** Start an empty screen. Returns its model, locked as with subghz_panel_lock() */
SubGhzPanelModel* subghz_panel_open(SubGhzPanel* panel, SubGhzPanelDraw draw);

/** Change the model between these two. The second draws it */
SubGhzPanelModel* subghz_panel_lock(SubGhzPanel* panel);
void subghz_panel_unlock(SubGhzPanel* panel);

uint16_t subghz_panel_get_selected(SubGhzPanel* panel);

/** Was Right held until the bar was full? True once per hold. Only ask on the tick, it comes after
 * all keys are read: behind a slow card the bar goes on filling until the release is */
bool subghz_panel_take_held(SubGhzPanel* panel);
