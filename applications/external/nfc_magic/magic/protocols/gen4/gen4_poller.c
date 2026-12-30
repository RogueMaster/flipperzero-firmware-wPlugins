#include "bit_buffer.h"
#include "core/check.h"
#include "gen4_poller_i.h"
#include "magic/protocols/gen4/gen4.h"
#include "magic/protocols/gen4/gen4_poller.h"
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include <nfc/nfc_poller.h>
#include <bit_lib.h>
#include <string.h>

#define GEN4_POLLER_THREAD_FLAG_DETECTED (1U << 0)
#define GEN4_POLLER_DEFAULT_CONFIG_SIZE  (28)

typedef NfcCommand (*Gen4PollerStateHandler)(Gen4Poller* instance);

typedef struct {
    NfcPoller* poller;
    Gen4Password password;
    Gen4 gen4_data;
    BitBuffer* tx_buffer;
    BitBuffer* rx_buffer;
    FuriThreadId thread_id;
    Gen4PollerError error;
} Gen4PollerDetectContext;

static const Gen4Config gen4_poller_default_config = {
    .data_raw = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x09, 0x78,
                 0x00, 0x91, 0x02, 0xDA, 0xBC, 0x19, 0x10, 0x10, 0x11, 0x12,
                 0x13, 0x14, 0x15, 0x16, 0x04, 0x00, 0x08, 0x00}};

