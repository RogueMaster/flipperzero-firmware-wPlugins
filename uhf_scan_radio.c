#include "uhf_scan_radio.h"

#include "uhf_frame.h"
#include "uhf_radio_profile.h"

#include <furi.h>
#include <furi_hal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RING_SIZE          1024U
#define COMMAND_TIMEOUT_MS 250U

#ifdef SEADER_ENABLE_RESOURCE_TRANSITION_LOG
#define SCAN_RADIO_TRACE(stage) FURI_LOG_I("SeaderScan", "%s", stage)
#else
#define SCAN_RADIO_TRACE(stage) ((void)0)
#endif

struct SeaderUhfScanRadio {
    FuriHalSerialHandle* serial;
    bool initialized_by_app;
    volatile bool rx_active;
    volatile uint16_t head;
    volatile uint16_t tail;
    volatile uint32_t overruns;
    uint8_t ring[RING_SIZE];
    SeaderUhfScanParser parser;
    SeaderUhfSettings scan;
    SeaderUhfSettings ordinary;
    bool ordinary_valid;
    bool profile_is_scan;
    bool scanning;
    bool stop_ack;
    bool rf_off_confirmed;
    const char* last_error;
    char error_detail[32];
};

static void scan_rx_cb(FuriHalSerialHandle* serial, FuriHalSerialRxEvent event, void* context) {
    if(!(event & FuriHalSerialRxEventData)) return;
    // Reading first clears the IRQ even during shutdown or a discarded frame.
    uint8_t byte = furi_hal_serial_async_rx(serial);
    SeaderUhfScanRadio* radio = context;
    if(!radio || !radio->rx_active) return;
    uint16_t head = radio->head;
    if((uint16_t)(head - radio->tail) == RING_SIZE) {
        radio->overruns++;
        return;
    }
    radio->ring[head & (RING_SIZE - 1U)] = byte;
    radio->head = head + 1U;
}

static bool scan_pop(SeaderUhfScanRadio* radio, uint8_t* byte) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    bool available = radio->tail != radio->head;
    if(available) {
        *byte = radio->ring[radio->tail & (RING_SIZE - 1U)];
        radio->tail++;
    }
    if(!primask) __enable_irq();
    return available;
}

static void scan_clear_rx(SeaderUhfScanRadio* radio) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    radio->tail = radio->head;
    if(!primask) __enable_irq();
    radio->parser.used = 0;
}

static bool scan_tx(SeaderUhfScanRadio* radio, uint8_t command, const uint8_t* data, size_t len) {
    uint8_t frame[80];
    size_t frame_len = 0;
    if(!radio || !radio->serial ||
       !seader_uhf_build_frame(command, data, len, frame, sizeof(frame), &frame_len))
        return false;
    furi_hal_serial_tx(radio->serial, frame, frame_len);
    furi_hal_serial_tx_wait_complete(radio->serial);
    return true;
}

static bool scan_exchange(
    void* context,
    uint8_t command,
    const uint8_t* request,
    size_t request_len,
    uint8_t* response,
    size_t response_cap,
    size_t expected_len) {
    SeaderUhfScanRadio* radio = context;
    if(!radio || !response || response_cap < expected_len || radio->scanning) return false;
    for(uint8_t send = 0; send < 2; send++) {
        scan_clear_rx(radio);
        if(!scan_tx(radio, command, request, request_len)) return false;
        uint8_t bytes[96];
        size_t used = 0;
        uint32_t begin = furi_get_tick();
        do {
            uint8_t byte;
            while(scan_pop(radio, &byte)) {
                if(used < sizeof(bytes)) {
                    bytes[used++] = byte;
                } else {
                    memmove(bytes, bytes + 1, sizeof(bytes) - 1U);
                    bytes[sizeof(bytes) - 1U] = byte;
                }
                size_t got = 0;
                uint8_t full_reply[96];
                if(seader_uhf_try_parse_frame(
                       bytes, used, 0x01U, command, full_reply, sizeof(full_reply), &got)) {
                    // Fixed replies are shorter than this buffer, so truncation cannot pass.
                    if(got != expected_len) return false;
                    memcpy(response, full_reply, got);
                    return true;
                }
                uint8_t error[4];
                if(command != 0xFFU && seader_uhf_try_parse_frame(
                                           bytes, used, 0x01U, 0xFFU, error, sizeof(error), &got))
                    return false;
            }
            furi_delay_ms(2);
        } while(furi_get_tick() - begin < COMMAND_TIMEOUT_MS);
        // The module occasionally ignores the first command after idle. Only silence retries.
        if(used) break;
    }
    return false;
}

