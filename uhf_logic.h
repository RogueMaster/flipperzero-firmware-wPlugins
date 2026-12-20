#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SEADER_UHF_NORMALIZED_CSN_LEN 16U
#define SEADER_UHF_TRACE_TID_LEN      12U
#define SEADER_UHF_SAM_USER_DATA_LEN  64U
#define SEADER_UHF_QT_COMMAND_LEN    8U
#define SEADER_UHF_US_REGION         0x02U
#define SEADER_UHF_NEAR_POWER_CDBM   2000U
#define SEADER_UHF_FAMILY_MONZA4QT   0x01U
#define SEADER_UHF_FAMILY_HIGGS3     0x02U
#define SEADER_UHF_SCAN_EPC_MAX      32U

typedef enum {
    SeaderUhfScanNone,
    SeaderUhfScanOne,
    SeaderUhfScanMultiple,
    SeaderUhfScanError,
} SeaderUhfScanResult;

typedef struct {
    uint8_t epc[2][SEADER_UHF_SCAN_EPC_MAX];
    size_t epc_len[2];
    size_t count;
    bool duplicate;
    bool overflow;
} SeaderUhfPollBatch;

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

bool seader_uhf_build_sam_csn_from_public_tid(
    const uint8_t* public_tid,
    size_t public_tid_len,
    uint8_t* csn_out,
    size_t csn_out_cap,
    size_t* csn_out_len);

/* CSN for the SAM from what a tag shows before it is unlocked: the 12 byte TID when the
   tag gives one, otherwise the 4 byte public TID followed by the 12 byte public EPC. */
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

/* QT Peek writes cache only. There is deliberately no persistent-write option. */
bool seader_uhf_build_qt_peek_command(
    uint32_t access_password,
    uint16_t private_control,
    uint8_t out[SEADER_UHF_QT_COMMAND_LEN]);

typedef struct {
    bool (*read_control)(void* context, uint16_t* control);
    bool (*peek_private)(void* context, uint16_t control);
    bool (*read_tid)(void* context, uint8_t* out, size_t cap, size_t* len);
    bool (*read_user)(void* context, uint8_t* out, size_t cap, size_t* len);
    bool (*restore_public)(void* context);
    bool (*rf_idle)(void* context);
} SeaderUhfPeekOps;

/* Never returns private data as usable until the public profile is confirmed. */
bool seader_uhf_run_peek_read(
    void* context,
    const SeaderUhfPeekOps* ops,
    uint8_t* tid,
    size_t tid_cap,
    size_t* tid_len,
    uint8_t* user,
    size_t user_cap,
    size_t* user_len);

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
