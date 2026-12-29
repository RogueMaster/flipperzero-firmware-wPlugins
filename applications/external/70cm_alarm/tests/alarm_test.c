// SPDX-License-Identifier: GPL-3.0-only
#include "alarm.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check_settings(void) {
    AlarmSettings settings = alarm_defaults();
    assert(alarm_settings_valid(&settings));
    settings.noise[0] = -204;
    assert(alarm_settings_set(&settings, 0, 433500000));
    assert(settings.noise[0] == -204);
    assert(alarm_settings_set(&settings, 1, 438712500));
    assert(settings.selected == 1 && settings.noise[1] == NoiseUnknown);
    assert(!alarm_settings_set(&settings, 1, 433500000));
    assert(!alarm_settings_set(&settings, 1, 440000000));
    assert(!alarm_settings_set(&settings, 1, 429999999));
    assert(alarm_settings_set(&settings, 2, 430000000));
    settings.noise[2] = -192;
    alarm_settings_remove(&settings, 1);
    assert(settings.selected == 1 && settings.frequency[1] == 430000000);
    assert(settings.noise[1] == -192 && settings.noise[0] == -204);
    alarm_settings_remove(&settings, 1);
    alarm_settings_remove(&settings, 0);
    assert(settings.count == 1 && settings.selected == 0);
    assert(alarm_settings_set(&settings, 0, 439999999));
    assert(settings.noise[0] == NoiseUnknown);
    for(unsigned i = 1; i < ChannelLimit; i++) {
        assert(alarm_settings_set(&settings, i, 431000000 + i));
    }
    assert(alarm_settings_valid(&settings));
    assert(!alarm_settings_set(&settings, ChannelLimit, 432000000));
    settings.frequency[0] = settings.frequency[1];
    assert(!alarm_settings_valid(&settings));
    settings.count = 255;
    assert(!alarm_settings_valid(&settings));
}

static void check_calibration(void) {
    int16_t samples[CalibrationSamples];
    for(int i = 0; i < CalibrationSamples; i++)
        samples[i] = -150 - i;
    assert(alarm_noise_percentile(samples) == -190);
    for(int i = 0; i < CalibrationSamples; i++)
        samples[i] = i % 2 ? -210 : -100;
    assert(alarm_noise_percentile(samples) == -210);
}

static void check_pmr(void) {
    AlarmSettings settings = alarm_defaults();
    assert(alarm_settings_set(&settings, 1, 446006250));
    assert(alarm_settings_set(&settings, 2, 446093750));
    assert(alarm_settings_set(&settings, 3, 446193750));
    settings.noise[2] = -205;
    uint8_t omitted;
    assert(alarm_add_pmr(&settings, &omitted) == 13 && !omitted);
    assert(settings.count == 17 && settings.selected == 3 && settings.noise[2] == -205);
    for(unsigned channel = 0; channel < PmrChannelCount; channel++) {
        uint32_t hz = 446006250 + channel * 12500;
        unsigned matches = 0;
        for(unsigned i = 0; i < settings.count; i++)
            matches += settings.frequency[i] == hz;
        assert(matches == 1);
    }
    assert(alarm_add_pmr(&settings, &omitted) == 0 && !omitted);
    assert(alarm_settings_valid(&settings));
    assert(!alarm_frequency_valid(446000000) && !alarm_frequency_valid(446206250));

    settings = alarm_defaults();
    for(unsigned i = 1; i < ChannelLimit - 2; i++) {
        assert(alarm_settings_set(&settings, i, 431000000 + i));
    }
    assert(alarm_add_pmr(&settings, &omitted) == 2 && omitted == 14);
    assert(alarm_add_pmr(&settings, &omitted) == 0 && omitted == 14);
}

static void check_migration(void) {
    uint8_t old[56] = {[48] = 1, [49] = 1, [52] = 15};
    const uint32_t frequency = 438700000;
    const int16_t noise = -207;
    memcpy(old, &frequency, sizeof(frequency));
    memcpy(old + 32, &noise, sizeof(noise));
    AlarmSettings settings;
    assert(alarm_settings_decode(&settings, old, sizeof(old)));
    assert(settings.version == 2 && settings.count == 1 && settings.selected == 0);
    assert(settings.frequency[0] == frequency && settings.noise[0] == noise);
    assert(settings.threshold == 15);
    assert(alarm_settings_decode(&settings, old, sizeof(old) - 1) == false);
    old[49] = 9;
    assert(!alarm_settings_decode(&settings, old, sizeof(old)));
    uint8_t omitted;
    assert(alarm_add_pmr(&settings, &omitted) == 16 && !omitted);
    AlarmSettings reopened;
    assert(alarm_settings_decode(&reopened, &settings, sizeof(settings)));
    assert(reopened.count == 17 && reopened.noise[0] == noise);
}

static void check_alarm(void) {
    AlarmDetector detector = {0};
    assert(!alarm_sample(&detector, 0, 19, 10));
    assert(!alarm_sample(&detector, 0, 24, 10));
    assert(!alarm_sample(&detector, 0, 19, 10)); /* Reject an isolated spike. */
    assert(!alarm_sample(&detector, 0, 20, 10));
    assert(alarm_sample(&detector, 0, 20, 10));
    for(int i = 0; i < 10; i++)
        assert(!alarm_sample(&detector, 0, 25, 10));
    for(int i = 0; i < 10; i++)
        assert(!alarm_sample(&detector, 0, 15, 10));
    assert(detector.active[0]);

    assert(!alarm_sample(&detector, 0, 14, 10));
    detector.consecutive = 0; /* The scanner retunes before sampling channel 1. */
    assert(!alarm_sample(&detector, 1, 20, 10));
    assert(alarm_sample(&detector, 1, 20, 10));
    detector.consecutive = 0;
    assert(!alarm_sample(&detector, 0, 14, 10));
    assert(detector.active[0]);
    assert(!alarm_sample(&detector, 0, 14, 10));
    assert(!detector.active[0] && detector.active[1]);
    assert(!alarm_sample(&detector, 0, 20, 10));
    assert(alarm_sample(&detector, 0, 20, 10));
}

int main(void) {
    check_settings();
    check_calibration();
    check_pmr();
    check_migration();
    check_alarm();
    puts("70cm alarm tests passed");
}
