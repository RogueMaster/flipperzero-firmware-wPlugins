#pragma once

#include <stdbool.h>
#include <input/input.h>

typedef enum {
    LinkTabHome,
    LinkTabWifi,
    LinkTabBle,
    LinkTabSaved,
    LinkTabHardware,
    LinkTabCount,
} LinkTab;

typedef enum {
    LinkTabIgnore,
    LinkTabPrevious,
    LinkTabNext,
    LinkTabOpen,
    LinkTabExit
} LinkTabAction;

static inline LinkTabAction link_tab_action(InputKey key) {
    switch(key) {
    case InputKeyLeft:
        return LinkTabPrevious;
    case InputKeyRight:
        return LinkTabNext;
    case InputKeyOk:
        return LinkTabOpen;
    case InputKeyBack:
        return LinkTabExit;
    default:
        return LinkTabIgnore;
    }
}

static inline LinkTab link_tab_step(LinkTab tab, bool forward) {
    return (tab + (forward ? 1 : LinkTabCount - 1)) % LinkTabCount;
}
