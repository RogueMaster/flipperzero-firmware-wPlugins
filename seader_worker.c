#include "seader_worker_i.h"
#include "seader_hf_read_plan.h"
#include "hf_read_lifecycle.h"
#include "hf_bridge_policy.h"
#include "worker_loop_policy.h"
#include "trace_log.h"
#include "resource_instrumentation.h"

#include <flipper_format/flipper_format.h>
#include <lib/bit_lib/bit_lib.h>

#define TAG "SeaderWorker"

#define APDU_HEADER_LEN                   5
#define ASN1_PREFIX                       6
#define SEADER_HF_CONVERSATION_TIMEOUT_MS 3000U
#define SEADER_WORKER_STACK_SIZE          4096U
// #define ASN1_DEBUG      true

#define RFAL_PICOPASS_TXRX_FLAGS                                                    \
    (FURI_HAL_NFC_LL_TXRX_FLAGS_CRC_TX_MANUAL | FURI_HAL_NFC_LL_TXRX_FLAGS_AGC_ON | \
     FURI_HAL_NFC_LL_TXRX_FLAGS_PAR_RX_REMV | FURI_HAL_NFC_LL_TXRX_FLAGS_CRC_RX_KEEP)

// Forward declaration
void seader_send_card_detected(SeaderUartBridge* seader_uart, CardDetails_t* cardDetails);
void seader_worker_reading(Seader* seader);

static void seader_worker_release_hf_session(Seader* seader) {
    if(!seader) {
        return;
    }

    seader_hf_plugin_release(seader);
}

static void seader_worker_fail_hf_startup(Seader* seader, const char* detail) {
    if(!seader || !seader->worker) {
        return;
    }

    SeaderWorker* seader_worker = seader->worker;
    seader_hf_plugin_release(seader);
    seader->hf_read_state = SeaderHfReadStateTerminalFail;
    seader->hf_read_failure_reason = SeaderHfReadFailureReasonUnavailable;
    seader->hf_read_last_progress_tick = 0U;
    seader->hf_session_state = SeaderHfSessionStateUnloaded;
    if(seader->mode_runtime == SeaderModeRuntimeHF) {
        seader->mode_runtime = SeaderModeRuntimeNone;
    }
    strlcpy(
        seader->read_error,
        detail ? detail : seader_hf_read_failure_reason_text(seader->hf_read_failure_reason),
        sizeof(seader->read_error));
    seader_sam_force_idle_for_recovery(seader);
    seader_worker->stage = SeaderPollerEventTypeFail;
    if(seader_worker->callback) {
        seader_worker->callback(SeaderWorkerEventFail, seader_worker->context);
    }
}

typedef struct {
    volatile bool done;
    volatile bool detected;
} SeaderPicopassDetectContext;

static void seader_worker_reset_apdu_slots(SeaderWorker* seader_worker) {
    furi_assert(seader_worker);
    memset(seader_worker->apdu_slot_in_use, 0, sizeof(seader_worker->apdu_slot_in_use));
    memset(seader_worker->apdu_slots, 0, sizeof(seader_worker->apdu_slots));
}

static bool seader_worker_claim_apdu_slot(SeaderWorker* seader_worker, uint8_t* slot_index) {
    furi_assert(seader_worker);
    furi_assert(slot_index);

    for(uint8_t i = 0; i < SEADER_WORKER_APDU_SLOT_COUNT; i++) {
        if(!seader_worker->apdu_slot_in_use[i]) {
            seader_worker->apdu_slot_in_use[i] = true;
            *slot_index = i;
            return true;
        }
    }

    return false;
}

static void seader_worker_release_apdu_slot(SeaderWorker* seader_worker, uint8_t slot_index) {
    furi_assert(seader_worker);
    furi_assert(slot_index < SEADER_WORKER_APDU_SLOT_COUNT);

    seader_worker->apdu_slot_in_use[slot_index] = false;
    seader_worker->apdu_slots[slot_index].len = 0U;
}

static bool
    seader_worker_dequeue_apdu(SeaderWorker* seader_worker, uint8_t* slot_index, FuriWait timeout) {
    furi_assert(seader_worker);
    furi_assert(slot_index);
    return furi_message_queue_get(seader_worker->messages, slot_index, timeout) == FuriStatusOk;
}

static void seader_worker_fail_protocol(Seader* seader, const char* detail) {
    if(!seader || !seader->worker) {
        return;
    }

    SEADER_LOG_W(TAG, "%s", detail ? detail : "HF protocol failure");
    seader->hf_read_state = SeaderHfReadStateTerminalFail;
    seader->hf_read_failure_reason = SeaderHfReadFailureReasonProtocolError;
    strlcpy(
        seader->read_error,
        seader_hf_read_failure_reason_text(SeaderHfReadFailureReasonProtocolError),
        sizeof(seader->read_error));
    seader_sam_force_idle_for_recovery(seader);
    seader->worker->stage = SeaderPollerEventTypeFail;
    view_dispatcher_send_custom_event(seader->view_dispatcher, SeaderCustomEventWorkerExit);
}

