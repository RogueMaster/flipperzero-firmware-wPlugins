#include <furi.h>
#include <gui/canvas.h>
#include <gui/elements.h>
#include "write_tag_page.h"
#include "proxmark5_com.h"
#include "proxmark5_frame.h"
#include "pm3_cmd.h"
#include <string.h>

#define WRITE_RECONNECT_ATTEMPTS 3
#define EM4100_ID_LEN            5

typedef enum {
    WriteTagPageStateReady, // "place blank, press Write"
    WriteTagPageStateRunning,
    WriteTagPageStateReconnecting,
    WriteTagPageStateDisconnected,
    WriteTagPageStateSuccess,
    WriteTagPageStateTimeout,
    WriteTagPageStateError,
} WriteTagPageState;

typedef struct {
    WriteTagPageState state;
    int result;
    uint8_t em_id[EM4100_ID_LEN];
} WriteTagPageModel;

struct WriteTagPage {
    View* view;
    FuriThread* worker_thread;
    volatile bool worker_thread_cancel_requested;
    WriteTagPageBackCallback back_callback;
    void* back_callback_context;
};

static void write_tag_page_run(WriteTagPage* page);

// Clone a 5-byte EM4100 ID onto a T55x7 on the coil. The PM5 does the EM410x
// encoding and block writes; we just hand it the ID.
static int em410x_clone_t5577(volatile bool* cancel, const uint8_t id[EM4100_ID_LEN]) {
    if(cancel && *cancel) return PM3_EOPABORTED;

    struct {
        bool q5;
        bool em;
        bool add_electra;
        uint8_t clock;
        uint32_t high;
        uint32_t low;
    } PACKED payload;
    uint64_t v = ((uint64_t)id[0] << 32) | ((uint32_t)id[1] << 24) | ((uint32_t)id[2] << 16) |
                 ((uint32_t)id[3] << 8) | id[4];
    payload.q5 = false;
    payload.em = false;
    payload.add_electra = false;
    payload.clock = 64; // EM4100 default
    payload.high = (uint32_t)(v >> 32);
    payload.low = (uint32_t)v;

    clearCommandBuffer();
    if(!SendCommandNG(CMD_LF_EM410X_CLONE, (uint8_t*)&payload, sizeof(payload))) {
        return cancel && *cancel ? PM3_EOPABORTED : PM3_EIO;
    }
    PacketResponseNG response;
    int result = proxmark5_frame_wait(CMD_LF_EM410X_CLONE, &response, 3000, cancel);
    if(result != PM3_SUCCESS) {
        SendCommandNG(CMD_BREAK_LOOP, NULL, 0);
        return result;
    }
    return response.status;
}

static bool write_tag_reconnect(volatile bool* cancel) {
    for(unsigned attempt = 0; attempt < WRITE_RECONNECT_ATTEMPTS && !*cancel; attempt++) {
        if(proxmark5_com_handshake() && proxmark5_frame_synchronize()) {
            return true;
        }
    }
    return false;
}

static void write_tag_page_draw_callback(Canvas* canvas, void* context) {
    WriteTagPageModel* model = context;
    if(!model) return;

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 4, 13, "Write to Blank");
    canvas_set_font(canvas, FontSecondary);

    char line[32];
    const uint8_t* e = model->em_id;
    switch(model->state) {
    case WriteTagPageStateReady:
        canvas_draw_str(canvas, 4, 28, "Place blank T5577");
        canvas_draw_str(canvas, 4, 40, "on the LF antenna");
        snprintf(line, sizeof(line), "EM4100: %02X%02X%02X%02X%02X", e[0], e[1], e[2], e[3], e[4]);
        canvas_draw_str(canvas, 4, 52, line);
        break;
    case WriteTagPageStateRunning:
        canvas_draw_str(canvas, 4, 34, "Writing...");
        break;
    case WriteTagPageStateReconnecting:
        canvas_draw_str(canvas, 4, 34, "Reconnecting to PM5...");
        break;
    case WriteTagPageStateDisconnected:
        canvas_draw_str(canvas, 4, 34, "PM5 did not reconnect");
        break;
    case WriteTagPageStateSuccess:
        canvas_draw_str(canvas, 4, 28, "Success!");
        snprintf(line, sizeof(line), "Wrote %02X%02X%02X%02X%02X", e[0], e[1], e[2], e[3], e[4]);
        canvas_draw_str(canvas, 4, 41, line);
        break;
    case WriteTagPageStateTimeout:
        canvas_draw_str(canvas, 4, 34, "Device not responding");
        break;
    case WriteTagPageStateError:
        canvas_draw_str(canvas, 4, 28, "Write failed");
        canvas_draw_str(canvas, 4, 41, "Check card is a T5577");
        break;
    default:
        break;
    }

    elements_button_left(canvas, "Back");
    if(model->state != WriteTagPageStateRunning && model->state != WriteTagPageStateReconnecting) {
        elements_button_center(canvas, "Write");
    }
}

