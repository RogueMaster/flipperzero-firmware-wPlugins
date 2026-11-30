#pragma once

#ifndef FLIPPERLOG_BOARD
#if defined(ARDUINO_AVR_UNO)
#define FLIPPERLOG_BOARD "uno"
#elif defined(ARDUINO_AVR_NANO)
#define FLIPPERLOG_BOARD "nano"
#elif defined(ARDUINO_AVR_PRO)
#define FLIPPERLOG_BOARD "promini"
#elif defined(ARDUINO_AVR_MINI)
#define FLIPPERLOG_BOARD "mini"
#elif defined(ARDUINO_AVR_MEGA2560)
#define FLIPPERLOG_BOARD "mega2560"
#elif defined(ARDUINO_AVR_LEONARDO)
#define FLIPPERLOG_BOARD "leonardo"
#elif defined(ARDUINO_AVR_MICRO)
#define FLIPPERLOG_BOARD "micro"
#else
#define FLIPPERLOG_BOARD "unknown"
#endif
#endif
