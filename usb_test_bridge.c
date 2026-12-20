#ifdef SEADER_USB_TEST_MODE
#include "usb_test_bridge.h"
#include "usb_test_protocol.h"
#include "seader_i.h"

#include <cli/cli_vcp.h>
#include <furi_hal_usb_cdc.h>
#include <storage/storage.h>
#include <toolbox/stream/buffered_file_stream.h>

#define TEST_FLAG_CDC0 (1UL << 0)
#define TEST_FLAG_CDC1 (1UL << 1)
#define TEST_FLAG_STOP (1UL << 2)
#define TEST_FLAG_SAM  (1UL << 3)
#define TEST_FLAG_UHF  (1UL << 4)

typedef struct {
    uint8_t cdc;
    uint8_t kind;
    uint8_t port;
    uint16_t length;
    uint32_t tick_ms;
    uint8_t bytes[SEADER_TEST_MAX_PAYLOAD];
} TestMessage;

typedef struct {
    FuriThread* thread;
    FuriThread* tx_thread;
    bool thread_started;
    bool tx_thread_started;
    FuriMessageQueue* tx;
    TestMessage tx_message;
    uint8_t tx_frame[SEADER_TEST_MAX_FRAME];
    FuriSemaphore* cdc_done[2];
    FuriMutex* binding_mutex;
    FuriMutex* serial_tx_mutex[2];
    SeaderTestParser parsers[2];
    FuriHalUsbInterface* previous_usb;
    CliVcp* cli;
    FuriHalSerialHandle* serial[2];
    bool serial_initialized[2];
    bool serial_rx_started[2];
    volatile uint32_t serial_rx_tick[2];
    FuriStreamBuffer* serial_rx[2];
    FuriStreamBuffer* sam_rx;
    FuriThread* sam_thread;
    void* uhf_context;
    void (*uhf_rx)(void*, const uint8_t*, size_t);
    uint16_t sequence;
    volatile bool connected[2];
    volatile bool ever_connected[2];
    volatile uint32_t cdc_rx_calls[2];
    volatile uint32_t cdc_frames[2];
    volatile int32_t cdc_last_count[2];
    volatile uint32_t cdc_bytes[2];
    uint8_t cdc_first[2][8];
    volatile bool failed;
    volatile bool active;
    volatile bool fallback_direct;
    volatile bool stopping;
    volatile bool mode_set;
    volatile bool live_mode;
    uint8_t replay_board_class;
    void* app;
    void (*control)(void*, uint8_t);
} TestBridge;

static TestBridge bridge;
static uint8_t cdc_port_ids[2] = {0U, 1U};

static void test_fail(void) {
    bridge.failed = true;
    if(bridge.active && bridge.live_mode) bridge.fallback_direct = true;
}

static void test_signal(uint32_t flag) {
    if(bridge.thread) furi_thread_flags_set(furi_thread_get_id(bridge.thread), flag);
}

static void test_cdc_done(void* context) {
    const unsigned port = *(const uint8_t*)context;
    if(bridge.cdc_done[port]) furi_semaphore_release(bridge.cdc_done[port]);
}

static void test_cdc_rx(void* context) {
    const unsigned port = *(const uint8_t*)context;
    bridge.connected[port] = true;
    bridge.ever_connected[port] = true;
    bridge.cdc_rx_calls[port]++;
    test_signal(port == 0U ? TEST_FLAG_CDC0 : TEST_FLAG_CDC1);
}

static void test_cdc_state(void* context, CdcState state) {
    const unsigned port = *(const uint8_t*)context;
    bridge.connected[port] = state == CdcStateConnected;
    if(state == CdcStateConnected) bridge.ever_connected[port] = true;
    if(state == CdcStateDisconnected && bridge.active) {
        bridge.failed = true;
        bridge.fallback_direct = bridge.live_mode;
    }
    test_signal(port == 0U ? TEST_FLAG_CDC0 : TEST_FLAG_CDC1);
}

static CdcCallbacks test_cdc_callbacks = {
    .tx_ep_callback = test_cdc_done,
    .rx_ep_callback = test_cdc_rx,
    .state_callback = test_cdc_state,
};

