#include "gen1a_poller_i.h"
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include <nfc/helpers/nfc_data_generator.h>

#include <furi/furi.h>

#define TAG "GEN1A_POLLER"

#define GEN1A_POLLER_THREAD_FLAG_DETECTED (1U << 0)

typedef NfcCommand (*Gen1aPollerStateHandler)(Gen1aPoller* instance);

typedef struct {
    Nfc* nfc;
    BitBuffer* tx_buffer;
    BitBuffer* rx_buffer;
    FuriThreadId thread_id;
    bool detected;
} Gen1aPollerDetectContext;

Gen1aPollerError
    gen1a_poller_parse_block0(MfClassicBlock* block, uint8_t uid_len, MfClassicData* mf_data) {
    furi_assert(mf_data);
    furi_assert(block);
    furi_assert(uid_len == 4 || uid_len == 7);

    Gen1aPollerError ret = Gen1aPollerErrorNone;

    // Get UID, SAK, and ATQA from block 0. Only a 4-byte UID has a BCC between it and the SAK there.
    const uint8_t sak_offset = (uid_len == 7) ? 7 : 5;
    memcpy(mf_data->iso14443_3a_data->uid, block->data, uid_len);
    mf_data->iso14443_3a_data->uid_len = uid_len;
    mf_data->iso14443_3a_data->sak = block->data[sak_offset];
    memcpy(mf_data->iso14443_3a_data->atqa, &block->data[sak_offset + 1], 2);

    // Gen1 tags are always 1k
    mf_data->type = MfClassicType1k;

    return ret;
}

Gen1aPoller* gen1a_poller_alloc(Nfc* nfc) {
    furi_assert(nfc);

    Gen1aPoller* instance = malloc(sizeof(Gen1aPoller));
    instance->nfc = nfc;
    instance->uid_len = 4;

    nfc_config(instance->nfc, NfcModePoller, NfcTechIso14443a);
    nfc_set_guard_time_us(instance->nfc, ISO14443_3A_GUARD_TIME_US);
    nfc_set_fdt_poll_fc(instance->nfc, ISO14443_3A_FDT_POLL_FC);
    nfc_set_fdt_poll_poll_us(instance->nfc, ISO14443_3A_POLL_POLL_MIN_US);

    instance->tx_buffer = bit_buffer_alloc(GEN1A_POLLER_MAX_BUFFER_SIZE);
    instance->rx_buffer = bit_buffer_alloc(GEN1A_POLLER_MAX_BUFFER_SIZE);

    instance->mfc_device = nfc_device_alloc();

    instance->gen1a_event.data = &instance->gen1a_event_data;

    return instance;
}

void gen1a_poller_free(Gen1aPoller* instance) {
    furi_assert(instance);

    bit_buffer_free(instance->tx_buffer);
    bit_buffer_free(instance->rx_buffer);

    nfc_device_free(instance->mfc_device);

    free(instance);
}

void gen1a_poller_set_uid_len(Gen1aPoller* instance, uint8_t uid_len) {
    furi_assert(instance);
    // Only 4- and 7-byte UIDs are valid; anything else (e.g. undetected) falls back to 4.
    instance->uid_len = (uid_len == 7) ? 7 : 4;
}

void gen1a_poller_set_new_uid(
    Gen1aPoller* instance,
    const uint8_t* current_uid,
    const uint8_t* new_uid,
    uint8_t uid_len) {
    furi_assert(instance);
    furi_assert(current_uid);
    furi_assert(new_uid);
    furi_check(uid_len == 4 || uid_len == 7);

    memcpy(instance->current_uid, current_uid, uid_len);
    memcpy(instance->new_uid, new_uid, uid_len);
    instance->new_uid_len = uid_len;
}

NfcCommand gen1a_poller_detect_callback(NfcEvent event, void* context) {
    furi_assert(context);

    NfcCommand command = NfcCommandStop;
    Gen1aPollerDetectContext* gen1a_poller_detect_ctx = context;

    if(event.type == NfcEventTypePollerReady) {
        do {
            bit_buffer_set_size(gen1a_poller_detect_ctx->tx_buffer, 7);
            bit_buffer_set_byte(gen1a_poller_detect_ctx->tx_buffer, 0, 0x40);

            NfcError error = nfc_poller_trx(
                gen1a_poller_detect_ctx->nfc,
                gen1a_poller_detect_ctx->tx_buffer,
                gen1a_poller_detect_ctx->rx_buffer,
                GEN1A_POLLER_MAX_FWT);

            if(error != NfcErrorNone) break;
            if(bit_buffer_get_size(gen1a_poller_detect_ctx->rx_buffer) != 4) break;
            if(bit_buffer_get_byte(gen1a_poller_detect_ctx->rx_buffer, 0) != 0x0A) break;

            gen1a_poller_detect_ctx->detected = true;
        } while(false);
    }
    furi_thread_flags_set(gen1a_poller_detect_ctx->thread_id, GEN1A_POLLER_THREAD_FLAG_DETECTED);

    return command;
}

