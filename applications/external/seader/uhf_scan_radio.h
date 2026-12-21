#pragma once

#include "uhf_scan_protocol.h"
#include "uhf_settings_fal/interface.h"

typedef struct SeaderUhfScanRadio SeaderUhfScanRadio;
typedef void (*SeaderUhfScanRadioEvent)(void* context, const SeaderUhfScanEvent* event);

SeaderUhfScanRadio* seader_uhf_scan_radio_alloc(void);
// `cancel`, when not NULL and set, abandons setup between commands; the UART is then closed.
void seader_uhf_scan_radio_free(SeaderUhfScanRadio* radio);
bool seader_uhf_scan_radio_open(
    SeaderUhfScanRadio* radio,
    const SeaderUhfSettings* scan,
    const SeaderUhfSettings* ordinary,
    const volatile bool* cancel);
bool seader_uhf_scan_radio_start(SeaderUhfScanRadio* radio);
size_t seader_uhf_scan_radio_drain(
    SeaderUhfScanRadio* radio,
    SeaderUhfScanRadioEvent callback,
    void* context,
    size_t max_bytes);
// Continues delivering tag events until Stop ACK or timeout; always tries RF off.
bool seader_uhf_scan_radio_stop(
    SeaderUhfScanRadio* radio,
    SeaderUhfScanRadioEvent callback,
    void* context);
bool seader_uhf_scan_radio_restore(SeaderUhfScanRadio* radio);
bool seader_uhf_scan_radio_hunt(SeaderUhfScanRadio* radio, const uint8_t* epc, size_t epc_len);
bool seader_uhf_scan_radio_clear_select(SeaderUhfScanRadio* radio);
bool seader_uhf_scan_radio_read_tid(
    SeaderUhfScanRadio* radio,
    const uint8_t* epc,
    size_t epc_len,
    uint8_t* tid,
    size_t tid_cap,
    size_t* tid_len);
uint32_t seader_uhf_scan_radio_overruns(const SeaderUhfScanRadio* radio);
uint32_t seader_uhf_scan_radio_invalid_frames(const SeaderUhfScanRadio* radio);
bool seader_uhf_scan_radio_close(SeaderUhfScanRadio* radio);
/* Seconds of an inventory the module has not answered at all. A live module reports every
   round, tag or not. */
uint8_t seader_uhf_scan_radio_silent_restarts(const SeaderUhfScanRadio* radio);
/* True when the module can be left powered: RF-off is acknowledged and no select mask of
   ours is left on it. */
bool seader_uhf_scan_radio_is_off(const SeaderUhfScanRadio* radio);
const char* seader_uhf_scan_radio_last_error(const SeaderUhfScanRadio* radio);
