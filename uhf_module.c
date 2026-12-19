#include "uhf_module.h"

#include "seader_i.h"
#include "trace_log.h"
#include "uhf_frame.h"
#include "uhf_logic.h"
#include "uhf_uart.h"

#include <I2CCommand.h>
#include <I2CClockSpeed.h>
#include <Response.h>
#include <UHFModuleResponse.h>

#define TAG                         "SeaderUHF"
#define SEADER_UHF_UART_ID          FuriHalSerialIdUsart
#define SEADER_UHF_UART_BAUDRATE    115200U
#define SEADER_UHF_RX_MAX           96U
#define SEADER_UHF_PROBE_TIMEOUT_MS 220U
#define SEADER_UHF_PROBE_STEP_MS    5U
#define SEADER_UHF_CLOSE_SETTLE_MS  20U
#define SEADER_UHF_BUS_ADDRESS      0x2EU
#define SEADER_UHF_TID_HEADER_LEN   4U
/* A Monza 4QT in its public profile has a 2 word TID (E2801105, no serial) and answers a
   longer read with a memory overrun error. The 6 word read is for the private profile,
   reached through the access password. */
#define SEADER_UHF_WORDS_TID_PUBLIC 0x0002U
#define SEADER_UHF_WORDS_TID_READ   0x0006U
#define SEADER_UHF_WORDS_USER_READ  0x001FU

struct SeaderUhf {
    SeaderUhfUart uart;
    SeaderUhfModulePresence presence;
    SeaderUhfModuleProfile profile;
    uint8_t version_raw[SEADER_UHF_MODULE_VERSION_MAX_LEN];
    size_t version_raw_len;
    char hw_version[24];
    char sw_version[24];
    SeaderUhfTagSnapshot snapshot;
    /* A stored QT write changed the tag and it has not been confirmed back yet. Kept for
       the whole session so the next read gets another go at restoring it. */
    bool relock_pending;
    uint16_t relock_control;
    volatile bool stop_requested;
};

static const uint8_t seader_uhf_cmd_hw_version[] = {0xBB, 0x00, 0x03, 0x00, 0x01, 0x00, 0x04, 0x7E};
static const uint8_t seader_uhf_cmd_sw_version[] = {0xBB, 0x00, 0x03, 0x00, 0x01, 0x01, 0x05, 0x7E};
static const uint8_t seader_uhf_cmd_single_poll[] = {0xBB, 0x00, 0x22, 0x00, 0x00, 0x22, 0x7E};
static const uint8_t seader_uhf_cmd_rf_off[] = {0xBB, 0x00, 0xB0, 0x00, 0x01, 0x00, 0xB1, 0x7E};
static const uint8_t seader_uhf_cmd_rf_on[] = {0xBB, 0x00, 0xB0, 0x00, 0x01, 0xFF, 0xB0, 0x7E};
static const uint16_t seader_uhf_qt_public_mask = 0x4000U;

static void seader_uhf_log_hex(const char* label, const uint8_t* data, size_t len) {
    char hex[SEADER_UHF_EPC_MAX_LEN * 2U + 1U] = {0};
    if(len > SEADER_UHF_EPC_MAX_LEN) len = SEADER_UHF_EPC_MAX_LEN;
    for(size_t i = 0U; i < len; i++) {
        snprintf(hex + i * 2U, 3U, "%02x", data[i]);
    }
    SEADER_LOG_D(TAG, "%s=%s", label, hex);
}

/* What the module actually sent back, for a command whose expected reply did not come */
static void seader_uhf_log_last_rx(const SeaderUhf* uhf, const char* what) {
    char hex[24U * 2U + 1U] = {0};
    size_t len = uhf->uart.rx.stream_len;
    if(len > 24U) len = 24U;
    for(size_t i = 0U; i < len; i++) {
        snprintf(hex + i * 2U, 3U, "%02x", uhf->uart.rx.stream[i]);
    }
    SEADER_LOG_W(TAG, "%s: rx_len=%u rx=%s", what, (unsigned)uhf->uart.rx.stream_len, hex);
}

static void seader_uhf_reset_runtime_state(SeaderUhf* uhf) {
    if(!uhf) return;
    memset(&uhf->snapshot, 0, sizeof(uhf->snapshot));
}

static bool seader_uhf_send_expect_once(
    SeaderUhf* uhf,
    const uint8_t* tx,
    size_t tx_len,
    uint8_t expected_type,
    uint8_t expected_cmd,
    uint8_t* payload,
    size_t payload_cap,
    size_t* payload_len);

static bool seader_uhf_send_expect(
    SeaderUhf* uhf,
    const uint8_t* tx,
    size_t tx_len,
    uint8_t expected_type,
    uint8_t expected_cmd,
    uint8_t* payload,
    size_t payload_cap,
    size_t* payload_len) {
    if(!uhf || !tx || tx_len == 0U || !payload || !payload_len) return false;

    /* The module now and then swallows a command whole, most often the first one after
       a pause. Total silence gets one resend; every command sent here has the same effect
       when sent twice. A reply of any kind, an error included, is never resent. */
    for(uint8_t send = 0U; send < 2U; send++) {
        if(seader_uhf_send_expect_once(
               uhf, tx, tx_len, expected_type, expected_cmd, payload, payload_cap, payload_len)) {
            return true;
        }
        if(uhf->uart.rx.stream_len != 0U) break;
    }
    return false;
}