static bool
    scan_command_ok(SeaderUhfScanRadio* radio, uint8_t command, const uint8_t* data, size_t len) {
    if(command == 0xB0U && len == 1U && data[0] != 0U) radio->rf_off_confirmed = false;
    uint8_t reply = 0xFF;
    return scan_exchange(radio, command, data, len, &reply, 1, 1) && reply == 0;
}

static bool scan_rf_off(SeaderUhfScanRadio* radio) {
    const uint8_t off = 0;
    for(uint8_t attempt = 0; attempt < 3; attempt++) {
        if(scan_command_ok(radio, 0xB0, &off, 1)) {
            radio->rf_off_confirmed = true;
            furi_delay_ms(20);
            return true;
        }
    }
    return false;
}

static bool scan_apply_profile(SeaderUhfScanRadio* radio) {
    if(radio->profile_is_scan) return true;
    if(!seader_uhf_radio_configure(&radio->scan, scan_exchange, radio)) return false;
    radio->profile_is_scan = true;
    return true;
}

static bool scan_setup_demod(SeaderUhfScanRadio* radio) {
    uint8_t reply[4] = {0};
    const uint8_t demod[] = {0x02, 0x06, 0x00, 0xB0};
    if(!scan_command_ok(radio, 0xF0, demod, sizeof(demod))) {
        radio->last_error = "demod write";
        return false;
    }
    if(!scan_exchange(radio, 0xF1, NULL, 0, reply, sizeof(reply), 4)) {
        radio->last_error = "demod no reply";
        return false;
    }
    if(memcmp(reply, demod, sizeof(demod)) != 0) {
        snprintf(
            radio->error_detail,
            sizeof(radio->error_detail),
            "demod %02X%02X%02X%02X",
            reply[0],
            reply[1],
            reply[2],
            reply[3]);
        radio->last_error = radio->error_detail;
        return false;
    }
    return true;
}

static bool scan_setup_query(SeaderUhfScanRadio* radio) {
    uint8_t reply[4] = {0};
    const uint8_t query[] = {0x10, 0x20};
    furi_delay_ms(50U);
    if(!scan_command_ok(radio, 0x0E, query, sizeof(query))) {
        radio->last_error = "query write";
        return false;
    }
    if(!scan_exchange(radio, 0x0D, NULL, 0, reply, sizeof(reply), 2) ||
       memcmp(reply, query, sizeof(query)) != 0) {
        radio->last_error = "query verify";
        return false;
    }
    return true;
}

SeaderUhfScanRadio* seader_uhf_scan_radio_alloc(void) {
    return calloc(1, sizeof(SeaderUhfScanRadio));
}

void seader_uhf_scan_radio_free(SeaderUhfScanRadio* radio) {
    if(!radio) return;
    seader_uhf_scan_radio_close(radio);
    free(radio);
}

