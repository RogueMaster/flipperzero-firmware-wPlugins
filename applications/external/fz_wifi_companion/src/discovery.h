#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FW_DISCOVERY_LIMIT 32
#define FW_CLIENT_WATCH_MS 30000u
typedef struct {
    char mac[18], ssid[33], auth[16];
    uint8_t channel;
    int8_t rssi;
} FwAp;
typedef struct {
    char mac[18];
    int8_t rssi;
    bool have_rssi;
    uint32_t tx, rx;
    uint64_t age_ms;
} FwClient;
typedef enum {
    FwDiscoverScan,
    FwDiscoverSelect,
    FwDiscoverClients
} FwDiscoverAction;
typedef enum {
    FwDiscoverIdle,
    FwDiscoverCheck,
    FwDiscoverScanning,
    FwDiscoverAps,
    FwDiscoverSet,
    FwDiscoverVerify,
    FwDiscoverWatching,
    FwDiscoverCancel, /* Wait for the acknowledgement of an explicit stop. */
    FwDiscoverDrain /* Cancel a short request without sending another command. */
} FwDiscoverPhase;
typedef enum {
    FwDiscoverNone,
    FwDiscoverApResult,
    FwDiscoverTargetResult,
    FwDiscoverClientResult,
    FwDiscoverCancelled,
    FwDiscoverError
} FwDiscoverResult;
typedef struct {
    void* context;
    bool (*send)(void* context, const char* command);
} FwDiscoverIo;
typedef struct {
    FwDiscoverIo io;
    FwDiscoverPhase phase;
    FwDiscoverAction action;
    FwDiscoverResult result;
    FwAp aps[FW_DISCOVERY_LIMIT], selected, pending;
    FwClient clients[FW_DISCOVERY_LIMIT];
    unsigned ap_count, client_count, expected, rows;
    uint32_t ap_total, client_overflow, started, timeout, aps_generation;
    bool aps_valid, target_valid, clients_valid;
    bool reply, header, ack, prompt, bad, cancelling_error;
    bool scan_active, scan_progress_valid;
    uint8_t scan_completed, scan_total, scan_channel;
    /* Timed observation starts at the board's ACK; cancellation freezes elapsed time. */
    bool watch_progress_valid;
    uint32_t watch_started, watch_elapsed_ms;
    char error[64];
} FwDiscovery;

bool fw_ap_parse(const char* text, unsigned index, FwAp* ap);
bool fw_client_parse(const char* text, unsigned index, FwClient* client);
void fw_discovery_init(FwDiscovery* d, FwDiscoverIo io);
bool fw_discovery_active(const FwDiscovery* d);
bool fw_discovery_cancelling(const FwDiscovery* d);
/* Caller grants exclusive UART ownership only when the board is at a prompt. */
bool fw_discovery_start(FwDiscovery* d, FwDiscoverAction action, unsigned index, uint32_t now);
bool fw_discovery_scan(FwDiscovery* d, bool active, uint32_t now);
void fw_discovery_line(FwDiscovery* d, const char* text);
void fw_discovery_prompt(FwDiscovery* d);
void fw_discovery_tick(FwDiscovery* d, uint32_t now);
void fw_discovery_cancel(FwDiscovery* d, uint32_t now);
void fw_discovery_fault(FwDiscovery* d, const char* error, uint32_t now);
/* A board reset or terminal mutation invalidates all menu snapshots. */
void fw_discovery_invalidate(FwDiscovery* d);
