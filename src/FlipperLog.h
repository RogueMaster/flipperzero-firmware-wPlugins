#pragma once

#include <Arduino.h>

#include "flipperlog/config.h"
#include "flipperlog/board.h"
#include "flipperlog/built_at.h"
#include "flipperlog/free_ram.h"
#include "flipperlog/reset_reason.h"

// * it is a Print, so print(), println() and anything that takes a Print write log lines too
#if FLIPPERLOG_IS_PRINT
class FlipperLogClass : public Print {
public:
    using Print::write;
#else
class FlipperLogClass {
public:
#endif

    void begin(Print& output) {
        _output = &output;

        if(!ready()) {
            return;
        }

        startBoot();
        finishBoot();
    }

    template <typename Name>
    void begin(Print& output, const Name& name) {
        _output = &output;

        if(!ready()) {
            return;
        }

        startBoot();
        printPair(F("name"), name);
        finishBoot();
    }

    // * call it from loop(), it is what sends the heartbeat
    void update() {
#if FLIPPERLOG_HEARTBEAT
        if(!ready() || _heartbeatInterval == 0) {
            return;
        }

        const uint32_t now = millis();
        if(now - _lastHeartbeat < _heartbeatInterval) {
            return;
        }
        _lastHeartbeat = now;

        startLine(F("HEARTBEAT"));
        printPair(F("interval"), _heartbeatInterval);
#if FLIPPERLOG_FREE_RAM && FLIPPERLOG_HAS_FREE_RAM
        printPair(F("free_ram"), flipperlog::freeRam());
#endif
        _output->println();
#endif
    }

    void setLevel(uint8_t level) {
        _level = level;
    }

    void setPrintLevel(uint8_t level) {
#if FLIPPERLOG_IS_PRINT
        _printLevel = level;
#else
        (void)level;
#endif
    }

    void setHeartbeatInterval(uint32_t milliseconds) {
#if FLIPPERLOG_HEARTBEAT
        _heartbeatInterval = milliseconds;
#else
        (void)milliseconds;
#endif
    }

    template <typename... Parts>
    void debug(const Parts&... parts) {
        log(FLIPPERLOG_LEVEL_DEBUG, parts...);
    }

    template <typename... Parts>
    void info(const Parts&... parts) {
        log(FLIPPERLOG_LEVEL_INFO, parts...);
    }

    template <typename... Parts>
    void warn(const Parts&... parts) {
        log(FLIPPERLOG_LEVEL_WARN, parts...);
    }

    template <typename... Parts>
    void error(const Parts&... parts) {
        log(FLIPPERLOG_LEVEL_ERROR, parts...);
    }

    template <typename Name, typename Number>
    void value(const Name& name, const Number& number) {
        if(!ready()) {
            return;
        }

        startLine(F("VALUE"));
        printPair(name, number);
        _output->println();
    }

    template <typename Name, typename Number, typename Unit>
    void value(const Name& name, const Number& number, const Unit& unit) {
        if(!ready()) {
            return;
        }

        startLine(F("VALUE"));
        printPair(name, number);
        _output->print(unit);
        _output->println();
    }

#if !FLIPPERLOG_ENABLED
    // ? a build with logging off keeps compiling the print() calls and drops them
    template <typename... Parts>
    void print(const Parts&...) {
    }

    template <typename... Parts>
    void println(const Parts&...) {
    }
#endif

#if FLIPPERLOG_IS_PRINT
    // ? every print() ends up here one character at a time, the first of a line gets the header
    size_t write(uint8_t character) override {
        if(character == '\n') {
            finishPrintedLine();
            return 1;
        }

        if(character == '\r') {
            return 1;
        }

        if(!_lineOpen) {
            _lineOpen = true;
            _lineMuted = !enabled(_printLevel);

            if(!_lineMuted) {
                printHeader(levelWord(_printLevel));
                _output->print(' ');
            }
        }

        if(!_lineMuted) {
            _output->write(character);
        }

        return 1;
    }
#endif

private:
    Print* _output = nullptr;
    uint8_t _level = FLIPPERLOG_LEVEL;
#if FLIPPERLOG_IS_PRINT
    uint8_t _printLevel = FLIPPERLOG_PRINT_LEVEL;
    bool _lineOpen = false;
    bool _lineMuted = false;
#endif
#if FLIPPERLOG_HEARTBEAT
    uint32_t _heartbeatInterval = FLIPPERLOG_HEARTBEAT_INTERVAL;
    uint32_t _lastHeartbeat = 0;
#endif

