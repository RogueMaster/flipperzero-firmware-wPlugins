#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SEADER_READER_NAME_MAX        32
#define SEADER_READER_DEFAULT_VID     0x1209U
#define SEADER_READER_DEFAULT_PID     0x5346U
#define SEADER_READER_DEFAULT_MANUF   "ACS"
#define SEADER_READER_DEFAULT_PRODUCT "ACR39U ICC Reader"

typedef struct {
    uint16_t vid;
    uint16_t pid;
    char manufacturer[SEADER_READER_NAME_MAX];
    char product[SEADER_READER_NAME_MAX];
} SeaderReaderConfig;

void seader_reader_config_default(SeaderReaderConfig* config);
void seader_reader_identity_apply(
    SeaderReaderConfig* config,
    const char* manufacturer,
    const char* product,
    uint32_t pid,
    bool has_pid);
