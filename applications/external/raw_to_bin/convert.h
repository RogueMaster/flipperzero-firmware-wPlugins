#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MAX_RUNS    2560
#define MAX_BITS    4096
#define OUTPUT_SIZE 2560

typedef enum {
    ModeAuto,
    ModeOriginal,
    ModeVolpe
} ConvertMode;

typedef struct {
    uint32_t cycles;
    uint32_t min[3], max[3];
    uint64_t high_us, period_us;
} ToneWindow;

typedef struct {
    ToneWindow current, accepted;
    uint32_t pending_high;
    bool conflict;
} ToneScan;

typedef struct {
    int32_t runs[MAX_RUNS];
    uint32_t count;
    uint32_t period;
    uint32_t frequency;
    char preset[64];
    char custom[512];
    bool tone;
    ToneScan scan;
    bool module;
    bool raw;
    bool version;
    bool type;
    char line[544];
    size_t used;
    bool samples;
    bool has_sample;
} Capture;

typedef struct {
    uint32_t te;
    uint32_t bits;
    uint32_t max_error;
    uint32_t frequency;
    bool reduced;
    bool synthesized;
    uint32_t pulse_hz, duty_percent, cycles, baud, shortest;
    uint8_t bytes[MAX_BITS / 8];
    char file[OUTPUT_SIZE];
} BinFile;

/** Initialize before passing consecutive file chunks to capture_feed. */
void capture_init(Capture* c);
bool capture_feed(Capture* c, const char* data, size_t size);
/** Finalize the last line and validate metadata and sample count. */
bool capture_finish(Capture* c);
/** Convert a validated capture. Volpe explicitly substitutes the measured profile. */
bool convert_capture(const Capture* c, ConvertMode mode, BinFile* out);
