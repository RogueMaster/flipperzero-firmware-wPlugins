#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "config.h"

class UartLink;

// Fixed-size frame queue. Wi-Fi callback enqueues (no heap); a dedicated
// task drains the queue, base64-encodes each frame, and sends a FRAME
// line over UART. See docs/PROTOCOL.md §4.3.
class FrameStream {
public:
    void begin(UartLink* link);
    void end();

    // Called from Wi-Fi callback. Copies the frame into the queue.
    // Returns false and increments dropped/oversize when the frame
    // cannot be accepted.
    bool enqueue(const uint8_t* frame, uint16_t len, uint8_t channel, int8_t rssi);

    size_t queued() const {
        return queue_ != nullptr ? uxQueueMessagesWaiting(queue_) : 0;
    }

    uint32_t droppedCount() const {
        return dropped_;
    }
    uint32_t oversizeCount() const {
        return oversize_;
    }

private:
    struct FrameItem {
        uint16_t len;
        uint8_t channel;
        int8_t rssi;
        uint32_t ts_ms;
        uint8_t data[PWNA_FRAME_MAX];
    };

    static void txTask(void* arg);

    UartLink* link_ = nullptr;
    QueueHandle_t queue_ = nullptr;
    TaskHandle_t task_ = nullptr;

    uint32_t dropped_ = 0;
    uint32_t oversize_ = 0;
};
