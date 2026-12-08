#include "mood.h"

namespace {
constexpr uint32_t kBoredAfterMs = 60000;
constexpr uint32_t kLonelyAfterMs = 300000;
constexpr uint32_t kSleepAfterMs = 1800000;
constexpr uint32_t kIdleSleepAfterMs = 600000;
}  // namespace

void MoodEngine::onHandshake() {
    handshakes_++;
    mood_ = Mood::Happy;
    last_event_ms_ = millis();
}

void MoodEngine::onPmkid() {
    pmkids_++;
    mood_ = Mood::Excited;
    last_event_ms_ = millis();
}

void MoodEngine::onDeauth() {
    mood_ = Mood::Angry;
    last_event_ms_ = millis();
}

void MoodEngine::onError() {
    mood_ = Mood::Angry;
    last_event_ms_ = millis();
}

void MoodEngine::onAttackStop() {
    // Leaving a deauth attack should not leave the face angry forever.
    mood_ = Mood::Bored;
    last_event_ms_ = millis();
}

void MoodEngine::tick(uint32_t now_ms, bool scanning) {
    if (last_event_ms_ == 0) {
        last_event_ms_ = now_ms;
        mood_ = Mood::Bored;
        return;
    }

    if (!scanning) {
        if (now_ms - last_event_ms_ > kIdleSleepAfterMs) {
            mood_ = Mood::Sleeping;
        }
        return;
    }

    const uint32_t idle = (now_ms >= last_event_ms_)
                              ? (now_ms - last_event_ms_)
                              : 0;
    if (idle > kSleepAfterMs) {
        mood_ = Mood::Sleeping;
    } else if (idle > kLonelyAfterMs) {
        mood_ = Mood::Lonely;
    } else if (idle > kBoredAfterMs) {
        mood_ = Mood::Bored;
    }
}

const char* MoodEngine::name() const {
    switch (mood_) {
        case Mood::Bored:
            return "bored";
        case Mood::Lonely:
            return "lonely";
        case Mood::Happy:
            return "happy";
        case Mood::Excited:
            return "excited";
        case Mood::Angry:
            return "angry";
        case Mood::Sleeping:
            return "sleeping";
    }
    return "bored";
}

const char* MoodEngine::face() const {
    switch (mood_) {
        case Mood::Bored:
            return "(-_-)";
        case Mood::Lonely:
            return "(o_o)";
        case Mood::Happy:
            return "(^_^)";
        case Mood::Excited:
            return "(>_<)";
        case Mood::Angry:
            return "(>:[)";
        case Mood::Sleeping:
            return "(-.-)";
    }
    return "(o_o)";
}
