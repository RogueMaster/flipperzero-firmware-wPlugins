#include "gen2_poller_i.h"
#include <nfc/helpers/nfc_data_generator.h>

#include <furi/furi.h>

#define GEN2_POLLER_THREAD_FLAG_DETECTED (1U << 0)

#define TAG "GEN2"

typedef NfcCommand (*Gen2PollerStateHandler)(Gen2Poller* instance);

typedef struct {
    NfcPoller* poller;
    BitBuffer* tx_buffer;
    BitBuffer* rx_buffer;
    FuriThreadId thread_id;
    bool detected;
    Gen2PollerError error;
} Gen2PollerDetectContext;

// Array of known Gen2 ATS responses
// 0978009102DABC1910F005 - flavour 2
// 0978009102DABC1910F005 - flavour 4
// 0D780071028849A13020150608563D - flavour 6
// Other flavours can't be detected other than by just trying to write to block 0
const uint8_t GEN2_ATS[3][16] = {
    {0x09, 0x78, 0x00, 0x91, 0x02, 0xDA, 0xBC, 0x19, 0x10, 0xF0, 0x05},
    {0x09, 0x78, 0x00, 0x91, 0x02, 0xDA, 0xBC, 0x19, 0x10, 0xF0, 0x05},
    {0x0D, 0x78, 0x00, 0x71, 0x02, 0x88, 0x49, 0xA1, 0x30, 0x20, 0x15, 0x06, 0x08, 0x56, 0x3D}};

static const MfClassicBlock gen2_poller_default_empty_block = {
    .data =
        {0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00,
         0x00},
};

static MfClassicBlock gen2_poller_default_sector_trailer_block = {
    .data =
        {0xFF,
         0xFF,
         0xFF,
         0xFF,
         0xFF,
         0xFF,
         0xFF,
         0x07,
         0x80,
         0x69,
         0xFF,
         0xFF,
         0xFF,
         0xFF,
         0xFF,
         0xFF},
};

const char* const gen2_problem_strings[] = {
    "UID may be non-\nrewritable. Check data after writing",
    "No data in selected file",
    "Some sectors are locked",
    "Can't find keys to some sectors",
    "The selected file is incomplete",
};

static Gen2Poller* gen2_poller_alloc_internal(Nfc* nfc, bool with_write_ctx) {
    Gen2Poller* instance = malloc(sizeof(Gen2Poller));
    instance->poller = nfc_poller_alloc(nfc, NfcProtocolIso14443_3a);
    instance->data = mf_classic_alloc();
    instance->crypto = crypto1_alloc();
    instance->tx_plain_buffer = bit_buffer_alloc(GEN2_POLLER_MAX_BUFFER_SIZE);
    instance->tx_encrypted_buffer = bit_buffer_alloc(GEN2_POLLER_MAX_BUFFER_SIZE);
    instance->rx_plain_buffer = bit_buffer_alloc(GEN2_POLLER_MAX_BUFFER_SIZE);
    instance->rx_encrypted_buffer = bit_buffer_alloc(GEN2_POLLER_MAX_BUFFER_SIZE);
    instance->card_state = Gen2CardStateLost;
    // malloc'd above, so the dispatch state isn't zeroed for us: start the machine at Idle.
    instance->state = Gen2PollerStateIdle;
    instance->activation_errors = 0;

    instance->gen2_event.data = &instance->gen2_event_data;

    // The two ~4 KB write/wipe data buffers are only used by the write path. Detection
    // sessions skip them and leave the pointers NULL (gen2_poller_free's free(NULL) is
    // a no-op), since gen2_poller_alloc runs up to 5 times per detection.
    if(with_write_ctx) {
        instance->mode_ctx.write_ctx.mfc_data_source = malloc(sizeof(MfClassicData));
        instance->mode_ctx.write_ctx.mfc_data_target = malloc(sizeof(MfClassicData));
    } else {
        instance->mode_ctx.write_ctx.mfc_data_source = NULL;
        instance->mode_ctx.write_ctx.mfc_data_target = NULL;
    }

    instance->mode_ctx.write_ctx.need_halt_before_write = true;

    return instance;
}

Gen2Poller* gen2_poller_alloc(Nfc* nfc) {
    return gen2_poller_alloc_internal(nfc, true);
}

void gen2_poller_free(Gen2Poller* instance) {
    furi_assert(instance);
    furi_assert(instance->data);
    furi_assert(instance->crypto);
    furi_assert(instance->tx_plain_buffer);
    furi_assert(instance->rx_plain_buffer);
    furi_assert(instance->tx_encrypted_buffer);
    furi_assert(instance->rx_encrypted_buffer);

    nfc_poller_free(instance->poller);
    mf_classic_free(instance->data);
    crypto1_free(instance->crypto);
    bit_buffer_free(instance->tx_plain_buffer);
    bit_buffer_free(instance->rx_plain_buffer);
    bit_buffer_free(instance->tx_encrypted_buffer);
    bit_buffer_free(instance->rx_encrypted_buffer);

    free(instance->mode_ctx.write_ctx.mfc_data_source);
    free(instance->mode_ctx.write_ctx.mfc_data_target);

    free(instance);
}