bool gen1a_poller_detect(Nfc* nfc) {
    furi_assert(nfc);

    nfc_config(nfc, NfcModePoller, NfcTechIso14443a);
    nfc_set_guard_time_us(nfc, ISO14443_3A_GUARD_TIME_US);
    nfc_set_fdt_poll_fc(nfc, ISO14443_3A_FDT_POLL_FC);
    nfc_set_fdt_poll_poll_us(nfc, ISO14443_3A_POLL_POLL_MIN_US);

    Gen1aPollerDetectContext gen1a_poller_detect_ctx = {};
    gen1a_poller_detect_ctx.nfc = nfc;
    gen1a_poller_detect_ctx.tx_buffer = bit_buffer_alloc(GEN1A_POLLER_MAX_BUFFER_SIZE);
    gen1a_poller_detect_ctx.rx_buffer = bit_buffer_alloc(GEN1A_POLLER_MAX_BUFFER_SIZE);
    gen1a_poller_detect_ctx.thread_id = furi_thread_get_current_id();
    gen1a_poller_detect_ctx.detected = false;

    nfc_start(nfc, gen1a_poller_detect_callback, &gen1a_poller_detect_ctx);
    uint32_t flags = furi_thread_flags_wait(
        GEN1A_POLLER_THREAD_FLAG_DETECTED, FuriFlagWaitAny, FuriWaitForever);
    if(flags & GEN1A_POLLER_THREAD_FLAG_DETECTED) {
        furi_thread_flags_clear(GEN1A_POLLER_THREAD_FLAG_DETECTED);
    }
    nfc_stop(nfc);

    bit_buffer_free(gen1a_poller_detect_ctx.tx_buffer);
    bit_buffer_free(gen1a_poller_detect_ctx.rx_buffer);

    return gen1a_poller_detect_ctx.detected;
}

static void gen1a_poller_reset(Gen1aPoller* instance) {
    instance->current_block = 0;

    NfcDataGeneratorType type = (instance->uid_len == 7) ? NfcDataGeneratorTypeMfClassic1k_7b :
                                                           NfcDataGeneratorTypeMfClassic1k_4b;
    nfc_data_generator_fill_data(type, instance->mfc_device);

    // Wipe to an all-zero UID of the tag's length, keeping the generated SAK/ATQA.
    // mf_classic_set_uid writes the zeroed UID into block 0 plus the correct BCC for the
    // 4-byte layout (the 7-byte layout has no block-0 BCC).
    const uint8_t zero_uid[7] = {0};
    MfClassicData* mfc_data =
        (MfClassicData*)nfc_device_get_data(instance->mfc_device, NfcProtocolMfClassic);
    mf_classic_set_uid(mfc_data, zero_uid, (instance->uid_len == 7) ? 7 : 4);
}

NfcCommand gen1a_poller_idle_handler(Gen1aPoller* instance) {
    NfcCommand command = NfcCommandContinue;

    gen1a_poller_reset(instance);
    Gen1aPollerError error = gen1a_poller_wupa(instance);
    if(error == Gen1aPollerErrorNone) {
        instance->state = Gen1aPollerStateRequestMode;
        instance->gen1a_event.type = Gen1aPollerEventTypeDetected;
        command = instance->callback(instance->gen1a_event, instance->context);
    }

    return command;
}

NfcCommand gen1a_poller_request_mode_handler(Gen1aPoller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->gen1a_event.type = Gen1aPollerEventTypeRequestMode;
    command = instance->callback(instance->gen1a_event, instance->context);
    if(instance->gen1a_event_data.request_mode.mode == Gen1aPollerModeWipe) {
        instance->state = Gen1aPollerStateWipe;
    } else if(instance->gen1a_event_data.request_mode.mode == Gen1aPollerModeDump) {
        instance->state = Gen1aPollerStateDumpDataRequest;
    } else if(instance->gen1a_event_data.request_mode.mode == Gen1aPollerModeWriteUid) {
        instance->state = Gen1aPollerStateWriteUid;
    } else {
        instance->state = Gen1aPollerStateWriteDataRequest;
    }

    return command;
}

