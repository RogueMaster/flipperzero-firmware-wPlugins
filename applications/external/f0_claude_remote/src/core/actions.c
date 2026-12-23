#include "actions.h"

#include <stddef.h>

/* docs/guide/claude-code-setup.md binds Ctrl+Q to `voice:pushToTalk`: a Ctrl letter stays a
 * control code under any keyboard layout, where an Option chord arrives as a character no binding
 * matches. */
static const TransportKey actions_voice_key = TransportKeyControlQ;

static void actions_send_keystrokes(Transport* transport, const KeySequence* sequence) {
    for(size_t i = 0; i < sequence->count; i++) {
        transport_key_down(transport, sequence->keys[i]);
        transport_key_up(transport, sequence->keys[i]);
    }
}

void actions_perform(Transport* transport, Action action, const KeySequence* sequence) {
    switch(action) {
    case ActionSend:
        actions_send_keystrokes(transport, sequence);
        break;
    case ActionVoiceStart:
        transport_key_down(transport, actions_voice_key);
        break;
    case ActionVoiceStop:
        transport_key_up(transport, actions_voice_key);
        break;
    case ActionGiveUp:
        transport_withdraw(transport);
        break;
    case ActionStartOver:
        transport_offer(transport);
        break;
    case ActionNone:
    case ActionExit:
    case ActionNextLayout:
    case ActionPreviousLayout:
        break;
    }
}