static void seader_worker_clear_active_card(Seader* seader, const char* reason) {
    if(!seader) {
        return;
    }

    if(seader_sam_has_active_card(seader)) {
        SEADER_LOG_I(TAG, "Clear active SAM card (%s)", reason ? reason : "worker");
        seader_send_no_card_detected(seader);
    }
}

static NfcCommand
    seader_worker_picopass_detect_callback(PicopassPollerEvent event, void* context) {
    SeaderPicopassDetectContext* detect_context = context;

    if(event.type == PicopassPollerEventTypeCardDetected ||
       event.type == PicopassPollerEventTypeSuccess) {
        detect_context->detected = true;
        detect_context->done = true;
        return NfcCommandStop;
    } else if(event.type == PicopassPollerEventTypeFail) {
        detect_context->done = true;
        return NfcCommandStop;
    }

    return NfcCommandContinue;
}

static bool seader_worker_detect_picopass(Nfc* nfc) {
    bool detected = false;
    PicopassPoller* poller = picopass_poller_alloc(nfc);
    SeaderPicopassDetectContext detect_context = {0};

    if(!poller) {
        SEADER_LOG_W(TAG, "Failed to allocate Picopass detect poller");
        return false;
    }

    picopass_poller_start(poller, seader_worker_picopass_detect_callback, &detect_context);

    for(uint8_t i = 0; i < 10 && !detect_context.done; i++) {
        furi_delay_ms(10);
    }

    picopass_poller_stop(poller);
    detected = detect_context.detected;
    picopass_poller_free(poller);

    return detected;
}

static void seader_worker_add_detected_type(
    SeaderCredentialType* detected_types,
    size_t* detected_type_count,
    SeaderCredentialType type) {
    for(size_t i = 0; i < *detected_type_count; i++) {
        if(detected_types[i] == type) {
            return;
        }
    }

    if(*detected_type_count < SEADER_MAX_DETECTED_CARD_TYPES) {
        detected_types[*detected_type_count] = type;
        (*detected_type_count)++;
    }
}

static size_t __attribute__((unused)) seader_worker_detect_supported_types(
    Seader* seader,
    SeaderCredentialType* detected_types,
    size_t detected_capacity) {
    UNUSED(detected_capacity);
    size_t detected_type_count = 0;
    NfcPoller* poller_detect = nfc_poller_alloc(seader->nfc, NfcProtocolIso14443_4a);
    if(nfc_poller_detect(poller_detect)) {
        seader_worker_add_detected_type(
            detected_types, &detected_type_count, SeaderCredentialType14A);
    }
    nfc_poller_free(poller_detect);

    poller_detect = nfc_poller_alloc(seader->nfc, NfcProtocolMfClassic);
    if(nfc_poller_detect(poller_detect)) {
        seader_worker_add_detected_type(
            detected_types, &detected_type_count, SeaderCredentialTypeMifareClassic);
    }
    nfc_poller_free(poller_detect);

    if(seader_worker_detect_picopass(seader->nfc)) {
        seader_worker_add_detected_type(
            detected_types, &detected_type_count, SeaderCredentialTypePicopass);
    }

    return detected_type_count;
}

/***************************** Seader Worker API *******************************/

SeaderWorker* seader_worker_alloc() {
    SeaderWorker* seader_worker = calloc(1, sizeof(SeaderWorker));
    if(!seader_worker) {
        return NULL;
    }

    // Worker thread attributes
    seader_worker->thread = furi_thread_alloc_ex(
        "SeaderWorker", SEADER_WORKER_STACK_SIZE, seader_worker_task, seader_worker);
    seader_worker->messages =
        furi_message_queue_alloc(SEADER_WORKER_APDU_SLOT_COUNT, sizeof(uint8_t));

    if(!seader_worker->thread || !seader_worker->messages) {
        if(seader_worker->thread) {
            furi_thread_free(seader_worker->thread);
        }
        if(seader_worker->messages) {
            furi_message_queue_free(seader_worker->messages);
        }
        free(seader_worker);
        return NULL;
    }

    seader_worker->callback = NULL;
    seader_worker->context = NULL;
    seader_worker->storage = furi_record_open(RECORD_STORAGE);
    seader_worker_reset_apdu_slots(seader_worker);

    seader_worker_change_state(seader_worker, SeaderWorkerStateReady);

    return seader_worker;
}

void seader_worker_free(SeaderWorker* seader_worker) {
    furi_assert(seader_worker);

    furi_thread_free(seader_worker->thread);
    furi_message_queue_free(seader_worker->messages);

    furi_record_close(RECORD_STORAGE);

    free(seader_worker);
}

SeaderWorkerState seader_worker_get_state(SeaderWorker* seader_worker) {
    return seader_worker->state;
}