NfcCommand gen2_poller_detect_callback(NfcGenericEvent event, void* context) {
    furi_assert(context);
    furi_assert(event.protocol == NfcProtocolIso14443_3a);
    furi_assert(event.event_data);
    furi_assert(event.instance);

    NfcCommand command = NfcCommandStop;
    Gen2PollerDetectContext* detect_ctx = context;
    Iso14443_3aPoller* iso3_poller = event.instance;
    Iso14443_3aPollerEvent* iso3_event = event.event_data;
    detect_ctx->error = Gen2PollerErrorTimeout;

    bit_buffer_reset(detect_ctx->tx_buffer);
    bit_buffer_append_byte(detect_ctx->tx_buffer, GEN2_CMD_READ_ATS);
    bit_buffer_append_byte(detect_ctx->tx_buffer, GEN2_FSDI_256 << 4);

    if(iso3_event->type == Iso14443_3aPollerEventTypeReady) {
        do {
            const Iso14443_3aError iso14443_3a_error = iso14443_3a_poller_send_standard_frame(
                iso3_poller, detect_ctx->tx_buffer, detect_ctx->rx_buffer, GEN2_POLLER_MAX_FWT);

            if(iso14443_3a_error != Iso14443_3aErrorNone &&
               iso14443_3a_error != Iso14443_3aErrorWrongCrc) {
                FURI_LOG_E(TAG, "ATS request failed");
                detect_ctx->error = Gen2PollerErrorProtocol;
                break;

            } else {
                FURI_LOG_D(TAG, "ATS request succeeded:");
                // Check against known ATS responses
                for(size_t i = 0; i < COUNT_OF(GEN2_ATS); i++) {
                    if(memcmp(
                           bit_buffer_get_data(detect_ctx->rx_buffer),
                           GEN2_ATS[i],
                           sizeof(GEN2_ATS[i])) == 0) {
                        detect_ctx->error = Gen2PollerErrorNone;
                        break;
                    }
                }
            }
        } while(false);
    } else if(iso3_event->type == Iso14443_3aPollerEventTypeError) {
        detect_ctx->error = Gen2PollerErrorTimeout;
    }
    furi_thread_flags_set(detect_ctx->thread_id, GEN2_POLLER_THREAD_FLAG_DETECTED);

    return command;
}

Gen2PollerError gen2_poller_detect(Nfc* nfc) {
    furi_assert(nfc);

    Gen2PollerDetectContext detect_ctx = {
        .poller = nfc_poller_alloc(nfc, NfcProtocolIso14443_3a),
        .tx_buffer = bit_buffer_alloc(GEN2_POLLER_MAX_BUFFER_SIZE),
        .rx_buffer = bit_buffer_alloc(GEN2_POLLER_MAX_BUFFER_SIZE),
        .thread_id = furi_thread_get_current_id(),
        .detected = false,
        .error = Gen2PollerErrorNone,
    };

    nfc_poller_start(detect_ctx.poller, gen2_poller_detect_callback, &detect_ctx);
    uint32_t flags =
        furi_thread_flags_wait(GEN2_POLLER_THREAD_FLAG_DETECTED, FuriFlagWaitAny, FuriWaitForever);
    if(flags & GEN2_POLLER_THREAD_FLAG_DETECTED) {
        furi_thread_flags_clear(GEN2_POLLER_THREAD_FLAG_DETECTED);
    }
    nfc_poller_stop(detect_ctx.poller);

    bit_buffer_free(detect_ctx.tx_buffer);
    bit_buffer_free(detect_ctx.rx_buffer);
    nfc_poller_free(detect_ctx.poller);

    return detect_ctx.error;
}

// --- Gen2 sub-type classification (CUID write probe + static-nonce detection) ---

#define GEN2_STATIC_NONCE_SAMPLES (3)

// Fallback sector-0 keys for the CUID write probe, tried after whatever card-specific keys the
// caller supplied. Blank/fresh magic cards (and blank normal cards) use FF..FF; matching
// Proxmark3 we try B then A.
static const Gen2ProbeKey gen2_cuid_default_probe_keys[] = {
    {MfClassicKeyTypeB, {.data = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}}},
    {MfClassicKeyTypeA, {.data = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}}},
};

typedef struct {
    Gen2Poller* poller;
    FuriThreadId thread_id;
    MfClassicKey key;
    MfClassicKeyType key_type;
    bool cuid_writable;
    MfClassicNt nt;
    bool nt_valid;
} Gen2DetectContext;

static NfcCommand gen2_poller_cuid_probe_callback(NfcGenericEvent event, void* context) {
    furi_assert(context);
    furi_assert(event.event_data);
    furi_assert(event.instance);

    Gen2DetectContext* ctx = context;
    Gen2Poller* instance = ctx->poller;
    Iso14443_3aPollerEvent* iso3_event = event.event_data;
    instance->iso3_poller = event.instance;
    instance->auth_state = Gen2AuthStateIdle;

    if(iso3_event->type == Iso14443_3aPollerEventTypeReady) {
        Gen2PollerError error = gen2_poller_auth(instance, 0, &ctx->key, ctx->key_type, NULL);
        if(error == Gen2PollerErrorNone) {
            // The probe sends only the first write phase and reads the ACK/NAK.
            // We never send the data phase: returning Stop below drops the field,
            // so block 0 cannot be written whether the card ACKed or NAKed.
            Gen2PollerError probe_error =
                gen2_poller_probe_block0_writable(instance, &ctx->cuid_writable);
            if(probe_error != Gen2PollerErrorNone) {
                FURI_LOG_D(TAG, "Block 0 write probe did not complete: %d", probe_error);
            }
        }
    }

    furi_thread_flags_set(ctx->thread_id, GEN2_POLLER_THREAD_FLAG_DETECTED);
    return NfcCommandStop;
}