static bool seader_uhf_send_expect_once(
    SeaderUhf* uhf,
    const uint8_t* tx,
    size_t tx_len,
    uint8_t expected_type,
    uint8_t expected_cmd,
    uint8_t* payload,
    size_t payload_cap,
    size_t* payload_len) {
    seader_uhf_uart_rx_reset(&uhf->uart);
    if(!seader_uhf_uart_tx(&uhf->uart, tx, tx_len)) return false;

    uint32_t waited = 0U;
    while(waited <= SEADER_UHF_PROBE_TIMEOUT_MS) {
        if(seader_uhf_try_parse_frame(
               uhf->uart.rx.stream,
               uhf->uart.rx.stream_len,
               expected_type,
               expected_cmd,
               payload,
               payload_cap,
               payload_len)) {
            return true;
        }
        /* the module answered, with an error (command 0xFF): no point waiting longer.
           The frame stays in the rx stream for a caller that wants the code. */
        uint8_t error_payload[4] = {0};
        size_t error_len = 0U;
        if(expected_cmd != 0xFFU && seader_uhf_try_parse_frame(
                                        uhf->uart.rx.stream,
                                        uhf->uart.rx.stream_len,
                                        0x01U,
                                        0xFFU,
                                        error_payload,
                                        sizeof(error_payload),
                                        &error_len)) {
            return false;
        }
        furi_delay_ms(SEADER_UHF_PROBE_STEP_MS);
        waited += SEADER_UHF_PROBE_STEP_MS;
    }

    return false;
}

static bool seader_uhf_send_custom_expect(
    SeaderUhf* uhf,
    uint8_t command,
    const uint8_t* command_payload,
    size_t command_payload_len,
    uint8_t expected_type,
    uint8_t expected_cmd,
    uint8_t* payload,
    size_t payload_cap,
    size_t* payload_len) {
    uint8_t frame[80] = {0};
    size_t frame_len = 0U;
    if(!seader_uhf_build_frame(
           command, command_payload, command_payload_len, frame, sizeof(frame), &frame_len)) {
        return false;
    }
    return seader_uhf_send_expect(
        uhf, frame, frame_len, expected_type, expected_cmd, payload, payload_cap, payload_len);
}

static size_t
    seader_uhf_copy_ascii(char* dst, size_t dst_cap, const uint8_t* src, size_t src_len) {
    if(!dst || dst_cap == 0U || !src) return 0U;
    size_t out = 0U;
    for(size_t i = 0U; i < src_len && out + 1U < dst_cap; i++) {
        if(src[i] >= 0x20U && src[i] <= 0x7EU) dst[out++] = (char)src[i];
    }
    dst[out] = '\0';
    return out;
}

static void seader_uhf_apply_profile_from_versions(SeaderUhf* uhf) {
    uhf->profile.family = SeaderUhfModuleFamilyUnknown;
    uhf->profile.hardware_class = SeaderUhfHardwareClassUnknown;
    uhf->profile.baudrate = SEADER_UHF_UART_BAUDRATE;
    uhf->profile.query_word = 0x1020U;
    /* Select mode 0x02: the module sends Select before read, write and QT, but not
       before a poll. With 0x00 the mask left by the previous tag is applied to every
       poll, so a different tag never answers. */
    uhf->profile.inventory_mode = 0x02U;

    if(strstr(uhf->hw_version, "QM100")) {
        uhf->profile.family = SeaderUhfModuleFamilyQM100;
    } else if(strstr(uhf->hw_version, "M100")) {
        uhf->profile.family = SeaderUhfModuleFamilyM100;
    }

    if(strstr(uhf->hw_version, "30dBm")) {
        uhf->profile.hardware_class = SeaderUhfHardwareClass30dBm;
    } else if(strstr(uhf->hw_version, "26dBm")) {
        uhf->profile.hardware_class = SeaderUhfHardwareClass26dBm;
    } else if(strstr(uhf->hw_version, "20dBm")) {
        uhf->profile.hardware_class = SeaderUhfHardwareClass20dBm;
    }
}

/* The UART stays open from the first use until seader_uhf_end: one init and one deinit
   for the whole Read UHF visit instead of a pair around every module command. */
static bool seader_uhf_open_session(SeaderUhf* uhf) {
    if(uhf->uart.handle) return true;
    SEADER_LOG_I(TAG, "open_session: uart=%d baud=%lu", SEADER_UHF_UART_ID, uhf->profile.baudrate);
    bool ok = seader_uhf_uart_open(&uhf->uart, SEADER_UHF_UART_ID, uhf->profile.baudrate);
    SEADER_LOG_I(TAG, "open_session: %s", ok ? "ok" : "fail");
    return ok;
}

/* The module is never sent the sleep command (0x17): on the M100 it did not come back
   until its supply was cycled, and the supply is the board rail the app does not own. */