void seader_worker_start(
    SeaderWorker* seader_worker,
    SeaderWorkerState state,
    SeaderUartBridge* uart,
    SeaderWorkerCallback callback,
    void* context) {
    furi_assert(seader_worker);
    furi_assert(uart);

    if(furi_thread_get_state(seader_worker->thread) != FuriThreadStateStopped) {
        seader_worker_stop(seader_worker);
    }

    /* Worker startup owns queue/stage reset. Scene code must not pre-reset the live
       poller session because the worker is the runtime owner for those objects. */
    seader_worker_reset_poller_session(seader_worker);
    seader_worker->callback = callback;
    seader_worker->context = context;
    seader_worker->uart = uart;
    seader_worker->state = state;
    furi_thread_start(seader_worker->thread);
}

void seader_worker_stop(SeaderWorker* seader_worker) {
    furi_assert(seader_worker);
    if(furi_thread_get_state(seader_worker->thread) == FuriThreadStateStopped) {
        return;
    }

    seader_worker->state = SeaderWorkerStateStop;
    furi_thread_join(seader_worker->thread);
}

void seader_worker_join(SeaderWorker* seader_worker) {
    furi_assert(seader_worker);
    if(furi_thread_get_state(seader_worker->thread) == FuriThreadStateStopped) {
        return;
    }

    furi_thread_join(seader_worker->thread);
}

void seader_worker_change_state(SeaderWorker* seader_worker, SeaderWorkerState state) {
    seader_worker->state = state;
}

void seader_worker_cancel_poller_session(SeaderWorker* seader_worker) {
    furi_assert(seader_worker);
    SEADER_LOG_D(
        TAG,
        "Cancel poller session stage=%d queued=%ld",
        seader_worker->stage,
        furi_message_queue_get_count(seader_worker->messages));
    seader_trace(
        TAG,
        "cancel stage=%d queued=%ld",
        seader_worker->stage,
        furi_message_queue_get_count(seader_worker->messages));
    seader_worker->stage = SeaderPollerEventTypeComplete;
}

void seader_worker_reset_poller_session(SeaderWorker* seader_worker) {
    furi_assert(seader_worker);
    SEADER_LOG_D(
        TAG,
        "Reset poller session stage=%d queued=%ld",
        seader_worker->stage,
        furi_message_queue_get_count(seader_worker->messages));
    seader_trace(
        TAG,
        "reset stage=%d queued=%ld",
        seader_worker->stage,
        furi_message_queue_get_count(seader_worker->messages));

    furi_message_queue_reset(seader_worker->messages);
    seader_worker_reset_apdu_slots(seader_worker);
    seader_worker->stage = SeaderPollerEventTypeCardDetect;
}

/***************************** Seader Worker Thread *******************************/

bool seader_process_success_response(Seader* seader, uint8_t* apdu, size_t len) {
    SeaderWorker* seader_worker = seader->worker;

    if(seader_process_success_response_i(seader, apdu, len, false, NULL)) {
        // no-op, message was processed
    } else {
        const uint32_t space = furi_message_queue_get_space(seader_worker->messages);
        const SeaderHfBridgeApduDecision apdu_decision = seader_hf_bridge_apdu_decision(
            seader_worker->state == SeaderWorkerStateVirtualCredential,
            seader_worker->stage == SeaderPollerEventTypeConversation,
            len,
            SEADER_POLLER_MAX_BUFFER_SIZE,
            space > 0U);

        if(apdu_decision == SeaderHfBridgeApduDecisionDiscardStale) {
            SEADER_VERBOSE_I(
                TAG,
                "Discard stale SAM message outside active conversation, %d bytes, stage=%d, sam=%d",
                len,
                seader_worker->stage,
                seader->samCommand);
            seader_trace(
                TAG,
                "discard len=%d stage=%d sam=%d state=%d intent=%d",
                len,
                seader_worker->stage,
                seader->samCommand,
                seader->sam_state,
                seader->sam_intent);
            return true;
        }

        SEADER_VERBOSE_I(
            TAG,
            "Enqueue SAM message, %d bytes, stage=%d, sam=%d",
            len,
            seader_worker->stage,
            seader->samCommand);
        seader_trace(
            TAG, "enqueue len=%d stage=%d sam=%d", len, seader_worker->stage, seader->samCommand);
        if(apdu_decision == SeaderHfBridgeApduDecisionQueue) {
            uint8_t slot_index = 0U;
            if(!seader_worker_claim_apdu_slot(seader_worker, &slot_index)) {
                SEADER_LOG_W(TAG, "No free APDU slot for len=%u", (unsigned)len);
                seader_worker_fail_protocol(seader, "No free APDU slot");
                return true;
            }

            seader_worker->apdu_slots[slot_index].len = len;
            memcpy(seader_worker->apdu_slots[slot_index].buf, apdu, len);

            if(furi_message_queue_put(seader_worker->messages, &slot_index, FuriWaitForever) !=
               FuriStatusOk) {
                SEADER_LOG_W(TAG, "Failed to queue APDU slot=%u", slot_index);
                seader_worker_release_apdu_slot(seader_worker, slot_index);
                seader_worker_fail_protocol(seader, "Failed to queue SAM APDU");
            }
        } else if(len > SEADER_POLLER_MAX_BUFFER_SIZE) {
            SEADER_LOG_W(TAG, "Oversized SAM message len=%u", (unsigned)len);
            seader_worker_fail_protocol(seader, "Oversized SAM APDU");
        } else {
            SEADER_LOG_W(TAG, "No SAM APDU queue space for len=%u", (unsigned)len);
            seader_worker_fail_protocol(seader, "No SAM APDU queue space");
        }
    }
    return true;
}

