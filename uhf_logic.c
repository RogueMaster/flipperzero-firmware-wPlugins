#include "uhf_logic.h"
#include "uhf_frame.h"

#include <string.h>

bool seader_uhf_mode_routes_sam_command(SeaderUhfReadMode mode, bool plugin_loaded) {
    return plugin_loaded && (mode == SeaderUhfReadModeSio || mode == SeaderUhfReadModeRelock);
}

bool seader_uhf_relock_target_matches(
    const uint8_t* expected_epc,
    size_t expected_len,
    const uint8_t* observed_epc,
    size_t observed_len) {
    if(!expected_len) return true; /* Manual Relock has no prior target. */
    return expected_epc && observed_epc && expected_len == observed_len &&
           memcmp(expected_epc, observed_epc, expected_len) == 0;
}

uint8_t seader_uhf_tid_family(const uint8_t* tid, size_t tid_len) {
    if(!tid || tid_len < 4U) return 0U;
    if(memcmp(tid, (const uint8_t[]){0xE2, 0x80, 0x11, 0x05}, 4U) == 0)
        return SEADER_UHF_FAMILY_MONZA4QT;
    if(memcmp(tid, (const uint8_t[]){0xE2, 0x00, 0x34, 0x12}, 4U) == 0)
        return SEADER_UHF_FAMILY_HIGGS3;
    return 0U;
}

bool seader_uhf_private_map_public_epc_matches(
    const uint8_t* private_map_public_epc,
    size_t private_map_public_epc_len,
    const uint8_t* public_epc,
    size_t public_epc_len) {
    return private_map_public_epc && public_epc && private_map_public_epc_len == 12U &&
           public_epc_len == 12U && memcmp(private_map_public_epc, public_epc, 12U) == 0;
}

SeaderUhfScanResult seader_uhf_scan_observe_tag(
    const uint8_t* selected_epc,
    size_t selected_epc_len,
    const uint8_t* candidate_epc,
    size_t candidate_epc_len,
    const uint8_t* candidate_tid,
    size_t candidate_tid_len,
    uint8_t supported_families) {
    if(!candidate_epc || !candidate_epc_len || candidate_epc_len > SEADER_UHF_SCAN_EPC_MAX ||
       (selected_epc_len && !selected_epc))
        return SeaderUhfScanError;
    if(!(seader_uhf_tid_family(candidate_tid, candidate_tid_len) & supported_families))
        return selected_epc_len ? SeaderUhfScanOne : SeaderUhfScanNone;
    if(!selected_epc_len) return SeaderUhfScanOne;
    if(selected_epc_len == candidate_epc_len &&
       memcmp(selected_epc, candidate_epc, candidate_epc_len) == 0)
        return SeaderUhfScanOne;
    return SeaderUhfScanMultiple;
}

bool seader_uhf_poll_next(
    const SeaderUhfPollBatch* batch,
    size_t* offset,
    SeaderUhfCandidate* candidate) {
    if(*offset >= batch->used || batch->used > sizeof(batch->data)) return false;
    const size_t len = batch->data[(*offset)++];
    if(len == 0U || len > batch->used - *offset) return false;
    candidate->epc = batch->data + *offset;
    candidate->len = len;
    *offset += len;
    return true;
}

bool seader_uhf_collect_poll_batch(
    const uint8_t* stream,
    size_t stream_len,
    SeaderUhfPollBatch* batch) {
    if(!batch || (!stream && stream_len)) return false;
    batch->used = 0U;
    batch->count = 0U;
    batch->duplicate = false;
    size_t offset = 0U;
    while(offset < stream_len) {
        if(stream[offset] != 0xBBU) return false;
        if(stream_len - offset < 7U) return false;
        const size_t payload_len = ((size_t)stream[offset + 3U] << 8U) | stream[offset + 4U];
        if(payload_len > stream_len - offset - 7U) return false;
        const size_t frame_len = payload_len + 7U;
        if(stream[offset + frame_len - 1U] != 0x7EU ||
           seader_uhf_frame_checksum(stream + offset + 1U, frame_len - 3U) !=
               stream[offset + frame_len - 2U])
            return false;

        const uint8_t* payload = stream + offset + 5U;
        if(stream[offset + 1U] == 0x02U && stream[offset + 2U] == 0x22U) {
            size_t epc_offset = 0U;
            size_t epc_len = 0U;
            if(!seader_uhf_poll_epc_view(payload, payload_len, &epc_offset, &epc_len))
                return false;
            // A select resets UART RX. Keep just the distinct EPCs until classification.
            const uint8_t* epc = payload + epc_offset;
            size_t pos = 0U;
            SeaderUhfCandidate previous;
            bool duplicate = false;
            while(seader_uhf_poll_next(batch, &pos, &previous)) {
                if(previous.len == epc_len && memcmp(previous.epc, epc, epc_len) == 0) {
                    duplicate = true;
                    break;
                }
            }
            if(duplicate) {
                batch->duplicate = true;
            } else {
                if(epc_len + 1U > sizeof(batch->data) - batch->used) return false;
                batch->data[batch->used++] = (uint8_t)epc_len;
                memcpy(batch->data + batch->used, epc, epc_len);
                batch->used += epc_len;
                batch->count++;
            }
        } else if(stream[offset + 1U] == 0x01U && stream[offset + 2U] == 0xFFU) {
            if(payload_len != 1U || payload[0] != 0x15U) return false;
        } else {
            return false;
        }
        offset += frame_len;
    }
    return true;
}

