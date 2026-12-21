/*
 * Output sinks: USB CDC stream and SD card file.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <furi.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---- USB ----------------------------------------------------------------
 * Switches USB to the dual CDC configuration: interface 0 stays the Flipper
 * CLI (qFlipper keeps working), interface 1 carries the random stream. The
 * previous USB configuration is restored on free. */

#define USB_OUT_CHANNEL  1
#define USB_OUT_PKT_SIZE 64

typedef struct UsbOut UsbOut;

/* Thread flags raised on the worker thread by USB callbacks */
typedef struct {
    FuriThreadId thread;
    uint32_t flag_tx_done;
    uint32_t flag_rx;
    uint32_t flag_line;
} UsbOutNotify;

UsbOut* usb_out_alloc(const UsbOutNotify* notify);
void usb_out_free(UsbOut* usb);

/* The host opened the port (DTR set). */
bool usb_out_host_ready(UsbOut* usb);
/* Whether the last packet is still in flight. */
bool usb_out_busy(UsbOut* usb);
/* Call when flag_tx_done arrives. */
void usb_out_tx_done(UsbOut* usb);
/* Call when flag_line arrives: a new host session resets the in-flight state. */
void usb_out_line_changed(UsbOut* usb);
/* Call when flag_rx arrives: host-to-device data is read and ignored in M1. */
void usb_out_drain_rx(UsbOut* usb);
/* Send up to USB_OUT_PKT_SIZE bytes. Returns false if busy or host absent. */
bool usb_out_send(UsbOut* usb, const uint8_t* data, size_t len);

/* ---- SD card -------------------------------------------------------------- */

typedef struct SdOut SdOut;

/* Creates /ext/apps_data/ultra_entropy/<prefix>_YYYYMMDD_HHMMSS.bin.
 * The file name (without directory) is copied to name_out. NULL on error. */
SdOut* sd_out_open(const char* prefix, char* name_out, size_t name_len);
bool sd_out_write(SdOut* sd, const uint8_t* data, size_t len);
void sd_out_close(SdOut* sd);

/* ---- CryptoPro external gamma ---------------------------------------------
 * Creates /ext/apps_data/ultra_entropy/gamma_<set>/ with kpim (the set
 * number), db1/kis_1 and db2/kis_1. Every write goes to both files. The
 * directory name (without the parent) is copied to name_out. NULL on error
 * or if the directory already exists. */

typedef struct GammaOut GammaOut;

GammaOut* gamma_out_open(const char* set, char* name_out, size_t name_len);
bool gamma_out_write(GammaOut* g, const uint8_t* data, size_t len);
/* keep = false removes the whole directory: an unfinished set is not left
 * on the card. */
void gamma_out_close(GammaOut* g, bool keep);
