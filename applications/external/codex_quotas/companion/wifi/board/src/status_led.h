#ifndef CODEX_QUOTAS_STATUS_LED_H
#define CODEX_QUOTAS_STATUS_LED_H

#include <Arduino.h>
#include <esp_timer.h>
#include "status_policy.h"

class StatusLed {
public:
    void begin() {
        mutex_ = xSemaphoreCreateMutex();
        if(!mutex_) return;
        esp_timer_create_args_t config{};
        config.callback = expire;
        config.arg = this;
        config.name = "quota_led";
        if(esp_timer_create(&config, &timer_) != ESP_OK) return;

        for(size_t color = 0; color < 3; ++color) {
            // Official Flipper Wi-Fi Devboard: common-anode RGB, active low.
            digitalWrite(pins_[color], HIGH);
            pinMode(pins_[color], OUTPUT);
            if(ledcSetup(channels_[color], 5000, 8) == 0) return;
            ledcWrite(channels_[color], 255);
            ledcAttachPin(pins_[color], channels_[color]);
        }
        ready_ = true;
    }

    void show(Signal signal) {
        if(!ready_ || signal == Signal::None) return;
        Pattern p = pattern(signal);
        xSemaphoreTake(mutex_, portMAX_DELAY);
        (void)esp_timer_stop(timer_);
        apply(p);
        deadline_ = esp_timer_get_time() + p.duration;
        if(esp_timer_start_once(timer_, p.duration) != ESP_OK) {
            apply({255, 255, 255, 0});
            deadline_ = 0;
        }
        xSemaphoreGive(mutex_);
    }

private:
    struct Pattern {
        uint8_t r, g, b;
        uint32_t duration;
    };
    static Pattern pattern(Signal signal) {
        switch(signal) {
        case Signal::Boot:
            return {255, 255, 235, 320000};
        case Signal::WifiConnected:
            return {255, 240, 240, 220000};
        case Signal::Reading:
            return {255, 236, 255, 100000};
        case Signal::WifiError:
            return {235, 255, 255, 900000};
        case Signal::RelayError:
            return {235, 247, 255, 650000};
        default:
            return {255, 255, 255, 0};
        }
    }

    void apply(Pattern p) {
        ledcWrite(channels_[0], p.r);
        ledcWrite(channels_[1], p.g);
        ledcWrite(channels_[2], p.b);
    }

    static void expire(void* arg) {
        auto& self = *static_cast<StatusLed*>(arg);
        xSemaphoreTake(self.mutex_, portMAX_DELAY);
        // Ignore a previously queued callback if a newer pulse took its place.
        if(self.deadline_ && esp_timer_get_time() >= self.deadline_) {
            self.apply({255, 255, 255, 0});
            self.deadline_ = 0;
        }
        xSemaphoreGive(self.mutex_);
    }

    const uint8_t pins_[3] = {6, 5, 4};
    const uint8_t channels_[3] = {0, 1, 2};
    SemaphoreHandle_t mutex_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
    int64_t deadline_ = 0;
    bool ready_ = false;
};
#endif
