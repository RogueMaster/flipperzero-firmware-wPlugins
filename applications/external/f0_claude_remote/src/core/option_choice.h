#pragma once

#include <stddef.h>

#include "action.h"
#include "keymap_key.h"
#include "option.h"
#include "option_list.h"

typedef struct OptionChoice OptionChoice;

OptionChoice* option_choice_alloc(const OptionList* option_list);

void option_choice_free(OptionChoice* option_choice);

Action option_choice_tap(OptionChoice* option_choice, KeymapKey key);

void option_choice_set_value(OptionChoice* option_choice, Option option, size_t value);

const OptionList* option_choice_list(const OptionChoice* option_choice);

size_t option_choice_value(const OptionChoice* option_choice, Option option);

size_t option_choice_cursor(const OptionChoice* option_choice);

size_t option_choice_first_shown_row(const OptionChoice* option_choice);
