#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TELEMETRY_MODEL_SIZE  24
#define TELEMETRY_EFFORT_SIZE 12
#define TELEMETRY_MODE_SIZE   16
#define TELEMETRY_STATE_SIZE  16
#define TELEMETRY_RESET_SIZE  16

typedef struct {
    bool received;
    char model[TELEMETRY_MODEL_SIZE];
    char effort[TELEMETRY_EFFORT_SIZE];
    char mode[TELEMETRY_MODE_SIZE];
    char state[TELEMETRY_STATE_SIZE];
    char reset[TELEMETRY_RESET_SIZE];
    int8_t quota_pct;
    int8_t context_pct;
} Telemetry;

void telemetry_init(Telemetry* telemetry);

/* Parses a compact status frame:
 * AGY|m=Neon|e=high|q=82|r=3h12m|c=42|s=working|md=plan
 * Returns true if the line was a valid AGY frame and updated state. */
bool telemetry_parse_line(Telemetry* telemetry, const char* line);

/* Returns true when transitioning from active work to idle/review/error. */
bool telemetry_should_notify(const char* prev_state, const char* next_state);
