#pragma once
#include "radian.h"

#define EVERBLU_FREQ_DEFAULT 433820000UL
#define EVERBLU_FREQ_MIN     433050000UL
#define EVERBLU_FREQ_MAX     434790000UL

typedef enum {
    RadioOk,
    RadioAborted,
    RadioTxForbidden, /* Region erlaubt Senden nicht */
    RadioHardware, /* CC1101 antwortet nicht oder TX abgebrochen */
    RadioNoReply,
    RadioAckOnly, /* Zaehler hat bestaetigt, Daten kamen nicht an */
    RadioCrc,
    RadioWrongMeter,
} RadioResult;

typedef enum {
    RadioPhaseWakeup,
    RadioPhaseWaitAck,
    RadioPhaseWaitData,
} RadioPhase;

typedef void (*RadioProgress)(void* ctx, RadioPhase phase, uint8_t percent);

typedef struct {
    RadianReading reading;
    int16_t rssi_dbm;
    int32_t freq_error_hz;
} RadioReading;

/* Blockiert ca. 3 s. Nur aus einem Worker-Thread aufrufen. */
RadioResult radio_read_meter(
    uint32_t frequency,
    uint8_t year,
    uint32_t serial,
    const volatile bool* abort,
    RadioProgress progress,
    void* ctx,
    RadioReading* out);

