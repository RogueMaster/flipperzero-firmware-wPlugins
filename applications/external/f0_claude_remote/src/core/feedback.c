#include "feedback.h"

static const uint32_t feedback_step_flash_ms = 100;
static const uint32_t feedback_other_flash_ms = 400;

static const uint32_t feedback_row_ms = 3000;

/* The label names what flashed, so one list holds both. */
static bool feedback_flashes(Action action) {
    switch(action) {
    case ActionSend:
        return true;
    case ActionNone:
    case ActionVoiceStart:
    case ActionVoiceStop:
    case ActionExit:
    case ActionGiveUp:
    case ActionStartOver:
    case ActionNextLayout:
    case ActionPreviousLayout:
        break;
    }

    return false;
}

static bool feedback_step_alone(const KeySequence* sequence) {
    if(sequence->count != 1) {
        return false;
    }

    TransportKey key = sequence->keys[0];

    return key == TransportKeyArrowUp || key == TransportKeyArrowDown ||
           key == TransportKeyArrowLeft || key == TransportKeyArrowRight ||
           key == TransportKeyPageUp || key == TransportKeyPageDown;
}

bool feedback_vibrates(Action action, bool vibration) {
    switch(action) {
    case ActionSend:
    case ActionVoiceStart:
        return vibration;
    case ActionNone:
    case ActionVoiceStop:
    case ActionExit:
    case ActionGiveUp:
    case ActionStartOver:
    case ActionNextLayout:
    case ActionPreviousLayout:
        break;
    }

    return false;
}

/* Steps, by a line or by a page, come in series, and a flash longer than the gap between taps
 * would merge them. */
uint32_t feedback_flash_ms(Action action, const KeySequence* sequence) {
    if(!feedback_flashes(action)) {
        return 0;
    }

    return feedback_step_alone(sequence) ? feedback_step_flash_ms : feedback_other_flash_ms;
}

uint32_t feedback_sent_ms(Action action) {
    return feedback_flashes(action) ? feedback_row_ms : 0;
}

uint32_t feedback_no_next_layout_ms(Action action, const Layout* next) {
    switch(action) {
    case ActionNextLayout:
    case ActionPreviousLayout:
        return next == NULL ? feedback_row_ms : 0;
    case ActionNone:
    case ActionSend:
    case ActionVoiceStart:
    case ActionVoiceStop:
    case ActionExit:
    case ActionGiveUp:
    case ActionStartOver:
        break;
    }

    return 0;
}