bool seader_worker_process_sam_message(Seader* seader, uint8_t* apdu, uint32_t len) {
    furi_check(seader);
    SeaderWorker* seader_worker = seader->worker;
    furi_check(seader_worker);
    SeaderUartBridge* seader_uart = seader_worker->uart;
    furi_check(seader_uart);
    if(len < 2) {
        return false;
    }

    if(seader_worker->state == SeaderWorkerStateAPDURunner) {
        return seader_apdu_runner_response(seader, apdu, len);
    }

    if(seader_worker->state == SeaderWorkerStateReaderEmulation) {
        return seader_reader_sam_response(seader, apdu, len);
    }

    SEADER_VERBOSE_HEX(FuriLogLevelInfo, TAG, "APDU", apdu, len);
    seader_trace(
        TAG,
        "sam apdu len=%lu stage=%d sam=%d state=%d intent=%d sw=%02x%02x",
        len,
        seader_worker->stage,
        seader->samCommand,
        seader->sam_state,
        seader->sam_intent,
        apdu[len - 2],
        apdu[len - 1]);

    uint8_t SW1 = apdu[len - 2];
    uint8_t SW2 = apdu[len - 1];
    uint8_t GET_RESPONSE[] = {0x00, 0xc0, 0x00, 0x00, 0xff};

    switch(SW1) {
    case 0x61:
        // SEADER_LOG_I(TAG, "Request %d bytes", SW2);
        GET_RESPONSE[4] = SW2;
        seader_ccid_XfrBlock(seader_uart, GET_RESPONSE, sizeof(GET_RESPONSE));
        return true;
        break;
    case 0x90:
        if(SW2 == 0x00) {
            if(len > 2) {
                return seader_process_success_response(seader, apdu, len - 2);
            }
        }
        break;
    default:
        SEADER_LOG_W(TAG, "Unknown SW %02x%02x", SW1, SW2);
        break;
    }

    return false;
}

void seader_worker_virtual_credential(Seader* seader) {
    SeaderWorker* seader_worker = seader->worker;

    // Detect card
    seader_worker_card_detect(
        seader, 0, NULL, seader->credential->diversifier, sizeof(PicopassSerialNum), NULL, 0);

    bool running = true;
    bool processing_ok = true;
    // Max times the loop will run with no message to process
    uint8_t dead_loops = 20;

    while(running) {
        uint32_t count = furi_message_queue_get_count(seader_worker->messages);
        if(count > 0) {
            SEADER_VERBOSE_I(TAG, "Dequeue SAM message [%ld messages]", count);

            uint8_t slot_index = 0U;
            if(!seader_worker_dequeue_apdu(seader_worker, &slot_index, FuriWaitForever)) {
                SEADER_LOG_W(TAG, "furi_message_queue_get fail");
                view_dispatcher_send_custom_event(
                    seader->view_dispatcher, SeaderCustomEventWorkerExit);
                continue;
            }
            furi_assert(slot_index < SEADER_WORKER_APDU_SLOT_COUNT);
            SeaderAPDU* seaderApdu = &seader_worker->apdu_slots[slot_index];
            if(seader_process_success_response_i(
                   seader, seaderApdu->buf, seaderApdu->len, true, NULL)) {
                // no-op
            } else {
                SEADER_VERBOSE_I(TAG, "Response false");
                processing_ok = false;
            }
            seader_worker_release_apdu_slot(seader_worker, slot_index);
        } else {
            if(dead_loops > 0U) {
                dead_loops--;
            }
            running = seader_worker_virtual_credential_should_continue(
                processing_ok,
                seader_worker->state == SeaderWorkerStateVirtualCredential,
                seader_worker->stage == SeaderPollerEventTypeComplete,
                seader_worker->stage == SeaderPollerEventTypeFail,
                dead_loops);
            SEADER_VERBOSE_D(
                TAG, "Dead loops: %d -> Running: %s", dead_loops, running ? "true" : "false");
            if(running) furi_delay_ms(10); // Don't tight loop if empty
        }
        running = seader_worker_virtual_credential_should_continue(
            processing_ok,
            seader_worker->state == SeaderWorkerStateVirtualCredential,
            seader_worker->stage == SeaderPollerEventTypeComplete,
            seader_worker->stage == SeaderPollerEventTypeFail,
            dead_loops);
    }

    if(dead_loops > 0 && seader_worker->stage == SeaderPollerEventTypeComplete) {
        if(seader_worker->callback) {
            seader_worker->callback(SeaderWorkerEventSuccess, seader_worker->context);
        }
    } else if(dead_loops > 0) {
        SEADER_VERBOSE_D(TAG, "Final dead loops: %d", dead_loops);
    } else {
        view_dispatcher_send_custom_event(seader->view_dispatcher, SeaderCustomEventWorkerExit);
    }
}

#define SEADER_UHF_SAM_TIMEOUT_MS 10000U