static const uint8_t gen4_poller_default_block_0[GEN4_POLLER_BLOCK_SIZE] =
    {0x00, 0x01, 0x02, 0x03, 0x04, 0x04, 0x08, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

static const uint8_t gen4_poller_default_empty_block[GEN4_POLLER_BLOCK_SIZE] = {0};

static const uint8_t gen4_poller_default_sector_trailer_block[GEN4_POLLER_BLOCK_SIZE] =
    {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x07, 0x80, 0x69, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

static bool gen4_poller_is_sector_trailer(uint8_t block_num) {
    uint8_t sec_tr_block_num = 0;

    if(block_num < 128) {
        sec_tr_block_num = block_num | 0x03;
    } else {
        sec_tr_block_num = block_num | 0x0f;
    }

    return block_num == sec_tr_block_num;
}

Gen4Poller* gen4_poller_alloc(Nfc* nfc) {
    furi_assert(nfc);

    Gen4Poller* instance = malloc(sizeof(Gen4Poller));
    memset(instance, 0, sizeof(Gen4Poller));
    instance->state = Gen4PollerStateIdle;
    instance->poller = nfc_poller_alloc(nfc, NfcProtocolIso14443_3a);

    instance->gen4_event.data = &instance->gen4_event_data;

    instance->tx_buffer = bit_buffer_alloc(GEN4_POLLER_MAX_BUFFER_SIZE);
    instance->rx_buffer = bit_buffer_alloc(GEN4_POLLER_MAX_BUFFER_SIZE);

    instance->gen4_data = gen4_alloc();

    return instance;
}

void gen4_poller_free(Gen4Poller* instance) {
    furi_assert(instance);

    nfc_poller_free(instance->poller);

    bit_buffer_free(instance->tx_buffer);
    bit_buffer_free(instance->rx_buffer);

    gen4_free(instance->gen4_data);

    free(instance);
}

void gen4_poller_set_password(Gen4Poller* instance, Gen4Password password) {
    furi_assert(instance);

    instance->password = password;
}

NfcCommand gen4_poller_detect_callback(NfcGenericEvent event, void* context) {
    furi_assert(context);
    furi_assert(event.protocol == NfcProtocolIso14443_3a);
    furi_assert(event.instance);
    furi_assert(event.event_data);

    NfcCommand command = NfcCommandStop;
    Gen4PollerDetectContext* gen4_poller_detect_ctx = context;
    Iso14443_3aPoller* iso3_poller = event.instance;
    Iso14443_3aPollerEvent* iso3_event = event.event_data;
    gen4_poller_detect_ctx->error = Gen4PollerErrorTimeout;

    if(iso3_event->type == Iso14443_3aPollerEventTypeReady) {
        do {
            // check config
            bit_buffer_append_byte(gen4_poller_detect_ctx->tx_buffer, GEN4_CMD_PREFIX);
            bit_buffer_append_bytes(
                gen4_poller_detect_ctx->tx_buffer,
                gen4_poller_detect_ctx->password.bytes,
                GEN4_PASSWORD_LEN);
            bit_buffer_append_byte(gen4_poller_detect_ctx->tx_buffer, GEN4_CMD_GET_CFG);

            Iso14443_3aError error = iso14443_3a_poller_send_standard_frame(
                iso3_poller,
                gen4_poller_detect_ctx->tx_buffer,
                gen4_poller_detect_ctx->rx_buffer,
                GEN4_POLLER_MAX_FWT);

            if(error != Iso14443_3aErrorNone) {
                gen4_poller_detect_ctx->error = Gen4PollerErrorProtocol;
                break;
            }
            gen4_poller_detect_ctx->error = gen4_poller_parse_config_response(
                gen4_poller_detect_ctx->rx_buffer,
                &gen4_poller_detect_ctx->gen4_data.config,
                &gen4_poller_detect_ctx->gen4_data.config_size);
            if(gen4_poller_detect_ctx->error != Gen4PollerErrorNone) break;

            // check revision
            bit_buffer_reset(gen4_poller_detect_ctx->tx_buffer);
            bit_buffer_reset(gen4_poller_detect_ctx->rx_buffer);

            bit_buffer_append_byte(gen4_poller_detect_ctx->tx_buffer, GEN4_CMD_PREFIX);
            bit_buffer_append_bytes(
                gen4_poller_detect_ctx->tx_buffer,
                gen4_poller_detect_ctx->password.bytes,
                GEN4_PASSWORD_LEN);
            bit_buffer_append_byte(gen4_poller_detect_ctx->tx_buffer, GEN4_CMD_GET_REVISION);

            error = iso14443_3a_poller_send_standard_frame(
                iso3_poller,
                gen4_poller_detect_ctx->tx_buffer,
                gen4_poller_detect_ctx->rx_buffer,
                GEN4_POLLER_MAX_FWT);

            if(error != Iso14443_3aErrorNone) {
                gen4_poller_detect_ctx->error = Gen4PollerErrorProtocol;
                break;
            }
            size_t rx_bytes = bit_buffer_get_size_bytes(gen4_poller_detect_ctx->rx_buffer);
            if(rx_bytes != GEN4_REVISION_SIZE) {
                gen4_poller_detect_ctx->error = Gen4PollerErrorProtocol;
                break;
            }

            memcpy(
                gen4_poller_detect_ctx->gen4_data.revision.data,
                bit_buffer_get_data(gen4_poller_detect_ctx->rx_buffer),
                GEN4_REVISION_SIZE);

            gen4_poller_detect_ctx->error = Gen4PollerErrorNone;
        } while(false);
    } else if(iso3_event->type == Iso14443_3aPollerEventTypeError) {
        gen4_poller_detect_ctx->error = Gen4PollerErrorTimeout;
    }
    furi_thread_flags_set(gen4_poller_detect_ctx->thread_id, GEN4_POLLER_THREAD_FLAG_DETECTED);

    return command;
}

Gen4PollerError gen4_poller_detect(Nfc* nfc, Gen4Password password, Gen4* gen4_data) {
    furi_assert(nfc);

    Gen4PollerDetectContext gen4_poller_detect_ctx = {};
    gen4_poller_detect_ctx.poller = nfc_poller_alloc(nfc, NfcProtocolIso14443_3a);
    gen4_poller_detect_ctx.password = password;
    gen4_poller_detect_ctx.tx_buffer = bit_buffer_alloc(GEN4_POLLER_MAX_BUFFER_SIZE);
    gen4_poller_detect_ctx.rx_buffer = bit_buffer_alloc(GEN4_POLLER_MAX_BUFFER_SIZE);
    gen4_poller_detect_ctx.thread_id = furi_thread_get_current_id();
    gen4_poller_detect_ctx.error = Gen4PollerErrorNone;

    nfc_poller_start(
        gen4_poller_detect_ctx.poller, gen4_poller_detect_callback, &gen4_poller_detect_ctx);
    uint32_t flags =
        furi_thread_flags_wait(GEN4_POLLER_THREAD_FLAG_DETECTED, FuriFlagWaitAny, FuriWaitForever);
    if(flags & GEN4_POLLER_THREAD_FLAG_DETECTED) {
        furi_thread_flags_clear(GEN4_POLLER_THREAD_FLAG_DETECTED);
    }
    nfc_poller_stop(gen4_poller_detect_ctx.poller);

    nfc_poller_free(gen4_poller_detect_ctx.poller);
    bit_buffer_free(gen4_poller_detect_ctx.tx_buffer);
    bit_buffer_free(gen4_poller_detect_ctx.rx_buffer);

    if(gen4_poller_detect_ctx.error == Gen4PollerErrorNone) {
        gen4_copy(gen4_data, &gen4_poller_detect_ctx.gen4_data);
    }

    return gen4_poller_detect_ctx.error;
}

NfcCommand gen4_poller_idle_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->current_block = 0;
    instance->card_config_size = 0;

    instance->gen4_event.type = Gen4PollerEventTypeCardDetected;
    command = instance->callback(instance->gen4_event, instance->context);
    instance->state = Gen4PollerStateRequestMode;

    return command;
}

NfcCommand gen4_poller_request_mode_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->gen4_event.type = Gen4PollerEventTypeRequestMode;
    command = instance->callback(instance->gen4_event, instance->context);
    if(instance->gen4_event_data.request_mode.mode == Gen4PollerModeWipe) {
        instance->state = Gen4PollerStateWipe;
    } else if(instance->gen4_event_data.request_mode.mode == Gen4PollerModeWrite) {
        instance->state = Gen4PollerStateRequestWriteData;
    } else if(instance->gen4_event_data.request_mode.mode == Gen4PollerModeSetPassword) {
        instance->state = Gen4PollerStateChangePassword;
    } else if(instance->gen4_event_data.request_mode.mode == Gen4PollerModeGetInfo) {
        instance->state = Gen4PollerStateGetInfo;
    } else if(instance->gen4_event_data.request_mode.mode == Gen4PollerModeSetDefaultCfg) {
        instance->state = Gen4PollerStateSetDefaultConfig;
    } else if(instance->gen4_event_data.request_mode.mode == Gen4PollerModeSetShadowMode) {
        instance->state = Gen4PollerStateSetShadowMode;
    } else if(instance->gen4_event_data.request_mode.mode == Gen4PollerModeSetDirectWriteBlock0Mode) {
        instance->state = Gen4PollerStateSetDirectWriteBlock0;
    } else if(instance->gen4_event_data.request_mode.mode == Gen4PollerModeWriteUid) {
        instance->state = Gen4PollerStateWriteUid;
    } else {
        instance->state = Gen4PollerStateFail;
    }

    return command;
}