bool seader_uhf_scan_radio_open(
    SeaderUhfScanRadio* radio,
    const SeaderUhfSettings* scan,
    const SeaderUhfSettings* ordinary) {
    if(!radio || !scan || !ordinary || radio->serial) return false;
    radio->last_error = "UART busy";
    if(furi_hal_serial_control_is_busy(FuriHalSerialIdUsart)) return false;
    SCAN_RADIO_TRACE("before serial acquire");
    FuriHalSerialHandle* serial = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(!serial) return false;
    SCAN_RADIO_TRACE("after serial acquire");
    radio->initialized_by_app = !furi_hal_bus_is_enabled(FuriHalBusUSART1);
    if(radio->initialized_by_app)
        furi_hal_serial_init(serial, 115200U);
    else
        furi_hal_serial_set_br(serial, 115200U);
    radio->serial = serial;
    radio->scan = *scan;
    radio->ordinary = *ordinary;
    radio->ordinary_valid = true;
    radio->rx_active = true;
    SCAN_RADIO_TRACE("before UART RX start");
    furi_hal_serial_async_rx_start(serial, scan_rx_cb, radio, false);
    SCAN_RADIO_TRACE("after UART RX start");
    const uint8_t no_sleep = 0;
    const uint8_t exit_idle[] = {0, 1, 0};
    const uint8_t no_select = 1;
    const uint8_t on = 0xFF;
    // The normal UHF read path programs demodulation before enabling RF.
    for(uint8_t attempt = 0; attempt < 2U; attempt++) {
        SCAN_RADIO_TRACE("radio setup attempt");
        if(!scan_rf_off(radio)) {
            radio->last_error = "RF off";
        } else if(!scan_command_ok(radio, 0x1D, &no_sleep, 1)) {
            radio->last_error = "wake";
        } else if(!scan_command_ok(radio, 0x04, exit_idle, sizeof(exit_idle))) {
            radio->last_error = "idle exit";
        } else if(!seader_uhf_radio_configure(scan, scan_exchange, radio)) {
            radio->last_error = "profile";
        } else if(!scan_setup_demod(radio)) {
        } else if(!scan_command_ok(radio, 0xB0, &on, 1)) {
            radio->last_error = "RF on";
        } else if(!scan_setup_query(radio)) {
        } else if(!scan_command_ok(radio, 0x12, &no_select, 1)) {
            radio->last_error = "select clear";
        } else if(!scan_rf_off(radio)) {
            radio->last_error = "RF off";
        } else {
            radio->last_error = NULL;
            radio->profile_is_scan = true;
            return true;
        }
        furi_delay_ms(100U);
    }
    SCAN_RADIO_TRACE("radio setup failed; closing");
    seader_uhf_scan_radio_close(radio);
    SCAN_RADIO_TRACE("radio setup closed");
    return false;
}

bool seader_uhf_scan_radio_start(SeaderUhfScanRadio* radio) {
    if(!radio || !radio->serial || radio->scanning) return false;
    const uint8_t on = 0xFF;
    const uint8_t repeat[] = {0x22, 0x27, 0x10};
    radio->rf_off_confirmed = false;
    if(!scan_apply_profile(radio) || !scan_command_ok(radio, 0xB0, &on, 1)) {
        radio->last_error = "inventory RF on";
        seader_uhf_scan_radio_restore(radio);
        return false;
    }
    scan_clear_rx(radio);
    seader_uhf_scan_parser_reset(&radio->parser);
    radio->overruns = 0;
    radio->stop_ack = false;
    radio->scanning = scan_tx(radio, 0x27, repeat, sizeof(repeat));
    if(!radio->scanning) radio->last_error = "inventory command";
    if(!radio->scanning) seader_uhf_scan_radio_restore(radio);
    return radio->scanning;
}

size_t seader_uhf_scan_radio_drain(
    SeaderUhfScanRadio* radio,
    SeaderUhfScanRadioEvent callback,
    void* context,
    size_t max_bytes) {
    if(!radio) return 0;
    size_t processed = 0;
    uint8_t byte;
    while(processed < max_bytes && scan_pop(radio, &byte)) {
        SeaderUhfScanEvent event = {0};
        SeaderUhfScanEventType type = seader_uhf_scan_parser_feed(&radio->parser, byte, &event);
        if(type == SeaderUhfScanEventStop) radio->stop_ack = event.error_code == 0;
        if(type != SeaderUhfScanEventNone && callback) callback(context, &event);
        processed++;
    }
    return processed;
}

