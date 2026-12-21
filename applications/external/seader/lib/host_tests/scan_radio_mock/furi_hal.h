#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct FuriHalSerialHandle FuriHalSerialHandle;
typedef uint32_t FuriHalSerialRxEvent;
typedef void (*FuriHalSerialRxCallback)(
    FuriHalSerialHandle* serial, FuriHalSerialRxEvent event, void* context);
enum {FuriHalSerialRxEventData = 1, FuriHalSerialIdUsart = 1, FuriHalBusUSART1 = 1};
bool furi_hal_serial_control_is_busy(int id);
FuriHalSerialHandle* furi_hal_serial_control_acquire(int id);
void furi_hal_serial_control_release(FuriHalSerialHandle* serial);
bool furi_hal_bus_is_enabled(int bus);
void furi_hal_serial_init(FuriHalSerialHandle* serial, uint32_t baud);
void furi_hal_serial_set_br(FuriHalSerialHandle* serial, uint32_t baud);
void furi_hal_serial_deinit(FuriHalSerialHandle* serial);
void furi_hal_serial_async_rx_start(
    FuriHalSerialHandle* serial,
    FuriHalSerialRxCallback callback,
    void* context,
    bool report_errors);
void furi_hal_serial_async_rx_stop(FuriHalSerialHandle* serial);
uint8_t furi_hal_serial_async_rx(FuriHalSerialHandle* serial);
void furi_hal_serial_tx(FuriHalSerialHandle* serial, const uint8_t* data, size_t len);
void furi_hal_serial_tx_wait_complete(FuriHalSerialHandle* serial);