static NfcCommand gen2_poller_nt_probe_callback(NfcGenericEvent event, void* context) {
    furi_assert(context);
    furi_assert(event.event_data);
    furi_assert(event.instance);

    Gen2DetectContext* ctx = context;
    Gen2Poller* instance = ctx->poller;
    Iso14443_3aPollerEvent* iso3_event = event.event_data;
    instance->iso3_poller = event.instance;
    ctx->nt_valid = false;

    if(iso3_event->type == Iso14443_3aPollerEventTypeReady) {
        // Plain auth step 1 only: read the tag nonce, never complete the handshake.
        // No key needed.
        Gen2PollerError error = gen2_poller_get_nt(instance, 0, MfClassicKeyTypeA, &ctx->nt);
        ctx->nt_valid = (error == Gen2PollerErrorNone);
    }

    furi_thread_flags_set(ctx->thread_id, GEN2_POLLER_THREAD_FLAG_DETECTED);
    return NfcCommandStop;
}

// Runs one detection session in its own freshly-allocated Gen2Poller, so each call
// starts from a fresh RF field (the reset static-nonce detection relies on). A fresh
// poller per session is mandatory, not just convenient: an NfcPoller can be started
// only once. Stopping a session resets the shared Nfc config_state to Idle, and only
// nfc_poller_alloc (via iso14443_3a_poller_alloc -> nfc_config) sets it back to Done,
// so restarting the same poller would trip nfc_start's config_state check.
static void
    gen2_poller_run_detect_session(Nfc* nfc, NfcGenericCallback callback, Gen2DetectContext* ctx) {
    ctx->poller = gen2_poller_alloc_internal(nfc, false);
    ctx->thread_id = furi_thread_get_current_id();
    nfc_poller_start(ctx->poller->poller, callback, ctx);
    furi_thread_flags_wait(GEN2_POLLER_THREAD_FLAG_DETECTED, FuriFlagWaitAny, FuriWaitForever);
    furi_thread_flags_clear(GEN2_POLLER_THREAD_FLAG_DETECTED);
    nfc_poller_stop(ctx->poller->poller);
    gen2_poller_free(ctx->poller);
    ctx->poller = NULL;
}

static bool gen2_poller_probe_cuid_with_key(Nfc* nfc, const Gen2ProbeKey* probe_key) {
    Gen2DetectContext ctx = {
        .key = probe_key->key,
        .key_type = probe_key->key_type,
        .cuid_writable = false,
    };
    gen2_poller_run_detect_session(nfc, gen2_poller_cuid_probe_callback, &ctx);

    return ctx.cuid_writable;
}

static bool gen2_probe_key_already_tried(
    const Gen2ProbeKey* tried_keys,
    size_t tried_key_count,
    const Gen2ProbeKey* probe_key) {
    for(size_t i = 0; i < tried_key_count; i++) {
        if(tried_keys[i].key_type == probe_key->key_type &&
           memcmp(tried_keys[i].key.data, probe_key->key.data, sizeof(MfClassicKey)) == 0) {
            return true;
        }
    }

    return false;
}

// Card-specific keys go first: they are this card's own sector-0 keys, so they are likelier to
// authenticate than FF..FF. The auth gates gen2_poller_probe_block0_writable, so on a card with a
// personalised sector 0 they are the only keys that reach the write probe at all. Every key that
// doesn't confirm CUID costs one more RF session, which is also why a default that the caller
// already handed us is not sent twice: plenty of saved cards keep a default sector 0.
static bool
    gen2_poller_probe_cuid(Nfc* nfc, const Gen2ProbeKey* extra_keys, size_t extra_key_count) {
    for(size_t i = 0; i < extra_key_count; i++) {
        if(gen2_poller_probe_cuid_with_key(nfc, &extra_keys[i])) return true;
    }
    for(size_t i = 0; i < COUNT_OF(gen2_cuid_default_probe_keys); i++) {
        const Gen2ProbeKey* default_key = &gen2_cuid_default_probe_keys[i];
        if(gen2_probe_key_already_tried(extra_keys, extra_key_count, default_key)) continue;
        if(gen2_poller_probe_cuid_with_key(nfc, default_key)) return true;
    }

    return false;
}

static bool gen2_poller_probe_static_nonce(Nfc* nfc) {
    MfClassicNt nonces[GEN2_STATIC_NONCE_SAMPLES];
    size_t valid = 0;

    for(size_t i = 0; i < GEN2_STATIC_NONCE_SAMPLES; i++) {
        Gen2DetectContext ctx = {
            .nt_valid = false,
        };
        gen2_poller_run_detect_session(nfc, gen2_poller_nt_probe_callback, &ctx);
        if(ctx.nt_valid) {
            nonces[valid++] = ctx.nt;
        }
    }

    // Need at least two readings to decide. A 32-bit random/PRNG nonce repeating
    // across fresh activations is effectively impossible, so any repeat means the
    // card emits a static nonce.
    if(valid < 2) {
        // Inconclusive (card removed / unstable RF): report not-static, but log it
        // so a missed static-nonce classification can be diagnosed.
        FURI_LOG_D(
            TAG,
            "Static-nonce check inconclusive: %u/%u valid samples",
            (unsigned)valid,
            GEN2_STATIC_NONCE_SAMPLES);
        return false;
    }
    for(size_t i = 0; i < valid; i++) {
        for(size_t j = i + 1; j < valid; j++) {
            if(memcmp(nonces[i].data, nonces[j].data, sizeof(MfClassicNt)) == 0) {
                return true;
            }
        }
    }
    return false;
}

