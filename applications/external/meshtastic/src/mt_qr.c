// SPDX-License-Identifier: GPL-3.0-only
#include "mt_qr.h"

#include "lib/qrcodegen/qrcodegen.h"

int mt_qr_encode(const char* text, uint8_t qr[MT_QR_BUFFER_LEN], uint8_t temp[MT_QR_BUFFER_LEN]) {
    // Low is the least error correction: what lets a contact with its key fit. The library
    // raises it while the code stays the same size (boostEcl).
    if(!qrcodegen_encodeText(
           text,
           temp,
           qr,
           qrcodegen_Ecc_LOW,
           qrcodegen_VERSION_MIN,
           MT_QR_MAX_VERSION,
           qrcodegen_Mask_AUTO,
           true)) {
        return 0;
    }
    return qrcodegen_getSize(qr);
}

bool mt_qr_module(const uint8_t qr[MT_QR_BUFFER_LEN], int x, int y) {
    return qrcodegen_getModule(qr, x, y);
}
