#pragma once

#include <Arduino.h>

#if defined(ARDUINO_ARCH_AVR)

extern "C" {
extern char* __brkval;
extern char __heap_start;
}

namespace flipperlog {

// ? the gap between the top of the heap and the stack pointer, which is all the free RAM an AVR has
inline uint16_t freeRam() {
    char top;

    return static_cast<uint16_t>(&top - (__brkval == nullptr ? &__heap_start : __brkval));
}

} // namespace flipperlog

#define FLIPPERLOG_HAS_FREE_RAM 1

#elif defined(ARDUINO_ARCH_ESP32) || defined(ARDUINO_ARCH_ESP8266)

namespace flipperlog {

inline uint32_t freeRam() {
    return ESP.getFreeHeap();
}

} // namespace flipperlog

#define FLIPPERLOG_HAS_FREE_RAM 1

#else

#define FLIPPERLOG_HAS_FREE_RAM 0

#endif
