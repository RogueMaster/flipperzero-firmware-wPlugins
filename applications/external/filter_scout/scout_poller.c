#include "scout_poller.h"

#include <furi.h>
#include <furi_hal.h>
#include <drivers/st25r3916.h>
#include <drivers/st25r3916_reg.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>

#define TAG "ScoutPoller"

#define SCOUT_POLLER_RAW_MAX  (32U)
// Bound on one HAL wait, so a stuck chip ends the run instead of hanging it
#define SCOUT_POLLER_EVENT_MS (50U)

_Static_assert(SCOUT_TAG_MASK_STEP_FC == 64U, "the chip's fine mask step is 64 fc");
_Static_assert(SCOUT_TAG_MASK_LAST <= 0xFFU, "the mask timer is 8 bits");

static struct {
    uint8_t raw[SCOUT_POLLER_RAW_MAX];
    bool failed;
    bool masked; // the mask registers below hold the HAL's values
    uint8_t mask_rx_timer;
    uint8_t timer_emv;
} scout_poller;

static const FuriHalSpiBusHandle* scout_poller_spi(void) {
    return &furi_hal_spi_bus_handle_nfc;
}

// The HAL's poller init never writes the mask: left on, it would deafen every NFC app
static void scout_poller_unmask(void) {
    if(!scout_poller.masked) return;
    const FuriHalSpiBusHandle* spi = scout_poller_spi();
    st25r3916_write_reg(spi, ST25R3916_REG_MASK_RX_TIMER, scout_poller.mask_rx_timer);
    st25r3916_write_reg(spi, ST25R3916_REG_TIMER_EMV_CONTROL, scout_poller.timer_emv);
    scout_poller.masked = false;
}

bool scout_poller_acquire(void) {
    return furi_hal_nfc_acquire() == FuriHalNfcErrorNone;
}

void scout_poller_release(void) {
    scout_poller_unmask();
    furi_hal_nfc_release();
}

static void scout_poller_wait_block_tx(void) {
    while(furi_hal_nfc_timer_block_tx_is_running()) {
        FuriHalNfcEvent event = furi_hal_nfc_poller_wait_event(SCOUT_POLLER_EVENT_MS);
        if(event & (FuriHalNfcEventTimerBlockTxExpired | FuriHalNfcEventTimeout)) break;
    }
    furi_hal_nfc_timer_block_tx_stop();
}

bool scout_poller_field_on(void) {
    scout_poller.failed = false;
    if(furi_hal_nfc_low_power_mode_stop() != FuriHalNfcErrorNone) {
        // It registered the IRQ callback before the oscillator failed: a second one would crash
        furi_hal_nfc_low_power_mode_start();
        FURI_LOG_E(TAG, "NFC oscillator did not start");
        scout_poller.failed = true;
        return false;
    }
    furi_hal_nfc_set_mode(FuriHalNfcModePoller, FuriHalNfcTechIso14443a);
    furi_hal_nfc_poller_field_on();
    furi_hal_nfc_timer_block_tx_start_us(ISO14443_3A_GUARD_TIME_US);
    scout_poller_wait_block_tx();
    return true;
}

void scout_poller_mask(uint8_t steps) {
    const FuriHalSpiBusHandle* spi = scout_poller_spi();
    if(!scout_poller.masked) {
        st25r3916_read_reg(spi, ST25R3916_REG_MASK_RX_TIMER, &scout_poller.mask_rx_timer);
        st25r3916_read_reg(spi, ST25R3916_REG_TIMER_EMV_CONTROL, &scout_poller.timer_emv);
        st25r3916_change_reg_bits(
            spi,
            ST25R3916_REG_TIMER_EMV_CONTROL,
            ST25R3916_REG_TIMER_EMV_CONTROL_mrt_step,
            ST25R3916_REG_TIMER_EMV_CONTROL_mrt_step_64);
        scout_poller.masked = true;
    }
    st25r3916_write_reg(
        spi, ST25R3916_REG_MASK_RX_TIMER, steps ? steps : scout_poller.mask_rx_timer);
}

void scout_poller_field_off(uint32_t off_ms) {
    scout_poller_unmask();
    furi_hal_nfc_reset_mode();
    furi_hal_nfc_low_power_mode_start();
    furi_delay_ms(off_ms);
}