static void seader_uhf_rf_idle(SeaderUhf* uhf) {
    uint8_t payload[SEADER_UHF_RX_MAX] = {0};
    size_t payload_len = 0U;

    if(!uhf) return;
    if(uhf->uart.handle) {
        /* a missed command here would leave the carrier on */
        for(uint8_t attempt = 0U; attempt < 3U; attempt++) {
            if(seader_uhf_send_expect(
                   uhf,
                   seader_uhf_cmd_rf_off,
                   sizeof(seader_uhf_cmd_rf_off),
                   0x01U,
                   0xB0U,
                   payload,
                   sizeof(payload),
                   &payload_len)) {
                break;
            }
        }
        furi_delay_ms(SEADER_UHF_CLOSE_SETTLE_MS);
    }
}

static void seader_uhf_close_session(SeaderUhf* uhf) {
    if(!uhf) return;
    seader_uhf_rf_idle(uhf);
    seader_uhf_uart_close(&uhf->uart);
}

static bool seader_uhf_apply_ops_profile(SeaderUhf* uhf) {
    uint8_t payload[SEADER_UHF_RX_MAX] = {0};
    size_t payload_len = 0U;
    SEADER_LOG_I(TAG, "apply_ops_profile: start");
    if(!seader_uhf_send_expect(
           uhf,
           seader_uhf_cmd_rf_off,
           sizeof(seader_uhf_cmd_rf_off),
           0x01U,
           0xB0U,
           payload,
           sizeof(payload),
           &payload_len) ||
       payload_len < 1U || payload[0] != 0x00U) {
        seader_uhf_log_last_rx(uhf, "apply_ops_profile: rf_off failed");
        return false;
    }
    furi_delay_ms(50);
    if(!seader_uhf_send_expect(
           uhf,
           seader_uhf_cmd_rf_on,
           sizeof(seader_uhf_cmd_rf_on),
           0x01U,
           0xB0U,
           payload,
           sizeof(payload),
           &payload_len) ||
       payload_len < 1U || payload[0] != 0x00U) {
        SEADER_LOG_W(TAG, "apply_ops_profile: rf_on failed payload_len=%u", (unsigned)payload_len);
        return false;
    }
    furi_delay_ms(50);

    uint8_t query_payload[2] = {
        (uint8_t)(uhf->profile.query_word >> 8U), (uint8_t)uhf->profile.query_word};
    if(!seader_uhf_send_custom_expect(
           uhf,
           0x0EU,
           query_payload,
           sizeof(query_payload),
           0x01U,
           0x0EU,
           payload,
           sizeof(payload),
           &payload_len) ||
       payload_len < 1U || payload[0] != 0x00U) {
        SEADER_LOG_W(
            TAG, "apply_ops_profile: set query failed payload_len=%u", (unsigned)payload_len);
        return false;
    }

    if(!seader_uhf_send_custom_expect(
           uhf,
           0x12U,
           &uhf->profile.inventory_mode,
           1U,
           0x01U,
           0x12U,
           payload,
           sizeof(payload),
           &payload_len) ||
       payload_len < 1U || payload[0] != 0x00U) {
        SEADER_LOG_W(
            TAG, "apply_ops_profile: inventory mode failed payload_len=%u", (unsigned)payload_len);
        return false;
    }
    SEADER_LOG_I(TAG, "apply_ops_profile: ok");
    return true;
}

static bool seader_uhf_select_epc(SeaderUhf* uhf, const uint8_t* epc, size_t epc_len) {
    uint8_t command_payload[40] = {0};
    uint8_t payload[SEADER_UHF_RX_MAX] = {0};
    size_t payload_len = 0U;
    if(!uhf || !epc || epc_len == 0U || epc_len > 31U) return false;

    command_payload[0] = 0x01U;
    command_payload[1] = 0x00U;
    command_payload[2] = 0x00U;
    command_payload[3] = 0x00U;
    command_payload[4] = 0x20U;
    command_payload[5] = (uint8_t)(epc_len * 8U);
    command_payload[6] = 0x00U;
    memcpy(command_payload + 7U, epc, epc_len);

    if(!seader_uhf_send_custom_expect(
           uhf,
           0x0CU,
           command_payload,
           7U + epc_len,
           0x01U,
           0x0CU,
           payload,
           sizeof(payload),
           &payload_len)) {
        return false;
    }
    return payload_len >= 1U && payload[0] == 0x00U;
}

static bool seader_uhf_select_mask(
    SeaderUhf* uhf,
    uint8_t mem_bank,
    uint32_t bit_ptr,
    const uint8_t* mask,
    size_t mask_len) {
    uint8_t command_payload[48] = {0};
    uint8_t payload[SEADER_UHF_RX_MAX] = {0};
    size_t payload_len = 0U;

    if(!uhf || !mask || mask_len == 0U || mask_len > 31U) return false;

    command_payload[0] = (uint8_t)(mem_bank & 0x03U);
    command_payload[1] = (uint8_t)(bit_ptr >> 24U);
    command_payload[2] = (uint8_t)(bit_ptr >> 16U);
    command_payload[3] = (uint8_t)(bit_ptr >> 8U);
    command_payload[4] = (uint8_t)bit_ptr;
    command_payload[5] = (uint8_t)(mask_len * 8U);
    command_payload[6] = 0x00U;
    memcpy(command_payload + 7U, mask, mask_len);

    if(!seader_uhf_send_custom_expect(
           uhf,
           0x0CU,
           command_payload,
           7U + mask_len,
           0x01U,
           0x0CU,
           payload,
           sizeof(payload),
           &payload_len)) {
        return false;
    }

    return payload_len >= 1U && payload[0] == 0x00U;
}