static void test_serial_rx(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context);
static void test_sam_dma_rx(
    FuriHalSerialHandle* handle,
    FuriHalSerialRxEvent event,
    size_t size,
    void* context);

static bool test_open_serial(void) {
    bridge.serial_rx[0] = furi_stream_buffer_alloc(384U, 1U);
    bridge.serial_rx[1] = furi_stream_buffer_alloc(384U, 1U);
    if(!bridge.serial_rx[0] || !bridge.serial_rx[1]) return false;
    bridge.serial[0] = furi_hal_serial_control_acquire(FuriHalSerialIdLpuart);
    bridge.serial[1] = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(!bridge.serial[0] || !bridge.serial[1]) {
        for(unsigned i = 0; i < 2; ++i) {
            if(bridge.serial[i]) furi_hal_serial_control_release(bridge.serial[i]);
            bridge.serial[i] = NULL;
        }
        return false;
    }
    bridge.serial_initialized[0] = true;
    furi_hal_serial_init(bridge.serial[0], 115200U);
    bridge.serial_initialized[1] = !furi_hal_bus_is_enabled(FuriHalBusUSART1);
    if(bridge.serial_initialized[1])
        furi_hal_serial_init(bridge.serial[1], 115200U);
    else
        furi_hal_serial_set_br(bridge.serial[1], 115200U);
    furi_hal_serial_dma_rx_start(bridge.serial[0], test_sam_dma_rx, NULL, false);
    bridge.serial_rx_started[0] = true;
    furi_hal_serial_async_rx_start(bridge.serial[1], test_serial_rx, (void*)1U, false);
    bridge.serial_rx_started[1] = true;
    return true;
}

static void
    test_serial_rx(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    const unsigned index = (unsigned)(uintptr_t)context;
    if(!(event & FuriHalSerialRxEventData)) return;
    /* The byte must be consumed even when the USB queue is full. */
    uint8_t byte = furi_hal_serial_async_rx(handle);
    bridge.serial_rx_tick[index] = furi_get_tick();
    if(furi_stream_buffer_send(bridge.serial_rx[index], &byte, 1U, 0U) != 1U) test_fail();
    test_signal(index == 0U ? TEST_FLAG_SAM : TEST_FLAG_UHF);
}

static void test_sam_dma_rx(
    FuriHalSerialHandle* handle,
    FuriHalSerialRxEvent event,
    size_t size,
    void* context) {
    (void)context;
    if(!(event & (FuriHalSerialRxEventData | FuriHalSerialRxEventIdle))) return;
    uint8_t bytes[FURI_HAL_SERIAL_DMA_BUFFER_SIZE];
    while(size) {
        const size_t wanted = size < sizeof(bytes) ? size : sizeof(bytes);
        const size_t count = furi_hal_serial_dma_rx(handle, bytes, wanted);
        if(!count) break;
        bridge.serial_rx_tick[0] = furi_get_tick();
        if(furi_stream_buffer_send(bridge.serial_rx[0], bytes, count, 0U) != count) test_fail();
        size -= count;
    }
    test_signal(TEST_FLAG_SAM);
}

static bool test_send_usb(const TestMessage* message) {
    uint8_t* frame = bridge.tx_frame;
    const SeaderTestFrame packet = {
        .kind = message->kind,
        .port = message->port,
        .sequence = bridge.sequence++,
        .tick_ms = message->tick_ms,
        .payload = message->bytes,
        .length = message->length,
    };
    const size_t frame_len = seader_test_encode(frame, sizeof(bridge.tx_frame), &packet);
    if(!frame_len || !bridge.connected[message->cdc]) return false;
    while(furi_semaphore_acquire(bridge.cdc_done[message->cdc], 0U) == FuriStatusOk) {
    }
    for(size_t offset = 0; offset < frame_len;) {
        const uint16_t amount = frame_len - offset > CDC_DATA_SZ ? CDC_DATA_SZ :
                                                                   frame_len - offset;
        furi_hal_cdc_send(message->cdc, frame + offset, amount);
        if(furi_semaphore_acquire(bridge.cdc_done[message->cdc], 500U) != FuriStatusOk)
            return false;
        offset += amount;
    }
    return true;
}

