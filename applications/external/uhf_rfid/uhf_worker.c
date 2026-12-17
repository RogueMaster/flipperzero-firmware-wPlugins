#include "uhf_worker.h"
#include "uhf_tag.h"

#define UHF_WORKER_MAX_BANK_WORDS       64
#define UHF_WORKER_READ_MAX_RETRIES     3
// RFU bank words holding the kill and access passwords
#define UHF_WORKER_RFU_PASSWORD_WORDS   (2 * UHF_PASSWORD_BYTES / 2)
// Inventory: rounds per multi-poll command, and how long the module may stay
// silent before the command is sent again (it stops after its rounds run out).
#define UHF_WORKER_INVENTORY_ROUNDS     10000
#define UHF_WORKER_INVENTORY_FRAME_MS   100
#define UHF_WORKER_INVENTORY_RESTART_MS 1000

static bool uhf_worker_stopping(UHFWorker* uhf_worker) {
    return uhf_worker->state == UHFWorkerStateStop;
}

// yrm100 module commands
UHFWorkerEvent verify_module_connected(UHFWorker* uhf_worker) {
    M100Module* module = uhf_worker->module;
    char* hw_version = m100_get_hardware_version(module);
    char* sw_version = m100_get_software_version(module);
    char* manufacturer = m100_get_manufacturers(module);
    // verify all data exists
    if(hw_version == NULL || sw_version == NULL || manufacturer == NULL) return UHFWorkerEventFail;
    // sync settings with the module; keep defaults if it doesn't answer
    m100_get_transmitting_power(module);
    m100_get_working_region(module);
    return UHFWorkerEventSuccess;
}

UHFTag* send_polling_command(UHFWorker* uhf_worker) {
    // read epc bank
    UHFTag* uhf_tag = uhf_tag_alloc();
    M100ResponseType status;
    do {
        if(uhf_worker_stopping(uhf_worker)) {
            uhf_tag_free(uhf_tag);
            return NULL;
        }
        status = m100_single_poll(uhf_worker->module, uhf_tag);
    } while(status != M100SuccessResponse);
    return uhf_tag;
}

// Binary search for the largest word count the bank accepts.
// Successful reads grow monotonically, so the last one leaves the most data in the tag.
UHFWorkerEvent read_bank_till_max_length(UHFWorker* uhf_worker, UHFTag* uhf_tag, BankType bank) {
    int word_low = 1, word_high = UHF_WORKER_MAX_BANK_WORDS;
    int retries = 0;
    while(word_low <= word_high) {
        if(uhf_worker_stopping(uhf_worker)) return UHFWorkerEventAborted;
        int word_size = (word_low + word_high) / 2;
        M100ResponseType status =
            m100_read_label_data_storage(uhf_worker->module, uhf_tag, bank, 0, word_size);
        if(status == M100SuccessResponse) {
            word_low = word_size + 1;
            retries = 0;
        } else if(
            status == M100MemoryOverrun || status == M100MemoryLocked ||
            status == M100AccessDenied || ++retries > UHF_WORKER_READ_MAX_RETRIES) {
            // too large, locked, or this size keeps failing: treat as unreadable
            word_high = word_size - 1;
            retries = 0;
        }
    }
    return UHFWorkerEventSuccess;
}

// Select the tag already identified in uhf_tag, then read its other banks.
static UHFWorkerEvent read_selected_banks(UHFWorker* uhf_worker, UHFTag* uhf_tag) {
    while(m100_set_select(uhf_worker->module, uhf_tag) != M100SuccessResponse) {
        if(uhf_worker_stopping(uhf_worker)) return UHFWorkerEventAborted;
    }
    UHFWorkerEvent event = read_bank_till_max_length(uhf_worker, uhf_tag, TIDBank);
    if(event != UHFWorkerEventSuccess) return event;
    event = read_bank_till_max_length(uhf_worker, uhf_tag, UserBank);
    if(event != UHFWorkerEventSuccess) return event;
    // RFU is read with the default (zero) access password; a locked bank stays empty
    return read_bank_till_max_length(uhf_worker, uhf_tag, RFUBank);
}

UHFWorkerEvent read_single_card(UHFWorker* uhf_worker) {
    UHFTag* uhf_tag = send_polling_command(uhf_worker);
    if(uhf_tag == NULL) return UHFWorkerEventAborted;
    uhf_tag_wrapper_set_tag(uhf_worker->uhf_tag_wrapper, uhf_tag);
    return read_selected_banks(uhf_worker, uhf_tag);
}

static UHFWorkerEvent read_target_card(UHFWorker* uhf_worker) {
    UHFTag* uhf_tag = uhf_tag_alloc();
    uhf_tag_set_epc_id(uhf_tag, &uhf_worker->target);
    uhf_tag_wrapper_set_tag(uhf_worker->uhf_tag_wrapper, uhf_tag);
    return read_selected_banks(uhf_worker, uhf_tag);
}

// Continuous polling until stopped; each new EPC is added to the tag list.
static UHFWorkerEvent inventory(UHFWorker* uhf_worker) {
    M100Module* module = uhf_worker->module;
    while(!uhf_worker_stopping(uhf_worker)) {
        m100_multi_poll_start(module, UHF_WORKER_INVENTORY_ROUNDS);
        uint32_t last_frame = furi_get_tick();
        while(!uhf_worker_stopping(uhf_worker)) {
            UHFEpc epc;
            int8_t rssi = 0;
            M100ResponseType status =
                m100_multi_poll_next(module, &epc, &rssi, UHF_WORKER_INVENTORY_FRAME_MS);
            if(status == M100EmptyResponse) {
                if(furi_get_tick() - last_frame >=
                   furi_ms_to_ticks(UHF_WORKER_INVENTORY_RESTART_MS)) {
                    break;
                }
                continue;
            }
            last_frame = furi_get_tick();
            if(status != M100SuccessResponse) continue;
            if(uhf_tag_list_add(uhf_worker->tag_list, &epc, rssi) == UHFTagListAdded) {
                uhf_worker->callback(UHFWorkerEventCardDetected, uhf_worker->ctx);
            }
        }
    }
    m100_multi_poll_stop(module);
    return UHFWorkerEventAborted;
}