Gen2PollerError gen2_poller_detect_type(
    Nfc* nfc,
    const Gen2ProbeKey* extra_keys,
    size_t extra_key_count,
    Gen2Type* type) {
    furi_assert(nfc);
    furi_assert(type);
    furi_assert(extra_keys != NULL || extra_key_count == 0);

    *type = Gen2TypeUnknown;

    // 1. Known-ATS fingerprint: cheap, no auth, identifies a recognisable subset.
    if(gen2_poller_detect(nfc) == Gen2PollerErrorNone) {
        *type = Gen2TypeAts;
        return Gen2PollerErrorNone;
    }

    // 2. Behavioural CUID confirmation, then static-nonce classification. Each probe
    // runs in its own poller session (allocated per session in run_detect_session).
    if(gen2_poller_probe_cuid(nfc, extra_keys, extra_key_count)) {
        *type = gen2_poller_probe_static_nonce(nfc) ? Gen2TypeCuidStaticNonce : Gen2TypeCuid;
    }

    return (*type != Gen2TypeUnknown) ? Gen2PollerErrorNone : Gen2PollerErrorNotPresent;
}

const char* gen2_type_get_detail(Gen2Type type) {
    switch(type) {
    case Gen2TypeCuid:
        return "CUID";
    case Gen2TypeCuidStaticNonce:
        return "CUID. Static nonce";
    case Gen2TypeAts:
        return "CUID. ATS";
    case Gen2TypeUnknown:
    default:
        return NULL;
    }
}

NfcCommand gen2_poller_idle_handler(Gen2Poller* instance) {
    furi_assert(instance);

    NfcCommand command = NfcCommandContinue;

    instance->mode_ctx.write_ctx.current_block = 0;
    instance->mode_ctx.write_ctx.card_lost = false;
    instance->mode_ctx.write_ctx.card_changed = false;
    instance->mode_ctx.write_ctx.failed_block_count = 0;
    memset(
        instance->mode_ctx.write_ctx.failed_block_bitmap,
        0,
        sizeof(instance->mode_ctx.write_ctx.failed_block_bitmap));
    instance->gen2_event.type = Gen2PollerEventTypeDetected;
    command = instance->callback(instance->gen2_event, instance->context);
    instance->state = Gen2PollerStateRequestMode;

    return command;
}

NfcCommand gen2_poller_request_mode_handler(Gen2Poller* instance) {
    furi_assert(instance);

    NfcCommand command = NfcCommandContinue;

    instance->gen2_event.type = Gen2PollerEventTypeRequestMode;
    command = instance->callback(instance->gen2_event, instance->context);
    instance->mode = instance->gen2_event_data.poller_mode.mode;
    if(instance->mode == Gen2PollerModeWipe || instance->mode == Gen2PollerModeWriteUid) {
        instance->state = Gen2PollerStateWriteTargetDataRequest;
    } else {
        instance->state = Gen2PollerStateWriteSourceDataRequest;
    }

    return command;
}

NfcCommand gen2_poller_write_source_data_request_handler(Gen2Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->gen2_event.type = Gen2PollerEventTypeRequestDataToWrite;
    command = instance->callback(instance->gen2_event, instance->context);
    memcpy(
        instance->mode_ctx.write_ctx.mfc_data_source,
        instance->gen2_event_data.data_to_write.mfc_data,
        sizeof(MfClassicData));
    instance->state = Gen2PollerStateWriteTargetDataRequest;

    return command;
}

NfcCommand gen2_poller_write_target_data_request_handler(Gen2Poller* instance) {
    NfcCommand command = NfcCommandContinue;

    instance->gen2_event.type = Gen2PollerEventTypeRequestTargetData;
    command = instance->callback(instance->gen2_event, instance->context);
    memcpy(
        instance->mode_ctx.write_ctx.mfc_data_target,
        instance->gen2_event_data.target_data.mfc_data,
        sizeof(MfClassicData));
    if(instance->mode == Gen2PollerModeWipe) {
        instance->state = Gen2PollerStateWipe;
    } else if(instance->mode == Gen2PollerModeWriteUid) {
        instance->state = Gen2PollerStateWriteUid;
    } else {
        instance->state = Gen2PollerStateWrite;
    }

    return command;
}

static Gen2PollerError gen2_poller_write_block_handler(
    Gen2Poller* instance,
    uint16_t block_num,
    const MfClassicBlock* block,
    MfClassicKeyType key_type) {
    furi_assert(instance);

    Gen2PollerError error = Gen2PollerErrorNone;
    Gen2PollerWriteContext* write_ctx = &instance->mode_ctx.write_ctx;
    const MfClassicData* target = write_ctx->mfc_data_target;

    do {
        // Skip only a block we actually read that already matches. An unread block's buffer is
        // zero, which can falsely equal the default/source -- write it rather than trust it.
        if(mf_classic_is_block_read(target, block_num) &&
           memcmp(block->data, target->block[block_num].data, 16) == 0) {
            FURI_LOG_D(TAG, "Block %d is the same, skipping", block_num);
            break;
        }

        // Reauth if necessary
        if(write_ctx->need_halt_before_write) {
            const MfClassicSectorTrailer* sec_tr = mf_classic_get_sector_trailer_by_sector(
                target, mf_classic_get_sector_by_block(block_num));
            MfClassicKey auth_key = (key_type == MfClassicKeyTypeA) ? sec_tr->key_a :
                                                                      sec_tr->key_b;
            FURI_LOG_D(TAG, "Auth before writing block %d", block_num);
            error = gen2_poller_auth(instance, block_num, &auth_key, key_type, NULL);
            if(error != Gen2PollerErrorNone) {
                FURI_LOG_D(TAG, "Failed to auth to block %d for writing", block_num);
                break;
            }
        }

        // Write the block
        error = gen2_poller_write_block(instance, block_num, block);
        if(error != Gen2PollerErrorNone) {
            FURI_LOG_D(TAG, "Failed to write block %d", block_num);
            break;
        }
        write_ctx->card_changed = true;
    } while(false);
    FURI_LOG_D(TAG, "Block %d finished, halting", block_num);
    gen2_poller_halt(instance);
    return error;
}

