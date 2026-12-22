#pragma once
#include "discovery.h"
#include "traffic.h"

#define FW_AUTO_SECONDS     60u
#define FW_AUTO_DEADLINE_MS (2u * 60u * 60u * 1000u)
typedef enum {
    FwAutoIdle,
    FwAutoWatch,
    FwAutoNext,
    FwAutoCapture,
    FwAutoStopping,
    FwAutoSuccess,
    FwAutoIncomplete,
    FwAutoCancelled,
    FwAutoError
} FwAutoPhase;
typedef enum {
    FwAutoUntried,
    FwAutoTrying,
    FwAutoMiss,
    FwAutoFound,
    FwAutoInterrupted,
    FwAutoFailed
} FwAutoOutcome;
typedef enum {
    FwAutoEndNone,
    FwAutoEndValid,
    FwAutoEndNoClients,
    FwAutoEndExhausted,
    FwAutoEndIncomplete,
    FwAutoEndCancelled,
    FwAutoEndFault
} FwAutoEnd;
typedef struct {
    FwClient client;
    FwAutoOutcome outcome;
    unsigned attempts, mask;
    FwValidationState validation;
    uint32_t packets, bytes, dropped;
    bool saved;
    char filename[FW_FILENAME_MAX + 1], reason[64];
} FwAutoClient;
typedef struct FwAuto FwAuto;
typedef struct {
    void* context;
    /* Report begin/checkpoint/finish must sync before returning success. */
    bool (*begin)(void*, const FwAuto*);
    bool (*checkpoint)(void*, const FwAuto*, bool final);
    const char* (*filename)(void*);
} FwAutoIo;
struct FwAuto {
    FwAutoIo io;
    FwDiscovery* discovery;
    FwTraffic* traffic;
    FwAutoPhase phase;
    FwAutoEnd end;
    FwAp ap;
    FwAutoClient clients[FW_DISCOVERY_LIMIT];
    unsigned count, current, completed, saved, watches;
    uint32_t epoch, started, elapsed_ms, waiting_at, overflow;
    bool cancelled, failed, report_open, report_ok;
    char reason[64];
};
void fw_auto_init(FwAuto*, FwDiscovery*, FwTraffic*, FwAutoIo);
bool fw_auto_active(const FwAuto*);
bool fw_auto_start(FwAuto*, uint32_t epoch, uint32_t now, bool board_ready);
void fw_auto_tick(FwAuto*, uint32_t now, bool board_ready);
void fw_auto_stop(FwAuto*, uint32_t now);
void fw_auto_fault(FwAuto*, const char*, uint32_t now);
const char* fw_auto_phase_name(FwAutoPhase);
const char* fw_auto_outcome_name(FwAutoOutcome);
