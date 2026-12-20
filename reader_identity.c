#include "reader_identity.h"

#include <string.h>

static void seader_reader_identity_copy(char* destination, const char* source) {
    if(!source) return;
    size_t length = strlen(source);
    if(length >= SEADER_READER_NAME_MAX) length = SEADER_READER_NAME_MAX - 1U;
    memcpy(destination, source, length);
    destination[length] = '\0';
}

void seader_reader_config_default(SeaderReaderConfig* config) {
    if(!config) return;
    memset(config, 0, sizeof(*config));
    config->vid = SEADER_READER_DEFAULT_VID;
    config->pid = SEADER_READER_DEFAULT_PID;
    seader_reader_identity_copy(config->manufacturer, SEADER_READER_DEFAULT_MANUF);
    seader_reader_identity_copy(config->product, SEADER_READER_DEFAULT_PRODUCT);
}

void seader_reader_identity_apply(
    SeaderReaderConfig* config,
    const char* manufacturer,
    const char* product,
    uint32_t pid,
    bool has_pid) {
    if(!config) return;
    seader_reader_identity_copy(config->manufacturer, manufacturer);
    seader_reader_identity_copy(config->product, product);
    if(has_pid && pid > 0U && pid <= UINT16_MAX) config->pid = (uint16_t)pid;
}