typedef enum {
    Gen2PollerBlockWriteReady, // key_type may write the block now
    Gen2PollerBlockWriteRetry, // access bits reset; the card is halted, write on the next pass
    Gen2PollerBlockWriteBlocked, // no found key may write it, now or after a reset
} Gen2PollerBlockWrite;

// Finds the key to write block_num with. When no found key may write it, but both keys are known
// and one may rewrite the access bits, the sector trailer goes first, rewritten with the transport
// access bits FF 07 80, keys and GPB unchanged, which give key A full rights over the sector. A
// Write puts the dump's own trailer back later if the dump has one, otherwise the transport bits
// stay; a Wipe writes its default trailer anyway.
static Gen2PollerBlockWrite gen2_poller_prepare_block_write(
    Gen2Poller* instance,
    uint16_t block_num,
    MfClassicKeyType* key_type) {
    MfClassicData* target = instance->mode_ctx.write_ctx.mfc_data_target;

    if(gen2_poller_find_write_key(target, block_num, key_type)) return Gen2PollerBlockWriteReady;

    MfClassicKeyType reset_key_type;
    if(!gen2_poller_find_reset_key(target, block_num, &reset_key_type)) {
        FURI_LOG_E(TAG, "Block %d cannot be written", block_num);
        return Gen2PollerBlockWriteBlocked;
    }

    const uint8_t trailer_num = mf_classic_get_sector_trailer_num_by_block(block_num);
    MfClassicBlock trailer = target->block[trailer_num];
    memcpy(&trailer.data[6], "\xFF\x07\x80", 3);

    FURI_LOG_D(TAG, "Resetting access bits in trailer %d for block %d", trailer_num, block_num);
    if(gen2_poller_write_block_handler(instance, trailer_num, &trailer, reset_key_type) !=
       Gen2PollerErrorNone) {
        FURI_LOG_E(TAG, "Failed to reset access bits in trailer %d", trailer_num);
        return Gen2PollerBlockWriteBlocked;
    }
    // Track the card as it now is, so this block and the ones after it are judged on the new bits.
    target->block[trailer_num] = trailer;

    // The reset ended with a halt, and a halted card answers nothing but a wakeup: the block is
    // written on the next pass, after the poller activates the card again. That pass finds the
    // write key straight away, so it can't come back here.
    return gen2_poller_find_write_key(target, block_num, key_type) ? Gen2PollerBlockWriteRetry :
                                                                     Gen2PollerBlockWriteBlocked;
}

// Wiped block 0: an all-zero UID of the card's own length, then the SAK and ATQA the card reported
// at activation. They are kept rather than derived from the detected MfClassicType: a magic CUID
// card that answers 4K-only blocks gets detected as 4K (the firmware type probe auths block 254),
// but its real SAK still says 1K. Keeping them also keeps the real ATQA and the ISO14443-4 bit. A
// 4-byte UID is followed by its BCC, 0 here; a 7-byte one has none in block 0, so SAK follows it.
static MfClassicBlock gen2_poller_wiped_block_0(const Iso14443_3aData* iso3) {
    MfClassicBlock block_0 = {};
    const uint8_t sak_offset = (iso3->uid_len == 7) ? 7 : 5;

    block_0.data[sak_offset] = iso3->sak;
    block_0.data[sak_offset + 1] = iso3->atqa[0];
    block_0.data[sak_offset + 2] = iso3->atqa[1];

    return block_0;
}

static void gen2_poller_mark_block_failed(Gen2PollerWriteContext* write_ctx, uint16_t block_num) {
    furi_assert(block_num < GEN2_POLLER_MAX_BLOCKS);
    write_ctx->failed_block_bitmap[block_num >> 3] |= (1u << (block_num & 7u));
    write_ctx->failed_block_count++;
}

// The dump that drives the run: the card for a wipe, the source for a write. They can differ, a 1K
// dump written onto a card detected as 4K for one.
static const MfClassicData* gen2_poller_get_reference(const Gen2Poller* instance) {
    const Gen2PollerWriteContext* write_ctx = &instance->mode_ctx.write_ctx;
    return (instance->mode == Gen2PollerModeWipe) ? write_ctx->mfc_data_target :
                                                    write_ctx->mfc_data_source;
}

// A wipe is for every block of the card, a write only for the blocks the dump holds.
static bool gen2_poller_is_block_wanted(const Gen2Poller* instance, uint16_t block_num) {
    return instance->mode == Gen2PollerModeWipe ||
           mf_classic_is_block_read(gen2_poller_get_reference(instance), block_num);
}

// Picks the outcome once no block is left to visit. Failed means nothing landed, a dump without a
// single block included.
static void gen2_poller_finish(Gen2Poller* instance) {
    const Gen2PollerWriteContext* write_ctx = &instance->mode_ctx.write_ctx;
    const uint16_t total_blocks =
        mf_classic_get_total_block_num(gen2_poller_get_reference(instance)->type);
    uint16_t wanted_blocks = 0;
    for(uint16_t i = 0; i < total_blocks; i++) {
        if(gen2_poller_is_block_wanted(instance, i)) wanted_blocks++;
    }

    if(write_ctx->failed_block_count >= wanted_blocks) {
        instance->state = Gen2PollerStateFail;
    } else if(write_ctx->failed_block_count == 0) {
        instance->state = Gen2PollerStateSuccess;
    } else {
        instance->state = Gen2PollerStatePartial;
    }
}