static bool seader_uhf_read_memory_n(
    SeaderUhf* uhf,
    uint32_t access_password,
    uint8_t mem_bank,
    uint16_t word_ptr,
    uint16_t word_count,
    uint8_t* data_out,
    size_t data_out_cap,
    size_t* data_out_len,
    uint8_t attempts) {
    uint8_t command_payload[9] = {0};
    uint8_t payload[SEADER_UHF_RX_MAX] = {0};
    size_t payload_len = 0U;
    if(!uhf || !data_out || !data_out_len) return false;

    command_payload[0] = (uint8_t)(access_password >> 24U);
    command_payload[1] = (uint8_t)(access_password >> 16U);
    command_payload[2] = (uint8_t)(access_password >> 8U);
    command_payload[3] = (uint8_t)access_password;
    command_payload[4] = (uint8_t)(mem_bank & 0x03U);
    command_payload[5] = (uint8_t)(word_ptr >> 8U);
    command_payload[6] = (uint8_t)word_ptr;
    command_payload[7] = (uint8_t)(word_count >> 8U);
    command_payload[8] = (uint8_t)word_count;

    for(uint8_t attempt = 0U; attempt < attempts; attempt++) {
        if(seader_uhf_send_custom_expect(
               uhf,
               0x39U,
               command_payload,
               sizeof(command_payload),
               0x01U,
               0x39U,
               payload,
               sizeof(payload),
               &payload_len) &&
           payload_len >= 2U) {
            uint8_t ul = payload[0];
            if((size_t)ul + 1U <= payload_len) {
                size_t data_len = payload_len - (size_t)ul - 1U;
                if(data_len > 0U && data_len <= data_out_cap) {
                    memcpy(data_out, payload + 1U + ul, data_len);
                    *data_out_len = data_len;
                    return true;
                }
            }
        }
        /* an error reply comes back as command 0xFF with the code as its payload */
        uint8_t error_payload[4] = {0};
        size_t error_len = 0U;
        if(seader_uhf_try_parse_frame(
               uhf->uart.rx.stream,
               uhf->uart.rx.stream_len,
               0x01U,
               0xFFU,
               error_payload,
               sizeof(error_payload),
               &error_len) &&
           error_len > 0U) {
            SEADER_LOG_W(
                TAG,
                "read_memory: bank=%u ptr=%u words=%u error=0x%02x",
                mem_bank,
                word_ptr,
                word_count,
                error_payload[0]);
        }
        furi_delay_ms(15);
    }

    return false;
}

static bool seader_uhf_read_memory(
    SeaderUhf* uhf,
    uint32_t access_password,
    uint8_t mem_bank,
    uint16_t word_ptr,
    uint16_t word_count,
    uint8_t* data_out,
    size_t data_out_cap,
    size_t* data_out_len) {
    return seader_uhf_read_memory_n(
        uhf,
        access_password,
        mem_bank,
        word_ptr,
        word_count,
        data_out,
        data_out_cap,
        data_out_len,
        4U);
}

static bool seader_uhf_qt_read(SeaderUhf* uhf, uint32_t access_password, uint16_t* control_out) {
    uint8_t command_payload[8] = {0};
    uint8_t payload[SEADER_UHF_RX_MAX] = {0};
    size_t payload_len = 0U;

    if(!uhf || !control_out) return false;

    command_payload[0] = (uint8_t)(access_password >> 24U);
    command_payload[1] = (uint8_t)(access_password >> 16U);
    command_payload[2] = (uint8_t)(access_password >> 8U);
    command_payload[3] = (uint8_t)access_password;
    command_payload[4] = 0x00U;
    command_payload[5] = 0x01U;
    command_payload[6] = 0x00U;
    command_payload[7] = 0x00U;

    if(!seader_uhf_send_custom_expect(
           uhf,
           0xE5U,
           command_payload,
           sizeof(command_payload),
           0x01U,
           0xE5U,
           payload,
           sizeof(payload),
           &payload_len)) {
        seader_uhf_log_last_rx(uhf, "qt_read: no reply");
        return false;
    }
    /* Reply payload as seen from an M100 V2.3.5: one length byte, that many bytes of
       PC + EPC, then the two byte QT control word. */
    const size_t pc_epc_len = payload[0];
    if(payload_len < 3U || pc_epc_len + 3U > payload_len) {
        seader_uhf_log_last_rx(uhf, "qt_read: bad reply");
        return false;
    }

    *control_out =
        (uint16_t)(((uint16_t)payload[pc_epc_len + 1U] << 8U) | payload[pc_epc_len + 2U]);
    return true;
}