static void test_dispatch(const SeaderTestFrame* frame) {
    if(frame->kind == SeaderTestKindVirtualRx) {
        if(furi_mutex_acquire(bridge.binding_mutex, 100U) != FuriStatusOk) {
            test_fail();
            return;
        }
        if(frame->port == SeaderTestPortSam && bridge.sam_rx && bridge.sam_thread) {
            if(furi_stream_buffer_send(bridge.sam_rx, frame->payload, frame->length, 0U) !=
               frame->length)
                test_fail();
            furi_thread_flags_set(furi_thread_get_id(bridge.sam_thread), WorkerEvtRxDone);
        } else if(frame->port == SeaderTestPortUhf && bridge.uhf_rx) {
            bridge.uhf_rx(bridge.uhf_context, frame->payload, frame->length);
        } else {
            test_fail();
        }
        furi_mutex_release(bridge.binding_mutex);
    } else if(frame->kind == SeaderTestKindPhysicalTx) {
        if(!bridge.live_mode) {
            test_fail();
            return;
        }
        const unsigned index = frame->port == SeaderTestPortSam ? 0U : 1U;
        if(frame->port < SeaderTestPortSam || frame->port > SeaderTestPortUhf ||
           !bridge.serial[index]) {
            test_fail();
            return;
        }
        if(furi_mutex_acquire(bridge.serial_tx_mutex[index], 100U) != FuriStatusOk) {
            test_fail();
            return;
        }
        if(!bridge.fallback_direct) {
            furi_hal_serial_tx(bridge.serial[index], frame->payload, frame->length);
            furi_hal_serial_tx_wait_complete(bridge.serial[index]);
        }
        furi_mutex_release(bridge.serial_tx_mutex[index]);
    } else if(
        frame->kind == SeaderTestKindControl && frame->port == SeaderTestPortControl &&
        frame->length >= 1U) {
        if(!bridge.mode_set && frame->payload[0] == 0x10U && frame->length == 1U) {
            bridge.live_mode = true;
            bridge.mode_set = true;
        } else if(
            !bridge.mode_set && frame->payload[0] == 0x11U && frame->length == 2U &&
            (frame->payload[1] == 2U || frame->payload[1] == 3U)) {
            bridge.live_mode = frame->payload[0] == 0x10U;
            bridge.replay_board_class = frame->payload[1];
            bridge.mode_set = true;
        } else if(frame->length == 1U) {
            if(furi_mutex_acquire(bridge.binding_mutex, 100U) != FuriStatusOk) {
                test_fail();
                return;
            }
            if(bridge.control) bridge.control(bridge.app, frame->payload[0]);
            furi_mutex_release(bridge.binding_mutex);
        }
    }
}

static void test_receive_cdc(unsigned port) {
    if(!bridge.connected[port]) {
        bridge.parsers[port].length = 0U;
        return;
    }
    uint8_t bytes[CDC_DATA_SZ];
    const int32_t count = furi_hal_cdc_receive(port, bytes, sizeof(bytes));
    bridge.cdc_last_count[port] = count;
    if(count > 0) {
        bridge.cdc_bytes[port] += (uint32_t)count;
        if(bridge.cdc_bytes[port] == (uint32_t)count) {
            const size_t copy = count < 8 ? (size_t)count : 8U;
            memcpy(bridge.cdc_first[port], bytes, copy);
        }
        for(int32_t i = 0; i < count; ++i) {
            SeaderTestFrame frame;
            const SeaderTestParseResult result =
                seader_test_parse_byte(&bridge.parsers[port], bytes[i], &frame);
            if(result == SeaderTestParseFrame) {
                bridge.cdc_frames[port]++;
                test_dispatch(&frame);
            }
            if(result == SeaderTestParseInvalid) test_fail();
        }
        if(count == (int32_t)sizeof(bytes))
            test_signal(port == 0U ? TEST_FLAG_CDC0 : TEST_FLAG_CDC1);
    }
}