// A card that took a new password can have its answer lost, and then only that password works from now on.
// So before a command that sets one counts as failed, the card is asked with it.
static bool gen4_poller_has_password(Gen4Poller* instance, Gen4Password password) {
    Gen4Config config = {};
    size_t config_size = 0;
    return gen4_poller_get_config(instance, password, &config, &config_size) ==
           Gen4PollerErrorNone;
}

static bool gen4_poller_reset_config(Gen4Poller* instance) {
    const Gen4PollerError error = gen4_poller_set_config(
        instance,
        instance->password,
        &gen4_poller_default_config,
        GEN4_POLLER_DEFAULT_CONFIG_SIZE,
        false);
    if(error != Gen4PollerErrorNone) {
        FURI_LOG_E(TAG, "Failed to set default config: %d", error);
        // The default password answering proves the reset only where there was another one before
        const Gen4Password default_password = {};
        if(!gen4_password_is_set(&instance->password) ||
           !gen4_poller_has_password(instance, default_password)) {
            return false;
        }
    }
    gen4_password_reset(&instance->password);
    return true;
}

NfcCommand gen4_poller_wipe_handler(Gen4Poller* instance) {
    if(instance->current_block == GEN4_POLLER_BLOCKS_TOTAL) {
        instance->state = Gen4PollerStateSuccess;
        return NfcCommandContinue;
    }

    const uint8_t* block = gen4_poller_default_empty_block;
    if(instance->current_block == 0) {
        if(!gen4_poller_reset_config(instance)) {
            instance->state = Gen4PollerStateFail;
            return NfcCommandContinue;
        }
        block = gen4_poller_default_block_0;
    } else if(gen4_poller_is_sector_trailer(instance->current_block)) {
        block = gen4_poller_default_sector_trailer_block;
    }

    const Gen4PollerError error =
        gen4_poller_write_block(instance, instance->password, instance->current_block, block);
    if(error != Gen4PollerErrorNone) {
        FURI_LOG_D(TAG, "Failed to write %d block: %d", instance->current_block, error);
        instance->state = Gen4PollerStateFail;
        return NfcCommandContinue;
    }
    instance->current_block++;
    return NfcCommandContinue;
}

NfcCommand gen4_poller_request_write_data_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->gen4_event.type = Gen4PollerEventTypeRequestDataToWrite;
    command = instance->callback(instance->gen4_event, instance->context);
    instance->protocol = instance->gen4_event_data.request_data.protocol;
    instance->data = instance->gen4_event_data.request_data.data;

    if((instance->protocol == NfcProtocolMfClassic) ||
       (instance->protocol == NfcProtocolMfUltralight)) {
        instance->state = Gen4PollerStateWrite;
    } else {
        FURI_LOG_E(TAG, "Unsupported protocol");
        instance->state = Gen4PollerStateFail;
    }

    return command;
}

static NfcCommand gen4_poller_write_mf_classic(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    do {
        const MfClassicData* mfc_data = instance->data;
        const Iso14443_3aData* iso3_data = mfc_data->iso14443_3a_data;
        if(instance->current_block == 0) {
            instance->config.data_parsed.protocol = Gen4ProtocolMfClassic;
            instance->total_blocks = mf_classic_get_total_block_num(mfc_data->type);

            if(iso3_data->uid_len == 4) {
                instance->config.data_parsed.uid_len_code = Gen4UIDLengthSingle;
            } else if(iso3_data->uid_len == 7) {
                instance->config.data_parsed.uid_len_code = Gen4UIDLengthDouble;
            } else {
                FURI_LOG_E(TAG, "Unsupported UID len: %d", iso3_data->uid_len);
                instance->state = Gen4PollerStateFail;
                break;
            }

            instance->config.data_parsed.gtu_mode = Gen4ShadowModeDisabled;
            instance->config.data_parsed.atqa[0] = iso3_data->atqa[0];
            instance->config.data_parsed.atqa[1] = iso3_data->atqa[1];
            instance->config.data_parsed.sak = iso3_data->sak;
            instance->config.data_parsed.mfu_mode = Gen4UltralightModeUL_EV1;
            instance->config.data_parsed.total_blocks = instance->total_blocks - 1;
            instance->config.data_parsed.direct_write_mode = Gen4DirectWriteBlock0ModeDisabled;

            Gen4PollerError error = gen4_poller_set_config(
                instance, instance->password, &instance->config, instance->card_config_size, false);
            if(error != Gen4PollerErrorNone) {
                FURI_LOG_D(TAG, "Failed to write config: %d", error);
                instance->state = Gen4PollerStateFail;
                break;
            }
        }
        if(instance->current_block < instance->total_blocks &&
           !mf_classic_is_block_read(mfc_data, instance->current_block)) {
            // A block the dump lacks is all zeros here, and a sector trailer of zeros has invalid
            // access bits: writing it would take the sector away from every reader. Leave it alone.
            FURI_LOG_D(TAG, "Block %d not in the dump, skipping", instance->current_block);
        } else if(instance->current_block < instance->total_blocks) {
            FURI_LOG_D(TAG, "Writing block %d", instance->current_block);
            Gen4PollerError error = gen4_poller_write_block(
                instance,
                instance->password,
                instance->current_block,
                mfc_data->block[instance->current_block].data);
            if(error != Gen4PollerErrorNone) {
                FURI_LOG_D(TAG, "Failed to write %d block: %d", instance->current_block, error);
                instance->state = Gen4PollerStateFail;
                break;
            }
        } else {
            instance->state = Gen4PollerStateSuccess;
            break;
        }
        instance->current_block++;
    } while(false);

    return command;
}