static bool seader_uhf_qt_write(
    SeaderUhf* uhf,
    uint32_t access_password,
    uint16_t control_word,
    bool persistent) {
    uint8_t command_payload[8] = {0};
    uint8_t payload[SEADER_UHF_RX_MAX] = {0};
    size_t payload_len = 0U;

    if(!uhf) return false;

    command_payload[0] = (uint8_t)(access_password >> 24U);
    command_payload[1] = (uint8_t)(access_password >> 16U);
    command_payload[2] = (uint8_t)(access_password >> 8U);
    command_payload[3] = (uint8_t)access_password;
    command_payload[4] = 0x01U;
    /* Monza 4 datasheet: 0 writes volatile memory (a "peek", gone when the tag loses
       power), 1 writes the tag's NVM */
    command_payload[5] = persistent ? 0x01U : 0x00U;
    command_payload[6] = (uint8_t)(control_word >> 8U);
    command_payload[7] = (uint8_t)control_word;

    if(!seader_uhf_send_custom_expect(
           uhf,
           0xE5U,
           command_payload,
           sizeof(command_payload),
           0x01U,
           0xE6U,
           payload,
           sizeof(payload),
           &payload_len)) {
        seader_uhf_log_last_rx(uhf, "qt_write: no reply");
        return false;
    }

    /* Reply (firmware manual 2.36.2): length byte, that many bytes of PC + EPC, then one
       status byte, 0x00 for success. */
    const size_t pc_epc_len = payload[0];
    if(payload_len < 2U || pc_epc_len + 2U > payload_len) {
        seader_uhf_log_last_rx(uhf, "qt_write: bad reply");
        return false;
    }
    const uint8_t status = payload[pc_epc_len + 1U];
    SEADER_LOG_I(
        TAG, "qt_write: 0x%04x persistent=%d status=0x%02x", control_word, persistent, status);
    return status == 0x00U;
}

static bool
    seader_uhf_restore_qt_control(SeaderUhf* uhf, uint32_t access_password, const uint8_t* tid) {
    /* QT_SR and QT_MEM, the two bits the tag implements */
    const uint16_t qt_bits = 0xC000U;

    if(!uhf || !tid) return false;

    /* Write back the control word the tag had before the unlock (never a value rebuilt
       from a later read, which could drop the short-range bit), and only believe it once
       the tag reads it back. Known limit: the select is on the TID header, so a second
       Monza 4QT in range could take the write instead. */
    for(uint8_t attempt = 0U; attempt < 4U; attempt++) {
        uint16_t control_now = 0U;
        if(attempt > 0U) furi_delay_ms(30);
        if(!seader_uhf_select_mask(uhf, 0x02U, 0x00000000U, tid, SEADER_UHF_TID_HEADER_LEN)) {
            continue;
        }
        furi_delay_ms(20);
        if(!seader_uhf_qt_write(uhf, access_password, uhf->relock_control, true)) continue;
        if(seader_uhf_qt_read(uhf, access_password, &control_now) &&
           (control_now & qt_bits) == (uhf->relock_control & qt_bits)) {
            return true;
        }
    }

    return false;
}

static bool seader_uhf_parse_single_poll(
    const uint8_t* payload,
    size_t payload_len,
    uint8_t* epc,
    size_t epc_cap,
    size_t* epc_len) {
    if(!payload || payload_len < 5U || !epc || !epc_len) return false;
    size_t parsed_epc_len = payload_len - 5U;
    if(parsed_epc_len == 0U || parsed_epc_len > epc_cap) return false;
    memcpy(epc, payload + 3U, parsed_epc_len);
    *epc_len = parsed_epc_len;
    return true;
}

SeaderUhf* seader_uhf_alloc(void) {
    SeaderUhf* uhf = calloc(1, sizeof(SeaderUhf));
    if(!uhf) return NULL;
    uhf->profile.baudrate = SEADER_UHF_UART_BAUDRATE;
    uhf->profile.query_word = 0x1020U;
    uhf->profile.inventory_mode = 0x02U;
    return uhf;
}

void seader_uhf_free(SeaderUhf* uhf) {
    if(!uhf) return;
    seader_uhf_end(uhf);
    free(uhf);
}

bool seader_uhf_begin(SeaderUhf* uhf) {
    if(!uhf) return false;

    seader_uhf_reset_runtime_state(uhf);
    /* the module now and then misses a command; one unanswered version query should not
       hide Read UHF for the whole visit */
    for(uint8_t attempt = 0U; attempt < 2U; attempt++) {
        if(seader_uhf_refresh_presence(uhf)) return true;
        furi_delay_ms(100);
    }
    return false;
}

void seader_uhf_end(SeaderUhf* uhf) {
    if(!uhf) return;
    seader_uhf_close_session(uhf);
    seader_uhf_reset_runtime_state(uhf);
}

