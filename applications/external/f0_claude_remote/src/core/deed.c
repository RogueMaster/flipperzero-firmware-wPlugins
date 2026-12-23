#include "deed.h"

Deed deed_earned(Action action, bool clears) {
    switch(action) {
    case ActionVoiceStart:
        return DeedDictation;
    case ActionSend:
        return clears ? DeedClear : DeedNone;
    case ActionNone:
    case ActionVoiceStop:
    case ActionExit:
    case ActionGiveUp:
    case ActionStartOver:
    case ActionNextLayout:
    case ActionPreviousLayout:
        break;
    }

    return DeedNone;
}
