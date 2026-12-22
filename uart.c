#include "seader_i.h"
#include "trace_log.h"
#include "uart_rx_logic.h"
#ifdef SEADER_USB_TEST_MODE
#include "usb_test_bridge.h"
#include "usb_test_protocol.h"
#endif

#define TAG                              "SeaderUART"
#define BAUDRATE_DEFAULT                 115200
#define SEADER_UART_WORKER_STACK_SIZE    (3U * 1024U)
#define SEADER_UART_TX_WORKER_STACK_SIZE (1024U)
#define SEADER_UART_TX_QUEUE_DEPTH       (2U)

static void seader_uart_on_irq_rx_dma_cb(
    FuriHalSerialHandle* handle,
    FuriHalSerialRxEvent ev,
    size_t size,
    void* context) {
    SeaderUartBridge* seader_uart = (SeaderUartBridge*)context;
    if(ev & (FuriHalSerialRxEventData | FuriHalSerialRxEventIdle)) {
        uint8_t data[FURI_HAL_SERIAL_DMA_BUFFER_SIZE] = {0};
        while(size) {
            size_t ret = furi_hal_serial_dma_rx(
                handle,
                data,
                (size > FURI_HAL_SERIAL_DMA_BUFFER_SIZE) ? FURI_HAL_SERIAL_DMA_BUFFER_SIZE : size);
            if(ret == 0U) {
                seader_uart->rx_overflow = true;
                break;
            }
            if(furi_stream_buffer_send(seader_uart->rx_stream, data, ret, 0) != ret) {
                seader_uart->rx_overflow = true;
            }
            size -= ret;
        };
        furi_thread_flags_set(furi_thread_get_id(seader_uart->thread), WorkerEvtRxDone);
    }
}

void seader_uart_disable(SeaderUartBridge* seader_uart) {
    furi_assert(seader_uart);
    furi_thread_flags_set(furi_thread_get_id(seader_uart->thread), WorkerEvtStop);
    furi_thread_join(seader_uart->thread);
    furi_thread_free(seader_uart->thread);
    // No worker can still be using a pending retry or partial reply.
    seader_t_1_reset(seader_uart);
    free(seader_uart);
}

void seader_uart_serial_init(SeaderUartBridge* seader_uart, uint8_t uart_ch) {
    furi_assert(!seader_uart->serial_handle);

    seader_uart->serial_handle = furi_hal_serial_control_acquire(uart_ch);
    furi_assert(seader_uart->serial_handle);

    furi_hal_serial_init(seader_uart->serial_handle, BAUDRATE_DEFAULT);
    furi_hal_serial_dma_rx_start(
        seader_uart->serial_handle, seader_uart_on_irq_rx_dma_cb, seader_uart, false);
}

void seader_uart_set_sam_lines(SeaderUartBridge* seader_uart, bool attached) {
    furi_assert(seader_uart);
    if(!seader_uart->serial_handle) return;
    // The directions are an enumeration, not flags: one call for each line.
    if(attached) {
        furi_hal_serial_enable_direction(seader_uart->serial_handle, FuriHalSerialDirectionTx);
        furi_hal_serial_enable_direction(seader_uart->serial_handle, FuriHalSerialDirectionRx);
    } else {
        furi_hal_serial_tx_wait_complete(seader_uart->serial_handle);
        furi_hal_serial_disable_direction(seader_uart->serial_handle, FuriHalSerialDirectionRx);
        furi_hal_serial_disable_direction(seader_uart->serial_handle, FuriHalSerialDirectionTx);
    }
}

void seader_uart_serial_deinit(SeaderUartBridge* seader_uart) {
    furi_assert(seader_uart->serial_handle);
    furi_hal_serial_deinit(seader_uart->serial_handle);
    furi_hal_serial_control_release(seader_uart->serial_handle);
    seader_uart->serial_handle = NULL;
}

size_t seader_uart_process_buffer(Seader* seader, uint8_t* cmd, size_t cmd_len) {
    if(cmd_len < 2) {
        return cmd_len;
    }

    size_t consumed = 0;
    do {
        consumed = seader_ccid_process(seader, cmd, cmd_len);

        if(consumed > 0) {
            cmd_len = seader_uart_rx_discard_consumed(cmd, cmd_len, consumed);
        }
    } while(consumed > 0 && cmd_len > 0);
    return cmd_len;
}

