#include "hitag2_reader.h"
#include "hitag2_script.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_rfid.h>

#include <stm32wbxx_ll_dma.h>
#include <stm32wbxx_ll_tim.h>

#define TAG "Hitag2Reader"

// DMA feeds the script to the carrier timer, so it needs no CPU and its timing can't slip.
// The idea is from https://github.com/ilionel/flipper-hitag2 (GPL-3.0).
#define SCRIPT_DMA      DMA1, LL_DMA_CHANNEL_1
#define CARRIER_HIGH_US (4)

// The field stays on for all rounds: once it starts, the receiver misses more than a whole round.
// To wait longer than SESSION_END_MS before the first round does not help. That was measured: it
// only gets used to a tag that answers.

// A tag that hears no command for about 40 ms ends its session, and only then takes a new login.
// flipper-hitag2 found it on real tags: with less, they get stuck until the field goes off.
// The quiet end of the round before comes on top.
#define SESSION_END_MS (40)

#define EDGE_BUFFER  (512 * sizeof(Hitag2Edge))
#define EDGE_BATCH   (32 * sizeof(Hitag2Edge)) // wake the thread for this many, not for each one
#define EDGE_WAIT_MS (10U)
#define READER_STACK (2048)

#define READER_MEMORY (sizeof(Hitag2Reader) + EDGE_BUFFER + READER_STACK)
#define SPARE_MEMORY  (16 * 1024) // for the rest of the Flipper

struct Hitag2Reader {
    FuriThread* thread;
    FuriMutex* mutex;
    FuriStreamBuffer* edges;
    Hitag2Session session; // only the thread writes it, and then under the mutex
    volatile bool stop;

    // Written by the capture interrupt. The thread clears edge_lost before each round.
    uint32_t rise_us;
    volatile bool edge_lost;

    Hitag2Round round; // for the thread only
    Hitag2Script script;
};

static size_t script_position(const Hitag2Reader* reader) {
    return reader->script.size - LL_DMA_GetDataLength(SCRIPT_DMA);
}

static void reader_capture_callback(bool level, uint32_t duration, void* context) {
    Hitag2Reader* reader = context;

    // A fall and a rise both come with the time since the last rise, measured by a timer. So a
    // late interrupt can only blur the position, never the time between two edges.
    const Hitag2Edge edge = {
        .time_us = reader->rise_us + duration,
        .position = script_position(reader),
        .rise = !level,
    };
    if(edge.rise) reader->rise_us = edge.time_us;

    if(furi_stream_buffer_send(reader->edges, &edge, sizeof(edge), 0) != sizeof(edge)) {
        reader->edge_lost = true;
    }
}

static void reader_field_start(Hitag2Reader* reader) {
    furi_hal_rfid_tim_read_start(125000, 0.5);
    furi_hal_rfid_set_read_pulse(CARRIER_HIGH_US);
    furi_hal_rfid_set_read_period(HT2_T0_US - 1);
    LL_TIM_SetPrescaler(TIM1, SystemCoreClock / 1000000 - 1);
    LL_TIM_GenerateEvent_UPDATE(TIM1);

    LL_DMA_InitTypeDef dma = {0};
    dma.PeriphOrM2MSrcAddress = (uint32_t)&TIM1->ARR;
    dma.Direction = LL_DMA_DIRECTION_MEMORY_TO_PERIPH;
    dma.Mode = LL_DMA_MODE_NORMAL;
    dma.PeriphOrM2MSrcIncMode = LL_DMA_PERIPH_NOINCREMENT;
    dma.MemoryOrM2MDstIncMode = LL_DMA_MEMORY_INCREMENT;
    dma.PeriphOrM2MSrcDataSize = LL_DMA_PDATAALIGN_WORD;
    dma.MemoryOrM2MDstDataSize = LL_DMA_MDATAALIGN_BYTE;
    dma.PeriphRequest = LL_DMAMUX_REQ_TIM1_UP;
    dma.Priority = LL_DMA_PRIORITY_VERYHIGH;
    LL_DMA_Init(SCRIPT_DMA, &dma);
    LL_TIM_EnableDMAReq_UPDATE(TIM1);

    furi_hal_rfid_tim_read_capture_start(reader_capture_callback, reader);
}

static void reader_field_stop(void) {
    furi_hal_rfid_tim_read_capture_stop();
    LL_TIM_DisableDMAReq_UPDATE(TIM1);
    LL_DMA_DeInit(SCRIPT_DMA);
    furi_hal_rfid_tim_read_stop();
    furi_hal_rfid_pins_reset();
}

