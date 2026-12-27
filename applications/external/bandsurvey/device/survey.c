#include "survey.h"

#include <string.h>

static const size_t band_count[3] = {75, 119, 230};

uint32_t survey_frequency(size_t index) {
    if(index < 74) return 300000000u + (uint32_t)index * 650000u;
    if(index == 74) return 348000000u;
    if(index < 194) return 300000000u + (134u + (uint32_t)(index - 75)) * 650000u;
    if(index < SURVEY_VISITS) return 300000000u + (737u + (uint32_t)(index - 194)) * 650000u;
    return 0;
}

size_t survey_band(size_t index) {
    return index < 75 ? 0 : index < 194 ? 1 : 2;
}

static void put32(uint8_t* p, uint32_t value) {
    for(size_t i = 0; i < 4; i++)
        p[i] = (uint8_t)(value >> (8 * i));
}

uint32_t survey_crc(uint32_t crc, const uint8_t* data, size_t size) {
    crc = ~crc;
    for(size_t i = 0; i < size; i++) {
        crc ^= data[i];
        for(size_t bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return ~crc;
}

static void make_header(uint8_t* data, uint32_t wall_time) {
    memcpy(data, "SGS1", 4);
    put32(data + 4, wall_time);
    put32(data + 8, 1000);
    put32(data + 12, 300000000);
    put32(data + 16, 650000);
    put32(data + 20, 348000000);
    put32(data + 24, 650000);
    data[28] = 3;
    data[29] = 0;
    data[30] = (uint8_t)-85;
    data[31] = 1;
}

bool survey_can_append_row(uint32_t completed_rows) {
    return SURVEY_HEADER_SIZE + ((uint64_t)completed_rows + 1u) * SURVEY_ROW_SIZE +
               SURVEY_END_SIZE <=
           SURVEY_MAX_BYTES;
}

SurveyQuality survey_quality(const SurveyProgress* progress) {
    if(!progress->valid[0] && !progress->valid[1] && !progress->valid[2]) return SurveyInvalid;
    if(progress->full_rows < 20 || progress->long_gap) return SurveyLimited;
    for(size_t band = 0; band < 3; band++) {
        uint64_t expected = (uint64_t)progress->rows * band_count[band];
        if(progress->valid[band] * 100u < expected * 95u) return SurveyLimited;
    }
    return SurveyUsable;
}

static bool write_synced(const SurveyOps* ops, const uint8_t* bytes, size_t size) {
    return ops->write(ops->context, bytes, size) == size && ops->sync(ops->context);
}

static SurveyStop check_stop(const SurveyOps* ops, bool* good) {
    SurveyStop request = ops->stop_requested(ops->context);
    if(request) return request;
    if(ops->battery(ops->context) <= 10) return SurveyStopBattery;
    uint64_t space;
    if(!ops->free_space(ops->context, &space)) {
        *good = false;
        return SurveyContinue;
    }
    if(space < SURVEY_RESERVE + SURVEY_ROW_SIZE) return SurveyStopSpace;
    return SurveyContinue;
}

SurveyResult survey_run(const SurveyOps* ops, uint32_t wall_time) {
    void* context = ops->context;
    SurveyResult result = {0};
    SurveyProgress* progress = &result.progress;
    uint8_t row[SURVEY_ROW_SIZE];
    uint8_t prior[SURVEY_VISITS] = {0};
    uint8_t empty[3] = {0};
    uint8_t header[SURVEY_HEADER_SIZE];
    make_header(header, wall_time);
    progress->last_progress = ops->tick(context);
    uint64_t initial_space;
    if(!ops->free_space(context, &initial_space)) {
        result.failure = SurveyFailureStorage;
        return result;
    }
    if(initial_space < SURVEY_RESERVE + SURVEY_HEADER_SIZE + SURVEY_END_SIZE) {
        result.stop = SurveyStopSpace;
        return result;
    }
    if(!ops->create(context)) {
        result.failure = SurveyFailureStorage;
        return result;
    }
    bool good = write_synced(ops, header, sizeof(header));
    if(!good) result.failure = SurveyFailureWriteClose;
    uint32_t crc = survey_crc(0, header, sizeof(header));
    bool radio_started = false;
    bool previous_usb = false;
    uint32_t previous_end = 0;
    uint32_t now = ops->tick(context);
    if(good && (now - progress->last_progress >= SURVEY_STALL_MS ||
                ops->stop_requested(context) == SurveyStopStall)) {
        progress->worker_stalled = true;
        result.stop = SurveyStopStall;
    }
    progress->last_progress = now;
    ops->progress(context, progress);
    while(good && !result.stop) {
        result.stop = check_stop(ops, &good);
        if(!good) result.failure = SurveyFailureStorage;
        if(good && (ops->tick(context) - progress->last_progress >= SURVEY_STALL_MS ||
                    ops->stop_requested(context) == SurveyStopStall)) {
            progress->worker_stalled = true;
            result.stop = SurveyStopStall;
        }
        /* A space query error must leave the file incomplete. */
        if(result.stop) break;
        if(!good) break;
        if(!radio_started) {
            radio_started = true;
            if(!ops->radio_begin(context)) {
                result.stop = SurveyStopRadio;
                progress->radio_fault = true;
                break;
            }
        }
        if(!survey_can_append_row(progress->rows)) {
            result.stop = SurveyStopSpace;
            break;
        }
        memcpy(row, "ROW1", 4);
        put32(row + 4, progress->rows);
        uint32_t start = ops->tick(context);
        if(progress->rows && start - previous_end > UINT32_MAX / 2u) {
            good = false;
            break;
        }
        put32(row + 8, start);
        bool usb = ops->usb(context);
        uint32_t last_tick = start;
        row[16] = usb;
        row[17] = ops->battery(context);
        row[18] = progress->rows && usb != previous_usb;
        row[19] = 0;
        if(row[17] <= 10) {
            result.stop = SurveyStopBattery;
            break;
        }
        if(row[17] > 100) {
            good = false;
            break;
        }
        size_t valid[3] = {0};
        int8_t first[3] = {0};
        bool varied[3] = {false};
        for(size_t i = 0; i < SURVEY_VISITS; i++) {
            int8_t reading = SURVEY_MISSING;
            SurveyVisit status = ops->visit(context, survey_frequency(i), &reading);
            if(!status && reading == SURVEY_MISSING) status = SurveyVisitReading;
            size_t band = survey_band(i);
            if(status) {
                reading = SURVEY_MISSING;
                row[19] |= (uint8_t)status;
            } else {
                if(!valid[band]) first[band] = reading;
                if(first[band] != reading) varied[band] = true;
                valid[band]++;
            }
            row[20 + i] = (uint8_t)reading;
            if(ops->usb(context) != usb) row[18] = 1;
            uint32_t now = ops->tick(context);
            if(now - last_tick > UINT32_MAX / 2u) {
                good = false;
                break;
            }
            last_tick = now;
        }
        if(!good) break;
        previous_usb = ops->usb(context);
        if(previous_usb != usb) row[18] = 1;
        uint32_t end = ops->tick(context);
        if(end - last_tick > UINT32_MAX / 2u) {
            good = false;
            break;
        }
        previous_end = end;
        put32(row + 12, end);
        if(!write_synced(ops, row, sizeof(row))) {
            result.failure = SurveyFailureWriteClose;
            good = false;
            break;
        }
        crc = survey_crc(crc, row, sizeof(row));
        if(progress->rows && start - progress->last_start > SURVEY_STALL_MS)
            progress->long_gap = true;
        if(end - start > SURVEY_STALL_MS) progress->long_gap = true;
        if(!row[19]) {
            if(progress->rows && !memcmp(prior, row + 20, SURVEY_VISITS))
                progress->identical = true;
            progress->full_rows++;
        }
        memcpy(prior, row + 20, SURVEY_VISITS);
        for(size_t band = 0; band < 3; band++) {
            progress->valid[band] += valid[band];
            if(valid[band] == band_count[band] && !varied[band]) progress->flat_band = true;
            empty[band] = valid[band] ? 0 : empty[band] + 1;
            if(empty[band] >= 2) progress->radio_fault = true;
        }
        progress->last_start = start;
        now = ops->tick(context);
        if(now - progress->last_progress >= SURVEY_STALL_MS || end - start > SURVEY_STALL_MS ||
           ops->stop_requested(context) == SurveyStopStall)
            progress->worker_stalled = true;
        progress->last_progress = now;
        progress->rows++;
        ops->progress(context, progress);
#ifdef BANDSURVEY_TEST_ABORT_BEFORE_MARKER
        result.failure = SurveyFailureTest;
        good = false;
        break;
#endif
        if(progress->worker_stalled) {
            result.stop = SurveyStopStall;
            break;
        }
        if(progress->radio_fault) {
            result.stop = SurveyStopRadio;
            break;
        }
    }
    if(radio_started) ops->radio_end(context);
    if(good && ops->stop_requested(context) == SurveyStopStall) {
        progress->worker_stalled = true;
        result.stop = SurveyStopStall;
    }
    uint8_t marker[SURVEY_END_SIZE];
    if(good && result.stop) {
        memcpy(marker, "END1", 4);
        put32(marker + 4, progress->rows);
        put32(marker + 8, (uint32_t)result.stop);
        put32(marker + 12, survey_crc(crc, marker, 12));
        good = write_synced(ops, marker, sizeof(marker));
        if(!good) result.failure = SurveyFailureWriteClose;
    }
    bool closed = ops->close(context);
    if(!closed) result.failure = SurveyFailureWriteClose;
    if(good && closed && result.stop) {
        uint64_t size =
            SURVEY_HEADER_SIZE + (uint64_t)progress->rows * SURVEY_ROW_SIZE + SURVEY_END_SIZE;
        result.saved = ops->verify(context, size, marker, sizeof(marker));
        if(!result.saved) result.failure = SurveyFailureVerify;
    }
    result.quality = survey_quality(progress);
    return result;
}

bool survey_button_press(SurveyButton* button, uint32_t now) {
    if(!button->started) {
        button->started = true;
        return true;
    }
    if(button->released && !button->down) {
        button->down = true;
        button->held_since = now;
    }
    return false;
}

bool survey_button_release(SurveyButton* button, uint32_t now) {
    bool stop = survey_button_hold(button, now) >= SURVEY_HOLD_MS;
    button->released = button->started;
    button->down = false;
    return stop;
}

uint32_t survey_button_hold(const SurveyButton* button, uint32_t now) {
    if(!button->down) return 0;
    uint32_t elapsed = now - button->held_since;
    return elapsed > SURVEY_HOLD_MS ? SURVEY_HOLD_MS : elapsed;
}

bool survey_back_event(bool* down, bool enabled, bool pressed) {
    bool exit = enabled && !pressed && *down;
    *down = enabled && pressed;
    return exit;
}
