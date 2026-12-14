#include "zb_lm1a_uart.h"
#include <string.h>

/* ISR 只搬运字节，解析及 UI 更新全部在应用线程进行。 */
static void rx_callback(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* ctx) {
    ZbUart* u = ctx;
    if(event & FuriHalSerialRxEventData) {
        uint8_t byte = furi_hal_serial_async_rx(handle);
        u->rx_bytes++;
        if(furi_stream_buffer_send(u->rx, &byte, 1, 0) != 1) u->dropped++;
    }
    if(event & (FuriHalSerialRxEventFrameError | FuriHalSerialRxEventNoiseError |
                FuriHalSerialRxEventOverrunError | FuriHalSerialRxEventParityError)) {
        u->uart_errors++;
    }
}

static void transmit(ZbUart* u, const uint8_t* data, size_t size) {
    if(!u->serial) return;
    furi_hal_serial_tx(u->serial, data, size);
    furi_hal_serial_tx_wait_complete(u->serial);
    u->tx_bytes += size;
}

void zb_uart_hold_sleep(void) {
    /* Preload output low before switching mode; do not momentarily wake it. */
    furi_hal_gpio_write(&gpio_ibutton, false);
    furi_hal_gpio_init(&gpio_ibutton, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);
    furi_hal_gpio_write(&gpio_ibutton, false);
}

bool zb_uart_open(ZbUart* u, uint32_t baud) {
    memset(u, 0, sizeof(*u));
    u->serial = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(!u->serial) return false;
    u->rx = furi_stream_buffer_alloc(512, 1);
    furi_hal_serial_init(u->serial, baud);
    furi_hal_serial_async_rx_start(u->serial, rx_callback, u, true);
    zb_uart_hold_sleep();
    furi_hal_gpio_write(&gpio_ibutton, true);
    return true;
}

static void send_read_reg(ZbUart* u, uint16_t reg) {
    uint8_t bytes[5];
    size_t n = zb_command_read(reg, bytes);
    transmit(u, bytes, n);
}

void zb_uart_sync(ZbUart* u) {
    const uint8_t byte = 0x55;
    transmit(u, &byte, 1);
}

void zb_uart_read_status(ZbUart* u) {
    send_read_reg(u, 0x0000);
}

void zb_uart_read_hardware(ZbUart* u) {
    send_read_reg(u, 0x000A);
}

void zb_uart_read_software(ZbUart* u) {
    send_read_reg(u, 0x000C);
}

void zb_uart_read_voltage(ZbUart* u) {
    send_read_reg(u, 0x0006);
}

void zb_uart_aim(ZbUart* u, bool enable) {
    uint8_t bytes[9];
    size_t n = zb_command_write(0x01BE, enable ? 1 : 0, bytes);
    transmit(u, bytes, n);
}

void zb_uart_measure_mode(ZbUart* u, ZbMeasureMode mode) {
    uint8_t bytes[9];
    size_t n = zb_command_write(0x0020, (uint16_t)mode, bytes);
    transmit(u, bytes, n);
}

void zb_uart_measure(ZbUart* u, bool continuous) {
    zb_uart_measure_mode(u, continuous ? ZbMeasureContAuto : ZbMeasureSingleAuto);
}

void zb_uart_stop(ZbUart* u) {
    const uint8_t stop = 0x58;
    transmit(u, &stop, 1);
}

bool zb_uart_poll(ZbUart* u, ZbFrame* frame) {
    uint8_t byte;
    uint32_t now = furi_get_tick();
    /* 截断帧超时后重新同步；不影响累计诊断计数。 */
    if(u->parser.used && now - u->last_rx_tick > furi_ms_to_ticks(200)) {
        u->parser.used = 0;
    }
    while(furi_stream_buffer_receive(u->rx, &byte, 1, 0) == 1) {
        u->last_rx_tick = now;
        if(zb_parser_feed(&u->parser, byte, frame)) return true;
    }
    return false;
}

void zb_uart_close(ZbUart* u) {
    if(!u->serial) return;
    zb_uart_stop(u);
    zb_uart_aim(u, false);
    furi_delay_ms(30);
    furi_hal_gpio_write(&gpio_ibutton, false);
    /* 保持输出低电平直至下一位使用者配置，避免浮空重新唤醒。 */
    furi_hal_serial_async_rx_stop(u->serial);
    furi_hal_serial_deinit(u->serial);
    furi_hal_serial_control_release(u->serial);
    furi_stream_buffer_free(u->rx);
    u->serial = NULL;
}
