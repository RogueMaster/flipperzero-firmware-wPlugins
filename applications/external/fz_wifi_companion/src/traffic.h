#pragma once
#include "eapol.h"
#include "recorder.h"
#include "pcap_join.h"
#define FW_TRAFFIC_RETRY_MS 5000u

typedef enum {
    FwTrafficIdle,
    FwTrafficRunning,
    FwTrafficCooldown,
    FwTrafficDone,
    FwTrafficCancelled,
    FwTrafficError
} FwTrafficPhase;
typedef enum {
    FwTrafficNoFailure,
    FwTrafficFault,
    FwTrafficPmfRequired
} FwTrafficFailure;
typedef struct {
    void* context;
    bool (*open)(void*); /* One uniquely named PCAP for the entire workflow. */
    bool (*write)(void*, const uint8_t*, size_t); /* Write AND sync before returning true. */
    bool (*finish)(void*, const FwCaptureInfo*);
    void (*abandon)(void*, const char*);
    void (*message)(void*, const char*);
} FwTrafficIo;
typedef struct {
    FwTrafficIo io;
    FwRecorder* recorder;
    FwEapol eapol;
    FwValidation validation;
    FwValidationResult result;
    FwPcapJoin join;
    FwCaptureInfo total;
    unsigned observed_client, completed;
    bool file_open, start_seen;
    uint32_t first_capture_at, offset_ms;
    FwTrafficPhase phase;
    FwTrafficFailure failure;
    char bssid[18], client[18], reason[64];
    uint8_t channel;
    uint32_t seconds, epoch, started_at, captured_at, query_at, retry_at;
    unsigned attempt, saved, control;
    bool deauth, cancelled, failed, finishing, request_queued, request_sent, burst_complete,
        reply_seen;
} FwTraffic;
void fw_traffic_init(FwTraffic*, FwRecorder*, FwTrafficIo);
bool fw_traffic_active(const FwTraffic*);
bool fw_traffic_start(
    FwTraffic*,
    const char* bssid,
    uint8_t channel,
    const char* client,
    uint32_t seconds,
    uint32_t epoch,
    uint32_t now);
void fw_traffic_tick(FwTraffic*, uint32_t now, bool board_ready);
void fw_traffic_stop(FwTraffic*);
void fw_traffic_fault(FwTraffic*, const char* reason);
void fw_traffic_sent(FwTraffic*, const char* command);
void fw_traffic_line(FwTraffic*, const char* line);
void fw_traffic_prompt(FwTraffic*);
bool fw_traffic_write(FwTraffic*, const uint8_t* bytes, size_t size);
bool fw_traffic_attempt_finish(FwTraffic*, const FwCaptureInfo*);
void fw_traffic_abandon(FwTraffic*, const char*);
unsigned fw_traffic_mask(const FwTraffic*);