static NfcCommand gen4_poller_write_mf_ultralight(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    do {
        const MfUltralightData* mfu_data = instance->data;
        const Iso14443_3aData* iso3_data = mfu_data->iso14443_3a_data;
        if(instance->current_block == 0) {
            instance->total_blocks = 64;
            instance->config.data_parsed.protocol = Gen4ProtocolMfUltralight;
            switch(mfu_data->type) {
            case MfUltralightTypeNTAG203:
                FURI_LOG_D(TAG, "NTAG203 type");
                instance->config.data_parsed.mfu_mode = Gen4UltralightModeNTAG;
                instance->total_blocks = 42;
                break;
            case MfUltralightTypeNTAG213:
                FURI_LOG_D(TAG, "NTAG213 type");
                instance->config.data_parsed.mfu_mode = Gen4UltralightModeNTAG;
                instance->total_blocks = 45;
                break;
            case MfUltralightTypeNTAG215:
                FURI_LOG_D(TAG, "NTAG215 type");
                instance->config.data_parsed.mfu_mode = Gen4UltralightModeNTAG;
                instance->total_blocks = 135;
                break;
            case MfUltralightTypeNTAG216:
                FURI_LOG_D(TAG, "NTAG216 type");
                instance->config.data_parsed.mfu_mode = Gen4UltralightModeNTAG;
                instance->total_blocks = 231;
                break;
            case MfUltralightTypeNTAGI2C1K:
            case MfUltralightTypeNTAGI2C2K:
            case MfUltralightTypeNTAGI2CPlus1K:
            case MfUltralightTypeNTAGI2CPlus2K:
                FURI_LOG_D(TAG, "NTAG type");
                instance->config.data_parsed.mfu_mode = Gen4UltralightModeNTAG;
                instance->total_blocks = 128;
                break;

            case MfUltralightTypeOrigin:
                FURI_LOG_D(TAG, "Ultralight type");
                instance->config.data_parsed.mfu_mode = Gen4UltralightModeUL;
                break;

            case MfUltralightTypeMfulC:
                FURI_LOG_D(TAG, "MfulC type");
                instance->config.data_parsed.mfu_mode = Gen4UltralightModeUL_C;
                break;

            case MfUltralightTypeUL11:
            case MfUltralightTypeUL21:
            default:
                FURI_LOG_D(TAG, "EV1 type");
                instance->config.data_parsed.mfu_mode = Gen4UltralightModeUL_EV1;
                break;
            }

            if(iso3_data->uid_len == 4) {
                instance->config.data_parsed.uid_len_code = Gen4UIDLengthSingle;
            } else if(iso3_data->uid_len == 7) {
                instance->config.data_parsed.uid_len_code = Gen4UIDLengthDouble;
            } else {
                FURI_LOG_E(TAG, "Unsupported UID len: %d", iso3_data->uid_len);
                instance->state = Gen4PollerStateFail;
                break;
            }

            instance->config.data_parsed.gtu_mode = Gen4ShadowModeHighSpeedDisabled;
            instance->config.data_parsed.atqa[0] = iso3_data->atqa[0];
            instance->config.data_parsed.atqa[1] = iso3_data->atqa[1];
            instance->config.data_parsed.sak = iso3_data->sak;
            instance->config.data_parsed.total_blocks = instance->total_blocks - 1;
            instance->config.data_parsed.direct_write_mode = Gen4DirectWriteBlock0ModeDisabled;

            Gen4PollerError error = gen4_poller_set_config(
                instance, instance->password, &instance->config, instance->card_config_size, false);
            if(error != Gen4PollerErrorNone) {
                FURI_LOG_D(TAG, "Failed to write config: %d", error);
                instance->state = Gen4PollerStateFail;
                break;
            }
        }

        if(instance->current_block < mfu_data->pages_read) {
            FURI_LOG_D(
                TAG, "Writing page %zu / %zu", instance->current_block, mfu_data->pages_read);
            Gen4PollerError error = gen4_poller_write_block(
                instance,
                instance->password,
                instance->current_block,
                mfu_data->page[instance->current_block].data);
            if(error != Gen4PollerErrorNone) {
                FURI_LOG_D(TAG, "Failed to write %d page: %d", instance->current_block, error);
                instance->state = Gen4PollerStateFail;
                break;
            }
            instance->current_block++;
        } else {
            uint8_t block[GEN4_POLLER_BLOCK_SIZE] = {};
            bool write_success = true;

            if(mf_ultralight_support_feature(
                   mf_ultralight_get_feature_support_set(mfu_data->type),
                   MfUltralightFeatureSupportReadSignature)) {
                FURI_LOG_D(TAG, "Writing Signature");
                for(size_t i = 0; i < 8; i++) {
                    memcpy(block, &mfu_data->signature.data[i * 4], 4); //-V1086
                    Gen4PollerError error =
                        gen4_poller_write_block(instance, instance->password, 0xF2 + i, block);
                    if(error != Gen4PollerErrorNone) {
                        write_success = false;
                        break;
                    }
                }
                if(!write_success) {
                    FURI_LOG_E(TAG, "Failed to write Signature");
                    instance->state = Gen4PollerStateFail;
                    break;
                }
            } else {
                FURI_LOG_D(TAG, "Signature is not supported, skipping");
            }

            if(mf_ultralight_support_feature(
                   mf_ultralight_get_feature_support_set(mfu_data->type),
                   MfUltralightFeatureSupportReadVersion)) {
                FURI_LOG_D(TAG, "Writing Version part 1");
                block[0] = mfu_data->version.header;
                block[1] = mfu_data->version.vendor_id;
                block[2] = mfu_data->version.prod_type;
                block[3] = mfu_data->version.prod_subtype;
                Gen4PollerError error =
                    gen4_poller_write_block(instance, instance->password, 0xFA, block);
                if(error != Gen4PollerErrorNone) {
                    FURI_LOG_E(TAG, "Failed to write 1st part Version");
                    instance->state = Gen4PollerStateFail;
                    break;
                }

                FURI_LOG_D(TAG, "Writing Version part 2");
                block[0] = mfu_data->version.prod_ver_major;
                block[1] = mfu_data->version.prod_ver_minor;
                block[2] = mfu_data->version.storage_size;
                block[3] = mfu_data->version.protocol_type;
                error = gen4_poller_write_block(instance, instance->password, 0xFB, block);
                if(error != Gen4PollerErrorNone) {
                    FURI_LOG_E(TAG, "Failed to write 2nd part Version");
                    instance->state = Gen4PollerStateFail;
                    break;
                }
            } else {
                FURI_LOG_D(TAG, "Version is not supported, skipping");
            }

            if(mf_ultralight_support_feature(
                   mf_ultralight_get_feature_support_set(mfu_data->type),
                   MfUltralightFeatureSupportPasswordAuth)) {
                FURI_LOG_D(TAG, "Writing Password");
                MfUltralightConfigPages* config_pages = NULL;
                if(mf_ultralight_get_config_page(mfu_data, &config_pages)) {
                    block[0] = config_pages->password.data[0];
                    block[1] = config_pages->password.data[1];
                    block[2] = config_pages->password.data[2];
                    block[3] = config_pages->password.data[3];
                    Gen4PollerError error =
                        gen4_poller_write_block(instance, instance->password, 0xE5, block);
                    if(error != Gen4PollerErrorNone) {
                        FURI_LOG_E(TAG, "Failed to write Password to sector E5");
                        instance->state = Gen4PollerStateFail;
                        break;
                    }
                    error = gen4_poller_write_block(instance, instance->password, 0xF0, block);
                    if(error != Gen4PollerErrorNone) {
                        FURI_LOG_E(TAG, "Failed to write Password to sector F0");
                        instance->state = Gen4PollerStateFail;
                        break;
                    }

                    FURI_LOG_D(TAG, "Writing PACK");
                    block[0] = config_pages->pack.data[0];
                    block[1] = config_pages->pack.data[1];
                    block[2] = 0x00;
                    block[3] = 0x00;
                    error = gen4_poller_write_block(instance, instance->password, 0xE6, block);
                    if(error != Gen4PollerErrorNone) {
                        FURI_LOG_E(TAG, "Failed to write PACK to sector E6");
                        instance->state = Gen4PollerStateFail;
                        break;
                    }
                    error = gen4_poller_write_block(instance, instance->password, 0xF1, block);
                    if(error != Gen4PollerErrorNone) {
                        FURI_LOG_E(TAG, "Failed to write PACK to sector F1");
                        instance->state = Gen4PollerStateFail;
                        break;
                    }
                }
            } else {
                FURI_LOG_D(TAG, "Password is not supported, skipping");
            }

            instance->state = Gen4PollerStateSuccess;
        }
    } while(false);

    return command;
}

