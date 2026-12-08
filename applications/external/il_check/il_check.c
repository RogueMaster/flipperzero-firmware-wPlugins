// Runs the anti-clone checks of the IronLogic CP-Z-2 (mod. MF-I) reader, FW 7.28, against the card
// on the Flipper and predicts whether the reader would accept it. Read-only: nothing is written.
// Every frame goes to the log at level debug (CLI: log debug), as il_checks.py prints it on the PM3.

#include "il_check_seq.h"

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <input/input.h>

#define TAG "IlCheck"

#define IL_PAUSE_STEP   (8U)
#define IL_PAUSE_MIN    (IL_PAUSE_STEP)
#define IL_PAUSE_MAX_US (20U)
#define IL_STEPS        (1U + IL_SEQ_RUNS + IL_SEQ_PAUSE_RUNS)

typedef enum {
    IlStateStart,
    IlStateRunning,
    IlStateBusy,
    IlStateNoCard,
    IlStateNfcError,
    IlStateDone,
} IlState;

typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* input;
    ViewPort* view_port;
    FuriThread* worker;

    uint32_t pause_cycles;
    IlState state;
    uint8_t step;
    IlResult result; // the worker's while running, drawn only once Done
} IlCheckApp;

static const char* const il_check_names[IlCheckCount] = {
    [IlCheck1] = "Check 1:",
    [IlCheck2] = "Check 2:",
    [IlCheckRecovery] = "Recovery:",
    [IlCheckSeesPause] = "Sees pause (info):",
};

static void il_check_set_step(IlCheckApp* app, uint8_t step) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->step = step;
    furi_mutex_release(app->mutex);
    view_port_update(app->view_port);
}

static void il_check_log_result(const IlResult* result) {
    char r50[16], r40[16], probe[16], sak[16];
    for(size_t i = 0; i < IL_SEQ_RUNS; i++) {
        const IlRun* run = &result->runs[i];
        if(run->hal_fail) {
            FURI_LOG_W(TAG, "run %u: NFC failure, not scored", i + 1);
            continue;
        }
        if(!run->selected) {
            FURI_LOG_I(TAG, "run %u: no select", i + 1);
            continue;
        }
        il_frame_format(&run->r50, r50, sizeof(r50));
        il_frame_format(&run->r40, r40, sizeof(r40));
        il_frame_format(&run->probe.sak, probe, sizeof(probe));
        il_frame_format(&run->recover_sak, sak, sizeof(sak));
        FURI_LOG_I(
            TAG,
            "run %u: 50(7) %s  40(7) %s  REQA %s%s  pause  SELECT %s (%lu us)  | then REQA %s, SELECT %s",
            i + 1,
            r50,
            r40,
            run->probe.atqa ? "ATQA" : "no ATQA",
            run->atqa_retry ? " (2nd REQA)" : "",
            probe,
            run->probe.gap_us,
            run->recover_atqa ? "ATQA" : "--",
            sak);
    }
    for(size_t i = 0; i < IL_SEQ_PAUSE_RUNS; i++) {
        const IlPauseRun* run = &result->pauses[i];
        if(run->hal_fail) {
            FURI_LOG_W(TAG, "pause only %u: NFC failure, not scored", i + 1);
            continue;
        }
        il_frame_format(&run->probe.sak, probe, sizeof(probe));
        FURI_LOG_I(
            TAG,
            "pause only %u: REQA %s  pause  SELECT %s (%lu us)",
            i + 1,
            run->probe.atqa ? "ATQA" : "--",
            probe,
            run->probe.gap_us);
    }
    const IlScore* s = result->score;
    FURI_LOG_I(
        TAG,
        "check 1 %u/%u, check 2 %u/%u, recovery %u/%u, sees pause %u/%u: %s",
        s[IlCheck1].k,
        s[IlCheck1].n,
        s[IlCheck2].k,
        s[IlCheck2].n,
        s[IlCheckRecovery].k,
        s[IlCheckRecovery].n,
        s[IlCheckSeesPause].k,
        s[IlCheckSeesPause].n,
        il_result_verdict(result));
}

static int32_t il_check_worker(void* context) {
    IlCheckApp* app = context;
    IlResult* result = &app->result;
    const uint32_t pause_cycles = app->pause_cycles;
    IlState state = IlStateBusy;

    if(il_nfc_acquire()) {
        IlSeq* seq = il_seq_alloc();
        if(il_seq_discover(seq, &result->card)) {
            for(size_t i = 0; i < IL_SEQ_RUNS; i++) {
                il_check_set_step(app, 1 + i);
                il_seq_reader(seq, &result->card, pause_cycles, &result->runs[i]);
            }
            for(size_t i = 0; i < IL_SEQ_PAUSE_RUNS; i++) {
                il_check_set_step(app, 1 + IL_SEQ_RUNS + i);
                il_seq_pause_only(seq, &result->card, pause_cycles, &result->pauses[i]);
            }
            il_result_score(result);
            il_check_log_result(result);
            state = IlStateDone;
        } else {
            state = il_nfc_failed() ? IlStateNfcError : IlStateNoCard;
        }
        il_seq_free(seq);
        il_nfc_release();
    }

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->state = state;
    furi_mutex_release(app->mutex);
    view_port_update(app->view_port);
    return 0;
}

