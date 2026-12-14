#pragma once
#include "detector.h"
#include <stddef.h>

#define LORA_PAYLOAD_SAMPLES 1024
#define LORA_PAYLOAD_PULSES  160
#define LORA_PAYLOAD_NIBBLES 514
#define LORA_PAYLOAD_METRICS 268

typedef enum {
    LoraPayloadHeaderFailed,
    LoraPayloadDamaged,
    LoraPayloadCrcOk,
} LoraPayloadStatus;
typedef struct {
    uint64_t detection_time;
    LoraPayloadStatus status;
    uint8_t length, coding_rate, decoded_bytes, sf;
    bool payload_complete, crc_present;
    uint16_t received_crc, computed_crc;
    /* A bounded soft-metric search found a CRC-consistent candidate.
     * It remains tentative; CRC alone does not authenticate a correction. */
    bool crc_repaired;
    uint8_t crc_corrections;
    /* Weak protocol prior from the first decoded payload block. */
    uint8_t format_score;
    float quality;
    int8_t packet_type;
    uint8_t hops, node_type, combined_copies;
    char name[33], channel_name[33], route_hint[33], detail[48], text[240];
    bool public_mac_ok;
    uint8_t private_ack[6], private_ack_len;
    uint8_t receipt_hash[4];
    bool receipt_valid;
    uint32_t request_id;
    bool meshtastic;
    uint8_t data[255];
} LoraPayloadResult;
typedef void (*LoraPayloadCallback)(const LoraPayloadResult*, void*);
typedef struct {
    uint64_t end;
    uint32_t duration;
    bool high;
} LoraPayloadPulse;
typedef struct {
    LoraPayloadPulse pulses[LORA_PAYLOAD_PULSES];
    unsigned pulse_write, pulse_count;
    uint64_t time_us, origin;
    LoraDetection detection;
    bool active, header, has_crc, edge_refine;
    unsigned sample_count, block_count, nibble_count, need, symbols;
    float symbol_start, period, drift, phase_bias;
    int32_t template_sum[LORA_PAYLOAD_SAMPLES + 1];
    unsigned template_count;
    float re[LORA_PAYLOAD_SAMPLES];
    float llr[8][11];
    uint8_t nibbles[LORA_PAYLOAD_NIBBLES];
    int8_t metrics[LORA_PAYLOAD_METRICS][16];
    /* Optional 8 KB scratch for combining damaged copies of a long advert.
     * Core CRC/private decoding works when memory pressure leaves this NULL. */
    int16_t (*advert_metrics)[16];
    uint8_t advert_body[132];
    unsigned advert_length, advert_copies;
    uint64_t advert_time;
    LoraPayloadResult result;
    bool (*cancelled)(void*); /* optional, checked at each symbol for prompt shutdown */
    LoraPayloadCallback callback;
    /* Optional independent channel-MAC check for CRC repair ranking. */
    bool (*channel_mac)(LoraPayloadResult*, void*);
    void* context;
} LoraPayload;

void lora_payload_init(LoraPayload*, LoraPayloadCallback, void*);
/* MeshCore US SF7 and Meshtastic SF7..11; unsupported PHYs stay detection-only. */
bool lora_payload_supported(const LoraDetection*);
bool lora_payload_start(LoraPayload*, const LoraDetection*);
void lora_payload_feed(LoraPayload*, bool high, uint32_t duration);
/* Finish a bounded capture, preserving any recovered payload prefix. */
void lora_payload_end(LoraPayload*);
/* Strict bounds-checked protocol parsing, also usable by desktop tests. */
bool lora_payload_describe(LoraPayloadResult*);
/* Bounded MeshCore-only recovery for a complete, failed-CRC payload. */
bool lora_payload_recover_crc(LoraPayload*);

/* Prefer independently CRC-checked, structurally valid, then better-correlated results. */
bool lora_payload_better(const LoraPayloadResult* candidate, const LoraPayloadResult* previous);
