// The internal CC1101 as a D-STAR modem front end: GFSK (BT 0.5), 4800 baud,
// minimum deviation (1.587 kHz with the 26 MHz crystal), 58 kHz filter,
// asynchronous serial mode (data on GDO0; GDO2 drives the antenna switch).
#pragma once

#include <furi.h>
#include "core/dstar_tx.h"

typedef struct DsRadio DsRadio;

// Called from the capture interrupt for each run of the demodulated line.
typedef void (*DsRadioRunCallback)(void* ctx, bool level, uint32_t duration_us);

// PA table values for the power settings (433 MHz column of TI's table).
typedef enum {
    DsPowerM30, // -30 dBm
    DsPowerM20,
    DsPowerM15,
    DsPowerM10,
    DsPower0,
    DsPowerP5,
    DsPowerP10, // +10 dBm
    DsPowerCount,
} DsPower;
extern const char* const ds_power_names[DsPowerCount];

DsRadio* ds_radio_alloc(void);
void ds_radio_free(DsRadio* radio);
bool ds_radio_open(DsRadio* radio); // internal CC1101
void ds_radio_close(DsRadio* radio);

// Tune (Hz, correction already applied by the caller). Returns the tuned frequency, 0 if refused.
uint32_t ds_radio_tune(DsRadio* radio, uint32_t hz);
void ds_radio_set_power(DsRadio* radio, DsPower power);

bool ds_radio_start_rx(DsRadio* radio, DsRadioRunCallback cb, void* ctx);
void ds_radio_stop_rx(DsRadio* radio);
bool ds_radio_rx_running(const DsRadio* radio);

// Transmit what `tx` produces (it must be begun). Refuses frequencies outside
// 420-450 MHz or the firmware's TX ranges. Returns false if it didn't key up.
bool ds_radio_start_tx(DsRadio* radio, DStarTx* tx);
// Transmit any (level, duration) run stream, e.g. CW identification. Same frequency rules.
// lead_level: the opposite of the stream's first level (the async engine drops the first run).
typedef bool (*DsRadioRunSource)(void* src, bool* level, uint32_t* duration_us);
bool ds_radio_start_tx_runs(DsRadio* radio, DsRadioRunSource next, void* src, bool lead_level);
bool ds_radio_tx_done(DsRadio* radio);
void ds_radio_stop_tx(DsRadio* radio);
bool ds_radio_tx_running(const DsRadio* radio);

float ds_radio_rssi(DsRadio* radio);
// The demodulator's carrier offset estimate (FREQEST), Hz, while receiving.
int32_t ds_radio_freqest_hz(DsRadio* radio);
// True if TX would be allowed on this frequency.
bool ds_radio_tx_frequency_ok(uint32_t hz);
