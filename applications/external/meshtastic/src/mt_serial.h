// GPIO serial link to the radio: USART on pins 13 (TX) / 14 (RX), 5 V on pin 1.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <furi.h>

typedef struct MtSerial MtSerial;

// rx_stream receives every byte from the radio; rx_thread gets rx_flag set whenever bytes arrive.
MtSerial* mt_serial_alloc(FuriStreamBuffer* rx_stream, FuriThreadId rx_thread, uint32_t rx_flag);
void mt_serial_free(MtSerial* serial);

// Takes the USART from the expansion service, turns on 5 V for the add-on and starts receiving.
bool mt_serial_open(MtSerial* serial, uint32_t baud);

// Releases the USART. 5 V is left on on purpose, so the add-on keeps running on the mesh.
void mt_serial_close(MtSerial* serial);

// The line's speed, while it is open.
void mt_serial_set_baud(MtSerial* serial, uint32_t baud);

void mt_serial_write(MtSerial* serial, const uint8_t* data, size_t len);
