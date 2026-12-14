#pragma once

#include <gui/view.h>

#include "../core/irs_tv.h"
#include "../irs_events.h"

/* The Fake TV: a TV drawing with channel and volume, what it made of the last
 * press, and the demo remote the Flipper's buttons work. */
typedef struct IrsTvView IrsTvView;
typedef void (*IrsTvViewCallback)(IrsEvent event, void* context);

typedef struct {
    const char* title; /* static strings: only the pointers are kept */
    char text[IRS_TV_TEXT_MAX];
    IrsTvStage stage;
    bool is_on;
    uint8_t channel;
    uint8_t volume;
    const char* remote_name;
    const char* button_name;
} IrsTvViewState;

IrsTvView* irs_tv_view_alloc(IrsTvViewCallback callback, void* context);
void irs_tv_view_free(IrsTvView* tv_view);
View* irs_tv_view_get_view(IrsTvView* tv_view);

void irs_tv_view_set_state(IrsTvView* tv_view, const IrsTvViewState* state);

/* Only the demo remote changed: the TV and its message stay. */
void irs_tv_view_set_remote(IrsTvView* tv_view, const char* remote_name, const char* button_name);