bool seader_uhf_refresh_presence(SeaderUhf* uhf) {
    uint8_t hw_payload[SEADER_UHF_RX_MAX] = {0};
    uint8_t sw_payload[SEADER_UHF_RX_MAX] = {0};
    size_t hw_payload_len = 0U;
    size_t sw_payload_len = 0U;
    if(!uhf) return false;

    memset(uhf->hw_version, 0, sizeof(uhf->hw_version));
    memset(uhf->sw_version, 0, sizeof(uhf->sw_version));
    memset(uhf->version_raw, 0, sizeof(uhf->version_raw));
    uhf->version_raw_len = 0U;
    uhf->presence = SeaderUhfModulePresenceAbsent;

    if(!seader_uhf_open_session(uhf)) return false;
    bool hw_ok = seader_uhf_send_expect(
        uhf,
        seader_uhf_cmd_hw_version,
        sizeof(seader_uhf_cmd_hw_version),
        0x01U,
        0x03U,
        hw_payload,
        sizeof(hw_payload),
        &hw_payload_len);
    furi_delay_ms(10);
    bool sw_ok = seader_uhf_send_expect(
        uhf,
        seader_uhf_cmd_sw_version,
        sizeof(seader_uhf_cmd_sw_version),
        0x01U,
        0x03U,
        sw_payload,
        sizeof(sw_payload),
        &sw_payload_len);
    const bool detected = hw_ok || sw_ok;
    seader_uhf_rf_idle(uhf);
    SEADER_LOG_I(TAG, "presence: hw_ok=%d sw_ok=%d", hw_ok, sw_ok);

    if(!detected) return false;

    seader_uhf_copy_ascii(uhf->hw_version, sizeof(uhf->hw_version), hw_payload, hw_payload_len);
    seader_uhf_copy_ascii(uhf->sw_version, sizeof(uhf->sw_version), sw_payload, sw_payload_len);
    uhf->version_raw_len = (size_t)snprintf(
        (char*)uhf->version_raw,
        sizeof(uhf->version_raw),
        "SW=%s|HW=%s",
        uhf->sw_version,
        uhf->hw_version);
    if(uhf->version_raw_len >= sizeof(uhf->version_raw)) {
        uhf->version_raw_len = sizeof(uhf->version_raw) - 1U;
    }

    seader_uhf_apply_profile_from_versions(uhf);
    uhf->presence = SeaderUhfModulePresencePresent;
    return true;
}

bool seader_uhf_relock_pending(const SeaderUhf* uhf) {
    return uhf && uhf->relock_pending;
}

void seader_uhf_request_stop(SeaderUhf* uhf, bool stop) {
    if(uhf) uhf->stop_requested = stop;
}

bool seader_uhf_is_available(const SeaderUhf* uhf) {
    return uhf && uhf->presence == SeaderUhfModulePresencePresent;
}

const SeaderUhfModuleProfile* seader_uhf_get_profile(const SeaderUhf* uhf) {
    return uhf ? &uhf->profile : NULL;
}

const SeaderUhfTagSnapshot* seader_uhf_get_snapshot(const SeaderUhf* uhf) {
    return uhf ? &uhf->snapshot : NULL;
}

const char* seader_uhf_get_hw_version(const SeaderUhf* uhf) {
    return uhf ? uhf->hw_version : "";
}

const char* seader_uhf_get_sw_version(const SeaderUhf* uhf) {
    return uhf ? uhf->sw_version : "";
}

bool seader_uhf_inventory_tag(SeaderUhf* uhf, SeaderUhfReadResult* result) {
    uint8_t payload[SEADER_UHF_RX_MAX] = {0};
    size_t payload_len = 0U;
    if(!uhf || !result) return false;
    memset(result, 0, sizeof(*result));
    SEADER_LOG_I(TAG, "inventory: start");

    if(!seader_uhf_open_session(uhf)) {
        SEADER_LOG_W(TAG, "inventory: session open failed");
        return false;
    }
    bool ok = false;
    bool polled = false;
    do {
        if(!seader_uhf_apply_ops_profile(uhf)) {
            SEADER_LOG_W(TAG, "inventory: apply ops profile failed");
            break;
        }

        for(uint8_t i = 0U; i < 6U && !uhf->stop_requested; i++) {
            if(seader_uhf_send_expect(
                   uhf,
                   seader_uhf_cmd_single_poll,
                   sizeof(seader_uhf_cmd_single_poll),
                   0x02U,
                   0x22U,
                   payload,
                   sizeof(payload),
                   &payload_len) &&
               seader_uhf_parse_single_poll(
                   payload,
                   payload_len,
                   result->tag.epc,
                   sizeof(result->tag.epc),
                   &result->tag.epc_len)) {
                polled = true;
                SEADER_LOG_I(TAG, "inventory: poll ok epc_len=%u", (unsigned)result->tag.epc_len);
                break;
            }
            furi_delay_ms(50);
        }

        if(!polled) {
            SEADER_LOG_W(TAG, "inventory: no tag response");
            break;
        }
        if(!seader_uhf_select_epc(uhf, result->tag.epc, result->tag.epc_len)) {
            SEADER_LOG_W(TAG, "inventory: select EPC failed");
            break;
        }
        furi_delay_ms(20);
        if(!seader_uhf_read_memory(
               uhf,
               0U,
               0x02U,
               0x0000U,
               SEADER_UHF_WORDS_TID_PUBLIC,
               result->tag.public_tid,
               sizeof(result->tag.public_tid),
               &result->tag.public_tid_len)) {
            SEADER_LOG_W(TAG, "inventory: public TID read failed");
            break;
        }
        if(!seader_uhf_build_sam_csn(
               result->tag.public_tid,
               result->tag.public_tid_len,
               result->tag.epc,
               result->tag.epc_len,
               result->tag.sam_csn,
               sizeof(result->tag.sam_csn),
               &result->tag.sam_csn_len)) {
            SEADER_LOG_W(
                TAG,
                "inventory: SAM CSN normalize failed public_tid_len=%u",
                (unsigned)result->tag.public_tid_len);
            break;
        }
        SEADER_LOG_I(
            TAG,
            "inventory: tid_len=%u sam_csn_len=%u",
            (unsigned)result->tag.public_tid_len,
            (unsigned)result->tag.sam_csn_len);
    } while(false);
    /* the EPC alone is a result; callers that need the TID check its length */
    ok = polled;
    seader_uhf_rf_idle(uhf);

    if(ok) {
        seader_uhf_log_hex("inventory: epc", result->tag.epc, result->tag.epc_len);
        seader_uhf_log_hex("inventory: tid", result->tag.public_tid, result->tag.public_tid_len);
        memcpy(&uhf->snapshot, &result->tag, sizeof(uhf->snapshot));
        result->module_ok = true;
    }
    return ok;
}

