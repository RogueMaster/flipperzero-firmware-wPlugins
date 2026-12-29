// SPDX-License-Identifier: GPL-3.0-only
#include "alarm.h"

#include <string.h>

enum {
    SettingsVersion = 2,
    PmrFirstHz = 446006250,
    PmrSpacingHz = 12500
};

typedef struct {
    uint32_t frequency[8];
    int16_t noise[8];
    uint8_t version;
    uint8_t count;
    uint8_t selected;
    uint8_t hopping;
    uint8_t threshold;
    uint8_t reserved[3];
} LegacySettings;

_Static_assert(sizeof(LegacySettings) == 56, "Legacy settings layout changed");
_Static_assert(sizeof(AlarmSettings) == 200, "Settings layout changed");

bool alarm_frequency_valid(uint32_t hz) {
    if(hz >= FrequencyMin && hz < FrequencyMax) return true;
    if(hz < PmrFirstHz) return false;
    uint32_t offset = hz - PmrFirstHz;
    return offset < PmrChannelCount * PmrSpacingHz && offset % PmrSpacingHz == 0;
}

static bool contains_frequency(const AlarmSettings* settings, uint8_t except, uint32_t hz) {
    for(uint8_t i = 0; i < settings->count; i++) {
        if(i != except && settings->frequency[i] == hz) return true;
    }
    return false;
}

AlarmSettings alarm_defaults(void) {
    return (AlarmSettings){
        .frequency = {433500000},
        .noise = {NoiseUnknown},
        .version = SettingsVersion,
        .count = 1,
        .threshold = 10,
    };
}

bool alarm_settings_valid(const AlarmSettings* settings) {
    if(settings->version != SettingsVersion || !settings->count ||
       settings->count > ChannelLimit || settings->selected >= settings->count ||
       settings->hopping > 1 || settings->threshold < ThresholdMin ||
       settings->threshold > ThresholdMax) {
        return false;
    }
    for(uint8_t i = 0; i < settings->count; i++) {
        if(!alarm_frequency_valid(settings->frequency[i])) return false;
        if(settings->noise[i] != NoiseUnknown &&
           (settings->noise[i] < -276 || settings->noise[i] > -20)) {
            return false;
        }
        for(uint8_t j = 0; j < i; j++) {
            if(settings->frequency[i] == settings->frequency[j]) return false;
        }
    }
    return true;
}

bool alarm_settings_decode(AlarmSettings* settings, const void* data, size_t size) {
    if(size == sizeof(*settings)) {
        memcpy(settings, data, size);
        return alarm_settings_valid(settings);
    }
    if(size != sizeof(LegacySettings)) return false;

    LegacySettings old;
    memcpy(&old, data, size);
    if(old.version != 1 || !old.count || old.count > 8) return false;
    *settings = alarm_defaults();
    settings->count = old.count;
    settings->selected = old.selected;
    settings->hopping = old.hopping;
    settings->threshold = old.threshold;
    memcpy(settings->frequency, old.frequency, sizeof(old.frequency));
    memcpy(settings->noise, old.noise, sizeof(old.noise));
    return alarm_settings_valid(settings);
}

uint8_t alarm_add_pmr(AlarmSettings* settings, uint8_t* omitted) {
    uint8_t initial_count = settings->count;
    *omitted = 0;
    for(uint8_t i = 0; i < PmrChannelCount; i++) {
        uint32_t hz = PmrFirstHz + i * PmrSpacingHz;
        if(contains_frequency(settings, ChannelLimit, hz)) continue;
        if(settings->count == ChannelLimit) {
            (*omitted)++;
            continue;
        }
        settings->frequency[settings->count] = hz;
        settings->noise[settings->count] = NoiseUnknown;
        settings->count++;
    }
    return settings->count - initial_count;
}

bool alarm_settings_set(AlarmSettings* settings, uint8_t channel, uint32_t hz) {
    if(channel > settings->count || channel >= ChannelLimit || !alarm_frequency_valid(hz) ||
       contains_frequency(settings, channel, hz)) {
        return false;
    }
    if(channel == settings->count || settings->frequency[channel] != hz) {
        settings->frequency[channel] = hz;
        settings->noise[channel] = NoiseUnknown;
    }
    if(channel == settings->count) settings->count++;
    settings->selected = channel;
    return true;
}

void alarm_settings_remove(AlarmSettings* settings, uint8_t channel) {
    if(settings->count <= 1 || channel >= settings->count) return;
    size_t tail = settings->count - channel - 1;
    memmove(
        settings->frequency + channel,
        settings->frequency + channel + 1,
        tail * sizeof(settings->frequency[0]));
    memmove(
        settings->noise + channel,
        settings->noise + channel + 1,
        tail * sizeof(settings->noise[0]));
    settings->count--;
    if(settings->selected > channel || settings->selected == settings->count) {
        settings->selected--;
    }
}

int16_t alarm_noise_percentile(int16_t samples[CalibrationSamples]) {
    for(uint8_t i = 1; i < CalibrationSamples; i++) {
        int16_t sample = samples[i];
        uint8_t j = i;
        while(j && samples[j - 1] > sample) {
            samples[j] = samples[j - 1];
            j--;
        }
        samples[j] = sample;
    }
    return samples[CalibrationSamples / 5 - 1];
}

bool alarm_sample(AlarmDetector* detector, uint8_t channel, int16_t delta, uint8_t threshold) {
    bool active = detector->active[channel];
    bool crosses = active ? delta <= 2 * (threshold - 3) : delta >= 2 * threshold;
    if(!crosses) {
        detector->consecutive = 0;
        return false;
    }
    if(++detector->consecutive < 2) return false;
    detector->consecutive = 0;
    detector->active[channel] = !active;
    return !active;
}
