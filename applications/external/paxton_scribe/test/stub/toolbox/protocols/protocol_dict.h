#pragma once

enum {
    LFRFIDProtocolEM4100,
    LFRFIDProtocolMax,
};

typedef struct {
    uint8_t data[5];
} ProtocolDict;

static const int lfrfid_protocols[1];

static inline ProtocolDict* protocol_dict_alloc(const void* protocols, size_t count) {
    (void)protocols, (void)count;
    return calloc(1, sizeof(ProtocolDict));
}
static inline void protocol_dict_free(ProtocolDict* dict) {
    free(dict);
}
static inline void
    protocol_dict_set_data(ProtocolDict* dict, int id, const uint8_t* data, size_t size) {
    assert(id == LFRFIDProtocolEM4100 && size == sizeof(dict->data));
    memcpy(dict->data, data, size);
}
static inline void protocol_dict_get_data(ProtocolDict* dict, int id, uint8_t* data, size_t size) {
    assert(id == LFRFIDProtocolEM4100 && size == sizeof(dict->data));
    memcpy(data, dict->data, size);
}
