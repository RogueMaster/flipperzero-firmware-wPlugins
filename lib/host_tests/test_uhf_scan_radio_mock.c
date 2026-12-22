#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "furi_hal.h"
#include "uhf_frame.h"
#include "uhf_radio_profile.h"
#include "uhf_scan_radio.h"

struct FuriHalSerialHandle { uint8_t unused; };
static struct FuriHalSerialHandle serial_handle;
static FuriHalSerialRxCallback rx_callback;
static void* rx_context;
static uint8_t rx_byte;
static uint32_t tick;
static bool uart_busy;
static bool profile_fails;
static uint8_t failed_command;
static bool corrupt_reply;
static bool rf_on_seen;
static unsigned failure_count;

// Module stall, as captured on the M100 (seader-scan-radio-trace-20261220 and the
// Hardware Exerciser bridge run): a reply head arrives on time, the tail about 590 ms
// after the command, and every command sent in between is swallowed.
#define STALL_MS 590U
static uint8_t stall_command;
static uint8_t stall_argument;
static unsigned stall_skip;
static unsigned stall_times;
static size_t stall_head;
static uint32_t stall_until;
static unsigned tx_during_stall;
static uint8_t tx_argument;
static struct {
    uint32_t at;
    uint8_t byte;
} pending[64];
static size_t pending_count;
// Read-memory (0x39) answers: 0 plain ack, 1 module error frame, 2 the tag's TID,
// 3 a burst of line noise longer than the receive buffer and then the TID.
static uint8_t tid_mode;
static uint8_t tid_epc[32];
static size_t tid_epc_len;
static uint8_t select_mask_bits;
static const uint8_t tag_tid[12] = {0xE2, 0x80, 0x11, 0x05, 0x20, 0x00, 1, 2, 3, 4, 5, 6};

static void reset_mock(void) {
    rx_callback = NULL;
    rx_context = NULL;
    tick = 0;
    uart_busy = false;
    profile_fails = false;
    failed_command = 0;
    corrupt_reply = false;
    rf_on_seen = false;
    failure_count = 0;
    stall_command = 0;
    stall_argument = 0;
    stall_skip = 0;
    stall_times = 0;
    stall_head = 0;
    stall_until = 0;
    tx_during_stall = 0;
    pending_count = 0;
    tid_mode = 0;
    tid_epc_len = 0;
    select_mask_bits = 0;
}