static void test_receive_serial(unsigned index) {
    TestMessage message = {
        .cdc = 1U,
        .kind = SeaderTestKindPhysicalRx,
        .port = index == 0U ? SeaderTestPortSam : SeaderTestPortUhf,
    };
    message.length = furi_stream_buffer_receive(
        bridge.serial_rx[index], message.bytes, sizeof(message.bytes), 0U);
    message.tick_ms = bridge.serial_rx_tick[index];
    if(bridge.fallback_direct && message.length) {
        const SeaderTestFrame frame = {
            .kind = SeaderTestKindVirtualRx,
            .port = message.port,
            .payload = message.bytes,
            .length = message.length,
        };
        test_dispatch(&frame);
        if(message.length == sizeof(message.bytes))
            test_signal(index == 0U ? TEST_FLAG_SAM : TEST_FLAG_UHF);
        return;
    }
    if(message.length && furi_message_queue_put(bridge.tx, &message, 0U) != FuriStatusOk)
        test_fail();
    if(message.length == sizeof(message.bytes))
        test_signal(index == 0U ? TEST_FLAG_SAM : TEST_FLAG_UHF);
}

static int32_t test_worker(void* context) {
    (void)context;
    while(true) {
        const uint32_t flags = furi_thread_flags_wait(
            TEST_FLAG_CDC0 | TEST_FLAG_CDC1 | TEST_FLAG_STOP | TEST_FLAG_SAM | TEST_FLAG_UHF,
            FuriFlagWaitAny,
            20U);
        if(flags == FuriFlagErrorTimeout) continue;
        if(flags & FuriFlagError) {
            test_fail();
            break;
        }
        if(flags & TEST_FLAG_STOP) break;
        if(flags & TEST_FLAG_CDC0) test_receive_cdc(0U);
        if(flags & TEST_FLAG_CDC1) test_receive_cdc(1U);
        if(flags & TEST_FLAG_SAM) test_receive_serial(0U);
        if(flags & TEST_FLAG_UHF) test_receive_serial(1U);
    }
    return 0;
}

static int32_t test_tx_worker(void* context) {
    (void)context;
    while(!bridge.stopping) {
        if(furi_message_queue_get(bridge.tx, &bridge.tx_message, 100U) == FuriStatusOk &&
           !test_send_usb(&bridge.tx_message))
            test_fail();
    }
    return 0;
}

bool seader_test_bridge_start(void) {
    memset(&bridge, 0, sizeof(bridge));
    bridge.tx = furi_message_queue_alloc(4U, sizeof(TestMessage));
    bridge.cdc_done[0] = furi_semaphore_alloc(1U, 0U);
    bridge.cdc_done[1] = furi_semaphore_alloc(1U, 0U);
    bridge.binding_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    bridge.serial_tx_mutex[0] = furi_mutex_alloc(FuriMutexTypeNormal);
    bridge.serial_tx_mutex[1] = furi_mutex_alloc(FuriMutexTypeNormal);
    if(!bridge.tx || !bridge.cdc_done[0] || !bridge.cdc_done[1] || !bridge.binding_mutex ||
       !bridge.serial_tx_mutex[0] || !bridge.serial_tx_mutex[1])
        return false;
    bridge.cli = furi_record_open(RECORD_CLI_VCP);
    bridge.previous_usb = furi_hal_usb_get_config();
    furi_hal_usb_unlock();
    cli_vcp_disable(bridge.cli);
    if(!furi_hal_usb_set_config(&usb_cdc_dual, NULL)) return false;
    bridge.thread = furi_thread_alloc_ex("SeaderTestUSB", 2048U, test_worker, NULL);
    bridge.tx_thread = furi_thread_alloc_ex("SeaderTestTx", 1536U, test_tx_worker, NULL);
    if(!bridge.thread || !bridge.tx_thread) return false;
    furi_thread_start(bridge.thread);
    bridge.thread_started = true;
    furi_thread_start(bridge.tx_thread);
    bridge.tx_thread_started = true;
    furi_hal_cdc_set_callbacks(0U, &test_cdc_callbacks, &cdc_port_ids[0]);
    furi_hal_cdc_set_callbacks(1U, &test_cdc_callbacks, &cdc_port_ids[1]);
    return true;
}

