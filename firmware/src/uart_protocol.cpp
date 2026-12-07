#include "uart_protocol.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "config.h"

void UartLink::begin(HardwareSerial& serial, uint32_t baud) {
    serial_ = &serial;
    serial_->begin(baud, SERIAL_8N1, PWNA_UART_RX, PWNA_UART_TX);
    if (tx_mutex_ == nullptr) {
        tx_mutex_ = xSemaphoreCreateMutex();
    }
}

bool UartLink::readLine(char* out, size_t out_len) {
    if (serial_ == nullptr || out == nullptr || out_len == 0) {
        return false;
    }

    while (serial_->available() > 0) {
        const char c = static_cast<char>(serial_->read());
        if (c == '\r') {
            continue;
        }
        if (c == '\n') {
            if (discarding_) {
                discarding_ = false;
                len_ = 0;
                continue;
            }
            if (len_ == 0) {
                continue;
            }
            buf_[len_] = '\0';
            const size_t copy_len =
                (len_ < out_len - 1) ? len_ : out_len - 1;
            memcpy(out, buf_, copy_len);
            out[copy_len] = '\0';
            len_ = 0;
            return true;
        }
        if (discarding_) {
            continue;
        }
        if (len_ < sizeof(buf_) - 1) {
            buf_[len_++] = c;
        } else {
            // Overflow: drop the rest of this line, resync on '\n'.
            discarding_ = true;
            len_ = 0;
        }
    }
    return false;
}

void UartLink::send(const char* fmt, ...) {
    if (serial_ == nullptr) {
        return;
    }

    char line[PWNA_LINE_MAX];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);

    if (tx_mutex_ != nullptr) {
        xSemaphoreTake(tx_mutex_, portMAX_DELAY);
    }
    serial_->print(line);
    serial_->print('\n');
    if (tx_mutex_ != nullptr) {
        xSemaphoreGive(tx_mutex_);
    }
}

void UartLink::sendRaw(const char* line) {
    if (serial_ == nullptr || line == nullptr) {
        return;
    }
    if (tx_mutex_ != nullptr) {
        xSemaphoreTake(tx_mutex_, portMAX_DELAY);
    }
    serial_->print(line);
    serial_->print('\n');
    if (tx_mutex_ != nullptr) {
        xSemaphoreGive(tx_mutex_);
    }
}
