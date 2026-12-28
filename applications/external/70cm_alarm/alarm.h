// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    ChannelLimit = 32,
    PmrChannelCount = 16,
    CalibrationSamples = 50,
    NoiseUnknown = 32767,
    FrequencyMin = 430000000,
    FrequencyMax = 440000000,
    ThresholdMin = 3,
    ThresholdMax = 30,
};

typedef struct {
    uint32_t frequency[ChannelLimit];
    int16_t noise[ChannelLimit]; /* Half dBm */
    uint8_t version;
    uint8_t count;
    uint8_t selected;
    uint8_t hopping;
    uint8_t threshold;
    uint8_t reserved[3];
} AlarmSettings;

typedef struct {
    bool active[ChannelLimit];
    uint8_t consecutive;
} AlarmDetector;

AlarmSettings alarm_defaults(void);
bool alarm_settings_valid(const AlarmSettings* settings);
bool alarm_settings_decode(AlarmSettings* settings, const void* data, size_t size);
bool alarm_frequency_valid(uint32_t hz);
uint8_t alarm_add_pmr(AlarmSettings* settings, uint8_t* omitted);
bool alarm_settings_set(AlarmSettings* settings, uint8_t channel, uint32_t hz);
void alarm_settings_remove(AlarmSettings* settings, uint8_t channel);
int16_t alarm_noise_percentile(int16_t samples[CalibrationSamples]);
bool alarm_sample(AlarmDetector* detector, uint8_t channel, int16_t delta, uint8_t threshold);
