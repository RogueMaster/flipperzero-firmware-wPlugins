#include "uhf_sam_bridge.h"

#include "seader_i.h"
#include "uhf_interface_fal/uhf_interface.h"
#include "uhf_logic.h"
#include "trace_log.h"

#include <I2CClockSpeed.h>
#include <I2CCommand.h>
#include <Response.h>
#include <UHFModuleResponse.h>

#define SEADER_UHF_BUS_ADDRESS 0x2EU

static bool seader_uhf_send_response_payload(
    Seader* seader,
    Response_t* response,
    const OCTET_STRING_t* request_header) {
    const uint8_t* header = request_header->buf;
    seader_send_response(seader, response, header[1], header[0], 0x00U);
    return true;
}

bool seader_uhf_plugin_handle_i2c_command(Seader* seader, const I2CCommand_t* i2c_command) {
    if(!seader || !seader->plugin_uhf || !seader->uhf_plugin_ctx || !i2c_command ||
       !i2c_command->header.buf || i2c_command->header.size != 6U) {
        return false;
    }
    if(i2c_command->busAddress != SEADER_UHF_BUS_ADDRESS) return false;

    const PluginUhf* plugin = seader->plugin_uhf;
    void* plugin_ctx = seader->uhf_plugin_ctx;
    Response_t response = {0};
    response.present = Response_PR_uhfModuleResponse;
    UHFModuleResponse_t* uhf_response = &response.choice.uhfModuleResponse;
    memset(uhf_response, 0, sizeof(*uhf_response));

    switch(i2c_command->uhfModuleCommand.present) {
    case UHFModuleCommand_PR_uhfModuleCommandGetVersion: {
        size_t version_len = 0U;
        const uint8_t* version = plugin->get_version_raw(plugin_ctx, &version_len);
        uhf_response->present = UHFModuleResponse_PR_uhfModuleResponseVersion;
        OCTET_STRING_fromBuf(
            &uhf_response->choice.uhfModuleResponseVersion, (const char*)version, version_len);
        break;
    }
    case UHFModuleCommand_PR_uhfModuleCommandGetProperties:
        uhf_response->present = UHFModuleResponse_PR_uhfModuleResponseGetProperties;
        uhf_response->choice.uhfModuleResponseGetProperties.i2cMaxClockSpeedInKHz =
            calloc(1, sizeof(I2CClockSpeed_t));
        *uhf_response->choice.uhfModuleResponseGetProperties.i2cMaxClockSpeedInKHz =
            I2CClockSpeed_i2c100KHz;
        break;
    case UHFModuleCommand_PR_uhfModuleCommandSetAccessPassword:
        uhf_response->present = UHFModuleResponse_PR_uhfModuleResponseSetAccessPassword;
        if(!plugin->set_access_password(
               plugin_ctx,
               i2c_command->uhfModuleCommand.choice.uhfModuleCommandSetAccessPassword.buf,
               i2c_command->uhfModuleCommand.choice.uhfModuleCommandSetAccessPassword.size)) {
            seader_trace("UHFBridge", "set access password rejected");
            ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_Response, &response);
            return false;
        }
        break;
    case UHFModuleCommand_PR_uhfModuleCommandGetPrivateData: {
        if(seader->uhf_read_mode == SeaderUhfReadModeRelock) {
            seader->uhf_relock_success = plugin->relock_only(plugin_ctx);
            ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_Response, &response);
            return false; /* The SAM conversation ends without releasing private data. */
        }
        uint8_t sam_tid[SEADER_UHF_TRACE_TID_LEN] = {0};
        uint8_t sam_user_data[SEADER_UHF_SAM_USER_DATA_LEN] = {0};
        size_t sam_tid_len = 0U;
        size_t sam_user_data_len = 0U;
        if(!plugin->read_private_data(plugin_ctx)) {
            seader_trace(
                "UHFBridge",
                "private read failed step=%u qt=%04x pending=%u",
                plugin->get_last_error(plugin_ctx),
                plugin->get_last_qt_control(plugin_ctx),
                plugin->relock_pending(plugin_ctx));
            ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_Response, &response);
            return false;
        }
        const SeaderUhfTagSnapshot* tag = plugin->get_snapshot(plugin_ctx);
        if(!tag || !seader_uhf_normalize_private_data_for_sam(
                       tag->private_tid,
                       tag->private_tid_len,
                       tag->user_data,
                       tag->user_data_len,
                       sam_tid,
                       sizeof(sam_tid),
                       &sam_tid_len,
                       sam_user_data,
                       sizeof(sam_user_data),
                       &sam_user_data_len)) {
            seader_trace("UHFBridge", "private response normalization failed");
            ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_Response, &response);
            return false;
        }
        uhf_response->present = UHFModuleResponse_PR_uhfModuleResponseGetPrivateData;
        OCTET_STRING_fromBuf(
            &uhf_response->choice.uhfModuleResponseGetPrivateData.tid,
            (const char*)sam_tid,
            sam_tid_len);
        OCTET_STRING_fromBuf(
            &uhf_response->choice.uhfModuleResponseGetPrivateData.userData,
            (const char*)sam_user_data,
            sam_user_data_len);
        break;
    }
    default:
        ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_Response, &response);
        return false;
    }

    const bool ok = seader_uhf_send_response_payload(seader, &response, &i2c_command->header);
    ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_Response, &response);
    return ok;
}
