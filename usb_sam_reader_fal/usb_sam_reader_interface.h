#pragma once

#include "../usb_sam_reader_logic.h"

#include <stdbool.h>
#include <stdint.h>

#define USB_SAM_READER_PLUGIN_APP_ID      "plugin_usb_sam_reader"
#define USB_SAM_READER_PLUGIN_API_VERSION 2

#define USB_SAM_READER_NAME_MAX 32U

typedef struct {
    uint16_t vid;
    uint16_t pid;
    char manufacturer[USB_SAM_READER_NAME_MAX];
    char product[USB_SAM_READER_NAME_MAX];
} UsbSamReaderIdentity;

typedef struct {
    void* context;
    void (*get_atr)(void* context, uint8_t* atr, uint16_t* atr_length);
    SeaderUsbSamRawTransceive transceive;
} UsbSamReaderHost;

typedef struct {
    uint32_t apdu_count;
    uint32_t ccid_count;
    const char* last_command;
    uint16_t atr_length;
    int32_t last_usb_write;
} UsbSamReaderStats;

typedef struct {
    const char* name;
    bool (*probe)(char* reason, size_t reason_size);
    void* (*alloc)(const UsbSamReaderIdentity* identity, const UsbSamReaderHost* host);
    bool (*start)(void* plugin_context);
    void (*stop)(void* plugin_context);
    void (*free)(void* plugin_context);
    void (*get_stats)(const void* plugin_context, UsbSamReaderStats* stats);
} PluginUsbSamReader;
