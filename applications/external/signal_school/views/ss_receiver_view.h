#pragma once

#include <gui/view.h>

#include "../ss_events.h"

/* A door that opens or stays shut, and why. */
typedef struct SsReceiverView SsReceiverView;
typedef void (*SsReceiverViewCallback)(SsEvent event, void* context);

typedef struct {
    const char* title; /* static strings: only the pointers are kept */
    const char* text;
    bool is_door_open;
    bool is_paired;
    bool is_demo; /* paired with a made-up remote, which needs a button to press */
} SsReceiverViewState;

SsReceiverView* ss_receiver_view_alloc(SsReceiverViewCallback callback, void* context);
void ss_receiver_view_free(SsReceiverView* receiver_view);
View* ss_receiver_view_get_view(SsReceiverView* receiver_view);

/* 0 Hz when the radio is unavailable. */
void ss_receiver_view_set_frequency(SsReceiverView* receiver_view, uint32_t frequency_hz);
void ss_receiver_view_set_state(SsReceiverView* receiver_view, const SsReceiverViewState* state);
void ss_receiver_view_close_door(SsReceiverView* receiver_view);
