#ifndef GHOST_NRF24_H
#define GHOST_NRF24_H

#include "ghost_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* nRF24L01+ SPI commands */
#define NRF24_CMD_R_REGISTER      0x00u
#define NRF24_CMD_W_REGISTER      0x20u
#define NRF24_CMD_R_RX_PAYLOAD    0x61u
#define NRF24_CMD_W_TX_PAYLOAD    0xA0u
#define NRF24_CMD_FLUSH_TX        0xE1u
#define NRF24_CMD_FLUSH_RX        0xE2u
#define NRF24_CMD_REUSE_TX_PL     0xE3u
#define NRF24_CMD_W_TX_PAYLOAD_NOACK 0xB0u
#define NRF24_CMD_NOP             0xFFu

/* nRF24L01+ registers */
#define NRF24_REG_CONFIG          0x00u
#define NRF24_REG_EN_AA           0x01u
#define NRF24_REG_EN_RXADDR       0x02u
#define NRF24_REG_SETUP_AW        0x03u
#define NRF24_REG_SETUP_RETR      0x04u
#define NRF24_REG_RF_CH           0x05u
#define NRF24_REG_RF_SETUP        0x06u
#define NRF24_REG_STATUS          0x07u
#define NRF24_REG_OBSERVE_TX      0x08u
#define NRF24_REG_RPD             0x09u
#define NRF24_REG_RX_ADDR_P0      0x0Au
#define NRF24_REG_RX_ADDR_P1      0x0Bu
#define NRF24_REG_TX_ADDR         0x10u
#define NRF24_REG_RX_PW_P0        0x11u
#define NRF24_REG_RX_PW_P1        0x12u
#define NRF24_REG_FIFO_STATUS     0x17u
#define NRF24_REG_DYNPD           0x1Cu
#define NRF24_REG_FEATURE         0x1Du

/* Register bits */
#define NRF24_CFG_EN_CRC          (1u << 3)
#define NRF24_CFG_CRCO_2B         (1u << 2)
#define NRF24_CFG_PWR_UP          (1u << 1)
#define NRF24_CFG_PRIM_RX         (1u << 0)

#define NRF24_STATUS_RX_DR        (1u << 6)
#define NRF24_STATUS_TX_DS        (1u << 5)
#define NRF24_STATUS_MAX_RT       (1u << 4)

#define NRF24_FIFO_RX_EMPTY       (1u << 0)

typedef enum {
    GHOST_PWR_MIN  = 0, /* -18 dBm */
    GHOST_PWR_LOW  = 1, /* -12 dBm */
    GHOST_PWR_HIGH = 2, /*  -6 dBm */
    GHOST_PWR_MAX  = 3, /*   0 dBm */
} ghost_tx_power_t;

typedef enum {
    GHOST_RATE_1MBPS   = 0,
    GHOST_RATE_2MBPS   = 1,
    GHOST_RATE_250KBPS = 2,
} ghost_data_rate_t;

/* Hardware Abstraction Layer supplied by each platform (Flipper / Cardputer ADV / Zero / Virtual) */
typedef struct {
    void (*spi_xfer)(void* ctx, const uint8_t* tx, uint8_t* rx, size_t len);
    void (*set_ce)(void* ctx, bool high);
    void (*delay_us)(void* ctx, uint32_t us);
    uint32_t (*millis)(void* ctx);
    void* ctx;
} ghost_nrf24_hal_t;

typedef struct {
    ghost_nrf24_hal_t hal;
    uint8_t channel;
    uint8_t addr[5];
    ghost_tx_power_t tx_power;
    ghost_data_rate_t data_rate;
    bool auto_ack;
    bool initialized;
} ghost_nrf24_t;

/* Hardware self-test diagnostics (especially useful with a single Rabbit Labs board!) */
typedef struct {
    bool spi_alive;        /* STATUS isn't 0x00 or 0xFF (checks 5V rail & wiring) */
    bool reg_rw_ok;        /* RF_CH write/readback verified */
    bool addr_rw_ok;       /* 5-byte TX_ADDR write/readback verified */
    bool pwr_up_ok;        /* CONFIG PWR_UP bit sticks */
    uint8_t status_byte;
    uint8_t config_byte;
    uint8_t rpd_hits_ism;  /* Count of busy ISM channels detected during quick sweep */
} ghost_hw_selftest_t;

void ghost_nrf24_bind(ghost_nrf24_t* dev, const ghost_nrf24_hal_t* hal);
bool ghost_nrf24_init(ghost_nrf24_t* dev, const uint8_t addr[5], uint8_t channel, ghost_data_rate_t rate, ghost_tx_power_t pwr);

uint8_t ghost_nrf24_read_reg(ghost_nrf24_t* dev, uint8_t reg);
void ghost_nrf24_write_reg(ghost_nrf24_t* dev, uint8_t reg, uint8_t val);
void ghost_nrf24_read_reg_buf(ghost_nrf24_t* dev, uint8_t reg, uint8_t* buf, size_t len);
void ghost_nrf24_write_reg_buf(ghost_nrf24_t* dev, uint8_t reg, const uint8_t* buf, size_t len);

void ghost_nrf24_set_channel(ghost_nrf24_t* dev, uint8_t ch);
void ghost_nrf24_set_tx_power(ghost_nrf24_t* dev, ghost_tx_power_t pwr);
void ghost_nrf24_set_address(ghost_nrf24_t* dev, const uint8_t addr[5]);
void ghost_nrf24_set_auto_ack(ghost_nrf24_t* dev, bool enable);

void ghost_nrf24_flush_rx(ghost_nrf24_t* dev);
void ghost_nrf24_flush_tx(ghost_nrf24_t* dev);
void ghost_nrf24_start_rx(ghost_nrf24_t* dev);
void ghost_nrf24_stop_rx(ghost_nrf24_t* dev);

/* Blocking single-packet TX (returns true on TX_DS; if wait_ack=true requires hardware ACK) */
bool ghost_nrf24_tx_packet(ghost_nrf24_t* dev, const uint8_t data[GHOST_FRAME_SIZE], bool wait_ack);

bool ghost_nrf24_rx_available(ghost_nrf24_t* dev);
bool ghost_nrf24_read_rx(ghost_nrf24_t* dev, uint8_t out_data[GHOST_FRAME_SIZE]);

/* Samples 1-bit Received Power Detector on a channel (dwell ~200us) */
bool ghost_nrf24_sample_rpd(ghost_nrf24_t* dev, uint8_t ch);

/* Sweeps an array of channels (e.g., the 16 FHSS hop channels), counting RPD hits per channel */
void ghost_nrf24_scan_channels(
    ghost_nrf24_t* dev,
    const uint8_t* channels,
    size_t count,
    uint8_t samples_per_ch,
    uint8_t* out_hits);

/* Full single-board hardware self-test */
bool ghost_nrf24_self_test(ghost_nrf24_t* dev, ghost_hw_selftest_t* out_report);

#ifdef __cplusplus
}
#endif

#endif /* GHOST_NRF24_H */
