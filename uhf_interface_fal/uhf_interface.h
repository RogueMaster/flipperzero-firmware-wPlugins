#pragma once

#include "../uhf_module.h"
#ifdef SEADER_USB_TEST_MODE
#include "../uhf_uart.h"
#endif

#define UHF_PLUGIN_APP_ID      "plugin_uhf"
#define UHF_PLUGIN_API_VERSION 11

typedef bool (*SeaderUhfSendDer)(
    void* context,
    const uint8_t* bytes,
    size_t length,
    uint8_t from,
    uint8_t to);

typedef struct {
    const char* name;
#ifdef SEADER_USB_TEST_MODE
    void (*set_test_transport)(const SeaderUhfTestTransport* transport);
#endif
    bool (*probe)(char* reason, size_t reason_size);
    void* (*alloc)(void);
    void (*free)(void* plugin_ctx);
    bool (*begin)(void* plugin_ctx);
    void (*end)(void* plugin_ctx);
    bool (*set_radio_settings)(void* plugin_ctx, const SeaderUhfSettings* settings);
    void (*request_stop)(void* plugin_ctx, bool stop);
    void (*set_progress_callback)(
        void* plugin_ctx,
        SeaderUhfProgressCallback callback,
        void* context);
    bool (*relock_pending)(const void* plugin_ctx);
    SeaderUhfError (*get_last_error)(const void* plugin_ctx);
    uint16_t (*get_last_qt_control)(const void* plugin_ctx);
    bool (*is_available)(const void* plugin_ctx);
    const SeaderUhfModuleProfile* (*get_profile)(const void* plugin_ctx);
    const SeaderUhfTagSnapshot* (*get_snapshot)(const void* plugin_ctx);
    const char* (*get_hw_version)(const void* plugin_ctx);
    const char* (*get_sw_version)(const void* plugin_ctx);
    const uint8_t* (*get_version_raw)(const void* plugin_ctx, size_t* version_len);
    SeaderUhfScanResult (*inventory_tag)(void* plugin_ctx, uint8_t supported_families);
    bool (*set_access_password)(void* plugin_ctx, const uint8_t* key, size_t key_len);
    bool (*read_private_data)(void* plugin_ctx);
    bool (*relock_only)(void* plugin_ctx);
    bool (*try_routed_apdu)(
        void* plugin_ctx,
        bool relock_only,
        bool* relock_success,
        const uint8_t* apdu,
        size_t length,
        SeaderUhfSendDer send,
        void* send_context,
        bool* processed);
} PluginUhf;