bool seader_uhf_set_access_password(SeaderUhf* uhf, const uint8_t* key, size_t key_len) {
    if(!uhf || !key || key_len != 4U) return false;
    memcpy(uhf->snapshot.access_password, key, 4U);
    uhf->snapshot.access_password_len = 4U;
    return true;
}

bool seader_uhf_read_private_data(SeaderUhf* uhf, SeaderUhfReadResult* result) {
    uint8_t tid[SEADER_UHF_TID_MAX_LEN] = {0};
    uint8_t user[SEADER_UHF_USER_DATA_MAX_LEN] = {0};
    size_t tid_len = 0U;
    size_t user_len = 0U;
    uint32_t access_password = 0U;
    uint16_t qt_control = 0U;
    bool qt_known = false;
    if(!uhf || !result || uhf->snapshot.epc_len == 0U) return false;
    if(uhf->snapshot.access_password_len == 4U) {
        access_password = ((uint32_t)uhf->snapshot.access_password[0] << 24U) |
                          ((uint32_t)uhf->snapshot.access_password[1] << 16U) |
                          ((uint32_t)uhf->snapshot.access_password[2] << 8U) |
                          uhf->snapshot.access_password[3];
    }

    if(!seader_uhf_open_session(uhf)) return false;
    bool ok = false;
    do {
        /* The SAM asks for this once and gives up on a failure, so a module that sits
           out a command or two (seen for close to half a second) gets more than one go. */
        bool profile_ok = false;
        for(uint8_t attempt = 0U; attempt < 3U && !profile_ok; attempt++) {
            if(attempt > 0U) furi_delay_ms(50);
            profile_ok = seader_uhf_apply_ops_profile(uhf);
        }
        if(!profile_ok) break;
        if(uhf->snapshot.public_tid_len == SEADER_UHF_TRACE_TID_LEN) {
            if(!seader_uhf_select_mask(
                   uhf,
                   0x02U,
                   0x00000000U,
                   uhf->snapshot.public_tid,
                   uhf->snapshot.public_tid_len)) {
                break;
            }
        } else if(!seader_uhf_select_epc(uhf, uhf->snapshot.epc, uhf->snapshot.epc_len)) {
            break;
        }
        furi_delay_ms(20);

        if(access_password != 0U && seader_uhf_qt_read(uhf, access_password, &qt_control)) {
            qt_known = true;
        }

        SeaderUhfPrivateReadPlan plan =
            seader_uhf_plan_private_read(access_password != 0U, qt_known, qt_control);
        SEADER_LOG_I(
            TAG,
            "private read: password=%d qt_known=%d qt=0x%04x unlock=%d",
            access_password != 0U,
            qt_known,
            qt_control,
            plan.should_unlock);
        if(!plan.can_read) break;

        if(plan.should_unlock) {
            /* Switch the tag to its private memory map with a stored (NVM) write, then
               check that the long TID is readable. A volatile "peek" write would be the
               gentler choice, but it does not survive from one M100 command to the next:
               the control word read back afterwards was still public. The relock at the
               end of this function writes the public map back. */
            const uint16_t private_control = (uint16_t)(qt_control & ~seader_uhf_qt_public_mask);
            uint16_t control_now = 0xFFFFU;

            /* before the write, not after: a write whose reply is missed may still
               have reached the tag */
            uhf->relock_pending = true;
            uhf->relock_control = qt_control;
            if(!seader_uhf_qt_write(uhf, access_password, private_control, true)) break;
            furi_delay_ms(20);
            /* the EPC is different in the private map: select on the TID header, which is
               the same in both */
            if(!seader_uhf_select_mask(
                   uhf, 0x02U, 0x00000000U, uhf->snapshot.public_tid, SEADER_UHF_TID_HEADER_LEN)) {
                SEADER_LOG_W(TAG, "private read: select after unlock failed");
                break;
            }
            furi_delay_ms(20);
            const bool control_read = seader_uhf_qt_read(uhf, access_password, &control_now);
            SEADER_LOG_I(
                TAG, "private read: after unlock qt_read=%d qt=0x%04x", control_read, control_now);
        }

        if(tid_len == 0U &&
           !seader_uhf_read_memory(
               uhf, 0U, 0x02U, 0x0000U, SEADER_UHF_WORDS_TID_READ, tid, sizeof(tid), &tid_len) &&
           !seader_uhf_read_memory(
               uhf,
               access_password,
               0x02U,
               0x0000U,
               SEADER_UHF_WORDS_TID_READ,
               tid,
               sizeof(tid),
               &tid_len)) {
            break;
        }

        if(!seader_uhf_read_memory(
               uhf, 0U, 0x03U, 0x0000U, SEADER_UHF_WORDS_USER_READ, user, sizeof(user), &user_len) &&
           !seader_uhf_read_memory(
               uhf,
               access_password,
               0x03U,
               0x0000U,
               SEADER_UHF_WORDS_USER_READ,
               user,
               sizeof(user),
               &user_len)) {
            break;
        }
        memcpy(uhf->snapshot.private_tid, tid, tid_len);
        uhf->snapshot.private_tid_len = tid_len;
        memcpy(uhf->snapshot.user_data, user, user_len);
        uhf->snapshot.user_data_len = user_len;
        ok = true;
    } while(false);

    /* always put the tag back, whether or not the read worked; also when an earlier
       read in this session did not manage to */
    if(uhf->relock_pending && access_password != 0U) {
        const bool restored =
            seader_uhf_restore_qt_control(uhf, access_password, uhf->snapshot.public_tid);
        if(restored) uhf->relock_pending = false;
        SEADER_LOG_I(TAG, "private read: ok=%d restored=%d", ok, restored);
    }
    seader_uhf_rf_idle(uhf);

    if(ok) {
        result->module_ok = true;
        result->private_data_ok = true;
        memcpy(&result->tag, &uhf->snapshot, sizeof(result->tag));
    }
    return ok;
}

