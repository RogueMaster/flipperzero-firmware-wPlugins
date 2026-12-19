#pragma once
#include "protocol.h"
#include "validation.h"
typedef struct {
    uint32_t id, offset_ms, records, bytes, dropped;
    char reason[24];
    bool deauth_requested;
} FwAttemptInfo;

typedef struct {
    uint32_t id, sequence, seconds, epoch, records, bytes, dropped, eapol;
    uint32_t messages[4];
    char bssid[18];
    uint8_t channel;
    char reason[24];
    uint32_t traffic_attempt, traffic_limit;
    bool deauth_requested;
    uint8_t indicator_mask;
    char indicator_client[18];
    FwValidationResult validation;
    FwAttemptInfo attempts[3];
} FwCaptureInfo;

typedef struct {
    void* context;
    bool (*send)(void*, const char*);
    /* Must write all bytes and flush before returning true. */
    bool (*write)(void*, const uint8_t*, size_t);
    bool (*finish)(void*, const FwCaptureInfo*);
    void (*abandon)(void*, const char*);
    void (*message)(void*, const char*);
} FwRecorderIo;

typedef enum {
    FwIdle,
    FwPreflight,
    FwTarget,
    FwStart,
    FwRead,
    FwAck,
    FwStatus,
    FwClose,
    FwStop,
    FwUser,
    FwAbort,
    FwReject, /* Discard the remainder of a rejected reply through its prompt. */
    FwDone,
    FwFailed
} FwPhase;

typedef struct {
    FwRecorderIo io;
    /* Optional per-request sink. Open only after both preflight prompts. */
    bool (*prepare)(void*);
    FwCaptureInfo info;
    FwPcap pcap;
    FwPhase phase, next;
    bool sent, reply, prompt, possible_start, stop_requested;
    bool global_stop;
    bool user_stopping; /* UI latch; cleared only when a new recorder starts. */
    unsigned attempts;
    uint32_t started_at, sent_at, delay_until;
    char command[64];
    char queued[64];
    char expected_bssid[18];
    uint8_t expected_channel;
    bool require_deauth, aggregate;
    char error[96];
} FwRecorder;

void fw_recorder_init(FwRecorder*, FwRecorderIo);
bool fw_recorder_active(const FwRecorder*);
bool fw_recorder_pending(const FwRecorder*);
bool fw_recorder_start(FwRecorder*, uint32_t seconds, uint32_t epoch, uint32_t now);
void fw_recorder_tick(FwRecorder*, uint32_t now);
void fw_recorder_line(FwRecorder*, const char* line);
void fw_recorder_prompt(FwRecorder*);
void fw_recorder_stop(FwRecorder*, bool global);
/* Queues an ordinary command between transfers; handles session shortcuts. */
bool fw_recorder_command(FwRecorder*, const char* command);
void fw_recorder_abort(FwRecorder*, const char* reason);

/* Optional GUI preflight constraint; set immediately after start, before ticking. */
bool fw_recorder_expect_target(FwRecorder*, const char* bssid, uint8_t channel, bool deauth);