NfcCommand gen1a_poller_wipe_handler(Gen1aPoller* instance) {
    NfcCommand command = NfcCommandContinue;
    Gen1aPollerError error = Gen1aPollerErrorNone;

    const MfClassicData* mfc_data =
        nfc_device_get_data(instance->mfc_device, NfcProtocolMfClassic);
    uint16_t total_block_num = mf_classic_get_total_block_num(mfc_data->type);

    if(instance->current_block == total_block_num) {
        instance->state = Gen1aPollerStateSuccess;
    } else {
        do {
            if(instance->current_block == 0) {
                error = gen1a_poller_data_access(instance);
                if(error != Gen1aPollerErrorNone) {
                    instance->state = Gen1aPollerStateFail;
                    break;
                }
            }
            error = gen1a_poller_write_block(
                instance, instance->current_block, &mfc_data->block[instance->current_block]);
            if(error != Gen1aPollerErrorNone) {
                instance->state = Gen1aPollerStateFail;
                break;
            }
            instance->current_block++;
        } while(false);
    }

    return command;
}

NfcCommand gen1a_poller_write_data_request_handler(Gen1aPoller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->gen1a_event.type = Gen1aPollerEventTypeRequestDataToWrite;
    command = instance->callback(instance->gen1a_event, instance->context);
    instance->state = Gen1aPollerStateWrite;

    return command;
}

NfcCommand gen1a_poller_write_handler(Gen1aPoller* instance) {
    NfcCommand command = NfcCommandContinue;
    Gen1aPollerError error = Gen1aPollerErrorNone;

    const MfClassicData* mfc_data = instance->gen1a_event_data.data_to_write.mfc_data;
    uint16_t total_block_num = mf_classic_get_total_block_num(mfc_data->type);

    if(instance->current_block == total_block_num) {
        instance->state = Gen1aPollerStateSuccess;
    } else {
        do {
            if(instance->current_block == 0) {
                error = gen1a_poller_data_access(instance);
                if(error != Gen1aPollerErrorNone) {
                    instance->state = Gen1aPollerStateFail;
                    break;
                }
            }
            // A block the dump lacks is all zeros here, and a sector trailer of zeros has invalid access
            // bits: writing it would take the sector away from every reader. Leave it alone.
            if(mf_classic_is_block_read(mfc_data, instance->current_block)) {
                error = gen1a_poller_write_block(
                    instance, instance->current_block, &mfc_data->block[instance->current_block]);
                if(error != Gen1aPollerErrorNone) {
                    instance->state = Gen1aPollerStateFail;
                    break;
                }
            }
            instance->current_block++;
        } while(false);
    }

    return command;
}

NfcCommand gen1a_poller_dump_data_request_handler(Gen1aPoller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->gen1a_event.type = Gen1aPollerEventTypeRequestDataToDump;
    command = instance->callback(instance->gen1a_event, instance->context);
    instance->state = Gen1aPollerStateDump;

    return command;
}

NfcCommand gen1a_poller_dump_handler(Gen1aPoller* instance) {
    NfcCommand command = NfcCommandContinue;
    Gen1aPollerError error = Gen1aPollerErrorNone;

    MfClassicData* mfc_data = instance->gen1a_event_data.data_to_dump.mfc_data;
    MfClassicBlock block = {};
    uint16_t total_block_num =
        mf_classic_get_total_block_num(MfClassicType1k); // Gen1 can only be 1k

    while(instance->current_block < total_block_num) {
        if(instance->current_block == 0) {
            error = gen1a_poller_data_access(instance);
            if(error != Gen1aPollerErrorNone) {
                instance->state = Gen1aPollerStateFail;
                break;
            }
        }

        error = gen1a_poller_read_block(instance, instance->current_block, &block);

        if(error != Gen1aPollerErrorNone) {
            instance->state = Gen1aPollerStateFail;
            break;
        } else {
            mf_classic_set_block_read(mfc_data, instance->current_block, &block);

            if(mf_classic_is_sector_trailer(instance->current_block)) {
                mf_classic_set_sector_trailer_read(
                    mfc_data, instance->current_block, (MfClassicSectorTrailer*)&block);
            }
        }

        if(instance->current_block == 0) {
            error = gen1a_poller_parse_block0(&mfc_data->block[0], instance->uid_len, mfc_data);
            if(error != Gen1aPollerErrorNone) {
                instance->state = Gen1aPollerStateFail;
                break;
            }
        }

        instance->current_block++;
    }

    if(instance->current_block == total_block_num) {
        instance->state = Gen1aPollerStateSuccess;
    }

    return command;
}

