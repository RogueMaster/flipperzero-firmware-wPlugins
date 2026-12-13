#include "uhf_worker.h"
#include "uhf_tag.h"

// yrm100 module commands
UHFWorkerEvent verify_module_connected(UHFWorker* uhf_worker) {
    char* hw_version = m100_get_hardware_version(uhf_worker->module);
    char* sw_version = m100_get_software_version(uhf_worker->module);
    char* manufacturer = m100_get_manufacturers(uhf_worker->module);
    // verify all data exists
    if(hw_version == NULL || sw_version == NULL || manufacturer == NULL) return UHFWorkerEventFail;
    return UHFWorkerEventSuccess;
}

UHFTag* send_polling_command(UHFWorker* uhf_worker) {
    // read epc bank
    UHFTag* uhf_tag = uhf_tag_alloc();
    M100ResponseType status;
    do {
        if(uhf_worker->state == UHFWorkerStateStop) {
            uhf_tag_free(uhf_tag);
            return NULL;
        }
        status = m100_single_poll(uhf_worker->module, uhf_tag);
    } while(status != M100SuccessResponse);
    return uhf_tag;
}

#define UHF_WORKER_MAX_BANK_WORDS   64
#define UHF_WORKER_READ_MAX_RETRIES 3

// Binary search for the largest word count the bank accepts.
// Successful reads grow monotonically, so the last one leaves the most data in the tag.
UHFWorkerEvent read_bank_till_max_length(UHFWorker* uhf_worker, UHFTag* uhf_tag, BankType bank) {
    int word_low = 1, word_high = UHF_WORKER_MAX_BANK_WORDS;
    int retries = 0;
    while(word_low <= word_high) {
        if(uhf_worker->state == UHFWorkerStateStop) return UHFWorkerEventAborted;
        int word_size = (word_low + word_high) / 2;
        M100ResponseType status =
            m100_read_label_data_storage(uhf_worker->module, uhf_tag, bank, 0, word_size);
        if(status == M100SuccessResponse) {
            word_low = word_size + 1;
            retries = 0;
        } else if(status == M100MemoryOverrun || ++retries > UHF_WORKER_READ_MAX_RETRIES) {
            // too large, or this size keeps failing: treat as unreadable
            word_high = word_size - 1;
            retries = 0;
        }
    }
    return UHFWorkerEventSuccess;
}

UHFWorkerEvent read_single_card(UHFWorker* uhf_worker) {
    UHFTag* uhf_tag = send_polling_command(uhf_worker);
    if(uhf_tag == NULL) return UHFWorkerEventAborted;
    uhf_tag_wrapper_set_tag(uhf_worker->uhf_tag_wrapper, uhf_tag);
    // set select
    while(m100_set_select(uhf_worker->module, uhf_tag) != M100SuccessResponse) {
        if(uhf_worker->state == UHFWorkerStateStop) return UHFWorkerEventAborted;
    }
    // read tid
    UHFWorkerEvent event;
    event = read_bank_till_max_length(uhf_worker, uhf_tag, TIDBank);
    if(event != UHFWorkerEventSuccess) return event;
    // read user
    event = read_bank_till_max_length(uhf_worker, uhf_tag, UserBank);
    if(event != UHFWorkerEventSuccess) return event;
    return UHFWorkerEventSuccess;
}

static bool write_bank(
    UHFWorker* uhf_worker,
    WriteMask mask,
    BankType bank,
    UHFTag* uhf_tag_from,
    UHFTag* uhf_tag_des) {
    while(m100_is_write_mask_enabled(uhf_worker->module, mask)) {
        M100ResponseType rp_type = m100_write_label_data_storage(
            uhf_worker->module, uhf_tag_from, uhf_tag_des, bank, 0, 0);
        if(uhf_worker->state == UHFWorkerStateStop) return false;
        if(rp_type == M100SuccessResponse) break;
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
        while(uhf_worker->state != UHFWorkerStateStop) {
            if(m100_set_select(uhf_worker->module, uhf_tag_des) == M100SuccessResponse) {
                selected = true;
                break;
            }
        }
        if(!selected) break;
        if(!write_bank(uhf_worker, WRITE_USER, UserBank, uhf_tag_from, uhf_tag_des)) break;
        if(!write_bank(uhf_worker, WRITE_TID, TIDBank, uhf_tag_from, uhf_tag_des)) break;
        if(!write_bank(uhf_worker, WRITE_EPC, EPCBank, uhf_tag_from, uhf_tag_des)) break;
        event = UHFWorkerEventSuccess;
    } while(false);
    uhf_tag_free(uhf_tag_des);
    return event;
}

int32_t uhf_worker_task(void* ctx) {
    UHFWorker* uhf_worker = ctx;
    if(uhf_worker->state == UHFWorkerStateVerify) {
        UHFWorkerEvent event = verify_module_connected(uhf_worker);
        uhf_worker->callback(event, uhf_worker->ctx);
    } else if(uhf_worker->state == UHFWorkerStateDetectSingle) {
        UHFWorkerEvent event = read_single_card(uhf_worker);
        uhf_worker->callback(event, uhf_worker->ctx);
    } else if(uhf_worker->state == UHFWorkerStateWriteSingle) {
        UHFWorkerEvent event = write_single_card(uhf_worker);
        uhf_worker->callback(event, uhf_worker->ctx);
    }
    return 0;
}

UHFWorker* uhf_worker_alloc() {
    UHFWorker* uhf_worker = (UHFWorker*)malloc(sizeof(UHFWorker));
    uhf_worker->thread =
        furi_thread_alloc_ex("UHFWorker", UHF_WORKER_STACK_SIZE, uhf_worker_task, uhf_worker);
    uhf_worker->module = m100_module_alloc();
    uhf_worker->callback = NULL;
    uhf_worker->ctx = NULL;
    uhf_worker->state = UHFWorkerStateNone;
    uhf_worker->uhf_tag_wrapper = NULL;
    return uhf_worker;
}

void uhf_worker_change_state(UHFWorker* worker, UHFWorkerState state) {
    worker->state = state;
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
    free(uhf_worker);
}
