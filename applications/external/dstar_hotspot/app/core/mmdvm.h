// The modem side of the MMDVM serial protocol, D-STAR only.
//
// Enough of it that stock MMDVMHost (Pi-Star, WPSD) opens the Flipper as a
// D-STAR-only modem. Protocol version 2 is used, so the modem can say it has
// D-STAR and nothing else. Frames are E0, a length byte (whole frame), a type
// byte, then the payload.
//
// Transmit is refused unless the platform has armed it (mmdvm_set_tx_allowed):
// MMDVMHost would otherwise key the radio whenever network traffic arrives.
#pragma once

#include "dstar_tx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MMDVM_FRAME_START  0xE0
#define MMDVM_GET_VERSION  0x00
#define MMDVM_GET_STATUS   0x01
#define MMDVM_SET_CONFIG   0x02
#define MMDVM_SET_MODE     0x03
#define MMDVM_SET_FREQ     0x04
#define MMDVM_SEND_CWID    0x0A
#define MMDVM_DSTAR_HEADER 0x10
#define MMDVM_DSTAR_DATA   0x11
#define MMDVM_DSTAR_LOST   0x12
#define MMDVM_DSTAR_EOT    0x13
#define MMDVM_ACK          0x70
#define MMDVM_NAK          0x7F
#define MMDVM_SERIAL_DATA  0x80
#define MMDVM_TRANSPARENT  0x90
#define MMDVM_QSO_INFO     0x91
#define MMDVM_DEBUG1       0xF1

#define MMDVM_MODE_IDLE    0
#define MMDVM_MODE_DSTAR   1
#define MMDVM_MODE_CW      98
#define MMDVM_MODE_LOCKOUT 99
#define MMDVM_MODE_ERROR   100

// NAK reasons, as the MMDVM firmware uses them
#define MMDVM_ERR_INVALID_REQUEST 1
#define MMDVM_ERR_WRONG_MODE      2
#define MMDVM_ERR_TOO_SHORT       3
#define MMDVM_ERR_INVALID_VALUE   4

typedef struct {
    // Bytes to the host.
    void (*write)(void* ctx, const uint8_t* data, size_t len);
    // New frequencies (Hz) and RF level (0-255). Return false to NAK them.
    bool (*set_freq)(void* ctx, uint32_t rx_hz, uint32_t tx_hz, uint8_t rf_level);
    // Optional: the host changed mode, or sent QSO info for a display.
    void (*mode_changed)(void* ctx, uint8_t mode);
    // Optional: send a CW identification (text = callsign). Only called while TX is allowed.
    void (*cw_id)(void* ctx, const uint8_t* text, size_t len);
} MmdvmPlatform;

typedef struct {
    MmdvmPlatform p;
    void* ctx;
    DStarTx* tx;
    // parser
    uint8_t buf[300];
    uint16_t have;
    uint16_t want;
    // state from the host
    uint8_t mode;
    bool dstar_enabled;
    bool rx_invert, tx_invert, ptt_invert, simplex, debug;
    uint8_t tx_delay_10ms;
    uint8_t dstar_tx_level;
    uint32_t rx_freq, tx_freq;
    uint8_t rf_level;
    bool configured;
    // state from the platform
    bool tx_allowed;
    bool tx_on; // the radio is keyed right now
    bool lockout;
    // identity
    char description[48];
    uint8_t udid[12];
    // stats
    uint32_t frames_in;
    uint32_t tx_refused; // header/data dropped because TX isn't armed or allowed
    uint32_t naks;
    uint32_t bad_frames;
} MmdvmModem;

void mmdvm_init(MmdvmModem* m, const MmdvmPlatform* p, void* ctx, DStarTx* tx);
void mmdvm_input(MmdvmModem* m, const uint8_t* data, size_t len);
// The host closed the port: forget its configuration and any half-received frame, so the
// next thing to open the port starts clean (and is not taken for a configured host).
void mmdvm_host_closed(MmdvmModem* m);
static inline void mmdvm_set_tx_allowed(MmdvmModem* m, bool allowed) {
    m->tx_allowed = allowed;
}

// Received on air, to the host.
void mmdvm_dstar_header(MmdvmModem* m, const uint8_t header[DSTAR_HEADER_LEN]);
void mmdvm_dstar_data(MmdvmModem* m, const uint8_t frame[DSTAR_FRAME_LEN]);
void mmdvm_dstar_lost(MmdvmModem* m);
void mmdvm_dstar_eot(MmdvmModem* m);

#ifdef __cplusplus
}
#endif