bool seader_uhf_scan_radio_stop(
    SeaderUhfScanRadio* radio,
    SeaderUhfScanRadioEvent callback,
    void* context) {
    if(!radio || !radio->serial) return false;
    bool ack = !radio->scanning;
    bool tail_quiet = true;
    if(radio->scanning) {
        radio->stop_ack = false;
        bool sent = scan_tx(radio, 0x28, NULL, 0);
        uint32_t begin = furi_get_tick();
        while(sent && !radio->stop_ack && furi_get_tick() - begin < COMMAND_TIMEOUT_MS) {
            seader_uhf_scan_radio_drain(radio, callback, context, RING_SIZE);
            furi_delay_ms(2);
        }
        // Drain notifications already in transit before a command exchange clears RX.
        uint32_t quiet_since = furi_get_tick();
        uint32_t tail_begin = quiet_since;
        while(furi_get_tick() - quiet_since < 20U && furi_get_tick() - tail_begin < 100U) {
            if(seader_uhf_scan_radio_drain(radio, callback, context, RING_SIZE))
                quiet_since = furi_get_tick();
            furi_delay_ms(2);
        }
        tail_quiet = furi_get_tick() - quiet_since >= 20U && radio->parser.used == 0U &&
                     radio->tail == radio->head;
        ack = radio->stop_ack;
    }
    radio->scanning = false;
    bool rf_off = scan_rf_off(radio);
    return ack && tail_quiet && rf_off && radio->overruns == 0;
}

bool seader_uhf_scan_radio_is_off(const SeaderUhfScanRadio* radio) {
    return radio && radio->rf_off_confirmed;
}

bool seader_uhf_scan_radio_restore(SeaderUhfScanRadio* radio) {
    if(!radio || !radio->serial || !radio->ordinary_valid || radio->scanning) return false;
    bool ok = (radio->rf_off_confirmed || scan_rf_off(radio)) &&
              seader_uhf_radio_configure(&radio->ordinary, scan_exchange, radio);
    if(ok) radio->profile_is_scan = false;
    return ok;
}

bool seader_uhf_scan_radio_clear_select(SeaderUhfScanRadio* radio) {
    if(!radio || radio->scanning) return false;
    const uint8_t no_select = 1;
    bool ok = scan_command_ok(radio, 0x12, &no_select, 1);
    if(!ok) radio->last_error = "select clear";
    return ok;
}

bool seader_uhf_scan_radio_hunt(SeaderUhfScanRadio* radio, const uint8_t* epc, size_t epc_len) {
    if(!radio || !epc || epc_len == 0 || epc_len > 32 || radio->scanning) return false;
    if(!scan_apply_profile(radio)) goto failed;
    // M100 Select has an 8-bit mask length. For a 32-byte EPC, filter the
    // 31-byte prefix in hardware and the full EPC in the caller.
    size_t select_len = epc_len > 31U ? 31U : epc_len;
    uint8_t mask[38] = {1, 0, 0, 0, 0x20, (uint8_t)(select_len * 8U), 0};
    memcpy(mask + 7, epc, select_len);
    const uint8_t select = 0;
    if(!scan_command_ok(radio, 0x0C, mask, select_len + 7U) ||
       !scan_command_ok(radio, 0x12, &select, 1))
        goto failed;
    if(seader_uhf_scan_radio_start(radio)) return true;
failed:
    seader_uhf_scan_radio_clear_select(radio);
    seader_uhf_scan_radio_restore(radio);
    return false;
}