// Play the script, all of it or from the first page on, and listen until every edge of it is in
static void reader_play(Hitag2Reader* reader, bool login) {
    const Hitag2Script* script = &reader->script;
    const size_t from = login ? 0 : script->pages_at;

    memset(&reader->round, 0, sizeof(reader->round));
    furi_stream_buffer_reset(reader->edges);
    reader->edge_lost = false;

    LL_DMA_DisableChannel(SCRIPT_DMA);
    LL_DMA_SetMemoryAddress(SCRIPT_DMA, (uint32_t)&script->period[from]);
    LL_DMA_SetDataLength(SCRIPT_DMA, script->size - from);
    LL_DMA_EnableChannel(SCRIPT_DMA);

    while(!reader->stop) {
        // Sleep no longer than the script lasts: a tag that waits too long ends its session
        const uint32_t left_us = LL_DMA_GetDataLength(SCRIPT_DMA) * HT2_T0_US;
        const uint32_t wait_ms = MIN((left_us + 999) / 1000, EDGE_WAIT_MS);
        Hitag2Edge edge;
        if(furi_stream_buffer_receive(reader->edges, &edge, sizeof(edge), wait_ms) ==
           sizeof(edge)) {
            hitag2_script_sort(script, &reader->round, &edge);
        } else if(!left_us) {
            return;
        }
    }
}

static void reader_judge(Hitag2Reader* reader) {
    Hitag2Session* session = &reader->session;

    furi_mutex_acquire(reader->mutex, FuriWaitForever);
    if(reader->edge_lost) {
        session->pages = 0; // or the screen would go on showing a good signal
    } else {
        hitag2_session_round(session, &reader->round);
    }
    furi_mutex_release(reader->mutex);

    if(reader->edge_lost) FURI_LOG_W(TAG, "Edges lost, round dropped");
    FURI_LOG_D(
        TAG,
        "pages %u, known %02X, idle edges %lu, state %u",
        session->pages,
        session->fob.known,
        reader->round.idle_edges,
        session->state);
}

static int32_t reader_thread(void* context) {
    Hitag2Reader* reader = context;

    furi_hal_power_insomnia_enter();
    reader_field_start(reader);

    bool login = true;
    while(!reader->stop) {
        if(login) furi_delay_ms(SESSION_END_MS);
        reader_play(reader, login);
        if(reader->stop) break;
        reader_judge(reader);

        // A tag that answers stays logged in. The pause before a login makes the receiver miss the
        // first pages after it, so the round that follows a login always gets its chance.
        login = !login && !reader->session.pages;
    }

    reader_field_stop();
    furi_hal_power_insomnia_exit();
    return 0;
}

Hitag2Reader* hitag2_reader_alloc(void) {
    // A malloc() that fails restarts the Flipper, so ask first
    if(memmgr_heap_get_max_free_block() < sizeof(Hitag2Reader) + 1024) return NULL;
    if(memmgr_get_free_heap() < READER_MEMORY + SPARE_MEMORY) return NULL;

    Hitag2Reader* reader = malloc(sizeof(Hitag2Reader));
    hitag2_script_build(&reader->script);
    reader->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    reader->edges = furi_stream_buffer_alloc(EDGE_BUFFER, EDGE_BATCH);
    reader->thread = furi_thread_alloc_ex(TAG, READER_STACK, reader_thread, reader);
    return reader;
}

void hitag2_reader_free(Hitag2Reader* reader) {
    furi_check(furi_thread_get_state(reader->thread) == FuriThreadStateStopped);
    furi_thread_free(reader->thread);
    furi_stream_buffer_free(reader->edges);
    furi_mutex_free(reader->mutex);
    free(reader);
}

void hitag2_reader_start(Hitag2Reader* reader) {
    memset(&reader->session, 0, sizeof(reader->session));
    reader->rise_us = 0;
    reader->stop = false;
    furi_thread_start(reader->thread);
}

void hitag2_reader_stop(Hitag2Reader* reader) {
    reader->stop = true;
    furi_thread_join(reader->thread);
}

void hitag2_reader_get_session(Hitag2Reader* reader, Hitag2Session* session) {
    furi_mutex_acquire(reader->mutex, FuriWaitForever);
    *session = reader->session;
    furi_mutex_release(reader->mutex);
}