NfcCommand gen2_poller_wipe_handler(Gen2Poller* instance) {
    NfcCommand command = NfcCommandContinue;
    Gen2PollerError error = Gen2PollerErrorNone;
    Gen2PollerWriteContext* write_ctx = &instance->mode_ctx.write_ctx;
    uint16_t block_num = write_ctx->current_block;
    bool block_failed = false;

    do {
        // Check whether the ACs for that block are known in target data
        if(!mf_classic_is_block_read(
               write_ctx->mfc_data_target,
               mf_classic_get_sector_trailer_num_by_block(block_num))) {
            FURI_LOG_E(TAG, "Sector trailer for block %d not present in target data", block_num);
            block_failed = true;
            break;
        }

        MfClassicKeyType key_type;
        const Gen2PollerBlockWrite prepared =
            gen2_poller_prepare_block_write(instance, block_num, &key_type);
        if(prepared == Gen2PollerBlockWriteRetry) return command; // same block, next pass
        if(prepared == Gen2PollerBlockWriteBlocked) {
            block_failed = true;
            break;
        }

        // Write the default block depending on the block type
        const Iso14443_3aData* iso3 = write_ctx->mfc_data_target->iso14443_3a_data;
        if(block_num == 0 && iso3->uid_len != 4 && iso3->uid_len != 7) {
            FURI_LOG_E(TAG, "No block 0 layout for a %u-byte UID", iso3->uid_len);
            block_failed = true;
        } else if(block_num == 0) {
            const MfClassicBlock block_0 = gen2_poller_wiped_block_0(iso3);
            error = gen2_poller_write_block_handler(instance, block_num, &block_0, key_type);
        } else if(mf_classic_is_sector_trailer(block_num)) {
            error = gen2_poller_write_block_handler(
                instance, block_num, &gen2_poller_default_sector_trailer_block, key_type);
        } else {
            error = gen2_poller_write_block_handler(
                instance, block_num, &gen2_poller_default_empty_block, key_type);
        }
        if(error != Gen2PollerErrorNone) {
            FURI_LOG_E(TAG, "Couldn't write block %d", block_num);
            block_failed = true;
        }
    } while(false);

    // Each block is visited once, so just record the ones that failed -- a partial wipe then lists
    // exactly which blocks stayed untouched (e.g. only block 0 of a genuine MFC).
    if(block_failed) gen2_poller_mark_block_failed(write_ctx, block_num);

    write_ctx->current_block++;

    uint16_t total_blocks = mf_classic_get_total_block_num(write_ctx->mfc_data_target->type);
    if(write_ctx->current_block == total_blocks) gen2_poller_finish(instance);

    return command;
}

NfcCommand gen2_poller_write_handler(Gen2Poller* instance) {
    NfcCommand command = NfcCommandContinue;
    Gen2PollerError error = Gen2PollerErrorNone;
    Gen2PollerWriteContext* write_ctx = &instance->mode_ctx.write_ctx;
    uint16_t block_num = write_ctx->current_block;
    bool block_failed = false;

    do {
        // Nothing to write here: neither written nor failed. The app counts these from the dump.
        if(!gen2_poller_is_block_wanted(instance, block_num)) break;

        // Source has data for this block but the dict attack found no key for its sector -> we
        // can't auth, so it can't be written. Count it as a failure rather than skipping silently,
        // so a clone that wrote nothing reports Fail (was masked as Success).
        if(!mf_classic_is_block_read(
               write_ctx->mfc_data_target,
               mf_classic_get_sector_trailer_num_by_block(block_num))) {
            FURI_LOG_E(TAG, "Sector trailer for block %d not present in target data", block_num);
            block_failed = true;
            break;
        }

        MfClassicKeyType key_type;
        const Gen2PollerBlockWrite prepared =
            gen2_poller_prepare_block_write(instance, block_num, &key_type);
        if(prepared == Gen2PollerBlockWriteRetry) return command; // same block, next pass
        if(prepared == Gen2PollerBlockWriteBlocked) {
            block_failed = true;
            break;
        }

        // Write the block
        error = gen2_poller_write_block_handler(
            instance, block_num, &write_ctx->mfc_data_source->block[block_num], key_type);
        if(error != Gen2PollerErrorNone) {
            FURI_LOG_E(TAG, "Couldn't write block %d", block_num);
            block_failed = true;
        }
    } while(false);

    // Each block is visited once, so just record the ones that failed -> a partial write lists
    // exactly which blocks it couldn't write (mirrors the wipe handler).
    if(block_failed) gen2_poller_mark_block_failed(write_ctx, block_num);

    write_ctx->current_block++;

    // Always evaluate the terminal condition (current_block is post-incremented, so returning
    // early on the last block would overshoot total -> the poller would spin in Write forever).
    uint16_t total_blocks = mf_classic_get_total_block_num(write_ctx->mfc_data_source->type);
    if(write_ctx->current_block == total_blocks) gen2_poller_finish(instance);

    return command;
}

// The card is gone: every block not visited yet counts as failed, and what did land is reported.
static void gen2_poller_finish_card_lost(Gen2Poller* instance) {
    Gen2PollerWriteContext* write_ctx = &instance->mode_ctx.write_ctx;
    const uint16_t total_blocks =
        mf_classic_get_total_block_num(gen2_poller_get_reference(instance)->type);

    FURI_LOG_E(TAG, "Card removed before block %u", write_ctx->current_block);
    for(; write_ctx->current_block < total_blocks; write_ctx->current_block++) {
        if(gen2_poller_is_block_wanted(instance, write_ctx->current_block)) {
            gen2_poller_mark_block_failed(write_ctx, write_ctx->current_block);
        }
    }
    write_ctx->card_lost = true;
    gen2_poller_finish(instance);
}