void seader_test_bridge_stop(void) {
    furi_hal_cdc_set_callbacks(0U, NULL, NULL);
    furi_hal_cdc_set_callbacks(1U, NULL, NULL);
    bridge.stopping = true;
    for(unsigned i = 0; i < 2; ++i) {
        if(bridge.serial[i] && bridge.serial_rx_started[i]) {
            if(i == 0U)
                furi_hal_serial_dma_rx_stop(bridge.serial[i]);
            else
                furi_hal_serial_async_rx_stop(bridge.serial[i]);
            bridge.serial_rx_started[i] = false;
        }
    }
    if(bridge.thread) {
        if(bridge.thread_started) {
            test_signal(TEST_FLAG_STOP);
            furi_thread_join(bridge.thread);
        }
        furi_thread_free(bridge.thread);
        bridge.thread = NULL;
    }
    if(bridge.tx_thread) {
        if(bridge.tx_thread_started) furi_thread_join(bridge.tx_thread);
        furi_thread_free(bridge.tx_thread);
    }
    for(unsigned i = 0; i < 2; ++i) {
        if(bridge.serial[i]) {
            if(bridge.serial_initialized[i]) furi_hal_serial_deinit(bridge.serial[i]);
            furi_hal_serial_control_release(bridge.serial[i]);
        }
        if(bridge.serial_rx[i]) furi_stream_buffer_free(bridge.serial_rx[i]);
    }
    if(bridge.previous_usb) furi_hal_usb_set_config(bridge.previous_usb, NULL);
    if(bridge.cli) {
        cli_vcp_enable(bridge.cli);
        furi_record_close(RECORD_CLI_VCP);
    }
    for(unsigned i = 0; i < 2; ++i) {
        if(bridge.cdc_done[i]) furi_semaphore_free(bridge.cdc_done[i]);
    }
    if(bridge.binding_mutex) furi_mutex_free(bridge.binding_mutex);
    for(unsigned i = 0; i < 2; ++i) {
        if(bridge.serial_tx_mutex[i]) furi_mutex_free(bridge.serial_tx_mutex[i]);
    }
    if(bridge.tx) furi_message_queue_free(bridge.tx);
    memset(&bridge, 0, sizeof(bridge));
}

bool seader_test_bridge_virtual_tx(uint8_t port, const uint8_t* data, size_t length) {
    if(!bridge.tx || !data || !length || length > SEADER_TEST_MAX_PAYLOAD) return false;
    if(bridge.fallback_direct) {
        const unsigned index = port == SeaderTestPortSam ? 0U : 1U;
        if(port < SeaderTestPortSam || port > SeaderTestPortUhf || !bridge.serial[index])
            return false;
        if(furi_mutex_acquire(bridge.serial_tx_mutex[index], 100U) != FuriStatusOk) return false;
        furi_hal_serial_tx(bridge.serial[index], data, length);
        furi_hal_serial_tx_wait_complete(bridge.serial[index]);
        furi_mutex_release(bridge.serial_tx_mutex[index]);
        return true;
    }
    if(!bridge.connected[0] || bridge.failed) return false;
    TestMessage message = {
        .cdc = 0U,
        .kind = SeaderTestKindVirtualTx,
        .port = port,
        .length = length,
        .tick_ms = furi_get_tick()};
    memcpy(message.bytes, data, length);
    if(furi_message_queue_put(bridge.tx, &message, 0U) != FuriStatusOk) {
        test_fail();
        return false;
    }
    return true;
}

void seader_test_bridge_bind_sam(FuriStreamBuffer* stream, FuriThread* thread) {
    furi_mutex_acquire(bridge.binding_mutex, FuriWaitForever);
    bridge.sam_rx = stream;
    bridge.sam_thread = thread;
    furi_mutex_release(bridge.binding_mutex);
}

void seader_test_bridge_unbind_sam(void) {
    furi_mutex_acquire(bridge.binding_mutex, FuriWaitForever);
    bridge.sam_rx = NULL;
    bridge.sam_thread = NULL;
    furi_mutex_release(bridge.binding_mutex);
}