    bool ready() const {
        return FLIPPERLOG_ENABLED && _output != nullptr;
    }

    // ? the first check is a constant, so a level below FLIPPERLOG_LEVEL is removed by the compiler
    __attribute__((always_inline)) bool enabled(uint8_t level) const {
#if FLIPPERLOG_LEVEL > FLIPPERLOG_LEVEL_DEBUG
        if(level < FLIPPERLOG_LEVEL) {
            return false;
        }
#endif

        return level >= _level && level < FLIPPERLOG_LEVEL_NONE && ready();
    }

    static const __FlashStringHelper* levelWord(uint8_t level) {
        switch(level) {
        case FLIPPERLOG_LEVEL_DEBUG:
            return F("DEBUG");
        case FLIPPERLOG_LEVEL_WARN:
            return F("WARN");
        case FLIPPERLOG_LEVEL_ERROR:
            return F("ERROR");
        default:
            return F("INFO");
        }
    }

    template <typename... Parts>
    __attribute__((always_inline)) void log(uint8_t level, const Parts&... parts) {
        if(!enabled(level)) {
            return;
        }

        startLine(levelWord(level));
        _output->print(' ');
        printParts(parts...);
        _output->println();
    }

    void printHeader(const __FlashStringHelper* type) {
        _output->print(type);
        _output->print(' ');
        _output->print(millis());
    }

    void finishPrintedLine() {
#if FLIPPERLOG_IS_PRINT
        if(_lineOpen && !_lineMuted) {
            _output->println();
        }

        _lineOpen = false;
#endif
    }

    // ? a line started with print() and never ended would otherwise run into this one
    void startLine(const __FlashStringHelper* type) {
        finishPrintedLine();
        printHeader(type);
    }

    void startBoot() {
        startLine(F("BOOT"));
        printPair(F("protocol"), FLIPPERLOG_PROTOCOL);
    }

    void finishBoot() {
#if FLIPPERLOG_BOOT_DETAILS
        printPair(F("board"), F(FLIPPERLOG_BOARD));
#ifdef F_CPU
        printPair(F("clock"), static_cast<uint32_t>(F_CPU));
#endif
        printPair(F("built"), flipperlog::builtAt());
        printPair(F("library"), F(FLIPPERLOG_VERSION));
#endif
#if FLIPPERLOG_RESET_REASON
        _output->print(F(" reset="));
        flipperlog::printResetReason(*_output);
#endif
        _output->println();
#if FLIPPERLOG_HEARTBEAT
        _lastHeartbeat = millis();
#endif
    }

    template <typename Key, typename Value>
    void printPair(const Key& key, const Value& value) {
        _output->print(' ');
        _output->print(key);
        _output->print('=');
        printPart(value);
    }

    void printParts() {
    }

    template <typename First, typename... Rest>
    void printParts(const First& first, const Rest&... rest) {
        printPart(first);
        printParts(rest...);
    }

    template <typename Part>
    void printPart(const Part& part) {
        _output->print(part);
    }

    void printPart(float part) {
        _output->print(part, FLIPPERLOG_DECIMALS);
    }

    void printPart(double part) {
        _output->print(part, FLIPPERLOG_DECIMALS);
    }
};

// ? weak lets the header be included from several files while the sketch still gets one object
__attribute__((weak)) FlipperLogClass FlipperLog;