static void seader_worker_uhf_store_result(
    Seader* seader,
    const char* label,
    const uint8_t* data,
    size_t len) {
    if(len > sizeof(seader->uhf_result_data)) len = sizeof(seader->uhf_result_data);
    memset(seader->uhf_result_data, 0, sizeof(seader->uhf_result_data));
    memcpy(seader->uhf_result_data, data, len);
    seader->uhf_result_len = len;
    strlcpy(seader->uhf_result_label, label, sizeof(seader->uhf_result_label));
}

/* UHF reads use the M100 module instead of the NFC poller. EPC and TID reads end at the
   module. A SIO read announces the tag to the SAM, which then drives the module through
   i2cCommand payloads handled on the UART thread, and ends with the PACS response. */
static void seader_worker_uhf_reading(Seader* seader) {
    SeaderWorker* seader_worker = seader->worker;
    SeaderWorkerEvent event = SeaderWorkerEventFail;
    bool finished = false;
    seader->uhf_relock_success = false;
    seader->uhf_relock_warning = seader->uhf_read_mode == SeaderUhfReadModeRelock &&
                                 seader->uhf_relock_target_len > 0U;
    if(seader->uhf_read_mode != SeaderUhfReadModeRelock) seader->uhf_relock_target_len = 0U;
    seader->read_error[0] = '\0';

    SEADER_LOG_I(TAG, "UHF reading loop started mode=%d", seader->uhf_read_mode);
    if(!seader->plugin_uhf || !seader->uhf_plugin_ctx) return;
    const uint8_t supported_families =
        (seader->snmp_probe.has_monza4qt ? SEADER_UHF_FAMILY_MONZA4QT : 0U) |
        (seader->snmp_probe.has_higgs3 ? SEADER_UHF_FAMILY_HIGGS3 : 0U);
    if((seader->uhf_read_mode == SeaderUhfReadModeSio ||
        seader->uhf_read_mode == SeaderUhfReadModeRelock) &&
       (seader->snmp_probe.stage != SeaderUhfSnmpProbeStageDone || !supported_families)) {
        strlcpy(seader->read_error, seader_label_no_uhf_config, sizeof(seader->read_error));
        if(seader_worker->callback) seader_worker->callback(event, seader_worker->context);
        return;
    }
    seader->plugin_uhf->request_stop(seader->uhf_plugin_ctx, false);
    const uint8_t scan_families = (seader->uhf_read_mode == SeaderUhfReadModeSio ||
                                   seader->uhf_read_mode == SeaderUhfReadModeRelock) ?
                                      supported_families :
                                      (seader->uhf_read_mode == SeaderUhfReadModeEpc ?
                                           SEADER_UHF_SCAN_GENERIC_EPC :
                                           SEADER_UHF_SCAN_GENERIC_TID);
    uint8_t scan_errors = 0U;
    while(seader_worker->state == SeaderWorkerStateUhfReading && !finished) {
#ifdef SEADER_USB_TEST_MODE
        if(seader->usb_test_transport_failed) {
            strlcpy(seader->read_error, "SAM USB transport failed", sizeof(seader->read_error));
            finished = true;
            break;
        }
#endif
        const SeaderUhfScanResult scan =
            seader->plugin_uhf->inventory_tag(seader->uhf_plugin_ctx, scan_families);
        if(scan != SeaderUhfScanNone) seader_trace(TAG, "uhf scan result=%u", scan);
        if(scan == SeaderUhfScanMultiple) {
            strlcpy(
                seader->read_error,
                "Multiple UHF tags\nRemove extras",
                sizeof(seader->read_error));
            finished = true;
            break;
        }
        if(scan == SeaderUhfScanError) {
            if(++scan_errors >= 3U) {
                strlcpy(seader->read_error, "UHF module error", sizeof(seader->read_error));
                finished = true;
                break;
            }
        } else {
            scan_errors = 0U;
        }
        if(scan != SeaderUhfScanOne) {
            furi_delay_ms(100);
            continue;
        }
        const SeaderUhfTagSnapshot* tag = seader->plugin_uhf->get_snapshot(seader->uhf_plugin_ctx);
        if(!tag) continue;
        if(seader->uhf_read_mode == SeaderUhfReadModeRelock && !seader_uhf_relock_target_matches(
                                                                   seader->uhf_relock_target_epc,
                                                                   seader->uhf_relock_target_len,
                                                                   tag->public_epc,
                                                                   tag->public_epc_len)) {
            strlcpy(
                seader->read_error,
                "Different UHF tag\nPresent original tag",
                sizeof(seader->read_error));
            finished = true;
            break;
        }

        if(seader->uhf_read_mode == SeaderUhfReadModeEpc) {
            seader_worker_uhf_store_result(seader, "EPC", tag->epc, tag->epc_len);
            event = SeaderWorkerEventSuccess;
            finished = true;
            break;
        }
        if(tag->public_tid_len == 0U) {
            // TID and SIO reads both start from the public TID: poll again
            furi_delay_ms(100);
            continue;
        }
        if(seader->uhf_read_mode == SeaderUhfReadModeTid) {
            seader_worker_uhf_store_result(seader, "TID", tag->public_tid, tag->public_tid_len);
            event = SeaderWorkerEventSuccess;
            finished = true;
            break;
        }

        if(!seader_sam_can_accept_card(seader)) {
            SEADER_LOG_W(TAG, "UHF read with SAM busy state=%d", seader->sam_state);
            seader_sam_force_idle_for_recovery(seader);
        }

        SeaderCredential* credential = seader->credential;
        credential->type = SeaderCredentialTypeUhf;
        size_t diversifier_len = tag->public_epc_len;
        const uint8_t* diversifier = tag->public_epc;
        if(diversifier_len > sizeof(credential->diversifier)) {
            diversifier += diversifier_len - sizeof(credential->diversifier);
            diversifier_len = sizeof(credential->diversifier);
        }
        memcpy(credential->diversifier, diversifier, diversifier_len);
        credential->diversifier_len = diversifier_len;

        const bool use_tid_csn = tag->sam_csn_len > 0U;
        seader_worker->stage = SeaderPollerEventTypeConversation;
        view_dispatcher_send_custom_event(
            seader->view_dispatcher,
            SeaderCustomEventUhfProgressBase + SeaderUhfProgressCheckingSam);
        if(!seader_send_uhf_card_detected(
               seader,
               use_tid_csn ? tag->sam_csn : tag->epc,
               use_tid_csn ? tag->sam_csn_len : tag->epc_len)) {
            strlcpy(seader->read_error, "UHF card detect failed", sizeof(seader->read_error));
            finished = true;
            break;
        }

        const uint32_t started_at = furi_get_tick();
        while(seader_worker->stage == SeaderPollerEventTypeConversation &&
              seader_worker->state == SeaderWorkerStateUhfReading) {
#ifdef SEADER_USB_TEST_MODE
            if(seader->usb_test_transport_failed) {
                strlcpy(
                    seader->read_error, "SAM USB transport failed", sizeof(seader->read_error));
                break;
            }
#endif
            if(furi_get_tick() - started_at > SEADER_UHF_SAM_TIMEOUT_MS) {
                SEADER_LOG_W(TAG, "UHF SAM conversation timeout");
                seader->hf_read_failure_reason = SeaderHfReadFailureReasonSamTimeout;
                strlcpy(
                    seader->read_error,
                    seader_hf_read_failure_reason_text(SeaderHfReadFailureReasonSamTimeout),
                    sizeof(seader->read_error));
                break;
            }

            /* SAM APDUs the UART thread did not process are queued for this thread:
               the module commands (i2cCommand) run here, on the worker's stack. */
            uint8_t slot_index = 0U;
            if(furi_message_queue_get(seader_worker->messages, &slot_index, 10) != FuriStatusOk) {
                continue;
            }
            furi_assert(slot_index < SEADER_WORKER_APDU_SLOT_COUNT);
            SeaderAPDU* queued = &seader_worker->apdu_slots[slot_index];
            const size_t queued_len = queued->len;
            const bool handled =
                seader_process_success_response_i(seader, queued->buf, queued_len, true, NULL);
            seader_worker_release_apdu_slot(seader_worker, slot_index);
            if(!handled) {
                if(seader->uhf_read_mode == SeaderUhfReadModeRelock &&
                   seader->uhf_relock_success) {
                    break;
                }
                SEADER_LOG_W(TAG, "UHF SAM message not handled len=%u", (unsigned)queued_len);
                strlcpy(seader->read_error, "Unexpected SAM message", sizeof(seader->read_error));
                break;
            }
        }

        if(seader_worker->stage == SeaderPollerEventTypeComplete) {
            event = SeaderWorkerEventSuccess;
        }
        if(seader->uhf_read_mode == SeaderUhfReadModeRelock && seader->uhf_relock_success) {
            event = SeaderWorkerEventSuccess;
        }
        if(seader->uhf_read_mode == SeaderUhfReadModeRelock && seader->uhf_relock_success) {
            seader->uhf_relock_target_len = 0U;
            seader->uhf_relock_warning = false;
        }
        SEADER_LOG_I(TAG, "UHF SIO read ended stage=%d", seader_worker->stage);
        seader_worker_clear_active_card(
            seader, event == SeaderWorkerEventSuccess ? "uhf-complete" : "uhf-abort");
        finished = true;
    }

    /* A failed scan or SAM exchange can still leave a private tag in the field. */
    if(seader->plugin_uhf->relock_pending(seader->uhf_plugin_ctx)) {
        const SeaderUhfTagSnapshot* pending =
            seader->plugin_uhf->get_snapshot(seader->uhf_plugin_ctx);
        seader->uhf_relock_warning = true;
        if(seader->uhf_relock_target_len == 0U && pending &&
           pending->public_epc_len == sizeof(seader->uhf_relock_target_epc)) {
            memcpy(seader->uhf_relock_target_epc, pending->public_epc, pending->public_epc_len);
            seader->uhf_relock_target_len = pending->public_epc_len;
        }
        strlcpy(
            seader->read_error,
            "Tag may be private\nKeep in field; Relock",
            sizeof(seader->read_error));
    }

    if(finished && seader_worker->callback) {
        seader_worker->callback(event, seader_worker->context);
    }
    SEADER_LOG_I(TAG, "UHF reading loop stopped");
}