static void inject(uint8_t byte);
static void deliver_due(void) {
    size_t kept = 0;
    for(size_t i = 0; i < pending_count; i++) {
        if(pending[i].at <= tick)
            inject(pending[i].byte);
        else
            pending[kept++] = pending[i];
    }
    pending_count = kept;
}
uint32_t furi_get_tick(void) { return tick; }
void furi_delay_ms(uint32_t ms) {
    while(ms--) {
        tick++;
        deliver_due();
    }
}
uint32_t __get_PRIMASK(void) { return 0; }
void __disable_irq(void) {}
void __enable_irq(void) {}
bool furi_hal_serial_control_is_busy(int id) { assert(id == FuriHalSerialIdUsart); return uart_busy; }
FuriHalSerialHandle* furi_hal_serial_control_acquire(int id) {
    assert(id == FuriHalSerialIdUsart);
    return uart_busy ? NULL : &serial_handle;
}
void furi_hal_serial_control_release(FuriHalSerialHandle* serial) { assert(serial == &serial_handle); }
bool furi_hal_bus_is_enabled(int bus) { assert(bus == FuriHalBusUSART1); return false; }
void furi_hal_serial_init(FuriHalSerialHandle* serial, uint32_t baud) {
    assert(serial == &serial_handle && baud == 115200U);
}
void furi_hal_serial_set_br(FuriHalSerialHandle* serial, uint32_t baud) {
    assert(serial == &serial_handle && baud == 115200U);
}
void furi_hal_serial_deinit(FuriHalSerialHandle* serial) { assert(serial == &serial_handle); }
void furi_hal_serial_async_rx_start(
    FuriHalSerialHandle* serial,
    FuriHalSerialRxCallback callback,
    void* context,
    bool report_errors) {
    assert(serial == &serial_handle && !report_errors);
    rx_callback = callback;
    rx_context = context;
}
void furi_hal_serial_async_rx_stop(FuriHalSerialHandle* serial) {
    assert(serial == &serial_handle);
    rx_callback = NULL;
}
uint8_t furi_hal_serial_async_rx(FuriHalSerialHandle* serial) {
    assert(serial == &serial_handle);
    return rx_byte;
}
static void inject(uint8_t byte) {
    if(!rx_callback) return;
    rx_byte = byte;
    rx_callback(&serial_handle, FuriHalSerialRxEventData, rx_context);
}
static void reply(uint8_t command, const uint8_t* payload, size_t len, bool corrupt) {
    uint8_t frame[96] = {0xBB, 0x01, command, 0, (uint8_t)len};
    assert(len + 7U <= sizeof(frame));
    memcpy(frame + 5U, payload, len);
    frame[5U + len] = seader_uhf_frame_checksum(frame + 1U, 4U + len) ^ (corrupt ? 1U : 0U);
    frame[6U + len] = 0x7E;
    if(stall_times && command == stall_command && tx_argument == stall_argument) {
        if(stall_skip) {
            stall_skip--;
        } else {
            stall_times--;
            stall_until = tick + STALL_MS;
            for(size_t i = 0; i < len + 7U; i++) {
                if(i < stall_head) {
                    inject(frame[i]);
                } else {
                    assert(pending_count < sizeof(pending) / sizeof(pending[0]));
                    pending[pending_count].at = stall_until;
                    pending[pending_count++].byte = frame[i];
                }
            }
            return;
        }
    }
    for(size_t i = 0; i < len + 7U; i++) inject(frame[i]);
}
void furi_hal_serial_tx(FuriHalSerialHandle* serial, const uint8_t* frame, size_t len) {
    assert(serial == &serial_handle && len >= 7U && frame[0] == 0xBB);
    uint8_t command = frame[2];
    tx_argument = frame[4] ? frame[5] : 0U;
    if(tick < stall_until) {
        tx_during_stall++;
        return;
    }
    if(command == 0x27U) return;
    if(command == 0xB0U && frame[4] == 1U && frame[5] != 0U) rf_on_seen = true;
    if(command == failed_command) {
        failure_count++;
        if(corrupt_reply) {
            const uint8_t zero = 0;
            reply(command, &zero, 1U, true);
        }
        return;
    }
    if(command == 0x0CU) select_mask_bits = frame[10];
    if(command == 0x39U && tid_mode == 1U) {
        const uint8_t no_tag = 0x09;
        reply(0xFFU, &no_tag, 1U, false);
        return;
    }
    if(command == 0x39U && tid_mode) {
        uint8_t memory[1 + 2 + 32 + sizeof(tag_tid)] = {(uint8_t)(tid_epc_len + 2U), 0x30, 0x00};
        memcpy(memory + 3U, tid_epc, tid_epc_len);
        memcpy(memory + 3U + tid_epc_len, tag_tid, sizeof(tag_tid));
        if(tid_mode == 3U)
            for(size_t i = 0; i < 120U; i++) inject(0x55U);
        reply(command, memory, 3U + tid_epc_len + sizeof(tag_tid), false);
        return;
    }
    const uint8_t demod[] = {0x02, 0x06, 0x00, 0xB0};
    const uint8_t query[] = {0x10, 0x20};
    const uint8_t zero = 0;
    if(command == 0xF1U)
        reply(command, demod, sizeof(demod), false);
    else if(command == 0x0DU)
        reply(command, query, sizeof(query), false);
    else
        reply(command, &zero, 1U, false);
}
void furi_hal_serial_tx_wait_complete(FuriHalSerialHandle* serial) {
    assert(serial == &serial_handle);
}
bool seader_uhf_radio_configure(
    const SeaderUhfSettings* settings,
    SeaderUhfRadioExchange exchange,
    void* context) {
    assert(settings && exchange && context);
    return !profile_fails;
}

static const SeaderUhfSettings settings = {
    .region = SeaderUhfRegionUs,
    .power_cdbm = 2600U,
    .scan_power_cdbm = 2200U,
    .channel = SeaderUhfChannelAuto,
};

static SeaderUhfScanRadio* open_radio(void) {
    SeaderUhfScanRadio* radio = seader_uhf_scan_radio_alloc();
    assert(radio);
    assert(seader_uhf_scan_radio_open(radio, &settings, &settings, NULL));
    return radio;
}