bool seader_uhf_scan_radio_read_tid(
    SeaderUhfScanRadio* radio,
    const uint8_t* epc,
    size_t epc_len,
    uint8_t* tid,
    size_t tid_cap,
    size_t* tid_len) {
    if(!radio || !epc || epc_len == 0 || epc_len > 31 || !tid || !tid_len || radio->scanning)
        return false;
    *tid_len = 0;
    uint8_t mask[38] = {1, 0, 0, 0, 0x20, (uint8_t)(epc_len * 8U), 0};
    memcpy(mask + 7, epc, epc_len);
    const uint8_t select = 2;
    const uint8_t on = 0xFF;
    bool ok = false;
    if(!scan_apply_profile(radio) || !scan_command_ok(radio, 0xB0, &on, 1)) {
        seader_uhf_scan_radio_clear_select(radio);
        seader_uhf_scan_radio_restore(radio);
        return false;
    }
    if(!scan_command_ok(radio, 0x0C, mask, epc_len + 7U) ||
       !scan_command_ok(radio, 0x12, &select, 1))
        goto cleanup;
    uint8_t command[] = {0, 0, 0, 0, 2, 0, 0, 0, 6};
    uint8_t reply[96];
    for(uint8_t attempt = 0; attempt < 2 && !ok; attempt++) {
        command[8] = attempt ? 2 : 6;
        // Read-memory response length depends on EPC and TID, so use a separate exchange below.
        scan_clear_rx(radio);
        if(!scan_tx(radio, 0x39, command, sizeof(command))) break;
        uint8_t bytes[96];
        size_t used = 0;
        uint32_t begin = furi_get_tick();
        while(furi_get_tick() - begin < COMMAND_TIMEOUT_MS && !ok) {
            uint8_t byte;
            while(scan_pop(radio, &byte)) {
                if(used >= sizeof(bytes)) break;
                bytes[used++] = byte;
                size_t got = 0;
                if(seader_uhf_try_parse_frame(bytes, used, 1, 0x39, reply, sizeof(reply), &got)) {
                    size_t identity = got ? reply[0] : 0;
                    size_t length = got >= identity + 1U ? got - identity - 1U : 0;
                    if(identity == epc_len + 2U && got >= identity + 1U &&
                       memcmp(reply + 3, epc, epc_len) == 0 && length && length <= tid_cap) {
                        memcpy(tid, reply + identity + 1U, length);
                        *tid_len = length;
                        ok = true;
                    }
                    break;
                }
            }
            furi_delay_ms(2);
        }
    }
cleanup:
    if(!seader_uhf_scan_radio_clear_select(radio)) ok = false;
    if(!scan_rf_off(radio)) ok = false;
    if(!seader_uhf_scan_radio_restore(radio)) ok = false;
    if(!ok) *tid_len = 0;
    return ok;
}

uint32_t seader_uhf_scan_radio_overruns(const SeaderUhfScanRadio* radio) {
    return radio ? radio->overruns : 0;
}

uint32_t seader_uhf_scan_radio_invalid_frames(const SeaderUhfScanRadio* radio) {
    return radio ? radio->parser.invalid_frames : 0;
}

bool seader_uhf_scan_radio_close(SeaderUhfScanRadio* radio) {
    if(!radio || !radio->serial) return true;
    bool ok = true;
    if(radio->scanning || radio->profile_is_scan || !radio->rf_off_confirmed ||
       radio->last_error) {
        if((radio->scanning || !radio->rf_off_confirmed) &&
           !seader_uhf_scan_radio_stop(radio, NULL, NULL))
            ok = false;
        if(!seader_uhf_scan_radio_clear_select(radio)) ok = false;
        if(!seader_uhf_scan_radio_restore(radio)) ok = false;
    }
    furi_hal_serial_async_rx_stop(radio->serial);
    radio->rx_active = false;
    if(radio->initialized_by_app) furi_hal_serial_deinit(radio->serial);
    furi_hal_serial_control_release(radio->serial);
    radio->serial = NULL;
    radio->scanning = false;
    return ok;
}

const char* seader_uhf_scan_radio_last_error(const SeaderUhfScanRadio* radio) {
    return radio && radio->last_error ? radio->last_error : "radio unavailable";
}
