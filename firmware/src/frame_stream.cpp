#include "frame_stream.h"

#include <string.h>

#include "base64.h"
#include "config.h"
#include "uart_protocol.h"

void FrameStream::begin(UartLink* link) {
    link_ = link;
    if (queue_ == nullptr) {
        queue_ = xQueueCreate(PWNA_TX_QUEUE_DEPTH, sizeof(FrameItem));
    }
    if (task_ == nullptr && queue_ != nullptr) {
        xTaskCreate(txTask, "frame_tx", PWNA_TX_TASK_STACK, this, 1, &task_);
    }
}

void FrameStream::end() {
    if (task_ != nullptr) {
        vTaskDelete(task_);
        task_ = nullptr;
    }
    if (queue_ != nullptr) {
        vQueueDelete(queue_);
        queue_ = nullptr;
    }
}

bool FrameStream::enqueue(const uint8_t* frame, uint16_t len, uint8_t channel,
                          int8_t rssi) {
    if (queue_ == nullptr || frame == nullptr || len == 0) {
        dropped_++;
        return false;
    }
    if (len > PWNA_FRAME_MAX) {
        oversize_++;
        return false;
    }

    FrameItem item = {};
    item.len = len;
    item.channel = channel;
    item.rssi = rssi;
    item.ts_ms = millis();
    memcpy(item.data, frame, len);

    if (xQueueSend(queue_, &item, 0) != pdTRUE) {
        dropped_++;
        return false;
    }
    return true;
}

void FrameStream::txTask(void* arg) {
    auto* self = static_cast<FrameStream*>(arg);
    FrameItem item = {};

    // Pre-allocate base64 output buffer on the task stack.
    // 512 bytes -> ~684 base64 chars + overhead for the FRAME line.
    char b64[PWNA_FRAME_MAX * 2];
    char line[PWNA_LINE_MAX];

    for (;;) {
        if (xQueueReceive(self->queue_, &item, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (self->link_ == nullptr) {
            continue;
        }

        const size_t b64_len = base64Encode(item.data, item.len, b64, sizeof(b64));
        if (b64_len == 0) {
            self->dropped_++;
            continue;
        }

        const int written = snprintf(
            line, sizeof(line),
            "FRAME ts=%lu ch=%u rssi=%d len=%u data=%s",
            static_cast<unsigned long>(item.ts_ms),
            static_cast<unsigned>(item.channel),
            static_cast<int>(item.rssi),
            static_cast<unsigned>(item.len),
            b64);

        if (written <= 0 || written >= static_cast<int>(sizeof(line))) {
            self->dropped_++;
            continue;
        }

        self->link_->sendRaw(line);
    }
}
