#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum {
    InputKeyUp,
    InputKeyLeft,
    InputKeyRight,
    InputKeyOk,
    InputKeyBack
} InputKey;
typedef enum {
    InputTypeShort,
    InputTypeLong,
    InputTypeRepeat
} InputType;
typedef struct {
    InputKey key;
    InputType type;
} InputEvent;

#include "../boar_tabs.h"

static LabTabAction press(LabTab tab, bool focused, InputKey key, InputType type) {
    const InputEvent event = {.key = key, .type = type};
    return boar_tabs_action(tab, focused, &event);
}

int main(void) {
    LabTab tab = TabCalc;
    for(size_t i = 1; i < TabCount; ++i) {
        tab = boar_tabs_step(tab, true);
        assert((size_t)tab == i);
    }
    assert(boar_tabs_step(tab, true) == TabCalc);
    for(size_t i = TabCount - 1; i > 0; --i) {
        tab = boar_tabs_step(tab, false);
        assert((size_t)tab == i - 1);
    }
    assert(boar_tabs_step(tab, false) == TabGpio);

    assert(press(TabCalc, true, InputKeyUp, InputTypeShort) == TabPassToModule);
    assert(press(TabCalc, true, InputKeyOk, InputTypeShort) == TabPassToModule);
    assert(press(TabCalc, false, InputKeyRight, InputTypeShort) == TabNext);
    assert(press(TabCalc, false, InputKeyLeft, InputTypeLong) == TabPrevious);
    for(tab = TabRf; tab < TabCount; ++tab) {
        assert(press(tab, true, InputKeyLeft, InputTypeShort) == TabPrevious);
        assert(press(tab, true, InputKeyRight, InputTypeRepeat) == TabIgnore);
        assert(press(tab, true, InputKeyOk, InputTypeShort) == TabActivate);
        assert(press(tab, true, InputKeyOk, InputTypeLong) == TabIgnore);
        assert(press(tab, false, InputKeyLeft, InputTypeShort) == TabPassToModule);
        assert(press(tab, false, InputKeyRight, InputTypeShort) == TabPassToModule);
        const bool tuning = tab == TabRf || tab == TabScan;
        assert(
            press(tab, false, InputKeyLeft, InputTypeLong) ==
            (tuning ? TabPassToModule : TabPrevious));
        assert(
            press(tab, false, InputKeyRight, InputTypeLong) ==
            (tuning ? TabPassToModule : TabNext));
        assert(press(tab, false, InputKeyRight, InputTypeRepeat) == TabPassToModule);
        assert(press(tab, false, InputKeyBack, InputTypeShort) == TabFocusBar);
        assert(press(tab, true, InputKeyBack, InputTypeShort) == TabExit);
    }
}