// Why a check failed: the replies of the first run that failed it
static void il_check_why(const IlResult* result, IlCheck check, char* out, size_t size) {
    char a[10], b[10]; // a frame prints as at most "08 B6 DD"
    const IlScore* score = &result->score[check];
    out[0] = '\0';
    if(score->k == score->n || check == IlCheckSeesPause) return;

    const IlRun* run = &result->runs[score->first_fail];
    if(check == IlCheck1) {
        il_frame_format(&run->r50, a, sizeof(a));
        il_frame_format(&run->r40, b, sizeof(b));
        snprintf(out, size, "50:%s 40:%s", a, b);
    } else if(check == IlCheck2 && run->probe.atqa) {
        il_frame_format(&run->probe.sak, a, sizeof(a));
        snprintf(out, size, "SAK %s", a);
    } else if(check == IlCheck2) {
        snprintf(out, size, "no ATQA");
    } else {
        snprintf(out, size, run->recover_atqa ? "no SAK" : "no ATQA");
    }
}

static void il_check_draw_result(Canvas* canvas, const IlResult* result) {
    char line[48], why[32];
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 0, 10, il_result_verdict(result));

    canvas_set_font(canvas, FontSecondary);
    size_t len = snprintf(line, sizeof(line), "UID");
    for(size_t i = 0; i < result->card.uid_len && len < sizeof(line); i++) {
        len += snprintf(line + len, sizeof(line) - len, " %02X", result->card.uid[i]);
    }
    canvas_draw_str(canvas, 0, 21, line);

    for(size_t check = 0; check < IlCheckCount; check++) {
        const IlScore* score = &result->score[check];
        if(score->n == 0) {
            snprintf(line, sizeof(line), "%s --", il_check_names[check]);
        } else {
            il_check_why(result, check, why, sizeof(why));
            snprintf(
                line, sizeof(line), "%s %u/%u %s", il_check_names[check], score->k, score->n, why);
        }
        canvas_draw_str(canvas, 0, 32 + 10 * check, line);
    }
}

static void il_check_draw(Canvas* canvas, void* context) {
    IlCheckApp* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);

    if(app->state == IlStateDone) {
        il_check_draw_result(canvas, &app->result);
    } else {
        char line[48];
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 0, 10, "IL Check");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 0, 21, "CP-Z-2 (mod. MF-I) checks");

        if(app->state == IlStateRunning) {
            canvas_draw_str(canvas, 0, 33, "Testing, keep the card still");
            elements_progress_bar(canvas, 0, 38, 128, (float)app->step / IL_STEPS);
        } else {
            const char* status = app->state == IlStateBusy     ? "NFC is busy" :
                                 app->state == IlStateNoCard   ? "No card found" :
                                 app->state == IlStateNfcError ? "NFC error, try again" :
                                                                 "Hold the card to the back";
            canvas_draw_str(canvas, 0, 33, status);
            const uint32_t per_us = furi_hal_cortex_instructions_per_microsecond();
            const uint32_t us100 = (app->pause_cycles * 100 + per_us / 2) / per_us;
            snprintf(line, sizeof(line), "< Pause %lu.%02lu us >", us100 / 100, us100 % 100);
            canvas_draw_str(canvas, 0, 44, line);
            elements_button_center(canvas, "Start");
        }
    }

    furi_mutex_release(app->mutex);
}

static void il_check_input(InputEvent* event, void* context) {
    FuriMessageQueue* queue = context;
    furi_message_queue_put(queue, event, FuriWaitForever);
}

int32_t il_check_app(void* p) {
    UNUSED(p);
    IlCheckApp* app = malloc(sizeof(IlCheckApp));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->state = IlStateStart;
    // 151 cycles at 64 MHz
    app->pause_cycles = (uint64_t)IL_NFC_PAUSE_FC * SystemCoreClock / FURI_HAL_NFC_CARRIER_HZ;
    const uint32_t pause_max = IL_PAUSE_MAX_US * furi_hal_cortex_instructions_per_microsecond();
    app->worker = furi_thread_alloc_ex("IlCheckWorker", 4 * 1024, il_check_worker, app);
    furi_thread_set_priority(app->worker, FuriThreadPriorityHighest);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, il_check_draw, app);
    view_port_input_callback_set(app->view_port, il_check_input, app->input);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool running = true;
    while(running) {
        if(furi_message_queue_get(app->input, &event, FuriWaitForever) != FuriStatusOk) continue;
        if(event.type != InputTypeShort && event.type != InputTypeRepeat) continue;

        bool update = true;
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        const IlState state = app->state;
        if(state == IlStateRunning) {
            // The worker owns the NFC chip until it is done; a test takes under a second
            update = false;
        } else if(event.key == InputKeyBack) {
            if(state == IlStateStart) {
                running = false;
            } else {
                app->state = IlStateStart;
            }
        } else if(event.key == InputKeyOk) {
            furi_thread_join(app->worker);
            app->state = IlStateRunning;
            app->step = 0;
            furi_thread_start(app->worker);
        } else if(
            state != IlStateDone && event.key == InputKeyLeft &&
            app->pause_cycles > IL_PAUSE_MIN) {
            app->pause_cycles -= IL_PAUSE_STEP;
        } else if(state != IlStateDone && event.key == InputKeyRight && app->pause_cycles < pause_max) {
            app->pause_cycles += IL_PAUSE_STEP;
        } else {
            update = false;
        }
        furi_mutex_release(app->mutex);
        if(update) view_port_update(app->view_port);
    }

    furi_thread_join(app->worker);
    gui_remove_view_port(gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_thread_free(app->worker);
    furi_message_queue_free(app->input);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
