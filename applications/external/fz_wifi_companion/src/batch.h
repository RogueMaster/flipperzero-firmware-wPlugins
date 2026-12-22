#pragma once
#include "automation.h"

/* One radio/controller set, bounded queue, no heap allocation in the scheduler. */
#define FW_BATCH_AP_DEFAULT_MS (10u * 60u * 1000u)
#define FW_BATCH_DEFAULT_MS    (2u * 60u * 60u * 1000u)
typedef enum {
    FwBatchIdle,
    FwBatchNext,
    FwBatchRefresh,
    FwBatchSelect,
    FwBatchRun,
    FwBatchDrain,
    FwBatchIdleCheck,
    FwBatchDone,
    FwBatchStopped,
    FwBatchError
} FwBatchPhase;
typedef enum {
    FwBatchNotRun,
    FwBatchRunning,
    FwBatchValid,
    FwBatchNoClients,
    FwBatchExhausted,
    FwBatchIncomplete,
    FwBatchNotRediscovered,
    FwBatchUnsupported,
    FwBatchPmf,
    FwBatchApLimit,
    FwBatchCancelled,
    FwBatchFault
} FwBatchOutcome;
typedef struct {
    FwAp ap; /* Exact BSSID; refreshed SSID/channel never changes queue membership. */
    FwBatchOutcome outcome;
    uint32_t elapsed_ms;
    unsigned clients, tried, saved;
    char report[FW_FILENAME_MAX + 24]; /* Per-AP report contains all PCAP references. */
} FwBatchEntry;
typedef struct FwBatch FwBatch;
typedef struct {
    void* context;
    bool (*begin)(void*, const FwBatch*);
    bool (*checkpoint)(void*, const FwBatch*, bool final);
    const char* (*ap_report)(void*);
    bool (*send)(void*, const char*);
} FwBatchIo;
struct FwBatch {
    FwBatchIo io;
    FwAuto* automation;
    FwBatchPhase phase;
    FwBatchEntry entries[FW_DISCOVERY_LIMIT];
    unsigned count, current, completed;
    uint32_t epoch, started, ap_started, waiting_at, elapsed_ms, ap_limit_ms, limit_ms;
    FwBatchOutcome pending;
    bool stop, failed, auto_started, report_open, report_ok, idle_reply, idle_prompt, idle_bad;
    char reason[64];
};
void fw_batch_init(FwBatch*, FwAuto*, FwBatchIo);
bool fw_batch_active(const FwBatch*);
bool fw_batch_start(
    FwBatch*,
    uint32_t selection,
    uint32_t generation,
    uint32_t ap_limit_ms,
    uint32_t limit_ms,
    uint32_t epoch,
    uint32_t now,
    bool board_ready);
/* Tick BEFORE traffic/recorder ticks so deadlines cancel pending retries first. */
void fw_batch_tick(FwBatch*, uint32_t now, bool board_ready);
void fw_batch_stop(FwBatch*, uint32_t now);
void fw_batch_fault(FwBatch*, const char*, uint32_t now);
void fw_batch_line(FwBatch*, const char*);
void fw_batch_prompt(FwBatch*);
const char* fw_batch_outcome_name(FwBatchOutcome);
const char* fw_batch_outcome_label(FwBatchOutcome);
const char* fw_batch_phase_name(FwBatchPhase);
unsigned fw_batch_count(const FwBatch*, FwBatchOutcome);
typedef enum {
    FwBatchCommandPass,
    FwBatchCommandStop,
    FwBatchCommandLocal,
    FwBatchCommandEmpty,
    FwBatchCommandBusy
} FwBatchCommand;
/* Shared terminal policy, including idle gaps and report/cleanup phases. */
FwBatchCommand fw_batch_command(const FwBatch*, const char*);
