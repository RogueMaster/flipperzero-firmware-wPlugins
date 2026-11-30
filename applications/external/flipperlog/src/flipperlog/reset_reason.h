#pragma once

#include <Arduino.h>

#include "config.h"

namespace flipperlog {

#if defined(ARDUINO_ARCH_AVR) && defined(MCUSR)

inline void printResetFlag(Print& output, bool set, const __FlashStringHelper* name, bool& first) {
    if(!set) {
        return;
    }

    if(!first) {
        output.print(',');
    }

    output.print(name);
    first = false;
}

inline void printResetReason(Print& output) {
    const uint8_t flags = MCUSR;
    bool first = true;

#if FLIPPERLOG_CLEAR_RESET_FLAGS
    // ? the flags add up across resets until they are cleared, so the next boot would report this one too
    MCUSR = 0;
#endif

    printResetFlag(output, flags & _BV(PORF), F("power_on"), first);
    printResetFlag(output, flags & _BV(EXTRF), F("external"), first);
    printResetFlag(output, flags & _BV(BORF), F("brown_out"), first);
    printResetFlag(output, flags & _BV(WDRF), F("watchdog"), first);

    // ? the Uno and Nano bootloader clears the register before the sketch starts
    if(first) {
        output.print(F("unknown"));
    }
}

#else

inline void printResetReason(Print& output) {
    output.print(F("unknown"));
}

#endif

} // namespace flipperlog
