#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../core/keymap_key.h"
#include "../core/layout.h"
#include "../core/layout_notice.h"
#include "../core/link.h"
#include "../core/mode.h"
#include "../core/option.h"
#include "../core/option_list.h"
#include "../core/overlay.h"

typedef struct {
    Mode mode;
    Overlay overlay;
    KeymapKey voice_key;
    Link link;
    Link other_link;
    bool legend;

    uint8_t charge;
    bool charging;

    const Layout* layout;
    const LayoutNotice* notice;

    const LayoutCell* flash;
    const LayoutCell* sent;
    bool no_next_layout;

    const OptionList* option_list;
    size_t options[OptionMAX];
    size_t cursor;
    size_t first_shown_row;
} ViewState;
