#pragma once

/* Off comes first, so a value read as a bool is false off and true on. */
typedef enum {
    OptionToggleOff,
    OptionToggleOn,
    OptionToggleMAX,
} OptionToggle;
