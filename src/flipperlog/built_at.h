#pragma once

#include <Arduino.h>

// ? __DATE__ is "Mmm dd yyyy" and __TIME__ is "hh:mm:ss", the month is told apart by its letters
#define FLIPPERLOG_BUILD_MONTH                                                      \
    (__DATE__[0] == 'J' ? (__DATE__[1] == 'a' ? 1 : (__DATE__[2] == 'n' ? 6 : 7)) : \
     __DATE__[0] == 'F' ? 2 :                                                       \
     __DATE__[0] == 'M' ? (__DATE__[2] == 'r' ? 3 : 5) :                            \
     __DATE__[0] == 'A' ? (__DATE__[1] == 'p' ? 4 : 8) :                            \
     __DATE__[0] == 'S' ? 9 :                                                       \
     __DATE__[0] == 'O' ? 10 :                                                      \
     __DATE__[0] == 'N' ? 11 :                                                      \
                          12)

namespace flipperlog {

// * built at compile time as 2026-11-29T14:02:11, so it costs 20 bytes of flash and no code
static const char built_at[] PROGMEM = {
    __DATE__[7],
    __DATE__[8],
    __DATE__[9],
    __DATE__[10],
    '-',
    char('0' + FLIPPERLOG_BUILD_MONTH / 10),
    char('0' + FLIPPERLOG_BUILD_MONTH % 10),
    '-',
    __DATE__[4] == ' ' ? '0' : __DATE__[4],
    __DATE__[5],
    'T',
    __TIME__[0],
    __TIME__[1],
    ':',
    __TIME__[3],
    __TIME__[4],
    ':',
    __TIME__[6],
    __TIME__[7],
    '\0',
};

inline const __FlashStringHelper* builtAt() {
    return reinterpret_cast<const __FlashStringHelper*>(built_at);
}

} // namespace flipperlog