int32_t seader_worker_task(void* context) {
    seader_resource_instrumentation_checkpoint(SeaderResourceCheckpointWorkerStart);
    SeaderWorker* seader_worker = context;
    Seader* seader = seader_worker->context;
    SeaderUartBridge* seader_uart = seader_worker->uart;

    if(seader_worker->state == SeaderWorkerStateCheckSam) {
        SEADER_VERBOSE_D(TAG, "Check for SAM");
        seader_ccid_check_for_sam(seader_uart);
    } else if(seader_worker->state == SeaderWorkerStateVirtualCredential) {
        SEADER_VERBOSE_D(TAG, "Virtual Credential");
        seader_worker_virtual_credential(seader);
    } else if(seader_worker->state == SeaderWorkerStateAPDURunner) {
        SEADER_VERBOSE_D(TAG, "APDU Runner");
        seader_apdu_runner_init(seader);
        seader_resource_instrumentation_checkpoint(SeaderResourceCheckpointWorkerStop);
        return 0;
    } else if(seader_worker->state == SeaderWorkerStateHfTeardown) {
        SEADER_VERBOSE_I(TAG, "HF teardown started");
        seader_worker_release_hf_session(seader);
        if(seader_worker->callback) {
            seader_worker->callback(SeaderWorkerEventHfTeardownComplete, seader_worker->context);
        }
    } else if(seader_worker->state == SeaderWorkerStateReading) {
        SEADER_VERBOSE_D(TAG, "Reading mode started");
        seader_worker_reading(seader);
    } else if(seader_worker->state == SeaderWorkerStateUhfReading) {
        seader_worker_uhf_reading(seader);
    } else if(seader_worker->state == SeaderWorkerStateReaderEmulation) {
        SEADER_VERBOSE_I(TAG, "USB reader emulation started");
        seader_reader_run(seader);
    }
    seader_worker_change_state(seader_worker, SeaderWorkerStateReady);

    seader_resource_instrumentation_checkpoint(SeaderResourceCheckpointWorkerStop);
    return 0;
}

