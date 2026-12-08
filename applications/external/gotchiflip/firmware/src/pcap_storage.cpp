#include "pcap_storage.h"

#if PWNA_HAS_SD

#include <esp_random.h>
#include <esp_timer.h>
#include <string.h>

#include "config.h"

namespace {

constexpr uint32_t kPcapMagic = 0xa1b2c3d4;
constexpr uint32_t kSnapLen = 65535;
constexpr uint32_t kLinkTypeRadiotap = 127;
constexpr uint8_t kRadiotapLen = 13;

uint16_t channelToFreq(uint8_t channel) {
    if (channel == 14) {
        return 2484;
    }
    if (channel >= 1 && channel <= 13) {
        return static_cast<uint16_t>(2407 + channel * 5);
    }
    if (channel >= 32) {
        return static_cast<uint16_t>(5000 + channel * 5);
    }
    return 2412;
}

void writeLe16(File& file, uint16_t value) {
    const uint8_t bytes[2] = {static_cast<uint8_t>(value & 0xff),
                               static_cast<uint8_t>((value >> 8) & 0xff)};
    file.write(bytes, sizeof(bytes));
}

void writeLe32(File& file, uint32_t value) {
    const uint8_t bytes[4] = {
        static_cast<uint8_t>(value & 0xff),
        static_cast<uint8_t>((value >> 8) & 0xff),
        static_cast<uint8_t>((value >> 16) & 0xff),
        static_cast<uint8_t>((value >> 24) & 0xff),
    };
    file.write(bytes, sizeof(bytes));
}

portMUX_TYPE g_stats_mux = portMUX_INITIALIZER_UNLOCKED;

}  // namespace

bool PcapStorage::begin() {
    if (mounted_) {
        return true;
    }

    SPI.begin(PWNA_SD_SCK, PWNA_SD_MISO, PWNA_SD_MOSI, PWNA_SD_CS);
    if (!SD.begin(PWNA_SD_CS, SPI, PWNA_SD_SPI_HZ)) {
        return false;
    }
    SD.mkdir(PWNA_PCAP_DIR);
    mounted_ = true;

    if (file_mutex_ == nullptr) {
        file_mutex_ = xSemaphoreCreateMutex();
    }
    if (queue_ == nullptr) {
        queue_ = xQueueCreate(PWNA_PCAP_QUEUE_DEPTH, sizeof(PacketJob));
    }
    if (queue_ == nullptr || file_mutex_ == nullptr) {
        mounted_ = false;
        return false;
    }

    if (task_ == nullptr) {
        xTaskCreate(writerTask, "pcap_writer", 4096, this, 1, &task_);
    }
    return true;
}

void PcapStorage::end() {
    stopSession();

    if (task_ != nullptr) {
        vTaskDelete(task_);
        task_ = nullptr;
    }
    if (queue_ != nullptr) {
        vQueueDelete(queue_);
        queue_ = nullptr;
    }
    if (file_mutex_ != nullptr) {
        vSemaphoreDelete(file_mutex_);
        file_mutex_ = nullptr;
    }
    mounted_ = false;
}

bool PcapStorage::startSession() {
    if (!mounted_ || file_mutex_ == nullptr) {
        return false;
    }
    if (xSemaphoreTake(file_mutex_, portMAX_DELAY) != pdTRUE) {
        return false;
    }

    if (active_) {
        closeFileLocked();
    }
    const bool ok = openFileLocked();
    xSemaphoreGive(file_mutex_);
    return ok;
}

void PcapStorage::stopSession() {
    if (file_mutex_ == nullptr) {
        return;
    }
    if (xSemaphoreTake(file_mutex_, portMAX_DELAY) != pdTRUE) {
        return;
    }
    active_ = false;
    closeFileLocked();
    xSemaphoreGive(file_mutex_);
}