static bool seader_uhf_send_response_payload(
    Seader* seader,
    Response_t* response,
    const OCTET_STRING_t* request_header) {
    const uint8_t* header = request_header->buf;
    seader_send_response(seader, response, header[1], header[0], 0x00U);
    return true;
}

bool seader_uhf_handle_i2c_command(Seader* seader, SeaderUhf* uhf, const I2CCommand_t* i2c_command) {
    if(!seader || !uhf || !i2c_command || !i2c_command->header.buf ||
       i2c_command->header.size != 6U) {
        return false;
    }
    if(i2c_command->busAddress != SEADER_UHF_BUS_ADDRESS) return false;

    Response_t response = {0};
    response.present = Response_PR_uhfModuleResponse;
    UHFModuleResponse_t* uhf_response = &response.choice.uhfModuleResponse;
    memset(uhf_response, 0, sizeof(*uhf_response));

    switch(i2c_command->uhfModuleCommand.present) {
    case UHFModuleCommand_PR_uhfModuleCommandGetVersion:
        uhf_response->present = UHFModuleResponse_PR_uhfModuleResponseVersion;
        OCTET_STRING_fromBuf(
            &uhf_response->choice.uhfModuleResponseVersion,
            (const char*)uhf->version_raw,
            uhf->version_raw_len);
        break;
    case UHFModuleCommand_PR_uhfModuleCommandGetProperties:
        uhf_response->present = UHFModuleResponse_PR_uhfModuleResponseGetProperties;
        uhf_response->choice.uhfModuleResponseGetProperties.i2cMaxClockSpeedInKHz =
            calloc(1, sizeof(I2CClockSpeed_t));
        *uhf_response->choice.uhfModuleResponseGetProperties.i2cMaxClockSpeedInKHz =
            I2CClockSpeed_i2c100KHz;
        break;
    case UHFModuleCommand_PR_uhfModuleCommandSetAccessPassword:
        uhf_response->present = UHFModuleResponse_PR_uhfModuleResponseSetAccessPassword;
        (void)seader_uhf_set_access_password(
            uhf,
            i2c_command->uhfModuleCommand.choice.uhfModuleCommandSetAccessPassword.buf,
            i2c_command->uhfModuleCommand.choice.uhfModuleCommandSetAccessPassword.size);
        break;
    case UHFModuleCommand_PR_uhfModuleCommandGetPrivateData: {
        SeaderUhfReadResult result = {0};
        uint8_t sam_tid[SEADER_UHF_TRACE_TID_LEN] = {0};
        uint8_t sam_user_data[SEADER_UHF_SAM_USER_DATA_LEN] = {0};
        size_t sam_tid_len = 0U;
        size_t sam_user_data_len = 0U;
        if(!seader_uhf_read_private_data(uhf, &result)) {
            ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_Response, &response);
            return false;
        }
        if(!seader_uhf_normalize_private_data_for_sam(
               result.tag.private_tid,
               result.tag.private_tid_len,
               result.tag.user_data,
               result.tag.user_data_len,
               sam_tid,
               sizeof(sam_tid),
               &sam_tid_len,
               sam_user_data,
               sizeof(sam_user_data),
               &sam_user_data_len)) {
            ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_Response, &response);
            return false;
        }
        uhf_response->present = UHFModuleResponse_PR_uhfModuleResponseGetPrivateData;
        OCTET_STRING_fromBuf(
            &uhf_response->choice.uhfModuleResponseGetPrivateData.tid,
            (const char*)sam_tid,
            sam_tid_len);
        OCTET_STRING_fromBuf(
            &uhf_response->choice.uhfModuleResponseGetPrivateData.userData,
            (const char*)sam_user_data,
            sam_user_data_len);
        break;
    }
    default:
        ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_Response, &response);
        return false;
    }

    bool ok = seader_uhf_send_response_payload(seader, &response, &i2c_command->header);
    ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_Response, &response);
    return ok;
}
