#include "view_mark.h"

#include <f0_claude_remote_icons.h>

const Icon* view_mark_icon(LayoutMark mark) {
    switch(mark) {
    case LayoutMarkArrowUp:
        return &I_up;
    case LayoutMarkArrowDown:
        return &I_down;
    case LayoutMarkArrowLeft:
        return &I_left;
    case LayoutMarkArrowRight:
        return &I_right;
    case LayoutMarkPageUp:
        return &I_page_up;
    case LayoutMarkPageDown:
        return &I_page_down;
    case LayoutMarkEnter:
        return &I_enter;
    case LayoutMarkCommand:
        return &I_slash;
    case LayoutMarkVoice:
        return &I_microphone_small;
    case LayoutMarkNone:
        break;
    }

    return NULL;
}