void seader_worker_reading(Seader* seader) {
    SeaderWorker* seader_worker = seader->worker;
    SEADER_VERBOSE_I(TAG, "Reading loop started");

    if(!seader_hf_plugin_acquire(seader) || !seader->plugin_hf || !seader->hf_plugin_ctx) {
        SEADER_LOG_E(
            TAG,
            "HF plugin unavailable acquire=%d plugin=%p ctx=%p",
            seader->plugin_hf != NULL && seader->hf_plugin_ctx != NULL,
            (void*)seader->plugin_hf,
            seader->hf_plugin_ctx);
        seader_worker_fail_hf_startup(seader, "HF unavailable");
        return;
    }

    while(seader_worker->state == SeaderWorkerStateReading) {
        bool detected = false;
        SeaderPollerEventType result_stage = SeaderPollerEventTypeFail;
        SeaderCredentialType type_to_read = seader_hf_mode_get_selected_read_type(seader);
        SeaderHfReadPlan read_plan = {0};
        if(!seader_sam_can_accept_card(seader) || seader->hf_read_state != SeaderHfReadStateIdle) {
            SEADER_LOG_W(
                TAG,
                "Recover stale HF read state=%d sam=%d intent=%d",
                seader->hf_read_state,
                seader->sam_state,
                seader->sam_intent);
            seader_sam_force_idle_for_recovery(seader);
            seader->hf_read_state = SeaderHfReadStateIdle;
            seader->hf_read_failure_reason = SeaderHfReadFailureReasonNone;
            seader->hf_read_last_progress_tick = 0U;
        }
        SEADER_VERBOSE_D(
            TAG, "HF loop selected type=%d stage=%d", type_to_read, seader_worker->stage);

        if(type_to_read == SeaderCredentialTypeNone) {
            SeaderCredentialType detected_types[SEADER_MAX_DETECTED_CARD_TYPES] = {0};
            const size_t detected_type_count = seader->plugin_hf->detect_supported_types(
                seader->hf_plugin_ctx, detected_types, COUNT_OF(detected_types));
            SEADER_VERBOSE_I(TAG, "HF plugin detected %u type(s)", detected_type_count);
            read_plan =
                seader_hf_read_plan_build(type_to_read, detected_types, detected_type_count);
        } else {
            read_plan = seader_hf_read_plan_build(type_to_read, NULL, 0U);
        }

        if(read_plan.decision == SeaderHfReadDecisionSelectType) {
            seader_hf_mode_set_detected_types(
                seader, read_plan.detected_types, read_plan.detected_type_count);
            if(seader_worker->callback) {
                seader_worker->callback(SeaderWorkerEventSelectCardType, seader_worker->context);
            }
            break;
        } else if(read_plan.decision == SeaderHfReadDecisionStartRead) {
            SEADER_VERBOSE_I(TAG, "HF start read for type=%d", read_plan.type_to_read);
            seader->hf_read_state = SeaderHfReadStateDetecting;
            seader->hf_read_failure_reason = SeaderHfReadFailureReasonNone;
            seader->hf_read_last_progress_tick = furi_get_tick();
            detected = seader->plugin_hf->start_read_for_type(
                seader->hf_plugin_ctx, read_plan.type_to_read);
            if(detected) {
                seader->hf_session_state = SeaderHfSessionStateActive;
            }
            SEADER_VERBOSE_I(TAG, "HF start read result=%d", detected);
        }

        if(detected) {
            // Wait for conversation to finish
            while(seader_worker->stage != SeaderPollerEventTypeComplete &&
                  seader_worker->stage != SeaderPollerEventTypeFail &&
                  seader_worker->state == SeaderWorkerStateReading) {
                // The conversation is handled by the poller callback thread.
                // We just wait here for it to finish.
                furi_delay_ms(10);
            }
            result_stage = seader_worker->stage;
            /* SAM active-card state belongs to the read lifecycle, not to the success scene.
               Clear it as soon as the poller conversation reaches a terminal stage. */
            seader_worker_clear_active_card(
                seader,
                result_stage == SeaderPollerEventTypeComplete ? "read-complete" : "read-abort");

            if(result_stage == SeaderPollerEventTypeComplete) {
                // Notify UI of success
                if(seader_worker->callback) {
                    seader_worker->callback(SeaderWorkerEventSuccess, seader_worker->context);
                }
                break;
            }
        }

        if(seader_worker->state == SeaderWorkerStateReading) {
            furi_delay_ms(50);
        }
    }

    SEADER_VERBOSE_I(TAG, "Reading loop stopped");
}

