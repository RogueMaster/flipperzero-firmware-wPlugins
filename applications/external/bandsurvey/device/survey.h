#ifndef BAND_SURVEY_H
#define BAND_SURVEY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SURVEY_VISITS      424u
#define SURVEY_HEADER_SIZE 32u
#define SURVEY_ROW_SIZE    444u
#define SURVEY_END_SIZE    16u
#define SURVEY_RESERVE     65536u
#define SURVEY_MAX_BYTES   (512u * 1024u * 1024u)
#define SURVEY_MISSING     (-128)
#define SURVEY_HOLD_MS     1200u
#define SURVEY_STALL_MS    10000u

typedef enum {
    SurveyContinue = 0,
    SurveyStopUser = 1,
    SurveyStopBattery = 2,
    SurveyStopSpace = 3,
    SurveyStopRadio = 4,
    SurveyStopStall = 5,
} SurveyStop;

typedef enum {
    SurveyInvalid,
    SurveyLimited,
    SurveyUsable,
} SurveyQuality;

typedef enum {
    SurveyVisitOk = 0,
    SurveyVisitTune = 1,
    SurveyVisitReceive = 2,
    SurveyVisitReading = 4,
} SurveyVisit;

typedef struct {
    uint32_t rows;
    uint32_t full_rows;
    uint64_t valid[3];
    uint32_t last_progress;
    uint32_t last_start;
    bool long_gap;
    bool identical;
    bool flat_band;
    bool radio_fault;
    bool worker_stalled;
} SurveyProgress;

typedef struct {
    void* context;
    bool (*create)(void*);
    size_t (*write)(void*, const uint8_t*, size_t);
    bool (*sync)(void*);
    bool (*close)(void*);
    bool (*verify)(void*, uint64_t, const uint8_t*, size_t);
    bool (*free_space)(void*, uint64_t*);
    bool (*radio_begin)(void*);
    void (*radio_end)(void*);
    SurveyVisit (*visit)(void*, uint32_t, int8_t*);
    uint32_t (*tick)(void*);
    bool (*usb)(void*);
    uint8_t (*battery)(void*);
    SurveyStop (*stop_requested)(void*);
    void (*progress)(void*, const SurveyProgress*);
} SurveyOps;

typedef enum {
    SurveyFailureNone,
    SurveyFailureStorage,
    SurveyFailureWriteClose,
    SurveyFailureVerify,
    SurveyFailureTest,
} SurveyFailure;

typedef struct {
    bool saved;
    SurveyStop stop;
    SurveyFailure failure;
    SurveyProgress progress;
    SurveyQuality quality;
} SurveyResult;

typedef struct {
    bool started;
    bool released;
    bool down;
    uint32_t held_since;
} SurveyButton;

uint32_t survey_frequency(size_t index);
size_t survey_band(size_t index);
uint32_t survey_crc(uint32_t crc, const uint8_t* data, size_t size);
bool survey_can_append_row(uint32_t completed_rows);
SurveyQuality survey_quality(const SurveyProgress* progress);
SurveyResult survey_run(const SurveyOps* ops, uint32_t wall_time);
bool survey_button_press(SurveyButton* button, uint32_t now);
bool survey_button_release(SurveyButton* button, uint32_t now);
uint32_t survey_button_hold(const SurveyButton* button, uint32_t now);
bool survey_back_event(bool* down, bool enabled, bool pressed);

#endif