// The config is written back at the length the card itself reports: a card
// dumping 30 or 31 bytes may reject a 32 byte F0 payload (untested; the lengths
// known to be accepted are 28, our default config, and 30, the Proxmark3
// presets). Detection already read that length, but it lands in the scanner's
// own Gen4 rather than in ours, so ask the card again here.
static void gen4_poller_probe_card_config_size(Gen4Poller* instance) {
    Gen4Config probe = {};
    size_t probe_size = 0;
    Gen4PollerError error =
        gen4_poller_get_config(instance, instance->password, &probe, &probe_size);

    if(error == Gen4PollerErrorNone) {
        FURI_LOG_D(TAG, "Config size to write: %zu", probe_size);
    } else {
        probe_size = GEN4_CONFIG_SIZE_MAX;
        FURI_LOG_W(
            TAG, "Config size probe failed: %d, assuming %d bytes", error, GEN4_CONFIG_SIZE_MAX);
    }

    instance->card_config_size = probe_size;
    // Only the documented fields are rewritten by the write handlers, so carry
    // the card's own undocumented tail over; zeroed when the probe failed.
    memcpy(instance->config.data_parsed.tail, probe.data_parsed.tail, GEN4_CONFIG_TAIL_LEN);
}

NfcCommand gen4_poller_write_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    if(!gen4_config_dump_size_is_valid(instance->card_config_size)) {
        gen4_poller_probe_card_config_size(instance);
    }

    memcpy(
        instance->config.data_raw,
        gen4_poller_default_config.data_raw,
        GEN4_POLLER_DEFAULT_CONFIG_SIZE);

    memcpy(
        instance->config.data_parsed.password.bytes, instance->password.bytes, GEN4_PASSWORD_LEN);
    instance->config.data_parsed.ats_len = 0;
    memset(instance->config.data_parsed.ats, 0, GEN4_ATS_MAX_LEN);
    if(instance->protocol == NfcProtocolMfClassic) {
        command = gen4_poller_write_mf_classic(instance);
    } else if(instance->protocol == NfcProtocolMfUltralight) {
        command = gen4_poller_write_mf_ultralight(instance);
    } else {
        furi_crash("Unsupported protocol to write");
    }

    return command;
}