SeaderUhfRadioPlan seader_uhf_plan_us_radio(uint8_t region, uint16_t power_cdbm) {
    SeaderUhfRadioPlan plan = {
        .set_region = region != SEADER_UHF_US_REGION,
        .set_power = power_cdbm != SEADER_UHF_NEAR_POWER_CDBM,
    };
    plan.save_nv = plan.set_region || plan.set_power;
    return plan;
}

bool seader_uhf_poll_epc_view(
    const uint8_t* payload,
    size_t payload_len,
    size_t* epc_offset,
    size_t* epc_len) {
    if(!payload || !epc_offset || !epc_len || payload_len <= 5U || payload_len - 5U > 32U)
        return false;
    const size_t epc_bytes = payload_len - 5U;
    const uint16_t pc = ((uint16_t)payload[1U] << 8U) | payload[2U];
    if(((pc >> 11U) & 0x1FU) * 2U != epc_bytes) return false;
    *epc_offset = 3U;
    *epc_len = epc_bytes;
    return true;
}

bool seader_uhf_version_response_valid(const uint8_t* payload, size_t len, uint8_t subtype) {
    if(!payload || len < 3U || payload[0] != subtype) return false;
    if(subtype == 0U) {
        return (len >= 5U && memcmp(payload + 1U, "M100", 4U) == 0) ||
               (len >= 6U && memcmp(payload + 1U, "QM100", 5U) == 0);
    }
    return subtype == 1U && payload[1] == 'V' && payload[2] >= '0' && payload[2] <= '9';
}

bool seader_uhf_build_sam_csn(
    const uint8_t* public_tid,
    size_t public_tid_len,
    const uint8_t* epc,
    size_t epc_len,
    uint8_t* csn_out,
    size_t csn_out_cap,
    size_t* csn_out_len) {
    if(!public_tid || !epc || !csn_out || !csn_out_len) return false;
    if(public_tid_len < 4U || epc_len != 12U) return false;
    if(csn_out_cap < SEADER_UHF_NORMALIZED_CSN_LEN) return false;

    memcpy(csn_out, public_tid, 4U);
    memcpy(csn_out + 4U, epc, 12U);
    *csn_out_len = SEADER_UHF_NORMALIZED_CSN_LEN;
    return true;
}

SeaderUhfTidView seader_uhf_classify_tid_view(const uint8_t* tid, size_t tid_len) {
    if(!tid || tid_len < SEADER_UHF_TRACE_TID_LEN) return SeaderUhfTidViewUnknown;

    if(tid[4] == 0x00U && tid[5] == 0x00U) return SeaderUhfTidViewPublic;
    if(tid[4] == 0x20U && tid[5] == 0x00U) return SeaderUhfTidViewPrivate;
    return SeaderUhfTidViewUnknown;
}

SeaderUhfPrivateReadPlan
    seader_uhf_plan_private_read(bool have_access_password, bool qt_known, uint16_t qt_control) {
    SeaderUhfPrivateReadPlan plan = {0};

    if(have_access_password && qt_known) {
        plan.can_read = true;
        plan.should_unlock = (qt_control & 0x4000U) != 0U;
        plan.should_relock = true;
        plan.mode = plan.should_unlock ? SeaderUhfPrivateReadModeUnlockThenRead :
                                         SeaderUhfPrivateReadModeDirect;
    }

    return plan;
}