void seader_test_bridge_bind_uhf(void* context, void (*rx)(void*, const uint8_t*, size_t)) {
    furi_mutex_acquire(bridge.binding_mutex, FuriWaitForever);
    bridge.uhf_context = context;
    bridge.uhf_rx = rx;
    furi_mutex_release(bridge.binding_mutex);
}

void seader_test_bridge_unbind_uhf(void* context) {
    furi_mutex_acquire(bridge.binding_mutex, FuriWaitForever);
    if(bridge.uhf_context == context) {
        bridge.uhf_context = NULL;
        bridge.uhf_rx = NULL;
    }
    furi_mutex_release(bridge.binding_mutex);
}

bool seader_test_bridge_ready(void) {
    if(bridge.connected[0] && bridge.connected[1] && bridge.mode_set && !bridge.failed)
        bridge.active = true;
    return bridge.active;
}

bool seader_test_bridge_replay_mode(void) {
    return bridge.mode_set && !bridge.live_mode;
}

uint8_t seader_test_bridge_replay_board_class(void) {
    return bridge.replay_board_class;
}

bool seader_test_bridge_open_live_serial(void) {
    if(!bridge.mode_set || bridge.failed) return false;
    if(!bridge.live_mode || bridge.serial[0]) return true;
    if(test_open_serial()) return true;
    test_fail();
    return false;
}

bool seader_test_bridge_faulted(void) {
    return bridge.failed;
}

void seader_test_bridge_dump_startup(void) {
    char line[256];
    const int length = snprintf(
        line,
        sizeof(line),
        "connected=%u,%u rx=%lu,%lu frames=%lu,%lu bytes=%lu,%lu last=%ld,%ld first0=%02x%02x%02x%02x first1=%02x%02x%02x%02x mode=%u active=%u failed=%u dtr=%u,%u\n",
        bridge.connected[0],
        bridge.connected[1],
        (unsigned long)bridge.cdc_rx_calls[0],
        (unsigned long)bridge.cdc_rx_calls[1],
        (unsigned long)bridge.cdc_frames[0],
        (unsigned long)bridge.cdc_frames[1],
        (unsigned long)bridge.cdc_bytes[0],
        (unsigned long)bridge.cdc_bytes[1],
        (long)bridge.cdc_last_count[0],
        (long)bridge.cdc_last_count[1],
        bridge.cdc_first[0][0],
        bridge.cdc_first[0][1],
        bridge.cdc_first[0][2],
        bridge.cdc_first[0][3],
        bridge.cdc_first[1][0],
        bridge.cdc_first[1][1],
        bridge.cdc_first[1][2],
        bridge.cdc_first[1][3],
        bridge.mode_set,
        bridge.active,
        bridge.failed,
        furi_hal_cdc_get_ctrl_line_state(0U),
        furi_hal_cdc_get_ctrl_line_state(1U));
    if(length <= 0) return;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX);
    Stream* stream = buffered_file_stream_alloc(storage);
    if(buffered_file_stream_open(
           stream, APP_DATA_PATH("usb_test_startup.txt"), FSAM_READ_WRITE, FSOM_CREATE_ALWAYS)) {
        stream_write(stream, (const uint8_t*)line, (size_t)length);
    }
    buffered_file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
}

void seader_test_bridge_bind_app(void* app, void (*control)(void*, uint8_t)) {
    furi_mutex_acquire(bridge.binding_mutex, FuriWaitForever);
    bridge.app = app;
    bridge.control = control;
    furi_mutex_release(bridge.binding_mutex);
}

void seader_test_bridge_event(uint8_t code, const uint8_t* data, size_t length) {
    if(!bridge.tx || length > SEADER_TEST_MAX_PAYLOAD - 1U) return;
    TestMessage message = {
        .cdc = 0U, .kind = SeaderTestKindEvent, .port = SeaderTestPortEvent, .length = length + 1U};
    message.tick_ms = furi_get_tick();
    message.bytes[0] = code;
    if(length) memcpy(message.bytes + 1U, data, length);
    if(furi_message_queue_put(bridge.tx, &message, 0U) != FuriStatusOk) test_fail();
}
#endif