static bool write_bank(
    UHFWorker* uhf_worker,
    WriteMask mask,
    BankType bank,
    UHFTag* uhf_tag_from,
    UHFTag* uhf_tag_des) {
    uint16_t word_limit = 0;
    while(m100_is_write_mask_enabled(uhf_worker->module, mask)) {
        M100ResponseType rp_type = m100_write_label_data_storage(
            uhf_worker->module, uhf_tag_from, uhf_tag_des, bank, 0, 0, word_limit);
        if(uhf_worker_stopping(uhf_worker)) return false;
        if(rp_type == M100SuccessResponse) break;
        // The target's RFU bank is shorter than the source's: keep just the passwords
        if(bank == RFUBank && rp_type == M100MemoryOverrun && !word_limit) {
            word_limit = UHF_WORKER_RFU_PASSWORD_WORDS;
        }
    }
    return true;
}

UHFWorkerEvent write_single_card(UHFWorker* uhf_worker) {
    UHFTag* uhf_tag_from = uhf_worker->uhf_tag_wrapper->uhf_tag;
    if(uhf_tag_from == NULL) return UHFWorkerEventFail;
    UHFTag* uhf_tag_des = send_polling_command(uhf_worker);
    if(uhf_tag_des == NULL) return UHFWorkerEventAborted;
    UHFWorkerEvent event = UHFWorkerEventAborted;
    do {
        bool selected = false;
        while(!uhf_worker_stopping(uhf_worker)) {
            if(m100_set_select(uhf_worker->module, uhf_tag_des) == M100SuccessResponse) {
                selected = true;
                break;
            }
        }
        if(!selected) break;
        if(!write_bank(uhf_worker, WRITE_USER, UserBank, uhf_tag_from, uhf_tag_des)) break;
        if(!write_bank(uhf_worker, WRITE_TID, TIDBank, uhf_tag_from, uhf_tag_des)) break;
        if(!write_bank(uhf_worker, WRITE_EPC, EPCBank, uhf_tag_from, uhf_tag_des)) break;
        // RFU goes last, and only when it was actually read from the source tag:
        // writing zeros over a real password would be wrong.
        if(uhf_tag_get_rfu_size(uhf_tag_from) >= 2 * UHF_PASSWORD_BYTES &&
           !write_bank(uhf_worker, WRITE_RFU, RFUBank, uhf_tag_from, uhf_tag_des))
            break;
        event = UHFWorkerEventSuccess;
    } while(false);
    uhf_tag_free(uhf_tag_des);
    return event;
}

int32_t uhf_worker_task(void* ctx) {
    UHFWorker* uhf_worker = ctx;
    UHFWorkerEvent event;
    switch(uhf_worker->state) {
    case UHFWorkerStateVerify:
        event = verify_module_connected(uhf_worker);
        break;
    case UHFWorkerStateDetectSingle:
        event = read_single_card(uhf_worker);
        break;
    case UHFWorkerStateReadSelected:
        event = read_target_card(uhf_worker);
        break;
    case UHFWorkerStateDetectMultiple:
        event = inventory(uhf_worker);
        break;
    case UHFWorkerStateWriteSingle:
        event = write_single_card(uhf_worker);
        break;
    default:
        return 0;
    }
    uhf_worker->callback(event, uhf_worker->ctx);
    return 0;
}

UHFWorker* uhf_worker_alloc() {
    UHFWorker* uhf_worker = (UHFWorker*)malloc(sizeof(UHFWorker));
    *uhf_worker = (UHFWorker){0};
    uhf_worker->thread =
        furi_thread_alloc_ex("UHFWorker", UHF_WORKER_STACK_SIZE, uhf_worker_task, uhf_worker);
    uhf_worker->module = m100_module_alloc();
    uhf_worker->tag_list = uhf_tag_list_alloc();
    uhf_worker->state = UHFWorkerStateNone;
    return uhf_worker;
}

void uhf_worker_change_state(UHFWorker* worker, UHFWorkerState state) {
    worker->state = state;
}

void uhf_worker_set_target(UHFWorker* worker, const UHFEpc* epc) {
    worker->target = *epc;
}

void uhf_worker_start(
    UHFWorker* uhf_worker,
    UHFWorkerState state,
    UHFWorkerCallback callback,
    void* ctx) {
    uhf_worker->state = state;
    uhf_worker->callback = callback;
    uhf_worker->ctx = ctx;
    furi_thread_start(uhf_worker->thread);
}

void uhf_worker_stop(UHFWorker* uhf_worker) {
    furi_assert(uhf_worker);
    furi_assert(uhf_worker->thread);

    if(furi_thread_get_state(uhf_worker->thread) != FuriThreadStateStopped) {
        uhf_worker_change_state(uhf_worker, UHFWorkerStateStop);
        furi_thread_join(uhf_worker->thread);
    }
}

void uhf_worker_free(UHFWorker* uhf_worker) {
    furi_assert(uhf_worker);
    furi_thread_free(uhf_worker->thread);
    m100_module_free(uhf_worker->module);
    uhf_tag_list_free(uhf_worker->tag_list);
    free(uhf_worker);
}
