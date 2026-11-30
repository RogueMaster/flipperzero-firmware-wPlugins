#pragma once

#include <input/input.h>

typedef enum {
    TabCalc,
    TabRf,
    TabScan,
    TabLog,
    TabMemory,
    TabBook,
    TabGpio,
    TabCount,
} LabTab;

typedef enum {
    TabPassToModule,
    TabIgnore,
    TabActivate,
    TabFocusBar,
    TabPrevious,
    TabNext,
    TabExit,
} LabTabAction;

static inline LabTabAction boar_tabs_action(LabTab tab, bool focused, const InputEvent* event) {
    const InputKey key = event->key;
    if(key == InputKeyBack) return focused ? TabExit : TabFocusBar;
    if(key == InputKeyLeft || key == InputKeyRight) {
        const bool tuning = !focused && (tab == TabRf || tab == TabScan);
        const bool navigation = (event->type == InputTypeLong && !tuning) ||
                                (event->type == InputTypeShort && (focused || tab == TabCalc));
        if(navigation) return key == InputKeyLeft ? TabPrevious : TabNext;
        if(focused || tab == TabCalc) return TabIgnore;
    }
    if(!focused) return TabPassToModule;
    if(tab == TabCalc && event->type != InputTypeLong) return TabPassToModule;
    if(key == InputKeyOk && event->type == InputTypeShort) return TabActivate;
    return TabIgnore;
}

static inline LabTab boar_tabs_step(LabTab tab, bool forward) {
    const size_t step = forward ? 1 : TabCount - 1;
    return (tab + step) % TabCount;
}
