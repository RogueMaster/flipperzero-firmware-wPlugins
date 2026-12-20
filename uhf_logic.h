#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SEADER_UHF_NORMALIZED_CSN_LEN 16U
#define SEADER_UHF_TRACE_TID_LEN      12U
#define SEADER_UHF_SAM_USER_DATA_LEN  64U
#define SEADER_UHF_QT_COMMAND_LEN     8U
#define SEADER_UHF_US_REGION          0x02U
#define SEADER_UHF_NEAR_POWER_CDBM    2000U
#define SEADER_UHF_FAMILY_MONZA4QT    0x01U
#define SEADER_UHF_FAMILY_HIGGS3      0x02U
#define SEADER_UHF_SCAN_GENERIC_TID   0x40U
#define SEADER_UHF_SCAN_GENERIC_EPC   0x80U
#define SEADER_UHF_SCAN_EPC_MAX       32U

typedef enum {
    SeaderUhfReadModeNone,
    SeaderUhfReadModeSio,
    SeaderUhfReadModeEpc,
    SeaderUhfReadModeTid,
    SeaderUhfReadModeRelock,
} SeaderUhfReadMode;

bool seader_uhf_mode_routes_sam_command(SeaderUhfReadMode mode, bool plugin_loaded);
bool seader_uhf_relock_target_matches(
    const uint8_t* expected_epc,
    size_t expected_len,
    const uint8_t* observed_epc,
    size_t observed_len);

typedef enum {
    SeaderUhfScanNone,
    SeaderUhfScanOne,
    SeaderUhfScanMultiple,
    SeaderUhfScanError,
} SeaderUhfScanResult;

typedef enum {
    SeaderUhfProgressCheckingSam,
    SeaderUhfProgressOpening,
    SeaderUhfProgressReading,
    SeaderUhfProgressRelocking,
    SeaderUhfProgressConfirmed,
    SeaderUhfProgressCount,
} SeaderUhfProgress;

// Each notification has 12 framing bytes and at most 32 EPC bytes.
// Length-prefixed EPCs therefore need at most 33/44 of the receive space.
#define SEADER_UHF_UART_RX_STREAM_MAX 384U
typedef struct {
    uint8_t data[SEADER_UHF_UART_RX_STREAM_MAX * 3U / 4U];
    uint16_t used;
    uint8_t count;
    bool duplicate;
} SeaderUhfPollBatch;

typedef struct {
    const uint8_t* epc;
    size_t len;
} SeaderUhfCandidate;

bool seader_uhf_poll_next(
    const SeaderUhfPollBatch* batch,
    size_t* offset,
    SeaderUhfCandidate* candidate);

bool seader_uhf_collect_poll_batch(
    const uint8_t* stream,
    size_t stream_len,
    SeaderUhfPollBatch* batch);
uint8_t seader_uhf_tid_family(const uint8_t* tid, size_t tid_len);
bool seader_uhf_private_map_public_epc_matches(
    const uint8_t* private_map_public_epc,
    size_t private_map_public_epc_len,
    const uint8_t* public_epc,
    size_t public_epc_len);
SeaderUhfScanResult seader_uhf_scan_observe_tag(
    const uint8_t* selected_epc,
    size_t selected_epc_len,
    const uint8_t* candidate_epc,
    size_t candidate_epc_len,
    const uint8_t* candidate_tid,
    size_t candidate_tid_len,
    uint8_t supported_families);

typedef struct {
    bool set_region;
    bool set_power;
    bool save_nv;
} SeaderUhfRadioPlan;

SeaderUhfRadioPlan seader_uhf_plan_us_radio(uint8_t region, uint16_t power_cdbm);

bool seader_uhf_poll_epc_view(
    const uint8_t* payload,
    size_t payload_len,
    size_t* epc_offset,
    size_t* epc_len);

bool seader_uhf_version_response_valid(const uint8_t* payload, size_t len, uint8_t subtype);

typedef enum {
    SeaderUhfTidViewUnknown = 0,
    SeaderUhfTidViewPublic,
    SeaderUhfTidViewPrivate,
} SeaderUhfTidView;

typedef enum {
    SeaderUhfPrivateReadModeDirect = 0,
    SeaderUhfPrivateReadModeUnlockThenRead,
} SeaderUhfPrivateReadMode;

typedef struct {
    bool can_read;
    bool should_unlock;
    bool should_relock;
    SeaderUhfPrivateReadMode mode;
} SeaderUhfPrivateReadPlan;

/* The SAM ID is base TID (4 bytes) + public EPC (12 bytes) in either QT map. */
bool seader_uhf_build_sam_csn(
    const uint8_t* public_tid,
    size_t public_tid_len,
    const uint8_t* epc,
    size_t epc_len,
    uint8_t* csn_out,
    size_t csn_out_cap,
    size_t* csn_out_len);

SeaderUhfTidView seader_uhf_classify_tid_view(const uint8_t* tid, size_t tid_len);

SeaderUhfPrivateReadPlan
    seader_uhf_plan_private_read(bool have_access_password, bool qt_known, uint16_t qt_control);

/* The M100 drops tag power between operations, so QT writes must persist. */
bool seader_uhf_build_qt_write_command(
    uint32_t access_password,
    uint16_t private_control,
    uint8_t out[SEADER_UHF_QT_COMMAND_LEN]);

typedef struct {
    bool (*read_control)(void* context, uint16_t* control);
    bool (*write_private)(void* context, uint16_t control);
    bool (*verify_private)(void* context);
    bool (*read_tid)(void* context, uint8_t* out, size_t cap, size_t* len);
    bool (*read_user)(void* context, uint8_t* out, size_t cap, size_t* len);
    bool (*verify_public)(void* context, uint16_t expected_control);
    bool (*write_public)(void* context, uint16_t control);
    bool (*rf_idle)(void* context);
    void (*progress)(void* context, SeaderUhfProgress phase);
} SeaderUhfTransactionOps;

/* A false write result is ambiguous. Verify the actual map before deciding whether to retry.
   Completed private data remains usable when public restoration is unconfirmed. */
bool seader_uhf_run_private_transaction(
    void* context,
    const SeaderUhfTransactionOps* ops,
    bool initially_private,
    bool read_data,
    uint8_t* tid,
    size_t tid_cap,
    size_t* tid_len,
    uint8_t* user,
    size_t user_cap,
    size_t* user_len,
    bool* public_confirmed);

typedef struct {
    bool (*find_private_target)(void* context);
    bool (*write_public_once)(void* context, uint16_t control);
} SeaderUhfRelockTargetOps;

bool seader_uhf_restore_public_target(
    void* context,
    const SeaderUhfRelockTargetOps* ops,
    const uint8_t* selected_epc,
    size_t selected_epc_len,
    const uint8_t* public_epc,
    size_t public_epc_len,
    uint16_t public_control);

bool seader_uhf_normalize_private_data_for_sam(
    const uint8_t* tid,
    size_t tid_len,
    const uint8_t* user_data,
    size_t user_data_len,
    uint8_t* tid_out,
    size_t tid_out_cap,
    size_t* tid_out_len,
    uint8_t* user_data_out,
    size_t user_data_out_cap,
    size_t* user_data_out_len);