void seader_worker_run_hf_conversation(Seader* seader) {
    SeaderWorker* seader_worker = seader->worker;

    furi_thread_set_current_priority(FuriThreadPriorityHighest);

    /* The NFC callback thread stays in this loop while the SAM drives the conversation.
       The worker queue is the bridge between SAM APDUs and the poller callback thread. */
    while(seader_worker->stage == SeaderPollerEventTypeConversation &&
          seader_worker->state == SeaderWorkerStateReading) {
        uint8_t slot_index = 0U;
        // Short wait for SAM message
        FuriStatus status = furi_message_queue_get(seader_worker->messages, &slot_index, 100);

        if(status == FuriStatusOk) {
            seader->hf_read_state = SeaderHfReadStateConversationActive;
            seader->hf_read_last_progress_tick = furi_get_tick();
            furi_assert(slot_index < SEADER_WORKER_APDU_SLOT_COUNT);
            SeaderAPDU* seaderApdu = &seader_worker->apdu_slots[slot_index];
            SEADER_VERBOSE_D(TAG, "Dequeue SAM message [%d bytes]", seaderApdu->len);
            if(seader_process_success_response_i(
                   seader, seaderApdu->buf, seaderApdu->len, true, NULL)) {
                // message was processed, loop again to see if SAM has more to say
            } else {
                SEADER_VERBOSE_I(TAG, "Response false, ending conversation");
                seader_worker->stage = SeaderPollerEventTypeComplete;
                view_dispatcher_send_custom_event(
                    seader->view_dispatcher, SeaderCustomEventWorkerExit);
            }
            seader_worker_release_apdu_slot(seader_worker, slot_index);
        } else if(status == FuriStatusErrorTimeout) {
            const uint32_t elapsed = furi_get_tick() - seader->hf_read_last_progress_tick;
            if(seader_hf_read_should_timeout(
                   seader->hf_read_state, elapsed, SEADER_HF_CONVERSATION_TIMEOUT_MS)) {
                SEADER_LOG_W(TAG, "HF conversation timeout after %lu ms", elapsed);
                seader->hf_read_state = SeaderHfReadStateTerminalFail;
                seader->hf_read_failure_reason = SeaderHfReadFailureReasonSamTimeout;
                strlcpy(
                    seader->read_error,
                    seader_hf_read_failure_reason_text(SeaderHfReadFailureReasonSamTimeout),
                    sizeof(seader->read_error));
                seader_sam_force_idle_for_recovery(seader);
                seader_worker->stage = SeaderPollerEventTypeFail;
                view_dispatcher_send_custom_event(
                    seader->view_dispatcher, SeaderCustomEventWorkerExit);
            }
        } else {
            SEADER_LOG_W(TAG, "furi_message_queue_get fail %d", status);
            seader->hf_read_state = SeaderHfReadStateTerminalFail;
            seader->hf_read_failure_reason = SeaderHfReadFailureReasonProtocolError;
            strlcpy(
                seader->read_error,
                seader_hf_read_failure_reason_text(SeaderHfReadFailureReasonProtocolError),
                sizeof(seader->read_error));
            seader_sam_force_idle_for_recovery(seader);
            seader_worker->stage = SeaderPollerEventTypeFail;
            view_dispatcher_send_custom_event(
                seader->view_dispatcher, SeaderCustomEventWorkerExit);
        }
    }
}
