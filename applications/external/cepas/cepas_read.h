#pragma once

#include "cepas.h"

typedef enum {
    CepasLinkOk,
    CepasLinkCardLost,
    CepasLinkRetry, /* timeout or garbled reply, worth sending again */
    CepasLinkFailed,
} CepasLinkStatus;

/* Sends one APDU. On CepasLinkOk, resp points to the reply including SW1 SW2. */
typedef CepasLinkStatus (*CepasTransceive)(
    void* context,
    const uint8_t* cmd,
    size_t cmd_len,
    const uint8_t** resp,
    size_t* resp_len);

typedef enum {
    CepasReadOk,
    CepasReadCardLost,
    CepasReadNoAnswer,
    CepasReadNotCepas,
    CepasReadRefused,
    CepasReadBadData,
} CepasReadStatus;

CepasReadStatus
    cepas_read_card(CepasTransceive transceive, void* context, CepasCard* card, uint16_t* purse_sw);