// Read, patch and write back block 0 in one backdoor session, so SAK, ATQA and the manufacturer
// bytes stay those of the tag in the field. Reading it back afterwards is what declares success.
NfcCommand gen1a_poller_write_uid_handler(Gen1aPoller* instance) {
    furi_check(instance->new_uid_len == 4 || instance->new_uid_len == 7);

    MfClassicBlock block_0 = {};
    MfClassicBlock written = {};
    bool success = false;

    do {
        if(gen1a_poller_data_access(instance) != Gen1aPollerErrorNone) {
            FURI_LOG_E(TAG, "Backdoor wakeup failed");
            break;
        }
        if(gen1a_poller_read_block(instance, 0, &block_0) != Gen1aPollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to read block 0");
            break;
        }
        // The scanned UID, or the new one when a write landed but its result was lost.
        if(memcmp(block_0.data, instance->current_uid, instance->new_uid_len) != 0 &&
           memcmp(block_0.data, instance->new_uid, instance->new_uid_len) != 0) {
            FURI_LOG_E(TAG, "Block 0 doesn't hold the scanned UID: another card?");
            break;
        }

        nfc_magic_uid_patch_mf_classic_block_0(
            block_0.data, instance->new_uid, instance->new_uid_len);
        if(gen1a_poller_write_block(instance, 0, &block_0) != Gen1aPollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to write block 0");
            break;
        }

        if(gen1a_poller_read_block(instance, 0, &written) != Gen1aPollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to read block 0 back");
            break;
        }
        success = (memcmp(block_0.data, written.data, sizeof(MfClassicBlock)) == 0);
        if(!success) FURI_LOG_E(TAG, "Block 0 read back differs from the one written");
    } while(false);

    instance->state = success ? Gen1aPollerStateSuccess : Gen1aPollerStateFail;

    return NfcCommandContinue;
}

NfcCommand gen1a_poller_success_handler(Gen1aPoller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->gen1a_event.type = Gen1aPollerEventTypeSuccess;
    command = instance->callback(instance->gen1a_event, instance->context);
    instance->state = Gen1aPollerStateIdle;

    return command;
}

NfcCommand gen1a_poller_fail_handler(Gen1aPoller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->gen1a_event.type = Gen1aPollerEventTypeFail;
    command = instance->callback(instance->gen1a_event, instance->context);
    instance->state = Gen1aPollerStateIdle;

    return command;
}

static const Gen1aPollerStateHandler gen1a_poller_state_handlers[Gen1aPollerStateNum] = {
    [Gen1aPollerStateIdle] = gen1a_poller_idle_handler,
    [Gen1aPollerStateRequestMode] = gen1a_poller_request_mode_handler,
    [Gen1aPollerStateWipe] = gen1a_poller_wipe_handler,
    [Gen1aPollerStateWriteDataRequest] = gen1a_poller_write_data_request_handler,
    [Gen1aPollerStateWrite] = gen1a_poller_write_handler,
    [Gen1aPollerStateDumpDataRequest] = gen1a_poller_dump_data_request_handler,
    [Gen1aPollerStateDump] = gen1a_poller_dump_handler,
    [Gen1aPollerStateWriteUid] = gen1a_poller_write_uid_handler,
    [Gen1aPollerStateSuccess] = gen1a_poller_success_handler,
    [Gen1aPollerStateFail] = gen1a_poller_fail_handler,

};

NfcCommand gen1a_poller_run(NfcEvent event, void* context) {
    NfcCommand command = NfcCommandContinue;
    Gen1aPoller* instance = context;

    if(event.type == NfcEventTypePollerReady) {
        command = gen1a_poller_state_handlers[instance->state](instance);
    }

    if(instance->session_state == Gen1aPollerSessionStateStopRequest) {
        command = NfcCommandStop;
    }

    return command;
}

void gen1a_poller_start(Gen1aPoller* instance, Gen1aPollerCallback callback, void* context) {
    furi_assert(instance);
    furi_assert(callback);

    instance->callback = callback;
    instance->context = context;

    instance->session_state = Gen1aPollerSessionStateStarted;
    nfc_start(instance->nfc, gen1a_poller_run, instance);
}

void gen1a_poller_stop(Gen1aPoller* instance) {
    furi_assert(instance);

    instance->session_state = Gen1aPollerSessionStateStopRequest;
    nfc_stop(instance->nfc);
    instance->session_state = Gen1aPollerSessionStateIdle;
}

uint16_t gen1a_poller_get_progress(const Gen1aPoller* instance) {
    furi_assert(instance);

    return instance->current_block;
}
