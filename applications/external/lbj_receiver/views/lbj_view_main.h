/** The list of trains heard, or the "listening" screen while there is none. */
#pragma once

#include <gui/view.h>

#include "lbj_draw.h"

typedef struct LbjViewMain LbjViewMain;

typedef enum {
    LbjViewMainEventOpen, /**< OK on a train */
    LbjViewMainEventSettings,
} LbjViewMainEvent;

typedef void (*LbjViewMainCallback)(LbjViewMainEvent event, void* context);

LbjViewMain* lbj_view_main_alloc(void);
void lbj_view_main_free(LbjViewMain* instance);
View* lbj_view_main_get_view(LbjViewMain* instance);
void lbj_view_main_set_callback(LbjViewMain* instance, LbjViewMainCallback callback, void* context);

/** Show the current list. The selection stays on the train it was on. */
void lbj_view_main_update(LbjViewMain* instance, const LbjStore* store, const LbjStatus* status);

/** Id of the selected train, 0 when the list is empty. */
uint32_t lbj_view_main_get_selected(LbjViewMain* instance);
