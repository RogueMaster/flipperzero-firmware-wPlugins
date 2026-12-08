#pragma once

#include <Arduino.h>

// GotchiFlip mood. Names/faces are shared with the Flipper UI through
// the STATUS message (mood=<name>); the Flipper owns actual drawing.
enum class Mood : uint8_t {
    Bored = 0,
    Lonely,
    Happy,
    Excited,
    Angry,
    Sleeping,
};

class MoodEngine {
public:
    void onHandshake();
    void onPmkid();
    void onDeauth();
    void onError();
    void onAttackStop();

    // Re-evaluates idle moods. Call from loop().
    void tick(uint32_t now_ms, bool scanning);

    Mood mood() const {
        return mood_;
    }
    const char* name() const;
    const char* face() const;

private:
    Mood mood_ = Mood::Bored;
    uint32_t last_event_ms_ = 0;
    uint32_t handshakes_ = 0;
    uint32_t pmkids_ = 0;
};