NfcCommand gen4_poller_change_password_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    do {
        instance->gen4_event.type = Gen4PollerEventTypeRequestNewPassword;
        command = instance->callback(instance->gen4_event, instance->context);
        if(command != NfcCommandContinue) break;

        Gen4Password new_password = instance->gen4_event_data.request_password.password;
        Gen4PollerError error =
            gen4_poller_change_password(instance, instance->password, new_password);
        if(error != Gen4PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to change password: %d", error);
            if(!gen4_poller_has_password(instance, new_password)) {
                instance->state = Gen4PollerStateFail;
                break;
            }
        }

        instance->password = new_password;
        instance->state = Gen4PollerStateSuccess;
    } while(false);

    return command;
}

NfcCommand gen4_poller_set_default_cfg_handler(Gen4Poller* instance) {
    instance->state = gen4_poller_reset_config(instance) ? Gen4PollerStateSuccess :
                                                           Gen4PollerStateFail;

    return NfcCommandContinue;
}

NfcCommand gen4_poller_get_current_cfg_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    do {
        Gen4Config config = {};
        size_t config_size = 0;

        Gen4PollerError error =
            gen4_poller_get_config(instance, instance->password, &config, &config_size);
        if(error != Gen4PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to get current config: %d", error);
            instance->state = Gen4PollerStateFail;
            break;
        }
        // Copy config data to event data buffer
        instance->gen4_data->config = config;
        instance->gen4_data->config_size = config_size;

        instance->state = Gen4PollerStateSuccess;
    } while(false);

    return command;
}

NfcCommand gen4_poller_get_revision_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    do {
        Gen4Revision revision = {};
        Gen4PollerError error = gen4_poller_get_revision(instance, instance->password, &revision);
        if(error != Gen4PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to get revision: %d", error);
            instance->state = Gen4PollerStateFail;
            break;
        }
        // Copy revision data to event data buffer
        memcpy(instance->gen4_data->revision.data, revision.data, sizeof(revision));

        instance->state = Gen4PollerStateSuccess;
    } while(false);

    return command;
}

NfcCommand gen4_poller_get_info_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    do {
        Gen4 gen4_data = {};

        Gen4PollerError error =
            gen4_poller_get_revision(instance, instance->password, &gen4_data.revision);
        if(error != Gen4PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to get revision: %d", error);
            instance->state = Gen4PollerStateFail;
            break;
        }

        error = gen4_poller_get_config(
            instance, instance->password, &gen4_data.config, &gen4_data.config_size);
        if(error != Gen4PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to get current config: %d", error);
            instance->state = Gen4PollerStateFail;
            break;
        }

        // Copy config&&revision data to event data buffer
        gen4_copy(instance->gen4_data, &gen4_data);

        instance->state = Gen4PollerStateSuccess;
    } while(false);

    return command;
}

NfcCommand gen4_poller_set_shadow_mode_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    do {
        Gen4PollerError error =
            gen4_poller_set_shadow_mode(instance, instance->password, instance->shadow_mode);

        if(error != Gen4PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to set shadow mode: %d", error);
            instance->state = Gen4PollerStateFail;
            break;
        }

        instance->state = Gen4PollerStateSuccess;
    } while(false);

    return command;
}

NfcCommand gen4_poller_set_direct_write_block_0_mode_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    do {
        Gen4PollerError error = gen4_poller_set_direct_write_block_0_mode(
            instance, instance->password, instance->direct_write_block_0_mode);

        if(error != Gen4PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to set direct write to block 0 mode: %d", error);
            instance->state = Gen4PollerStateFail;
            break;
        }

        instance->state = Gen4PollerStateSuccess;
    } while(false);

    return command;
}