int32_t seader_uart_worker(void* context) {
    SeaderUartBridge* seader_uart = (SeaderUartBridge*)context;
    Seader* seader = seader_uart->owner;
    furi_thread_set_current_priority(FuriThreadPriorityHighest);

    memcpy(&seader_uart->cfg, &seader_uart->cfg_new, sizeof(SeaderUartConfig));

    seader_uart->rx_stream = furi_stream_buffer_alloc(SEADER_UART_RX_BUF_SIZE, 1);
    seader_uart->tx_queue =
        furi_message_queue_alloc(SEADER_UART_TX_QUEUE_DEPTH, sizeof(SeaderUartTxFrame));

    seader_uart->tx_thread = furi_thread_alloc_ex(
        "SeaderUartTxWorker", SEADER_UART_TX_WORKER_STACK_SIZE, seader_uart_tx_thread, seader_uart);

#ifdef SEADER_USB_TEST_MODE
    seader_test_bridge_bind_sam(seader_uart->rx_stream, seader_uart->thread);
#else
    seader_uart_serial_init(seader_uart, seader_uart->cfg.uart_ch);
    furi_hal_serial_set_br(seader_uart->serial_handle, seader_uart->cfg.baudrate);
#endif

    furi_thread_start(seader_uart->tx_thread);

    uint8_t cmd[SEADER_UART_RX_BUF_SIZE];
    size_t cmd_len = 0;

    while(1) {
        seader_sam_poll_startup(seader);
        seader_ccid_poll_timeouts(seader, seader_uart);
        uint32_t events =
            furi_thread_flags_wait(WORKER_ALL_RX_EVENTS, FuriFlagWaitAny, furi_ms_to_ticks(1000U));
        if(events == FuriFlagErrorTimeout) {
            seader_ccid_poll_timeouts(seader, seader_uart);
            continue;
        }
        if(events & FuriFlagError) {
            SEADER_LOG_E(
                TAG,
                "RX worker flag error events=0x%08lx thread=%p tx_thread=%p",
                (unsigned long)events,
                (void*)seader_uart->thread,
                (void*)seader_uart->tx_thread);
            break;
        }
        if(events & WorkerEvtStop) {
            memset(cmd, 0, cmd_len);
            cmd_len = 0;
            break;
        }
        if(events & WorkerEvtSamCheck) {
            // Whatever was half received belongs to the bridge's previous power state.
            cmd_len = 0;
            furi_stream_buffer_reset(seader_uart->rx_stream);
            seader_ccid_check_for_sam(seader_uart);
            continue;
        }
        if(events & (WorkerEvtRxDone | WorkerEvtSamTxComplete)) {
            if(seader_uart->rx_overflow) {
                SEADER_LOG_W(TAG, "RX overflow; discarding partial CCID frame");
                seader_uart->rx_overflow = false;
                cmd_len = 0;
                furi_stream_buffer_reset(seader_uart->rx_stream);
                continue;
            }
            if(cmd_len >= sizeof(cmd)) {
                SEADER_LOG_I(TAG, "RX buffer full, resetting");
                memset(cmd, 0, sizeof(cmd));
                cmd_len = 0;
            }

            size_t len = furi_stream_buffer_receive(
                seader_uart->rx_stream, cmd + cmd_len, sizeof(cmd) - cmd_len, 0);
            if(len > 0) {
#ifdef SEADER_USB_TEST_TRACE_UART
                const uint16_t rx_crc = seader_test_crc16(cmd + cmd_len, len);
                const uint8_t rx_note[] = {
                    (uint8_t)len,
                    (uint8_t)(len >> 8),
                    (uint8_t)cmd_len,
                    cmd[cmd_len],
                    len > 1U ? cmd[cmd_len + 1U] : 0U,
                    (uint8_t)rx_crc,
                    (uint8_t)(rx_crc >> 8),
                };
                seader_test_bridge_event(4U, rx_note, sizeof(rx_note));
#endif
                uint32_t delay_ms = seader_uart_rx_inter_chunk_delay_ms(len);
                if(delay_ms > 0U) {
                    furi_delay_ms(delay_ms);
                }

                cmd_len += len;
                cmd_len = seader_uart_process_buffer(seader, cmd, cmd_len);
#ifdef SEADER_USB_TEST_TRACE_UART
                const uint8_t parsed_note[] = {(uint8_t)cmd_len, (uint8_t)(cmd_len >> 8)};
                seader_test_bridge_event(5U, parsed_note, sizeof(parsed_note));
#endif
            }
        }
    }
    furi_thread_flags_set(furi_thread_get_id(seader_uart->tx_thread), WorkerEvtTxStop);
    furi_thread_join(seader_uart->tx_thread);
    furi_thread_free(seader_uart->tx_thread);

    // the last frame leaves the line before the port is closed
#ifdef SEADER_USB_TEST_MODE
    seader_test_bridge_unbind_sam();
#else
    furi_hal_serial_tx_wait_complete(seader_uart->serial_handle);
    seader_uart_serial_deinit(seader_uart);
#endif

    seader_sam_release_probe(seader);
    furi_stream_buffer_free(seader_uart->rx_stream);
    furi_message_queue_free(seader_uart->tx_queue);
    return 0;
}