bool scout_poller_failed(void) {
    return scout_poller.failed;
}

// Same flow as nfc_poller_trx_state_machine(), with a bounded wait
static ScoutTagReply scout_poller_exchange(uint32_t fwt_fc, BitBuffer* rx) {
    bit_buffer_reset(rx);
    bool tx_end = false;
    bool rx_start = false;

    while(true) {
        FuriHalNfcEvent event = furi_hal_nfc_poller_wait_event(SCOUT_POLLER_EVENT_MS);
        if(event & FuriHalNfcEventTimeout) {
            furi_hal_nfc_timer_fwt_stop();
            // The chip ends every reception it started: a stall is the chip's, not the tag's
            scout_poller.failed = true;
            return ScoutTagReplyFail;
        }
        if((event & FuriHalNfcEventTxEnd) && !tx_end) {
            tx_end = true;
            furi_hal_nfc_timer_fwt_start(fwt_fc);
            furi_hal_nfc_timer_block_tx_start_us(ISO14443_3A_POLL_POLL_MIN_US);
        }
        if(!tx_end) continue;
        if(event & (FuriHalNfcEventRxStart | FuriHalNfcEventRxEnd)) {
            rx_start = true;
            furi_hal_nfc_timer_fwt_stop();
        }
        if(event & FuriHalNfcEventRxEnd) {
            furi_hal_nfc_timer_block_tx_stop();
            furi_hal_nfc_timer_block_tx_start(ISO14443_3A_FDT_POLL_FC);
            size_t bits = 0;
            if(furi_hal_nfc_poller_rx(scout_poller.raw, sizeof(scout_poller.raw), &bits) !=
               FuriHalNfcErrorNone) {
                bits = 0;
            }
            if(!bits) return ScoutTagReplyError;
            bit_buffer_copy_bits(rx, scout_poller.raw, bits);
            return ScoutTagReplyData;
        }
        if((event & FuriHalNfcEventTimerFwtExpired) && !rx_start) return ScoutTagReplyNone;
    }
}

// Ends the last exchange's frame wait and drops its stale FWT flag, which would read as silence
static void scout_poller_tx_begin(void) {
    furi_hal_nfc_trx_reset();
    scout_poller_wait_block_tx();
    furi_hal_nfc_event_start();
}

ScoutTagReply scout_poller_reqa(BitBuffer* rx) {
    scout_poller_tx_begin();
    furi_hal_nfc_iso14443a_poller_trx_short_frame(FuriHalNfcaShortFrameAllReq);
    return scout_poller_exchange(SCOUT_POLLER_FWT_FC, rx);
}

ScoutTagReply scout_poller_trx(const BitBuffer* tx, BitBuffer* rx, uint32_t fwt_fc) {
    scout_poller_tx_begin();
    furi_hal_nfc_poller_tx(bit_buffer_get_data(tx), bit_buffer_get_size(tx));
    return scout_poller_exchange(fwt_fc, rx);
}

void scout_poller_pause(uint32_t width_cycles) {
    const FuriHalSpiBusHandle* spi = scout_poller_spi();
    scout_poller_wait_block_tx();

    // Detach the IRQ line, as furi_hal_nfc_transparent_mode_enter() does
    furi_hal_gpio_disable_int_callback(&gpio_nfc_irq_rfid_pull);
    st25r3916_direct_cmd(spi, ST25R3916_CMD_TRANSPARENT_MODE);
    // CS is pulled up so the chip stays transparent; MOSI becomes a GPIO driving the modulator
    furi_hal_spi_bus_handle_deinit(spi);

    FURI_CRITICAL_ENTER();
    const uint32_t start = DWT->CYCCNT;
    furi_hal_gpio_write(&gpio_spi_r_mosi, true);
    while(DWT->CYCCNT - start < width_cycles) {
    }
    furi_hal_gpio_write(&gpio_spi_r_mosi, false);
    FURI_CRITICAL_EXIT();

    // The next CS low leaves transparent mode
    furi_hal_spi_bus_handle_init(spi);
    furi_hal_gpio_disable_int_callback(&gpio_nfc_irq_rfid_pull); // drops an edge latched meanwhile
    furi_hal_gpio_enable_int_callback(&gpio_nfc_irq_rfid_pull);
}