static bool write_tag_page_input_callback(InputEvent* event, void* context) {
    WriteTagPage* page = context;
    if(!page || !event) return false;
    if(event->type != InputTypeShort) return false;

    WriteTagPageModel* model = view_get_model(page->view);
    WriteTagPageState state = model->state;
    view_commit_model(page->view, false);

    // Center "Write" starts (or retries) the write; ignored while busy.
    if(event->key == InputKeyOk && state != WriteTagPageStateRunning &&
       state != WriteTagPageStateReconnecting) {
        write_tag_page_run(page);
        return true;
    }

    if(event->key == InputKeyLeft) {
        write_tag_page_stop(page);
        if(page->back_callback) {
            page->back_callback(page->back_callback_context);
        }
        return true;
    }

    return false;
}

static void write_tag_page_do_write(WriteTagPage* page) {
    uint8_t id[EM4100_ID_LEN];
    WriteTagPageModel* model = view_get_model(page->view);
    memcpy(id, model->em_id, sizeof(id));
    view_commit_model(page->view, false);

    volatile bool* cancel = &page->worker_thread_cancel_requested;
    int result = PM3_EOPABORTED;
    if(proxmark5_frame_begin_operation(cancel)) {
        result = em410x_clone_t5577(cancel, id);
        if(result == PM3_ETIMEOUT && !*cancel) {
            WriteTagPageModel* m = view_get_model(page->view);
            m->state = WriteTagPageStateReconnecting;
            view_commit_model(page->view, true);
            result = write_tag_reconnect(cancel) ? em410x_clone_t5577(cancel, id) : PM3_ENOTTY;
        }
        proxmark5_frame_end_operation();
    }

    WriteTagPageModel* m = view_get_model(page->view);
    if(*cancel) result = PM3_EOPABORTED;
    m->result = result;
    if(result == PM3_SUCCESS) {
        m->state = WriteTagPageStateSuccess;
    } else if(result == PM3_EOPABORTED) {
        m->state = WriteTagPageStateReady;
    } else if(result == PM3_ENOTTY) {
        m->state = WriteTagPageStateDisconnected;
    } else if(result == PM3_ETIMEOUT) {
        m->state = WriteTagPageStateTimeout;
    } else {
        m->state = WriteTagPageStateError;
    }
    view_commit_model(page->view, true);
}

static int32_t write_tag_page_worker(void* context) {
    WriteTagPage* page = context;
    if(page) write_tag_page_do_write(page);
    return 0;
}

static void write_tag_page_run(WriteTagPage* page) {
    if(!page || !page->view) return;
    if(page->worker_thread) {
        if(furi_thread_get_state(page->worker_thread) != FuriThreadStateStopped) return;
        furi_thread_free(page->worker_thread);
    }
    page->worker_thread_cancel_requested = false;
    WriteTagPageModel* model = view_get_model(page->view);
    model->state = WriteTagPageStateRunning;
    model->result = PM3_SUCCESS;
    view_commit_model(page->view, true);

    page->worker_thread =
        furi_thread_alloc_ex("WriteTagPageTask", 8192, write_tag_page_worker, page);
    furi_thread_start(page->worker_thread);
}

void write_tag_page_set_em4100(WriteTagPage* page, const uint8_t* id) {
    if(!page || !page->view) return;
    WriteTagPageModel* model = view_get_model(page->view);
    memcpy(model->em_id, id, EM4100_ID_LEN);
    model->state = WriteTagPageStateReady;
    model->result = PM3_SUCCESS;
    view_commit_model(page->view, true);
}

WriteTagPage*
    write_tag_page_create(WriteTagPageBackCallback back_callback, void* back_callback_context) {
    WriteTagPage* page = calloc(1, sizeof(WriteTagPage));
    if(!page) return NULL;
    page->view = view_alloc();
    if(!page->view) {
        free(page);
        return NULL;
    }
    page->back_callback = back_callback;
    page->back_callback_context = back_callback_context;
    view_set_context(page->view, page);
    view_allocate_model(page->view, ViewModelTypeLocking, sizeof(WriteTagPageModel));
    view_set_draw_callback(page->view, write_tag_page_draw_callback);
    view_set_input_callback(page->view, write_tag_page_input_callback);

    WriteTagPageModel* model = view_get_model(page->view);
    model->state = WriteTagPageStateReady;
    model->result = PM3_SUCCESS;
    view_commit_model(page->view, false);
    return page;
}

void write_tag_page_stop(WriteTagPage* page) {
    if(!page) return;
    page->worker_thread_cancel_requested = true;
}

void write_tag_page_stop_worker(WriteTagPage* page) {
    if(!page || !page->worker_thread) return;
    write_tag_page_stop(page);
    furi_thread_join(page->worker_thread);
    furi_thread_free(page->worker_thread);
    page->worker_thread = NULL;
}

void write_tag_page_tick(WriteTagPage* page) {
    if(!page || !page->worker_thread ||
       furi_thread_get_state(page->worker_thread) != FuriThreadStateStopped) {
        return;
    }
    furi_thread_free(page->worker_thread);
    page->worker_thread = NULL;
}

View* write_tag_page_get_view(WriteTagPage* page) {
    return page ? page->view : NULL;
}

void write_tag_page_free(WriteTagPage* page) {
    if(!page) return;
    write_tag_page_stop_worker(page);
    if(page->view) {
        view_free_model(page->view);
        view_free(page->view);
        page->view = NULL;
    }
    free(page);
}