bool seader_uhf_build_qt_write_command(
    uint32_t access_password,
    uint16_t private_control,
    uint8_t out[SEADER_UHF_QT_COMMAND_LEN]) {
    if(!out || access_password == 0U) return false;
    out[0] = (uint8_t)(access_password >> 24U);
    out[1] = (uint8_t)(access_password >> 16U);
    out[2] = (uint8_t)(access_password >> 8U);
    out[3] = (uint8_t)access_password;
    out[4] = 1U;
    out[5] = 1U; /* M100 drops RF between commands. */
    out[6] = (uint8_t)(private_control >> 8U);
    out[7] = (uint8_t)private_control;
    return true;
}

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
    bool* public_confirmed) {
    if(!ops || !ops->read_control || !ops->write_private || !ops->verify_private ||
       !ops->read_tid || !ops->read_user || !ops->verify_public || !ops->write_public ||
       !ops->rf_idle || !tid || !tid_len || !user || !user_len || !public_confirmed)
        return false;
    *tid_len = 0U;
    *user_len = 0U;
    *public_confirmed = false;
    uint16_t control = 0U;
    bool data_ok = false;
    if(ops->read_control(context, &control) && ((control & 0x4000U) == 0U) == initially_private) {
        const uint16_t public_control = (uint16_t)(control | 0x4000U);
        if(!initially_private && read_data) {
            if(ops->progress) ops->progress(context, SeaderUhfProgressOpening);
            /* The write may change the tag even if its E6 reply is lost. */
            ops->write_private(context, (uint16_t)(control & ~0x4000U));
        }
        if(read_data) {
            if(read_data && ops->progress) ops->progress(context, SeaderUhfProgressReading);
            if(ops->verify_private(context) && read_data &&
               ops->read_tid(context, tid, tid_cap, tid_len) &&
               ops->read_user(context, user, user_cap, user_len)) {
                data_ok = true;
            }
        }
        if(ops->progress) ops->progress(context, SeaderUhfProgressRelocking);
        for(uint8_t attempt = 0U; attempt < 3U; attempt++) {
            if(ops->verify_public(context, public_control)) {
                *public_confirmed = true;
                break;
            }
            if(initially_private || read_data) ops->write_public(context, public_control);
            if(ops->verify_public(context, public_control)) {
                *public_confirmed = true;
                break;
            }
        }
        if(*public_confirmed && ops->progress) {
            ops->progress(context, SeaderUhfProgressConfirmed);
        }
    }
    const bool idle = ops->rf_idle(context);
    if(read_data && data_ok) return true;
    if(!*public_confirmed || !idle || (read_data && !data_ok)) {
        *tid_len = 0U;
        *user_len = 0U;
        return false;
    }
    return true;
}

bool seader_uhf_restore_public_target(
    void* context,
    const SeaderUhfRelockTargetOps* ops,
    const uint8_t* selected_epc,
    size_t selected_epc_len,
    const uint8_t* public_epc,
    size_t public_epc_len,
    uint16_t public_control) {
    if(!context || !ops || !ops->find_private_target || !ops->write_public_once || !selected_epc ||
       !public_epc || selected_epc_len == 0U || public_epc_len == 0U)
        return false;
    /* QT switches EPC maps immediately, even when its reply or the next poll is missed. */
    if(selected_epc_len == public_epc_len &&
       memcmp(selected_epc, public_epc, selected_epc_len) == 0 &&
       !ops->find_private_target(context))
        return false;
    if(ops->write_public_once(context, public_control)) return true;
    return ops->find_private_target(context) && ops->write_public_once(context, public_control);
}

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
    size_t* user_data_out_len) {
    if(!tid || !tid_out || !tid_out_len || !user_data_out || !user_data_out_len) return false;
    if(tid_len < SEADER_UHF_TRACE_TID_LEN || tid_out_cap < SEADER_UHF_TRACE_TID_LEN) return false;
    if(user_data_out_cap < SEADER_UHF_SAM_USER_DATA_LEN) return false;

    memcpy(tid_out, tid, SEADER_UHF_TRACE_TID_LEN);
    *tid_out_len = SEADER_UHF_TRACE_TID_LEN;

    memset(user_data_out, 0, SEADER_UHF_SAM_USER_DATA_LEN);
    if(user_data && user_data_len > 0U) {
        size_t copy_len = user_data_len;
        if(copy_len > SEADER_UHF_SAM_USER_DATA_LEN) copy_len = SEADER_UHF_SAM_USER_DATA_LEN;
        memcpy(user_data_out, user_data, copy_len);
    }
    *user_data_out_len = SEADER_UHF_SAM_USER_DATA_LEN;
    return true;
}
