#pragma once

#include "config.h"

#if PWNA_HAS_SD

#include <Arduino.h>
#include <SD.h>
#include <SPI.h>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

// Legacy PCAP writer. Unused on WROOM-32 (no SD).
class PcapStorage {
public:
    struct Stats {
        uint32_t packets;
        uint32_t bytes;
        uint32_t dropped;
    };

    bool begin();
    void end();

    bool startSession();
    void stopSession();
    bool isActive() const {
        return active_;
    }

    bool enqueuePacket(const uint8_t* frame, uint16_t len, uint8_t channel, int8_t rssi);

    Stats stats();
    const char* currentFile() const {
        return path_;
    }
    bool mounted() const {
        return mounted_;
    }

private:
    struct PacketJob {
        uint16_t len;
        uint8_t channel;
        int8_t rssi;
        uint8_t* data;
    };

    static void writerTask(void* arg);
    void writeRecord(const PacketJob& job);
    bool openFileLocked();
    void closeFileLocked();
    void writeGlobalHeader();

    QueueHandle_t queue_ = nullptr;
    TaskHandle_t task_ = nullptr;
    File file_;
    SemaphoreHandle_t file_mutex_ = nullptr;

    bool mounted_ = false;
    volatile bool active_ = false;
    char path_[64] = {0};

    Stats stats_ = {};
};

#endif // PWNA_HAS_SD
