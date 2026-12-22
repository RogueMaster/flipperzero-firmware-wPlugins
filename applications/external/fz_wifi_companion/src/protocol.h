#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FW_LINE_MAX      1024
#define FW_COMMAND_MAX   63
#define FW_CHUNK_MAX     256
#define FW_BYTE_LIMIT    (1024u * 1024u)
#define FW_FILENAME_MAX  64
/* Keep one excess byte plus the terminator so fw_filename rejects truncated directory entries. */
#define FW_DIR_NAME_SIZE (FW_FILENAME_MAX + 2)
/* Two CRLFs and the terminal prompt complete the 64-byte HIL response. */
#define FW_HIL_BODY_SIZE (64 - 6)

void fw_hil_health(
    char text[FW_HIL_BODY_SIZE + 1],
    const char* revision,
    const char* state,
    uint32_t tick,
    size_t heap);

bool fw_number(const char* text, uint32_t max, uint32_t* value);
bool fw_mac(const char* text);
bool fw_field(const char* line, const char* key, char* value, size_t size);
bool fw_uint_field(const char* line, const char* key, uint32_t* value);
uint32_t fw_crc32(const uint8_t* bytes, size_t size);
bool fw_chunk(const char* line, uint32_t id, uint32_t seq, uint8_t* data, size_t* size);
bool fw_pair(const char* line, const char* word, uint32_t id, uint32_t seq);
bool fw_filename(const char* name);
bool fw_command(const char* text);

/* Incremental framing validation. A DATA chunk can split any PCAP structure. */
typedef struct {
    uint8_t header[24];
    unsigned used;
    unsigned phase;
    uint32_t remaining;
    uint32_t bytes;
    uint32_t records;
    uint8_t channel;
} FwPcap;
bool fw_pcap_feed(FwPcap* parser, const uint8_t* data, size_t size);
bool fw_pcap_complete(const FwPcap* parser);