NfcCommand gen2_poller_success_handler(Gen2Poller* instance);
NfcCommand gen2_poller_fail_handler(Gen2Poller* instance);

// UID only, in one session, like the other families. The dict attack supplied the keys and access
// bits; block 0 itself is read here, from the card in the field, so nothing stale is written back.
// That card must have a UID of the new UID's length, or the patch would land on its SAK and ATQA.
NfcCommand gen2_poller_write_uid_handler(Gen2Poller* instance) {
    furi_check(instance->new_uid_len == 4 || instance->new_uid_len == 7);

    const MfClassicData* target = instance->mode_ctx.write_ctx.mfc_data_target;
    const Iso14443_3aData* card = nfc_poller_get_data(instance->poller);
    MfClassicBlock block_0 = {};
    MfClassicBlock written = {};
    bool success = false;

    do {
        if(card->uid_len != instance->new_uid_len) {
            FURI_LOG_E(
                TAG, "Card has a %u-byte UID, not %u", card->uid_len, instance->new_uid_len);
            break;
        }

        MfClassicKeyType key_type;
        if(!gen2_poller_find_write_key(target, 0, &key_type)) {
            FURI_LOG_E(TAG, "No found key may write block 0");
            break;
        }
        const MfClassicSectorTrailer* sec_tr = mf_classic_get_sector_trailer_by_sector(target, 0);
        MfClassicKey key = (key_type == MfClassicKeyTypeA) ? sec_tr->key_a : sec_tr->key_b;

        if(gen2_poller_auth(instance, 0, &key, key_type, NULL) != Gen2PollerErrorNone) {
            FURI_LOG_E(TAG, "Auth to block 0 failed");
            break;
        }
        // A key that may write a data block may also read it, whatever its access bits.
        if(gen2_poller_read_block(instance, 0, &block_0) != Gen2PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to read block 0");
            break;
        }

        nfc_magic_uid_patch_mf_classic_block_0(
            block_0.data, instance->new_uid, instance->new_uid_len);
        if(gen2_poller_write_block(instance, 0, &block_0) != Gen2PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to write block 0");
            break;
        }

        // Some cards ACK a block 0 write and keep the old block, so only the read-back counts.
        if(gen2_poller_read_block(instance, 0, &written) != Gen2PollerErrorNone) {
            FURI_LOG_E(TAG, "Failed to read block 0 back");
            break;
        }
        success = (memcmp(block_0.data, written.data, sizeof(MfClassicBlock)) == 0);
        if(!success) FURI_LOG_E(TAG, "Block 0 read back differs from the one written");
    } while(false);

    gen2_poller_halt(instance);
    instance->state = success ? Gen2PollerStateSuccess : Gen2PollerStateFail;

    // Report in this pass: the next one waits for the card to activate again, and a firmware that
    // still takes 0x88 at the start of a cascade level for a cascade tag never activates a card
    // whose new UID has it there.
    return success ? gen2_poller_success_handler(instance) : gen2_poller_fail_handler(instance);
}

NfcCommand gen2_poller_success_handler(Gen2Poller* instance) {
    furi_assert(instance);

    NfcCommand command = NfcCommandContinue;

    instance->gen2_event.type = Gen2PollerEventTypeSuccess;
    command = instance->callback(instance->gen2_event, instance->context);
    instance->state = Gen2PollerStateIdle;

    return command;
}

NfcCommand gen2_poller_partial_handler(Gen2Poller* instance) {
    furi_assert(instance);

    NfcCommand command = NfcCommandContinue;
    Gen2PollerWriteContext* write_ctx = &instance->mode_ctx.write_ctx;

    instance->gen2_event.type = Gen2PollerEventTypePartial;
    instance->gen2_event_data.partial.blocks_total =
        mf_classic_get_total_block_num(gen2_poller_get_reference(instance)->type);
    instance->gen2_event_data.partial.failed_count = write_ctx->failed_block_count;
    instance->gen2_event_data.partial.card_lost = write_ctx->card_lost;
    memcpy(
        instance->gen2_event_data.partial.failed_bitmap,
        write_ctx->failed_block_bitmap,
        sizeof(instance->gen2_event_data.partial.failed_bitmap));
    command = instance->callback(instance->gen2_event, instance->context);
    instance->state = Gen2PollerStateIdle;

    return command;
}

NfcCommand gen2_poller_fail_handler(Gen2Poller* instance) {
    furi_assert(instance);

    NfcCommand command = NfcCommandContinue;

    instance->gen2_event.type = Gen2PollerEventTypeFail;
    instance->gen2_event_data.fail.card_lost = instance->mode_ctx.write_ctx.card_lost;
    instance->gen2_event_data.fail.card_changed = instance->mode_ctx.write_ctx.card_changed;
    command = instance->callback(instance->gen2_event, instance->context);
    instance->state = Gen2PollerStateIdle;

    return command;
}

static const Gen2PollerStateHandler gen2_poller_state_handlers[Gen2PollerStateNum] = {
    [Gen2PollerStateIdle] = gen2_poller_idle_handler,
    [Gen2PollerStateRequestMode] = gen2_poller_request_mode_handler,
    [Gen2PollerStateWipe] = gen2_poller_wipe_handler,
    [Gen2PollerStateWriteSourceDataRequest] = gen2_poller_write_source_data_request_handler,
    [Gen2PollerStateWriteTargetDataRequest] = gen2_poller_write_target_data_request_handler,
    [Gen2PollerStateWrite] = gen2_poller_write_handler,
    [Gen2PollerStateWriteUid] = gen2_poller_write_uid_handler,
    [Gen2PollerStateSuccess] = gen2_poller_success_handler,
    [Gen2PollerStatePartial] = gen2_poller_partial_handler,
    [Gen2PollerStateFail] = gen2_poller_fail_handler,
};