bool PcapStorage::enqueuePacket(const uint8_t* frame, uint16_t len,
                                 uint8_t channel, int8_t rssi) {
    if (!active_ || queue_ == nullptr || frame == nullptr || len == 0 ||
        len > PWNA_PCAP_MAX_PACKET) {
        taskENTER_CRITICAL(&g_stats_mux);
        stats_.dropped++;
        taskEXIT_CRITICAL(&g_stats_mux);
        return false;
    }

    uint8_t* copy = static_cast<uint8_t*>(malloc(len));
    if (copy == nullptr) {
        taskENTER_CRITICAL(&g_stats_mux);
        stats_.dropped++;
        taskEXIT_CRITICAL(&g_stats_mux);
        return false;
    }
    memcpy(copy, frame, len);

    const PacketJob job = {len, channel, rssi, copy};
    if (xQueueSend(queue_, &job, 0) != pdTRUE) {
        free(copy);
        taskENTER_CRITICAL(&g_stats_mux);
        stats_.dropped++;
        taskEXIT_CRITICAL(&g_stats_mux);
        return false;
    }
    return true;
}

PcapStorage::Stats PcapStorage::stats() {
    taskENTER_CRITICAL(&g_stats_mux);
    const Stats snapshot = stats_;
    taskEXIT_CRITICAL(&g_stats_mux);
    return snapshot;
}

void PcapStorage::writerTask(void* arg) {
    auto* self = static_cast<PcapStorage*>(arg);
    PacketJob job = {};

    for (;;) {
        if (xQueueReceive(self->queue_, &job, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (job.data == nullptr) {
            continue;
        }

        if (xSemaphoreTake(self->file_mutex_, portMAX_DELAY) == pdTRUE) {
            if (self->active_ && self->file_) {
                self->writeRecord(job);
            }
            xSemaphoreGive(self->file_mutex_);
        }
        free(job.data);
    }
}

bool PcapStorage::openFileLocked() {
    const uint32_t seconds =
        static_cast<uint32_t>(esp_timer_get_time() / 1000000ULL);
    const uint32_t rnd = esp_random() & 0xffff;
    snprintf(path_, sizeof(path_), PWNA_PCAP_DIR "/hs_%08lx_%04lx.pcap",
             static_cast<unsigned long>(seconds),
             static_cast<unsigned long>(rnd));

    file_ = SD.open(path_, FILE_WRITE);
    if (!file_) {
        path_[0] = '\0';
        return false;
    }

    writeGlobalHeader();
    taskENTER_CRITICAL(&g_stats_mux);
    stats_ = {};
    taskEXIT_CRITICAL(&g_stats_mux);
    active_ = true;
    return true;
}

void PcapStorage::closeFileLocked() {
    if (file_) {
        file_.flush();
        file_.close();
    }
}

void PcapStorage::writeGlobalHeader() {
    writeLe32(file_, kPcapMagic);
    writeLe16(file_, 2);
    writeLe16(file_, 4);
    writeLe32(file_, 0);
    writeLe32(file_, 0);
    writeLe32(file_, kSnapLen);
    writeLe32(file_, kLinkTypeRadiotap);
}

void PcapStorage::writeRecord(const PacketJob& job) {
    uint8_t radiotap[kRadiotapLen] = {0};
    radiotap[2] = kRadiotapLen;
    radiotap[3] = 0;
    radiotap[4] = 0x28;

    const uint16_t freq = channelToFreq(job.channel);
    radiotap[8] = static_cast<uint8_t>(freq & 0xff);
    radiotap[9] = static_cast<uint8_t>((freq >> 8) & 0xff);
    radiotap[10] = 0x80;
    radiotap[11] = 0x00;
    radiotap[12] = static_cast<uint8_t>(job.rssi);

    const uint64_t now_us = esp_timer_get_time();
    const uint32_t ts_sec = static_cast<uint32_t>(now_us / 1000000ULL);
    const uint32_t ts_usec = static_cast<uint32_t>(now_us % 1000000ULL);
    const uint32_t incl_len = kRadiotapLen + job.len;

    writeLe32(file_, ts_sec);
    writeLe32(file_, ts_usec);
    writeLe32(file_, incl_len);
    writeLe32(file_, incl_len);
    file_.write(radiotap, kRadiotapLen);
    file_.write(job.data, job.len);

    taskENTER_CRITICAL(&g_stats_mux);
    stats_.packets++;
    stats_.bytes += incl_len;
    taskEXIT_CRITICAL(&g_stats_mux);
}

#endif  // PWNA_HAS_SD
