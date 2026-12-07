#include "blacklist.h"

#include <string.h>

void Blacklist::begin() {
    if (mutex_ == nullptr) {
        mutex_ = xSemaphoreCreateMutex();
    }
}

bool Blacklist::contains(const uint8_t bssid[6]) {
    if (mutex_ == nullptr || bssid == nullptr ||
        xSemaphoreTake(mutex_, pdMS_TO_TICKS(2)) != pdTRUE) {
        return false;
    }
    bool found = false;
    for (size_t i = 0; i < count_; ++i) {
        if (memcmp(entries_[i], bssid, 6) == 0) {
            found = true;
            break;
        }
    }
    xSemaphoreGive(mutex_);
    return found;
}

bool Blacklist::add(const uint8_t bssid[6]) {
    if (mutex_ == nullptr || bssid == nullptr ||
        xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
        return false;
    }

    // Deduplicate.
    for (size_t i = 0; i < count_; ++i) {
        if (memcmp(entries_[i], bssid, 6) == 0) {
            xSemaphoreGive(mutex_);
            return true;
        }
    }
    if (count_ >= PWNA_BLACKLIST_MAX) {
        xSemaphoreGive(mutex_);
        return false;
    }
    memcpy(entries_[count_], bssid, 6);
    count_++;
    xSemaphoreGive(mutex_);
    return true;
}

bool Blacklist::remove(const uint8_t bssid[6]) {
    if (mutex_ == nullptr || bssid == nullptr ||
        xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
        return false;
    }
    bool found = false;
    for (size_t i = 0; i < count_; ++i) {
        if (memcmp(entries_[i], bssid, 6) == 0) {
            // Shift remaining entries down.
            for (size_t j = i; j + 1 < count_; ++j) {
                memcpy(entries_[j], entries_[j + 1], 6);
            }
            count_--;
            found = true;
            break;
        }
    }
    xSemaphoreGive(mutex_);
    return found;
}

void Blacklist::clear() {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(10)) != pdTRUE) {
        return;
    }
    count_ = 0;
    memset(entries_, 0, sizeof(entries_));
    xSemaphoreGive(mutex_);
}

size_t Blacklist::count() {
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, pdMS_TO_TICKS(5)) != pdTRUE) {
        return 0;
    }
    const size_t c = count_;
    xSemaphoreGive(mutex_);
    return c;
}

bool Blacklist::at(size_t index, uint8_t out[6]) {
    if (mutex_ == nullptr || out == nullptr ||
        xSemaphoreTake(mutex_, pdMS_TO_TICKS(5)) != pdTRUE) {
        return false;
    }
    if (index >= count_) {
        xSemaphoreGive(mutex_);
        return false;
    }
    memcpy(out, entries_[index], 6);
    xSemaphoreGive(mutex_);
    return true;
}