// Every block ends with a halt, so the next one needs the card to activate again. Without this a
// card removed mid-run left the state machine waiting for a Ready that never came.
static NfcCommand gen2_poller_activation_error(Gen2Poller* instance) {
    switch(instance->state) {
    case Gen2PollerStateWipe:
    case Gen2PollerStateWrite:
        if(++instance->activation_errors < GEN2_POLLER_MAX_ACTIVATION_ERRORS) break;
        gen2_poller_finish_card_lost(instance);
        return gen2_poller_state_handlers[instance->state](instance);
    case Gen2PollerStateSuccess:
    case Gen2PollerStatePartial:
    case Gen2PollerStateFail:
        // Only the report is left, and that needs no card.
        return gen2_poller_state_handlers[instance->state](instance);
    default:
        // Idle waits for the first card for as long as it takes. The states between it and the
        // first block run on the activation that found the card.
        break;
    }

    return NfcCommandContinue;
}

NfcCommand gen2_poller_callback(NfcGenericEvent event, void* context) {
    furi_assert(context);
    furi_assert(event.protocol == NfcProtocolIso14443_3a);
    furi_assert(event.event_data);
    furi_assert(event.instance);

    NfcCommand command = NfcCommandContinue;
    Gen2Poller* instance = context;
    instance->iso3_poller = event.instance;
    Iso14443_3aPollerEvent* iso3_event = event.event_data;

    if(iso3_event->type == Iso14443_3aPollerEventTypeReady) {
        instance->activation_errors = 0;
        command = gen2_poller_state_handlers[instance->state](instance);
    } else if(iso3_event->type == Iso14443_3aPollerEventTypeError) {
        command = gen2_poller_activation_error(instance);
    }

    return command;
}

void gen2_poller_start(Gen2Poller* instance, Gen2PollerCallback callback, void* context) {
    furi_assert(instance);
    furi_assert(callback);

    instance->callback = callback;
    instance->context = context;

    nfc_poller_start(instance->poller, gen2_poller_callback, instance);
    return;
}

void gen2_poller_stop(Gen2Poller* instance) {
    furi_assert(instance);

    FURI_LOG_D(TAG, "Stopping Gen2 poller");
    nfc_poller_stop(instance->poller);
    return;
}

void gen2_poller_set_new_uid(Gen2Poller* instance, const uint8_t* uid, uint8_t uid_len) {
    furi_assert(instance);
    furi_assert(uid);
    furi_check(uid_len == 4 || uid_len == 7);

    memcpy(instance->new_uid, uid, uid_len);
    instance->new_uid_len = uid_len;
}

Gen2PollerUidWriteStatus
    gen2_poller_check_uid_write(const MfClassicData* target_data, uint8_t uid_len) {
    furi_assert(target_data);

    // No card seen yet (Skip before one was found): nothing was read, so nothing is wrong yet.
    const uint8_t card_uid_len = target_data->iso14443_3a_data->uid_len;
    if(card_uid_len == 0) return Gen2PollerUidWriteNotRead;
    // The new UID's length comes from the scan. A card of the other length, swapped in since,
    // keeps SAK and ATQA where the patch would put UID bytes or a BCC.
    if(card_uid_len != uid_len) return Gen2PollerUidWriteWrongCard;

    // The trailer holds the access bits that decide the write key. The write reads block 0 itself.
    if(!mf_classic_is_block_read(target_data, mf_classic_get_sector_trailer_num_by_block(0))) {
        return Gen2PollerUidWriteNotRead;
    }

    MfClassicKeyType key_type;
    if(!gen2_poller_find_write_key(target_data, 0, &key_type)) {
        return Gen2PollerUidWriteLocked;
    }

    return Gen2PollerUidWriteReady;
}

Gen2PollerWriteProblems gen2_poller_check_target_problems(NfcDevice* target_dev) {
    furi_assert(target_dev);

    Gen2PollerWriteProblems problems = {0};
    const MfClassicData* mfc_data = nfc_device_get_data(target_dev, NfcProtocolMfClassic);

    if(mfc_data) {
        uint16_t total_block_num = mf_classic_get_total_block_num(mfc_data->type);
        for(uint16_t i = 0; i < total_block_num; i++) {
            if(mf_classic_is_sector_trailer(i)) {
                problems.all_problems |=
                    gen2_poller_can_write_sector_trailer(mfc_data, i).all_problems;
            } else {
                problems.all_problems |=
                    gen2_poller_can_write_data_block(mfc_data, i).all_problems;
            }
        }
    } else {
        problems.no_data = true;
    }

    return problems;
}

Gen2PollerWriteProblems gen2_poller_check_source_problems(NfcDevice* source_dev) {
    furi_assert(source_dev);

    Gen2PollerWriteProblems problems = {0};
    const MfClassicData* mfc_data = nfc_device_get_data(source_dev, NfcProtocolMfClassic);

    if(mfc_data) {
        uint16_t total_block_num = mf_classic_get_total_block_num(mfc_data->type);
        for(uint16_t i = 0; i < total_block_num; i++) {
            if(!mf_classic_is_block_read(mfc_data, i)) {
                problems.missing_source_data = true;
            }
        }
    }

    return problems;
}