static bool gen4_poller_write_uid_mf_classic(Gen4Poller* instance) {
    uint8_t block_0[GEN4_POLLER_BLOCK_SIZE];
    uint8_t written[GEN4_POLLER_BLOCK_SIZE];

    if(gen4_poller_read_block(instance, instance->password, 0, block_0) != Gen4PollerErrorNone) {
        FURI_LOG_E(TAG, "Failed to read block 0");
        return false;
    }
    nfc_magic_uid_patch_mf_classic_block_0(block_0, instance->new_uid, instance->new_uid_len);
    if(gen4_poller_write_block(instance, instance->password, 0, block_0) != Gen4PollerErrorNone) {
        FURI_LOG_E(TAG, "Failed to write block 0");
        return false;
    }
    if(gen4_poller_read_block(instance, instance->password, 0, written) != Gen4PollerErrorNone) {
        FURI_LOG_E(TAG, "Failed to read block 0 back");
        return false;
    }
    if(memcmp(block_0, written, GEN4_POLLER_BLOCK_SIZE) != 0) {
        FURI_LOG_E(TAG, "Block 0 read back differs from the one written");
        return false;
    }

    return true;
}

// Pages the Ultralight UID write reads: 0-2 hold the UID, 3-5 only fill out the 16-byte frames.
#define GEN4_POLLER_WRITE_UID_UL_PAGES (NFC_MAGIC_UID_MF_ULTRALIGHT_PAGES + 3)

// A Gen4 write always sends 16 bytes, and the full Ultralight write fills the 12 after the page
// with the dump's next pages. Here they are what the card holds there by then (pages 1-2 already
// patched, 3-5 as read), so only the target page changes whether the card stores 4 bytes or 16.
static bool gen4_poller_write_uid_mf_ultralight(Gen4Poller* instance) {
    uint8_t pages[GEN4_POLLER_WRITE_UID_UL_PAGES * MF_ULTRALIGHT_PAGE_SIZE];
    uint8_t block[GEN4_POLLER_BLOCK_SIZE];

    // One read per page: only the first 4 bytes of a read are known to be the page asked for.
    for(uint8_t page = 0; page < GEN4_POLLER_WRITE_UID_UL_PAGES; page++) {
        if(gen4_poller_read_block(instance, instance->password, page, block) !=
           Gen4PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to read page %u", page);
            return false;
        }
        memcpy(&pages[page * MF_ULTRALIGHT_PAGE_SIZE], block, MF_ULTRALIGHT_PAGE_SIZE);
    }

    nfc_magic_uid_patch_mf_ultralight_pages(pages, instance->new_uid);

    // Page 0 holds the whole first anticollision level, so it changes in one write, last.
    for(int8_t page = NFC_MAGIC_UID_MF_ULTRALIGHT_PAGES - 1; page >= 0; page--) {
        if(gen4_poller_write_block(
               instance, instance->password, page, &pages[page * MF_ULTRALIGHT_PAGE_SIZE]) !=
           Gen4PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to write page %d", page);
            return false;
        }
    }

    for(uint8_t page = 0; page < NFC_MAGIC_UID_MF_ULTRALIGHT_PAGES; page++) {
        if(gen4_poller_read_block(instance, instance->password, page, block) !=
           Gen4PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to read page %u back", page);
            return false;
        }
        if(memcmp(block, &pages[page * MF_ULTRALIGHT_PAGE_SIZE], MF_ULTRALIGHT_PAGE_SIZE) != 0) {
            FURI_LOG_E(TAG, "Page %u read back differs from the one written", page);
            return false;
        }
    }

    return true;
}

NfcCommand gen4_poller_success_handler(Gen4Poller* instance);
NfcCommand gen4_poller_fail_handler(Gen4Poller* instance);

NfcCommand gen4_poller_write_uid_handler(Gen4Poller* instance) {
    furi_check(instance->new_uid_len == 4 || instance->new_uid_len == 7);

    bool success = false;

    do {
        // The config as it is now, not as detection saw it: it picks the layout to patch, and a
        // card swapped in since must not get a UID of the wrong length.
        Gen4Config config = {};
        size_t config_size = 0;
        Gen4PollerError error =
            gen4_poller_get_config(instance, instance->password, &config, &config_size);
        if(error != Gen4PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to read config: %d", error);
            break;
        }
        if(gen4_config_get_write_uid_len(&config) != instance->new_uid_len) {
            FURI_LOG_E(TAG, "Config doesn't take a %u-byte UID", instance->new_uid_len);
            break;
        }

        const bool is_mf_classic = (config.data_parsed.protocol == Gen4ProtocolMfClassic);
        if(gen4_config_is_shadow_mode_on(&config)) {
            // Turned off before the write, or the next power-up could put the old UID back. These
            // are the modes the full write leaves a card in.
            const Gen4ShadowMode off = is_mf_classic ? Gen4ShadowModeDisabled :
                                                       Gen4ShadowModeHighSpeedDisabled;
            error = gen4_poller_set_shadow_mode(instance, instance->password, off);
            if(error != Gen4PollerErrorNone) {
                FURI_LOG_E(TAG, "Failed to turn shadow mode off: %d", error);
                break;
            }
            // The command's reply only says the card answered. In Restore mode a write still reads
            // back fine before power-up puts the old UID back, so the config is what proves it.
            error = gen4_poller_get_config(instance, instance->password, &config, &config_size);
            if(error != Gen4PollerErrorNone || gen4_config_is_shadow_mode_on(&config)) {
                FURI_LOG_E(TAG, "Shadow mode is still on (err %d)", error);
                break;
            }
        }

        success = is_mf_classic ? gen4_poller_write_uid_mf_classic(instance) :
                                  gen4_poller_write_uid_mf_ultralight(instance);
    } while(false);

    instance->state = success ? Gen4PollerStateSuccess : Gen4PollerStateFail;

    // Report in this pass: the next one waits for the card to activate again, and a firmware that
    // still takes 0x88 at the start of a cascade level for a cascade tag never activates a card
    // whose new UID has it there.
    return success ? gen4_poller_success_handler(instance) : gen4_poller_fail_handler(instance);
}

