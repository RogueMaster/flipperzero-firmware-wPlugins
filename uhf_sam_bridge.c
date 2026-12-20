#include "uhf_sam_bridge.h"

#include "uhf_module.h"
#include "uhf_logic.h"
#include "uhf_response_codec.h"
#include "uhf_routed.h"
#include "trace_log.h"

#define SEADER_UHF_BUS_ADDRESS 0x2EU

bool seader_uhf_plugin_try_routed_apdu(
    void* plugin_ctx,
    bool relock_only,
    bool* relock_success,
    const uint8_t* apdu,
    size_t length,
    SeaderUhfSendDer send,
    void* send_context,
    bool* processed) {
    if(!processed) return false;
    SeaderUhfRoutedFrame routed = {0};
    if(!seader_uhf_routed_try_parse_apdu(apdu, length, &routed)) return false;
    *processed = false;
    if(!plugin_ctx || !send || routed.bus_address != SEADER_UHF_BUS_ADDRESS) return true;

    SeaderUhf* uhf = plugin_ctx;
    SeaderUhfResponseKind kind;
    const uint8_t* first = NULL;
    const uint8_t* second = NULL;
    size_t first_len = 0;
    size_t second_len = 0;
    uint8_t sam_tid[SEADER_UHF_TRACE_TID_LEN] = {0};
    uint8_t sam_user_data[SEADER_UHF_SAM_USER_DATA_LEN] = {0};

    switch(routed.command) {
    case SeaderUhfRoutedCommandGetVersion:
        kind = SeaderUhfResponseVersion;
        first = seader_uhf_get_version_raw(uhf, &first_len);
        break;
    case SeaderUhfRoutedCommandGetProperties:
        kind = SeaderUhfResponseProperties;
        break;
    case SeaderUhfRoutedCommandSetAccessPassword:
        kind = SeaderUhfResponsePasswordSet;
        if(!seader_uhf_set_access_password(uhf, routed.command_value, routed.command_value_len)) {
            seader_trace("UHFBridge", "set access password rejected");
            return true;
        }
        break;
    case SeaderUhfRoutedCommandGetPrivateData: {
        if(relock_only) {
            if(relock_success) *relock_success = seader_uhf_relock_only(uhf);
            return true;
        }
        if(!seader_uhf_read_private_data(uhf)) {
            seader_trace(
                "UHFBridge",
                "private read failed step=%u qt=%04x pending=%u",
                seader_uhf_get_last_error(uhf),
                seader_uhf_get_last_qt_control(uhf),
                seader_uhf_relock_pending(uhf));
            return true;
        }
        const SeaderUhfTagSnapshot* tag = seader_uhf_get_snapshot(uhf);
        if(!tag || !seader_uhf_normalize_private_data_for_sam(
                       tag->private_tid,
                       tag->private_tid_len,
                       tag->user_data,
                       tag->user_data_len,
                       sam_tid,
                       sizeof(sam_tid),
                       &first_len,
                       sam_user_data,
                       sizeof(sam_user_data),
                       &second_len)) {
            seader_trace("UHFBridge", "private response normalization failed");
            return true;
        }
        kind = SeaderUhfResponsePrivateData;
        first = sam_tid;
        second = sam_user_data;
        break;
    }
    default:
        return true;
    }

    uint8_t response[160];
    size_t offset = 0;
    size_t encoded_len = 0;
    if(!seader_uhf_encode_response(
           kind,
           first,
           first_len,
           second,
           second_len,
           response,
           sizeof(response),
           &offset,
           &encoded_len))
        return true;
    *processed = send(
        send_context, response + offset, encoded_len, routed.i2c_header[1], routed.i2c_header[0]);
    return true;
}