int main(void) {
    reset_mock();
    uart_busy = true;
    SeaderUhfScanRadio* radio = seader_uhf_scan_radio_alloc();
    assert(!seader_uhf_scan_radio_open(radio, &settings, &settings, NULL));
    assert(!strcmp(seader_uhf_scan_radio_last_error(radio), "UART busy"));
    assert(seader_uhf_scan_radio_is_off(radio));
    seader_uhf_scan_radio_free(radio);

    reset_mock();
    failed_command = 0xB0U;
    radio = seader_uhf_scan_radio_alloc();
    assert(!seader_uhf_scan_radio_open(radio, &settings, &settings, NULL));
    assert(!seader_uhf_scan_radio_is_off(radio));
    seader_uhf_scan_radio_free(radio);

    reset_mock();
    failed_command = 0x1DU;
    radio = seader_uhf_scan_radio_alloc();
    assert(!seader_uhf_scan_radio_open(radio, &settings, &settings, NULL));
    assert(failure_count >= 2U);
    assert(seader_uhf_scan_radio_is_off(radio));
    seader_uhf_scan_radio_free(radio);

    reset_mock();
    failed_command = 0x1DU;
    corrupt_reply = true;
    radio = seader_uhf_scan_radio_alloc();
    assert(!seader_uhf_scan_radio_open(radio, &settings, &settings, NULL));
    seader_uhf_scan_radio_free(radio);

    // Once an inventory has been sent the carrier is unknown until RF-off is acknowledged.
    reset_mock();
    radio = open_radio();
    assert(seader_uhf_scan_radio_start(radio));
    assert(!seader_uhf_scan_radio_is_off(radio));
    failed_command = 0xB0U;
    assert(!seader_uhf_scan_radio_stop(radio, NULL, NULL));
    assert(!seader_uhf_scan_radio_is_off(radio));
    failed_command = 0;
    seader_uhf_scan_radio_free(radio);

    reset_mock();
    radio = open_radio();
    assert(seader_uhf_scan_radio_is_off(radio));
    failed_command = 0xB0U;
    assert(!seader_uhf_scan_radio_stop(radio, NULL, NULL));
    assert(!seader_uhf_scan_radio_is_off(radio));
    failed_command = 0;
    seader_uhf_scan_radio_free(radio);

    reset_mock();
    // Entry and inventory start never send carrier-on, the command that stalled on the device.
    radio = open_radio();
    assert(seader_uhf_scan_radio_start(radio));
    assert(!rf_on_seen);
    assert(seader_uhf_scan_radio_stop(radio, NULL, NULL));
    seader_uhf_scan_radio_free(radio);

    reset_mock();
    radio = open_radio();
    assert(seader_uhf_scan_radio_start(radio));
    failed_command = 0x28U;
    assert(!seader_uhf_scan_radio_stop(radio, NULL, NULL));
    assert(seader_uhf_scan_radio_is_off(radio));
    seader_uhf_scan_radio_free(radio);

    reset_mock();
    radio = open_radio();
    profile_fails = true;
    assert(!seader_uhf_scan_radio_restore(radio));
    assert(!seader_uhf_scan_radio_close(radio));
    seader_uhf_scan_radio_free(radio);

    reset_mock();
    radio = open_radio();
    assert(seader_uhf_scan_radio_start(radio));
    for(size_t i = 0; i < 1200U; i++) inject(0x55U);
    assert(seader_uhf_scan_radio_overruns(radio) > 0U);
    // An overrun loses sightings but not the link: Stop still succeeds, the count
    // stays readable and survives the next inventory start.
    assert(seader_uhf_scan_radio_stop(radio, NULL, NULL));
    assert(seader_uhf_scan_radio_is_off(radio));
    assert(seader_uhf_scan_radio_start(radio));
    assert(seader_uhf_scan_radio_overruns(radio) > 0U);
    assert(seader_uhf_scan_radio_stop(radio, NULL, NULL));
    seader_uhf_scan_radio_free(radio);

    // Back during setup abandons it between commands and still closes the UART cleanly.
    reset_mock();
    radio = seader_uhf_scan_radio_alloc();
    failed_command = 0x1DU;
    volatile bool cancel = true;
    assert(!seader_uhf_scan_radio_open(radio, &settings, &settings, &cancel));
    assert(failure_count == 0U && rx_callback == NULL);
    assert(seader_uhf_scan_radio_is_off(radio));
    seader_uhf_scan_radio_free(radio);

    // Device trace, failed entry: the RF-on reply stalls after 4 bytes (BB 01 B0 00) and
    // the rest comes 590 ms after the command. TID read still sends RF-on: it must wait the
    // stall out, send nothing into it, and leave RF confirmed off.
    reset_mock();
    radio = open_radio();
    stall_command = 0xB0U;
    stall_argument = 0xFFU;
    stall_times = 1;
    stall_head = 4;
    uint8_t tid[12];
    size_t tid_len = 0;
    const uint8_t epc[] = {0xE2, 0x00, 0x00, 0x01};
    seader_uhf_scan_radio_read_tid(radio, epc, sizeof(epc), tid, sizeof(tid), &tid_len);
    assert(rf_on_seen && stall_times == 0U && tx_during_stall == 0U);
    assert(seader_uhf_scan_radio_is_off(radio));
    seader_uhf_scan_radio_free(radio);

    // Bridge capture: select-clear reply stalls after BB 01.
    reset_mock();
    stall_command = 0x12U;
    stall_argument = 0x01U;
    stall_times = 1;
    stall_head = 2;
    radio = seader_uhf_scan_radio_alloc();
    assert(seader_uhf_scan_radio_open(radio, &settings, &settings, NULL));
    assert(stall_times == 0U && tx_during_stall == 0U);
    seader_uhf_scan_radio_free(radio);

    // Bridge capture: RF-off reply stalls after 3 bytes. The split reply must still
    // confirm RF off, and nothing may be sent until the tail has arrived.
    reset_mock();
    radio = open_radio();
    assert(seader_uhf_scan_radio_start(radio));
    stall_command = 0xB0U;
    stall_argument = 0x00U;
    stall_times = 1;
    stall_head = 3;
    assert(seader_uhf_scan_radio_stop(radio, NULL, NULL));
    assert(seader_uhf_scan_radio_is_off(radio));
    assert(stall_times == 0U && tx_during_stall == 0U);
    seader_uhf_scan_radio_free(radio);

    // A stall that begins with no reply bytes: the module is deaf for 590 ms, so the
    // resends must outlast it.
    reset_mock();
    stall_command = 0x1DU;
    stall_argument = 0x00U;
    stall_times = 1;
    stall_head = 0;
    radio = seader_uhf_scan_radio_alloc();
    assert(seader_uhf_scan_radio_open(radio, &settings, &settings, NULL));
    assert(seader_uhf_scan_radio_is_off(radio));
    seader_uhf_scan_radio_free(radio);

    // Stop sent into a deaf module: the inventory must still be stopped and RF confirmed off.
    reset_mock();
    radio = open_radio();
    assert(seader_uhf_scan_radio_start(radio));
    stall_until = tick + STALL_MS;
    assert(seader_uhf_scan_radio_stop(radio, NULL, NULL));
    assert(seader_uhf_scan_radio_is_off(radio));
    seader_uhf_scan_radio_free(radio);

    // The module answers a read of an absent tag with an error frame. Each attempt must
    // end on it instead of running out the reply timeout.
    reset_mock();
    radio = open_radio();
    tid_mode = 1;
    uint32_t tid_begin = tick;
    assert(!seader_uhf_scan_radio_read_tid(radio, epc, sizeof(epc), tid, sizeof(tid), &tid_len));
    assert(tid_len == 0U && tick - tid_begin < 100U);
    assert(seader_uhf_scan_radio_is_off(radio));
    seader_uhf_scan_radio_free(radio);

    // Noise longer than the receive buffer ahead of the reply must not hide it.
    reset_mock();
    radio = open_radio();
    tid_mode = 3;
    tid_epc_len = sizeof(epc);
    memcpy(tid_epc, epc, sizeof(epc));
    assert(seader_uhf_scan_radio_read_tid(radio, epc, sizeof(epc), tid, sizeof(tid), &tid_len));
    assert(tid_len == sizeof(tag_tid) && !memcmp(tid, tag_tid, sizeof(tag_tid)));
    seader_uhf_scan_radio_free(radio);

    // A 32-byte EPC is selected by its 31-byte prefix and matched in full in the reply.
    reset_mock();
    radio = open_radio();
    tid_mode = 2;
    tid_epc_len = sizeof(tid_epc);
    for(size_t i = 0; i < sizeof(tid_epc); i++) tid_epc[i] = (uint8_t)(0xA0U + i);
    uint8_t long_tid[32];
    assert(seader_uhf_scan_radio_read_tid(
        radio, tid_epc, sizeof(tid_epc), long_tid, sizeof(long_tid), &tid_len));
    assert(select_mask_bits == 31U * 8U);
    assert(tid_len == sizeof(tag_tid) && !memcmp(long_tid, tag_tid, sizeof(tag_tid)));
    // The same prefix with a different last byte is another tag.
    tid_epc[31] ^= 1U;
    uint8_t wanted[32];
    memcpy(wanted, tid_epc, sizeof(wanted));
    wanted[31] ^= 1U;
    assert(!seader_uhf_scan_radio_read_tid(
        radio, wanted, sizeof(wanted), long_tid, sizeof(long_tid), &tid_len));
    seader_uhf_scan_radio_free(radio);

    puts("UHF scan radio fault gate passed");
    return 0;
}
