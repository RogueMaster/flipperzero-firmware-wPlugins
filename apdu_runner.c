#include "apdu_runner.h"
#include "apdu_runner_logic.h"
#include "ccid_logic.h"
#include "seader_i.h"
#include "trace_log.h"

#define TAG "APDU_Runner"

/* The worker starts the script, UART advances it, and Back may cancel either.
   Serialize ownership with the existing worker APDU lock. */
static void seader_apdu_close_locked(Seader* seader) {
    if(seader->apdu_log) {
        apdu_log_free(seader->apdu_log);
        seader->apdu_log = NULL;
    }
}

void seader_apdu_runner_cancel(Seader* seader) {
    SeaderWorker* worker = seader->worker;
    if(!worker) return;
    furi_mutex_acquire(worker->apdu_lock, FuriWaitForever);
    seader_apdu_close_locked(seader);
    furi_mutex_release(worker->apdu_lock);
}

static void seader_apdu_publish_unlock(Seader* seader, SeaderWorkerEvent event) {
    SeaderWorker* worker = seader->worker;
    SeaderWorkerCallback callback = worker->callback;
    void* context = worker->context;
    if(worker->state != SeaderWorkerStateAPDURunner) {
        callback = NULL;
        seader_apdu_close_locked(seader);
    } else if(event != SeaderWorkerEventAPDURunnerUpdate) {
        seader_apdu_close_locked(seader);
        seader_worker_change_state(worker, SeaderWorkerStateReady);
    }
    furi_mutex_release(worker->apdu_lock);
    if(callback) callback(event, context);
}

static bool seader_apdu_read_line(
    Seader* seader,
    uint8_t* dst,
    size_t capacity,
    bool status_only,
    size_t* len) {
    FuriString* line = furi_string_alloc();
    bool ok = apdu_log_get_next_log_str(seader->apdu_log, line) && seader_apdu_decode_line(
                                                                       furi_string_get_cstr(line),
                                                                       furi_string_size(line),
                                                                       hex_char_to_uint8,
                                                                       dst,
                                                                       capacity,
                                                                       status_only);
    if(ok) {
        *len = furi_string_size(line) / 2U;
        seader->apdu_runner_ctx.current_line++;
        SEADER_VERBOSE_I(
            TAG,
            "APDU log line %u: %s",
            seader->apdu_runner_ctx.current_line,
            furi_string_get_cstr(line));
    } else {
        SEADER_LOG_E(TAG, "Invalid APDU log line");
    }
    furi_string_free(line);
    return ok;
}

static bool seader_apdu_next_locked(Seader* seader) {
    SeaderUartBridge* uart = seader->worker->uart;
    /* T=1 chains from the entire workspace. T=0 leaves space for the CCID envelope. */
    size_t offset = uart->T == 1 ? 0 : SEADER_CCID_HEADER_LEN;
    size_t capacity = sizeof(uart->tx_buf) - offset - (uart->T == 1 ? 0 : 1);
    uint8_t* apdu = uart->tx_buf + offset;
    size_t len;
    if(!seader_apdu_read_line(seader, apdu, capacity, false, &len)) return false;
    if(uart->T == 1) return seader_send_t1(uart, apdu, len);
    seader_ccid_XfrBlock(uart, apdu, len);
    return true;
}

void seader_apdu_runner_init(Seader* seader) {
    SeaderWorker* worker = seader->worker;
    furi_mutex_acquire(worker->apdu_lock, FuriWaitForever);
    seader_apdu_close_locked(seader);
    seader->apdu_log = apdu_log_alloc(SEADER_APDU_RUNNER_FILE_NAME, APDULogModeOpenExisting);
    size_t lines = seader->apdu_log ? apdu_log_get_total_lines(seader->apdu_log) : 0;
    if(!lines || lines > UINT16_MAX || (lines & 1U)) {
        SEADER_LOG_E(TAG, "APDU log requires command/response pairs");
        seader_apdu_publish_unlock(seader, SeaderWorkerEventAPDURunnerError);
        return;
    }
    seader->apdu_runner_ctx.current_line = 0;
    seader->apdu_runner_ctx.total_lines = lines;
    bool ok = worker->state == SeaderWorkerStateAPDURunner && seader_apdu_next_locked(seader);
    seader_apdu_publish_unlock(
        seader, ok ? SeaderWorkerEventAPDURunnerUpdate : SeaderWorkerEventAPDURunnerError);
}

bool seader_apdu_runner_fail(Seader* seader) {
    if(seader->worker->state != SeaderWorkerStateAPDURunner) return false;
    seader_apdu_runner_response(seader, NULL, 0);
    return true;
}

bool seader_apdu_runner_response(Seader* seader, uint8_t* response, size_t len) {
    SeaderWorker* worker = seader->worker;
    furi_mutex_acquire(worker->apdu_lock, FuriWaitForever);
    if(!seader->apdu_log || worker->state != SeaderWorkerStateAPDURunner) {
        furi_mutex_release(worker->apdu_lock);
        return false;
    }
    if(!response || len < 2) {
        seader_apdu_publish_unlock(seader, SeaderWorkerEventAPDURunnerError);
        return false;
    }

    const uint8_t* sw = response + len - 2;
    if(sw[0] == 0x61) {
        if(!seader_send_get_response(worker->uart, sw[1])) {
            seader_apdu_publish_unlock(seader, SeaderWorkerEventAPDURunnerError);
            return false;
        }
        furi_mutex_release(worker->apdu_lock);
        return true;
    }

    SEADER_VERBOSE_HEX(FuriLogLevelInfo, TAG, "APDU Runner <=", response, len);
    uint8_t expected[2];
    size_t line_len;
    if(!seader_apdu_read_line(seader, expected, sizeof(expected), true, &line_len) ||
       memcmp(sw, expected, sizeof(expected)) != 0) {
        SEADER_LOG_W(TAG, "APDU runner response mismatch");
        seader_apdu_publish_unlock(seader, SeaderWorkerEventAPDURunnerError);
        return false;
    }
    if(seader->apdu_runner_ctx.current_line >= seader->apdu_runner_ctx.total_lines) {
        seader_apdu_publish_unlock(seader, SeaderWorkerEventAPDURunnerSuccess);
        return false;
    }
    bool ok = seader_apdu_next_locked(seader);
    seader_apdu_publish_unlock(
        seader, ok ? SeaderWorkerEventAPDURunnerUpdate : SeaderWorkerEventAPDURunnerError);
    return ok;
}
