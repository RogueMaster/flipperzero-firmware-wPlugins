#include <update_util/resources/manifest.h>
#include <nfc/protocols/slix/slix_i.h>
#include <nfc/protocols/iso15693_3/iso15693_3_poller_i.h>
#include <nfc/protocols/mf_plus/mf_plus_crypto.h>
#include <nfc/protocols/texkom/texkom_i.h>
#include <nfc/protocols/mf_classic/mf_classic_nonce_i.h>
#include <FreeRTOS.h>
#include <FreeRTOS-Kernel/include/queue.h>
#include <task.h>

#include <lfrfid/tools/hitags.h>
#include <rpc/rpc_i.h>
#include <storage/storage_open_timeout.h>
#include <flipper.pb.h>
#include <applications/system/js_app/js_thread.h>
#include <applications/system/js_app/js_value.h>
#include <toolbox/cli/shell/cli_shell_line.h>

static constexpr auto unit_tests_api_table = sort(create_array_t<sym_entry>(
    API_METHOD(resource_manifest_reader_alloc, ResourceManifestReader*, (Storage*)),
    API_METHOD(resource_manifest_reader_free, void, (ResourceManifestReader*)),
    API_METHOD(resource_manifest_reader_open, bool, (ResourceManifestReader*, const char*)),
    API_METHOD(resource_manifest_reader_next, ResourceManifestEntry*, (ResourceManifestReader*)),
    API_METHOD(resource_manifest_reader_previous, ResourceManifestEntry*, (ResourceManifestReader*)),
    API_METHOD(slix_process_iso15693_3_error, SlixError, (Iso15693_3Error)),
    API_METHOD(iso15693_3_poller_get_data, const Iso15693_3Data*, (Iso15693_3Poller*)),
    API_METHOD(mf_plus_crypto_cmac, void, (const uint8_t*, const uint8_t*, size_t, uint8_t*)),
    API_METHOD(mf_plus_crypto_cmac8, void, (const uint8_t*, const uint8_t*, size_t, uint8_t*)),
    API_METHOD(mf_classic_nonce_static_enc_seed, uint16_t, (uint32_t, uint8_t)),
    API_METHOD(mf_classic_nonce_static_enc, uint32_t, (uint16_t, uint64_t)),
    API_METHOD(mf_plus_crypto_build_read_iv, void, (const uint8_t*, uint16_t, uint16_t, uint8_t*)),
    API_METHOD(mf_plus_crypto_build_write_iv, void, (const uint8_t*, uint16_t, uint16_t, uint8_t*)),
    API_METHOD(texkom_decode_intervals, bool, (TexkomData*, const uint8_t*, size_t)),
    API_METHOD(texkom_update_crc, void, (TexkomData*)),
    API_METHOD(texkom_make_blank, bool, (TexkomData*, TexkomType)),
    API_METHOD(hitags_selftest, const char*, ()),
    API_METHOD(rpc_system_storage_get_error, PB_CommandStatus, (FS_Error)),
    API_METHOD(
        storage_file_open_timeout,
        bool,
        (File*, const char*, FS_AccessMode, FS_OpenMode, uint32_t)),
    API_METHOD(
        storage_file_md5_timeout,
        bool,
        (File*, const char*, FuriString*, FS_Error*, uint32_t)),
    API_METHOD(xQueueSemaphoreTake, BaseType_t, (QueueHandle_t, TickType_t)),
    API_METHOD(
        xTaskGenericNotify,
        BaseType_t,
        (TaskHandle_t, UBaseType_t, uint32_t, eNotifyAction, uint32_t*)),
    API_METHOD(xTaskGetCurrentTaskHandle, TaskHandle_t, ()),
    API_METHOD(vQueueDelete, void, (QueueHandle_t)),
    API_METHOD(
        xQueueGenericCreateStatic,
        QueueHandle_t,
        (const UBaseType_t, const UBaseType_t, uint8_t*, StaticQueue_t*, const uint8_t)),
    API_METHOD(
        xQueueGenericSend,
        BaseType_t,
        (QueueHandle_t, const void* const, TickType_t, const BaseType_t)),
// These functions belong to the JS Runner FAP, not the resident test firmware.
#ifndef JS_RUNNER_FAP
    API_METHOD(
        js_thread_run,
        JsThread*,
        (const char* script_path, JsThreadCallback callback, void* context)),
    API_METHOD(js_thread_stop, void, (JsThread * worker)),
    API_METHOD(js_value_buffer_size, size_t, (const JsValueParseDeclaration declaration)),
    API_METHOD(
        js_value_parse,
        JsValueParseStatus,
        (struct mjs * mjs,
         const JsValueParseDeclaration declaration,
         JsValueParseFlag flags,
         mjs_val_t* buffer,
         size_t buf_size,
         mjs_val_t* source,
         size_t n_c_vals,
         ...)),
#endif
    API_METHOD(cli_shell_line_alloc, CliShellLine*, (CliShell*)),
    API_METHOD(cli_shell_line_free, void, (CliShellLine*)),
    API_METHOD(cli_shell_line_get_editing, FuriString*, (CliShellLine*)),
    API_METHOD(cli_shell_line_get_line_position, size_t, (CliShellLine*)),
    API_VARIABLE(cli_shell_line_key_combo_set, CliShellKeyComboSet),
    API_VARIABLE(PB_Main_msg, PB_Main_msg_t)));