NfcCommand gen4_poller_success_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->gen4_event.type = Gen4PollerEventTypeSuccess;
    command = instance->callback(instance->gen4_event, instance->context);
    if(command != NfcCommandStop) {
        furi_delay_ms(100);
    }

    return command;
}

NfcCommand gen4_poller_fail_handler(Gen4Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->gen4_event.type = Gen4PollerEventTypeFail;
    command = instance->callback(instance->gen4_event, instance->context);
    if(command != NfcCommandStop) {
        furi_delay_ms(100);
    }

    return command;
}

static const Gen4PollerStateHandler gen4_poller_state_handlers[Gen4PollerStateNum] = {
    [Gen4PollerStateIdle] = gen4_poller_idle_handler,
    [Gen4PollerStateRequestMode] = gen4_poller_request_mode_handler,
    [Gen4PollerStateRequestWriteData] = gen4_poller_request_write_data_handler,
    [Gen4PollerStateWrite] = gen4_poller_write_handler,
    [Gen4PollerStateWipe] = gen4_poller_wipe_handler,
    [Gen4PollerStateChangePassword] = gen4_poller_change_password_handler,
    [Gen4PollerStateGetInfo] = gen4_poller_get_info_handler,
    [Gen4PollerStateSetDefaultConfig] = gen4_poller_set_default_cfg_handler,
    [Gen4PollerStateSetShadowMode] = gen4_poller_set_shadow_mode_handler,
    [Gen4PollerStateSetDirectWriteBlock0] = gen4_poller_set_direct_write_block_0_mode_handler,
    [Gen4PollerStateWriteUid] = gen4_poller_write_uid_handler,
    [Gen4PollerStateSuccess] = gen4_poller_success_handler,
    [Gen4PollerStateFail] = gen4_poller_fail_handler,

};

static NfcCommand gen4_poller_callback(NfcGenericEvent event, void* context) {
    furi_assert(context);
    furi_assert(event.protocol == NfcProtocolIso14443_3a);
    furi_assert(event.event_data);
    furi_assert(event.instance);

    NfcCommand command = NfcCommandContinue;
    Gen4Poller* instance = context;
    instance->iso3_poller = event.instance;
    Iso14443_3aPollerEvent* iso3_event = event.event_data;

    if(iso3_event->type == Iso14443_3aPollerEventTypeReady) {
        command = gen4_poller_state_handlers[instance->state](instance);
    }

    return command;
}

void gen4_poller_start(Gen4Poller* instance, Gen4PollerCallback callback, void* context) {
    furi_assert(instance);
    furi_assert(callback);

    instance->callback = callback;
    instance->context = context;

    nfc_poller_start(instance->poller, gen4_poller_callback, instance);
}

void gen4_poller_stop(Gen4Poller* instance) {
    furi_assert(instance);

    nfc_poller_stop(instance->poller);
}

const Gen4* gen4_poller_get_gen4_data(const Gen4Poller* instance) {
    furi_assert(instance);

    return instance->gen4_data;
}

void gen4_poller_struct_set_direct_write_block_0_mode(
    Gen4Poller* instance,
    Gen4DirectWriteBlock0Mode mode) {
    furi_assert(instance);

    instance->direct_write_block_0_mode = mode;
}

void gen4_poller_struct_set_shadow_mode(Gen4Poller* instance, Gen4ShadowMode mode) {
    furi_assert(instance);

    instance->shadow_mode = mode;
}

void gen4_poller_set_new_uid(Gen4Poller* instance, const uint8_t* uid, uint8_t uid_len) {
    furi_assert(instance);
    furi_assert(uid);
    furi_check(uid_len == 4 || uid_len == 7);

    memcpy(instance->new_uid, uid, uid_len);
    instance->new_uid_len = uid_len;
}

Gen4Password gen4_poller_get_password(const Gen4Poller* instance) {
    furi_assert(instance);

    return instance->password;
}

void gen4_poller_update_config(const Gen4Poller* instance, Gen4Config* config) {
    furi_assert(instance);
    furi_assert(config);

    memcpy(config->data_raw, instance->known_config.data_raw, instance->known_config_size);
}

uint16_t gen4_poller_get_progress(const Gen4Poller* instance) {
    furi_assert(instance);

    return instance->current_block;
}
