// The remote itself: 3 x 7 buttons with the Flipper held upright
#pragma once

#include "rabalux_state.h"

#include <gui/view.h>

typedef struct RabaluxRemoteView RabaluxRemoteView;

// Called once each time OK goes down
typedef void (*RabaluxRemoteViewCallback)(void* context, uint8_t index);

RabaluxRemoteView* rabalux_remote_view_alloc(void);
void rabalux_remote_view_free(RabaluxRemoteView* remote);
View* rabalux_remote_view_get_view(RabaluxRemoteView* remote);
void rabalux_remote_view_set_callback(
    RabaluxRemoteView* remote,
    RabaluxRemoteViewCallback callback,
    void* context);
void rabalux_remote_view_set_selected(RabaluxRemoteView* remote, uint8_t index);
uint8_t rabalux_remote_view_get_selected(RabaluxRemoteView* remote);
// For the estimate in the title
void rabalux_remote_view_set_state(RabaluxRemoteView* remote, const RabaluxState* state);
void rabalux_remote_view_set_sending(RabaluxRemoteView* remote, bool sending);