bool seader_uart_tx_enqueue(SeaderUartBridge* seader_uart, const uint8_t* data, size_t len) {
    if(!seader_uart || !seader_uart->tx_queue || !seader_uart->tx_thread) {
        return false;
    }

    SeaderUartTxFrame frame = {0};
    if(!seader_uart_tx_frame_copy(&frame, data, len, SEADER_UART_RX_BUF_SIZE)) {
        return false;
    }

    if(furi_message_queue_put(seader_uart->tx_queue, &frame, FuriWaitForever) != FuriStatusOk) {
        return false;
    }

    furi_thread_flags_set(furi_thread_get_id(seader_uart->tx_thread), WorkerEvtSamRx);
    return true;
}

SeaderUartBridge* seader_uart_enable(SeaderUartConfig* cfg, Seader* seader) {
    SeaderUartBridge* seader_uart = calloc(1, sizeof(SeaderUartBridge));
    seader_uart->owner = seader;

    seader_uart->T = 1;
    seader_t_1_reset(seader_uart);

    memcpy(&(seader_uart->cfg_new), cfg, sizeof(SeaderUartConfig));

    seader_uart->thread = furi_thread_alloc_ex(
        "SeaderUartWorker", SEADER_UART_WORKER_STACK_SIZE, seader_uart_worker, seader_uart);

    seader->uart = seader_uart;
    seader->worker->uart = seader_uart;
    furi_thread_start(seader_uart->thread);
    return seader_uart;
}

int32_t seader_uart_tx_thread(void* context) {
    SeaderUartBridge* seader_uart = (SeaderUartBridge*)context;
#ifdef SEADER_USB_TEST_MODE
    Seader* seader = seader_uart->owner;
#endif

    furi_thread_set_current_priority(FuriThreadPriorityHighest);
    while(1) {
        uint32_t events =
            furi_thread_flags_wait(WORKER_ALL_TX_EVENTS, FuriFlagWaitAny, FuriWaitForever);
        if(events & FuriFlagError) {
            SEADER_LOG_E(
                TAG,
                "TX worker flag error events=0x%08lx serial_handle=%p",
                (unsigned long)events,
                (void*)seader_uart->serial_handle);
            break;
        }
        if(events & (WorkerEvtSamRx | WorkerEvtTxStop)) {
            SeaderUartTxFrame frame = {0};
            while(seader_uart->tx_queue &&
                  furi_message_queue_get(seader_uart->tx_queue, &frame, 0) == FuriStatusOk) {
#ifdef SEADER_USB_TEST_MODE
                if(!seader_test_bridge_virtual_tx(SeaderTestPortSam, frame.data, frame.len)) {
                    SEADER_LOG_E(TAG, "USB test SAM transport failed");
                    seader->usb_test_transport_failed = true;
                }
#else
                furi_hal_serial_tx(seader_uart->serial_handle, frame.data, frame.len);
#endif
            }
        }
        if(events & WorkerEvtTxStop) break;
    }
    return 0;
}

void seader_uart_get_config(SeaderUartBridge* seader_uart, SeaderUartConfig* cfg) {
    furi_assert(seader_uart);
    furi_assert(cfg);
    memcpy(cfg, &(seader_uart->cfg_new), sizeof(SeaderUartConfig));
}

void seader_uart_get_state(SeaderUartBridge* seader_uart, SeaderUartState* st) {
    furi_assert(seader_uart);
    furi_assert(st);
    memcpy(st, &(seader_uart->st), sizeof(SeaderUartState));
}

SeaderUartBridge* seader_uart_alloc(Seader* seader) {
    SeaderUartConfig cfg = {.uart_ch = FuriHalSerialIdLpuart, .baudrate = BAUDRATE_DEFAULT};
    SeaderUartState uart_state;
    SeaderUartBridge* seader_uart;

    SEADER_VERBOSE_I(TAG, "Enable UART");
    seader_uart = seader_uart_enable(&cfg, seader);

    seader_uart_get_config(seader_uart, &cfg);
    seader_uart_get_state(seader_uart, &uart_state);
    return seader_uart;
}

void seader_uart_free(SeaderUartBridge* seader_uart) {
    seader_uart_disable(seader_uart);
}
