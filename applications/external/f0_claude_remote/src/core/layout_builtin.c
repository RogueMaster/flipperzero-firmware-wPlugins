#include "layout_builtin.h"

#include <stddef.h>

/* docs/guide/claude-code-setup.md binds the Ctrl+X chords on the computer to `command:` lines, as
 * typed text would come out garbled under a non-Latin keyboard layout, and its Enter would send the
 * draft. Effort max's chord must not end in Ctrl+Q, which starts a recording even as a chord's
 * second key. */
const Layout layout_builtin = {
    .name = "Built-in",
    .cells =
        {
            [ButtonUp] =
                {
                    [LayoutGestureTap] =
                        {.action = ActionSend,
                         .keys = KEY_SEQUENCE(TransportKeyArrowUp),
                         .label = {LayoutMarkArrowUp, NULL}},
                    [LayoutGestureHold] =
                        {.action = ActionSend,
                         .keys = KEY_SEQUENCE(TransportKeyControlX, TransportKeyControlF),
                         .label = {LayoutMarkCommand, "effort high"}},
                },
            [ButtonDown] =
                {
                    [LayoutGestureTap] =
                        {.action = ActionSend,
                         .keys = KEY_SEQUENCE(TransportKeyArrowDown),
                         .label = {LayoutMarkArrowDown, NULL}},
                    [LayoutGestureHold] =
                        {.action = ActionSend,
                         .keys = KEY_SEQUENCE(TransportKeyControlX, TransportKeyControlX),
                         .label = {LayoutMarkCommand, "effort max"}},
                },
            [ButtonLeft] =
                {
                    [LayoutGestureTap] =
                        {.action = ActionSend,
                         .keys = KEY_SEQUENCE(TransportKeyArrowLeft),
                         .label = {LayoutMarkArrowLeft, NULL}},
                    [LayoutGestureHold] =
                        {.action = ActionSend,
                         .keys = KEY_SEQUENCE(TransportKeyControlX, TransportKeyControlL),
                         .label = {LayoutMarkCommand, "clear"},
                         .clears = true},
                },
            [ButtonRight] =
                {
                    [LayoutGestureTap] =
                        {.action = ActionSend,
                         .keys = KEY_SEQUENCE(TransportKeyArrowRight),
                         .label = {LayoutMarkArrowRight, NULL}},
                    [LayoutGestureHold] =
                        {.action = ActionSend,
                         .keys = KEY_SEQUENCE(TransportKeyEsc),
                         .label = {LayoutMarkNone, "Esc"}},
                },
            [ButtonOk] =
                {
                    [LayoutGestureTap] =
                        {.action = ActionSend,
                         .keys = KEY_SEQUENCE(TransportKeyEnter),
                         .label = {LayoutMarkEnter, NULL}},
                    [LayoutGestureHold] =
                        {.action = ActionVoiceStart, .label = {LayoutMarkVoice, NULL}},
                },
        },
};
