#pragma once

#include "action.h"
#include "layout.h"
#include "layout_folder.h"
#include "layout_notice.h"

typedef struct LayoutChoice LayoutChoice;

LayoutChoice* layout_choice_alloc(LayoutFolder* layout_folder);

void layout_choice_free(LayoutChoice* layout_choice);

/* An empty kept name keeps none. */
const Layout* layout_choice_first(
    LayoutChoice* layout_choice,
    const char* kept,
    const Layout* fallback,
    LayoutNotice* notice);

/* Empty for the layout handed to fall back on. */
const char* layout_choice_in_use(const LayoutChoice* layout_choice);

/* NULL where no file but the one in use gives a layout, and for an action that does not ask. */
const Layout* layout_choice_next(LayoutChoice* layout_choice, Action action);
