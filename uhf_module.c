#include "uhf_module.h"

#include "trace_log.h"
#include "uhf_frame.h"
#include "uhf_logic.h"
#include "uhf_radio_profile.h"
#include "uhf_uart.h"

#define TAG                         "SeaderUHF"
#define SEADER_UHF_UART_ID          FuriHalSerialIdUsart
#define SEADER_UHF_UART_BAUDRATE    115200U
#define SEADER_UHF_RX_MAX           96U
#define SEADER_UHF_PROBE_TIMEOUT_MS 220U
#define SEADER_UHF_PROBE_STEP_MS    5U
#define SEADER_UHF_CLOSE_SETTLE_MS  20U
#define SEADER_UHF_TID_HEADER_LEN   4U
/* A Monza 4QT in its public profile has a 2 word TID (E2801105, no serial) and answers a
   longer read with a memory overrun error. The 6 word read is for the private profile,
   reached through the access password. */
#define SEADER_UHF_WORDS_TID_PUBLIC 0x0002U
#define SEADER_UHF_WORDS_TID_READ   0x0006U
#define SEADER_UHF_WORDS_PUBLIC_EPC 0x0006U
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
    /* A persistent private map may survive an app restart. */
    bool relock_pending;
    SeaderUhfError last_error;
    uint16_t last_qt_control;
    volatile bool stop_requested;
    SeaderUhfProgressCallback progress_callback;
    void* progress_context;
    SeaderUhfSettings radio_settings;
    bool sio_override_active;
};

void seader_uhf_set_progress_callback(
    SeaderUhf* uhf,
    SeaderUhfProgressCallback callback,
    void* context) {
    if(!uhf) return;
    uhf->progress_callback = callback;
    uhf->progress_context = context;
}

static const uint8_t seader_uhf_cmd_hw_version[] = {0xBB, 0x00, 0x03, 0x00, 0x01, 0x00, 0x04, 0x7E};
static const uint8_t seader_uhf_cmd_sw_version[] = {0xBB, 0x00, 0x03, 0x00, 0x01, 0x01, 0x05, 0x7E};
static const uint8_t seader_uhf_cmd_single_poll[] = {0xBB, 0x00, 0x22, 0x00, 0x00, 0x22, 0x7E};
static const uint8_t seader_uhf_cmd_rf_off[] = {0xBB, 0x00, 0xB0, 0x00, 0x01, 0x00, 0xB1, 0x7E};
static const uint8_t seader_uhf_cmd_rf_on[] = {0xBB, 0x00, 0xB0, 0x00, 0x01, 0xFF, 0xB0, 0x7E};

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
    /* A reply that has started is waited out; it is still never resent. */
    while(waited <=
          seader_uhf_reply_timeout_ms(uhf->uart.rx.stream_len, SEADER_UHF_PROBE_TIMEOUT_MS)) {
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
    if(seader_uhf_uart_is_open(&uhf->uart)) return true;
    SEADER_LOG_I(TAG, "open_session: uart=%d baud=%lu", SEADER_UHF_UART_ID, uhf->profile.baudrate);
    bool ok = seader_uhf_uart_open(&uhf->uart, SEADER_UHF_UART_ID, uhf->profile.baudrate);
    SEADER_LOG_I(TAG, "open_session: %s", ok ? "ok" : "fail");
    return ok;
}

/* The module is never sent the sleep command (0x17): on the M100 it did not come back
   until its supply was cycled, and the supply is the board rail the app does not own. */
static bool seader_uhf_rf_idle(SeaderUhf* uhf) {
    uint8_t payload[SEADER_UHF_RX_MAX] = {0};
    size_t payload_len = 0U;

    if(!uhf) return false;
    if(seader_uhf_uart_is_open(&uhf->uart)) {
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
                   &payload_len) &&
               payload_len >= 1U && payload[0] == 0x00U) {
                furi_delay_ms(SEADER_UHF_CLOSE_SETTLE_MS);
                return true;
            }
        }
        furi_delay_ms(SEADER_UHF_CLOSE_SETTLE_MS);
    }
    return false;
}

static void seader_uhf_close_session(SeaderUhf* uhf) {
    if(!uhf) return;
    seader_uhf_rf_idle(uhf);
    seader_uhf_uart_close(&uhf->uart);
}

static bool seader_uhf_disable_idle_modes(SeaderUhf* uhf) {
    uint8_t reply[1] = {0};
    size_t reply_len = 0U;
    const uint8_t no_auto_sleep = 0U;
    const uint8_t exit_idle[] = {0U, 1U, 0U};

    /* Keep the module awake throughout a Read UHF visit. Both commands and
       acknowledgments were verified on the attached M100 V2.3.5. */
    if(!seader_uhf_send_custom_expect(
           uhf,
           0x1DU,
           &no_auto_sleep,
           sizeof(no_auto_sleep),
           0x01U,
           0x1DU,
           reply,
           sizeof(reply),
           &reply_len) ||
       reply_len != 1U || reply[0] != 0U)
        return false;
    if(!seader_uhf_send_custom_expect(
           uhf, 0x04U, exit_idle, sizeof(exit_idle), 0x01U, 0x04U, reply, sizeof(reply), &reply_len) ||
       reply_len != 1U || reply[0] != 0U)
        return false;
    return true;
}

static bool seader_uhf_config_command(
    SeaderUhf* uhf,
    uint8_t command,
    const uint8_t* input,
    size_t input_len,
    uint8_t* output,
    size_t output_cap,
    size_t expected_len) {
    size_t output_len = 0U;
    return seader_uhf_send_custom_expect(
               uhf, command, input, input_len, 0x01U, command, output, output_cap, &output_len) &&
           output_len == expected_len;
}

static bool seader_uhf_radio_exchange(
    void* context,
    uint8_t command,
    const uint8_t* request,
    size_t request_len,
    uint8_t* response,
    size_t response_cap,
    size_t expected_len) {
    return seader_uhf_config_command(
        context, command, request, request_len, response, response_cap, expected_len);
}

/* Apply only volatile module settings, then verify the region and power readbacks. */
static bool seader_uhf_configure_radio(SeaderUhf* uhf, const SeaderUhfSettings* settings) {
    return seader_uhf_radio_configure(settings, seader_uhf_radio_exchange, uhf);
}

static bool seader_uhf_apply_ops_profile(SeaderUhf* uhf, bool sio) {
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
    const SeaderUhfSettings sio_settings = {
        .region = SeaderUhfRegionUs,
        .power_cdbm = 2000U,
        .scan_power_cdbm = 2000U,
        .channel = SeaderUhfChannelAuto,
    };
    if(sio) uhf->sio_override_active = true;
    if(!seader_uhf_configure_radio(uhf, sio ? &sio_settings : &uhf->radio_settings)) {
        SEADER_LOG_W(TAG, "radio profile setup failed");
        return false;
    }
    const uint8_t demod[4] = {0x02U, 0x06U, 0x00U, 0xB0U};
    if(!seader_uhf_config_command(uhf, 0xF0U, demod, sizeof(demod), payload, sizeof(payload), 1U) ||
       payload[0] != 0U ||
       !seader_uhf_config_command(uhf, 0xF1U, NULL, 0U, payload, sizeof(payload), 4U) ||
       memcmp(payload, demod, sizeof(demod)) != 0) {
        SEADER_LOG_W(TAG, "demodulator setup failed");
        return false;
    }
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
    if(!seader_uhf_config_command(uhf, 0x0DU, NULL, 0U, payload, sizeof(payload), 2U) ||
       payload[0] != query_payload[0] || payload[1] != query_payload[1])
        return false;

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

static bool seader_uhf_select_epc(SeaderUhf* uhf, const uint8_t* epc, size_t epc_len) {
    return seader_uhf_select_mask(uhf, 0x01U, 0x20U, epc, epc_len);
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

static bool seader_uhf_qt_read(
    SeaderUhf* uhf,
    uint32_t access_password,
    const uint8_t* expected_epc,
    size_t expected_epc_len,
    uint16_t* control_out) {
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
    if(payload_len < 3U || pc_epc_len < 2U || pc_epc_len + 3U > payload_len ||
       (expected_epc && (pc_epc_len != expected_epc_len + 2U ||
                         memcmp(payload + 3U, expected_epc, expected_epc_len) != 0))) {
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
    const uint8_t* expected_epc,
    size_t expected_epc_len) {
    uint8_t command_payload[8] = {0};
    uint8_t payload[SEADER_UHF_RX_MAX] = {0};
    size_t payload_len = 0U;

    if(!uhf || !seader_uhf_build_qt_write_command(access_password, control_word, command_payload))
        return false;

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
    if(payload_len < 2U || pc_epc_len + 2U > payload_len || pc_epc_len != expected_epc_len + 2U ||
       memcmp(payload + 3U, expected_epc, expected_epc_len) != 0) {
        seader_uhf_log_last_rx(uhf, "qt_write: bad reply");
        return false;
    }
    const uint8_t status = payload[pc_epc_len + 1U];
    SEADER_LOG_I(TAG, "qt_write: 0x%04x status=0x%02x", control_word, status);
    return status == 0x00U;
}

SeaderUhf* seader_uhf_alloc(void) {
    SeaderUhf* uhf = calloc(1, sizeof(SeaderUhf));
    if(!uhf) return NULL;
    uhf->profile.baudrate = SEADER_UHF_UART_BAUDRATE;
    uhf->profile.query_word = 0x1020U;
    uhf->profile.inventory_mode = 0x02U;
    uhf->radio_settings.region = SeaderUhfRegionUs;
    uhf->radio_settings.power_cdbm = 2000U;
    uhf->radio_settings.scan_power_cdbm = 2000U;
    uhf->radio_settings.channel = SeaderUhfChannelAuto;
    return uhf;
}

void seader_uhf_free(SeaderUhf* uhf) {
    if(!uhf) return;
    seader_uhf_end(uhf);
    free(uhf);
}

bool seader_uhf_begin(SeaderUhf* uhf) {
    if(!uhf) return false;

    if(uhf->sio_override_active) seader_uhf_end(uhf);

    seader_uhf_reset_runtime_state(uhf);
    /* the module now and then misses a command; one unanswered version query should not
       hide Read UHF for the whole visit */
    for(uint8_t attempt = 0U; attempt < 2U; attempt++) {
        if(seader_uhf_refresh_presence(uhf) && seader_uhf_disable_idle_modes(uhf)) return true;
        furi_delay_ms(100);
    }
    uhf->presence = SeaderUhfModulePresenceAbsent;
    seader_uhf_close_session(uhf);
    return false;
}

static bool seader_uhf_restore_radio_profile(SeaderUhf* uhf) {
    if(!uhf->sio_override_active) return true;
    if(!seader_uhf_uart_is_open(&uhf->uart)) return false;
    for(uint8_t attempt = 0U; attempt < 3U; attempt++) {
        if(seader_uhf_rf_idle(uhf) && seader_uhf_configure_radio(uhf, &uhf->radio_settings)) {
            uhf->sio_override_active = false;
            return true;
        }
    }
    SEADER_LOG_E(TAG, "UHF radio profile restore failed");
    return false;
}

void seader_uhf_end(SeaderUhf* uhf) {
    if(!uhf) return;
    seader_uhf_restore_radio_profile(uhf);
    seader_uhf_close_session(uhf);
    seader_uhf_reset_runtime_state(uhf);
}

bool seader_uhf_set_radio_settings(SeaderUhf* uhf, const SeaderUhfSettings* settings) {
    if(!uhf || !settings) return false;
    const uint16_t max_power = uhf->profile.hardware_class == SeaderUhfHardwareClass20dBm ||
                                       uhf->profile.hardware_class ==
                                           SeaderUhfHardwareClassUnknown ?
                                   2000U :
                                   2600U;
    if(settings->power_cdbm > max_power || !seader_uhf_open_session(uhf) ||
       !seader_uhf_rf_idle(uhf))
        return false;
    if(!seader_uhf_configure_radio(uhf, settings)) {
        if(!seader_uhf_configure_radio(uhf, &uhf->radio_settings))
            SEADER_LOG_E(TAG, "UHF radio profile rollback failed");
        return false;
    }
    uhf->radio_settings = *settings;
    uhf->sio_override_active = false;
    return true;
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
                     &hw_payload_len) &&
                 seader_uhf_version_response_valid(hw_payload, hw_payload_len, 0U);
    furi_delay_ms(10);
    bool sw_ok = seader_uhf_send_expect(
                     uhf,
                     seader_uhf_cmd_sw_version,
                     sizeof(seader_uhf_cmd_sw_version),
                     0x01U,
                     0x03U,
                     sw_payload,
                     sizeof(sw_payload),
                     &sw_payload_len) &&
                 seader_uhf_version_response_valid(sw_payload, sw_payload_len, 1U);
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

SeaderUhfError seader_uhf_get_last_error(const SeaderUhf* uhf) {
    return uhf ? uhf->last_error : SeaderUhfErrorOpen;
}

uint16_t seader_uhf_get_last_qt_control(const SeaderUhf* uhf) {
    return uhf ? uhf->last_qt_control : 0U;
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

const uint8_t* seader_uhf_get_version_raw(const SeaderUhf* uhf, size_t* version_len) {
    if(version_len) *version_len = uhf ? uhf->version_raw_len : 0U;
    return uhf ? uhf->version_raw : NULL;
}

static bool
    seader_uhf_public_tid_overrun(const SeaderUhf* uhf, const uint8_t* epc, size_t epc_len) {
    uint8_t error[32] = {0};
    size_t error_len = 0U;
    return seader_uhf_try_parse_frame(
               uhf->uart.rx.stream,
               uhf->uart.rx.stream_len,
               0x01U,
               0xFFU,
               error,
               sizeof(error),
               &error_len) &&
           error_len == epc_len + 4U && error[0] == 0xA3U && error[1] == epc_len + 2U &&
           memcmp(error + 4U, epc, epc_len) == 0;
}

SeaderUhfScanResult seader_uhf_inventory_tag(SeaderUhf* uhf, uint8_t supported_families) {
    if(!uhf || !supported_families) return SeaderUhfScanError;
    uhf->relock_pending = false;
    SEADER_LOG_I(TAG, "inventory: start");

    if(!seader_uhf_open_session(uhf)) {
        SEADER_LOG_W(TAG, "inventory: session open failed");
        return SeaderUhfScanError;
    }
    SeaderUhfScanResult result = SeaderUhfScanNone;
    memset(&uhf->snapshot, 0, sizeof(uhf->snapshot));
    do {
        if(!seader_uhf_apply_ops_profile(
               uhf,
               (supported_families &
                (SEADER_UHF_SCAN_GENERIC_EPC | SEADER_UHF_SCAN_GENERIC_TID)) == 0U)) {
            SEADER_LOG_W(TAG, "inventory: apply ops profile failed");
            result = SeaderUhfScanError;
            break;
        }

        for(uint8_t round = 0U; round < 6U && !uhf->stop_requested; round++) {
            seader_uhf_uart_rx_reset(&uhf->uart);
            if(!seader_uhf_uart_tx(
                   &uhf->uart, seader_uhf_cmd_single_poll, sizeof(seader_uhf_cmd_single_poll))) {
                result = SeaderUhfScanError;
                break;
            }
            /* A single inventory can report several tags. Wait for its notifications before
               sending a select command, which resets the shared receive buffer. */
            furi_delay_ms(SEADER_UHF_PROBE_TIMEOUT_MS);
            seader_uhf_uart_rx_pause(&uhf->uart);
            SeaderUhfPollBatch batch;
            if(uhf->uart.rx.overflow ||
               !seader_uhf_collect_poll_batch(
                   uhf->uart.rx.stream, uhf->uart.rx.stream_len, &batch)) {
                result = SeaderUhfScanError;
                break;
            }
            if(batch.duplicate && (supported_families &
                                   (SEADER_UHF_SCAN_GENERIC_EPC | SEADER_UHF_SCAN_GENERIC_TID))) {
                result = SeaderUhfScanMultiple;
                break;
            }
            size_t pos = 0U;
            SeaderUhfCandidate candidate;
            while(seader_uhf_poll_next(&batch, &pos, &candidate)) {
                if(supported_families &
                   (SEADER_UHF_SCAN_GENERIC_EPC | SEADER_UHF_SCAN_GENERIC_TID)) {
                    if(uhf->snapshot.epc_len) {
                        if(uhf->snapshot.epc_len != candidate.len ||
                           memcmp(uhf->snapshot.epc, candidate.epc, candidate.len) != 0) {
                            result = SeaderUhfScanMultiple;
                            break;
                        }
                        continue;
                    }
                    memcpy(uhf->snapshot.epc, candidate.epc, candidate.len);
                    uhf->snapshot.epc_len = candidate.len;
                    if(supported_families & SEADER_UHF_SCAN_GENERIC_TID) {
                        size_t tid_len = 0U;
                        if(!seader_uhf_select_epc(uhf, candidate.epc, candidate.len) ||
                           (!seader_uhf_read_memory_n(
                                uhf,
                                0U,
                                0x02U,
                                0U,
                                6U,
                                uhf->snapshot.public_tid,
                                sizeof(uhf->snapshot.public_tid),
                                &tid_len,
                                1U) &&
                            !seader_uhf_read_memory_n(
                                uhf,
                                0U,
                                0x02U,
                                0U,
                                2U,
                                uhf->snapshot.public_tid,
                                sizeof(uhf->snapshot.public_tid),
                                &tid_len,
                                2U))) {
                            result = SeaderUhfScanError;
                            break;
                        }
                        uhf->snapshot.public_tid_len = tid_len;
                    }
                    continue;
                }
                uint8_t tid[4] = {0};
                size_t tid_len = 0U;
                if(!seader_uhf_select_epc(uhf, candidate.epc, candidate.len) ||
                   !seader_uhf_read_memory(
                       uhf, 0U, 0x02U, 0U, SEADER_UHF_WORDS_TID_PUBLIC, tid, sizeof(tid), &tid_len)) {
                    result = SeaderUhfScanError;
                    break;
                }
                if(tid_len != sizeof(tid)) {
                    result = SeaderUhfScanError;
                    break;
                }
                const SeaderUhfScanResult observed = seader_uhf_scan_observe_tag(
                    uhf->snapshot.epc,
                    uhf->snapshot.epc_len,
                    candidate.epc,
                    candidate.len,
                    tid,
                    tid_len,
                    supported_families);
                if(observed == SeaderUhfScanMultiple || observed == SeaderUhfScanError) {
                    result = observed;
                    break;
                }
                if(observed == SeaderUhfScanNone || uhf->snapshot.epc_len) continue;
                memcpy(uhf->snapshot.epc, candidate.epc, candidate.len);
                uhf->snapshot.epc_len = candidate.len;
                memcpy(uhf->snapshot.public_tid, tid, tid_len);
                uhf->snapshot.public_tid_len = tid_len;
                if(seader_uhf_tid_family(tid, tid_len) == SEADER_UHF_FAMILY_MONZA4QT) {
                    uint8_t extended_tid[12] = {0};
                    size_t extended_len = 0U;
                    bool private_view = false;
                    uint8_t public_overruns = 0U;
                    for(uint8_t probe = 0U; probe < 2U; probe++) {
                        if(seader_uhf_read_memory_n(
                               uhf,
                               0U,
                               0x02U,
                               0U,
                               6U,
                               extended_tid,
                               sizeof(extended_tid),
                               &extended_len,
                               1U)) {
                            private_view = true;
                            break;
                        }
                        if(seader_uhf_public_tid_overrun(
                               uhf, uhf->snapshot.epc, uhf->snapshot.epc_len)) {
                            public_overruns++;
                        } else {
                            break;
                        }
                    }
                    if(private_view) {
                        if(extended_len != sizeof(extended_tid) ||
                           seader_uhf_classify_tid_view(extended_tid, extended_len) !=
                               SeaderUhfTidViewPrivate ||
                           !seader_uhf_read_memory(
                               uhf,
                               0U,
                               0x02U,
                               6U,
                               6U,
                               uhf->snapshot.public_epc,
                               sizeof(uhf->snapshot.public_epc),
                               &uhf->snapshot.public_epc_len) ||
                           uhf->snapshot.public_epc_len != 12U) {
                            result = SeaderUhfScanError;
                            break;
                        }
                        uhf->snapshot.starting_private = true;
                        memcpy(uhf->snapshot.private_tid, extended_tid, extended_len);
                        uhf->snapshot.private_tid_len = extended_len;
                        uhf->relock_pending = true;
                    } else if(public_overruns == 2U && uhf->snapshot.epc_len == 12U) {
                        memcpy(uhf->snapshot.public_epc, uhf->snapshot.epc, 12U);
                        uhf->snapshot.public_epc_len = 12U;
                    } else {
                        result = SeaderUhfScanError;
                        break;
                    }
                } else if(uhf->snapshot.epc_len == 12U) {
                    memcpy(uhf->snapshot.public_epc, uhf->snapshot.epc, 12U);
                    uhf->snapshot.public_epc_len = 12U;
                }
                if(!seader_uhf_build_sam_csn(
                       uhf->snapshot.public_tid,
                       uhf->snapshot.public_tid_len,
                       uhf->snapshot.public_epc,
                       uhf->snapshot.public_epc_len,
                       uhf->snapshot.sam_csn,
                       sizeof(uhf->snapshot.sam_csn),
                       &uhf->snapshot.sam_csn_len)) {
                    result = SeaderUhfScanError;
                    break;
                }
            }
            if(result != SeaderUhfScanNone) break;
            if(uhf->snapshot.epc_len && round > 0U) break;
            furi_delay_ms(50);
        }
    } while(false);
    if(result == SeaderUhfScanNone && uhf->snapshot.epc_len) result = SeaderUhfScanOne;
    if(!seader_uhf_rf_idle(uhf)) result = SeaderUhfScanError;
    if(!seader_uhf_restore_radio_profile(uhf)) result = SeaderUhfScanError;
    if(result != SeaderUhfScanOne) memset(&uhf->snapshot, 0, sizeof(uhf->snapshot));
    SEADER_LOG_I(TAG, "inventory: result=%u", result);
    return result;
}

bool seader_uhf_set_access_password(SeaderUhf* uhf, const uint8_t* key, size_t key_len) {
    if(!uhf || !key || key_len != 4U) return false;
    memcpy(uhf->snapshot.access_password, key, 4U);
    uhf->snapshot.access_password_len = 4U;
    return true;
}

typedef struct {
    SeaderUhf* uhf;
    uint32_t password;
    bool public_confirmed;
} SeaderUhfPeekContext;

static bool seader_uhf_find_private_target(SeaderUhf* uhf, uint32_t password) {
    for(uint8_t round = 0U; round < 3U; round++) {
        seader_uhf_uart_rx_reset(&uhf->uart);
        if(!seader_uhf_uart_tx(
               &uhf->uart, seader_uhf_cmd_single_poll, sizeof(seader_uhf_cmd_single_poll)))
            return false;
        furi_delay_ms(SEADER_UHF_PROBE_TIMEOUT_MS);
        seader_uhf_uart_rx_pause(&uhf->uart);
        SeaderUhfPollBatch batch;
        if(!seader_uhf_collect_poll_batch(uhf->uart.rx.stream, uhf->uart.rx.stream_len, &batch) ||
           uhf->uart.rx.overflow)
            return false;
        size_t pos = 0U;
        SeaderUhfCandidate candidate;
        while(seader_uhf_poll_next(&batch, &pos, &candidate)) {
            uint8_t tid[12] = {0};
            uint8_t public_epc[12] = {0};
            size_t tid_len = 0U;
            size_t epc_len = 0U;
            if(!seader_uhf_select_epc(uhf, candidate.epc, candidate.len) ||
               !seader_uhf_read_memory_n(uhf, 0U, 0x02U, 0U, 6U, tid, sizeof(tid), &tid_len, 2U) ||
               tid_len != sizeof(tid) ||
               memcmp(tid, uhf->snapshot.public_tid, SEADER_UHF_TID_HEADER_LEN) != 0 ||
               seader_uhf_classify_tid_view(tid, tid_len) != SeaderUhfTidViewPrivate ||
               !seader_uhf_read_memory_n(
                   uhf, 0U, 0x02U, 6U, 6U, public_epc, sizeof(public_epc), &epc_len, 2U) ||
               !seader_uhf_private_map_public_epc_matches(
                   public_epc, epc_len, uhf->snapshot.public_epc, uhf->snapshot.public_epc_len))
                continue;
            uint16_t control = 0U;
            if(!seader_uhf_qt_read(uhf, password, candidate.epc, candidate.len, &control) ||
               (control & 0x4000U))
                continue;
            memcpy(uhf->snapshot.epc, candidate.epc, candidate.len);
            uhf->snapshot.epc_len = candidate.len;
            memcpy(uhf->snapshot.private_tid, tid, tid_len);
            uhf->snapshot.private_tid_len = tid_len;
            return true;
        }
        furi_delay_ms(30);
    }
    return false;
}

static bool seader_uhf_peek_read_control(void* context, uint16_t* control) {
    SeaderUhfPeekContext* peek = context;
    if(!seader_uhf_select_epc(peek->uhf, peek->uhf->snapshot.epc, peek->uhf->snapshot.epc_len) ||
       !seader_uhf_qt_read(
           peek->uhf,
           peek->password,
           peek->uhf->snapshot.epc,
           peek->uhf->snapshot.epc_len,
           control)) {
        peek->uhf->last_error = SeaderUhfErrorQtRead;
        return false;
    }
    peek->uhf->last_qt_control = *control;
    return true;
}

static bool seader_uhf_peek_private(void* context, uint16_t control) {
    SeaderUhfPeekContext* peek = context;
    SeaderUhf* uhf = peek->uhf;
    uhf->relock_pending = true; /* the command may take effect without a reply */
    if(!seader_uhf_qt_write(
           uhf, peek->password, control, uhf->snapshot.epc, uhf->snapshot.epc_len)) {
        uhf->last_error = SeaderUhfErrorQtPeek;
        return false;
    }
    return true;
}

static bool seader_uhf_peek_read_tid(void* context, uint8_t* out, size_t cap, size_t* len) {
    SeaderUhfPeekContext* peek = context;
    if(cap < peek->uhf->snapshot.private_tid_len ||
       peek->uhf->snapshot.private_tid_len != SEADER_UHF_TRACE_TID_LEN) {
        peek->uhf->last_error = SeaderUhfErrorPrivateTid;
        return false;
    }
    memcpy(out, peek->uhf->snapshot.private_tid, SEADER_UHF_TRACE_TID_LEN);
    *len = SEADER_UHF_TRACE_TID_LEN;
    return true;
}

static bool seader_uhf_peek_read_user(void* context, uint8_t* out, size_t cap, size_t* len) {
    SeaderUhfPeekContext* peek = context;
    const bool read =
        seader_uhf_read_memory(
            peek->uhf, 0U, 0x03U, 0U, SEADER_UHF_WORDS_USER_READ, out, cap, len) ||
        seader_uhf_read_memory(
            peek->uhf, peek->password, 0x03U, 0U, SEADER_UHF_WORDS_USER_READ, out, cap, len);
    if(!read) peek->uhf->last_error = SeaderUhfErrorPrivateUser;
    return read;
}

static bool seader_uhf_verify_private(void* context) {
    SeaderUhfPeekContext* peek = context;
    if(seader_uhf_find_private_target(peek->uhf, peek->password)) return true;
    peek->uhf->last_error = SeaderUhfErrorPrivateSelect;
    return false;
}

static bool seader_uhf_verify_public(void* context, uint16_t expected_control) {
    SeaderUhfPeekContext* peek = context;
    SeaderUhf* uhf = peek->uhf;
    uint16_t control = 0U;
    uint8_t tid[4] = {0};
    size_t tid_len = 0U;
    const bool verified =
        seader_uhf_select_epc(uhf, uhf->snapshot.public_epc, uhf->snapshot.public_epc_len) &&
        seader_uhf_qt_read(
            uhf,
            peek->password,
            uhf->snapshot.public_epc,
            uhf->snapshot.public_epc_len,
            &control) &&
        control == expected_control &&
        seader_uhf_read_memory_n(uhf, 0U, 0x02U, 0U, 2U, tid, sizeof(tid), &tid_len, 2U) &&
        tid_len == sizeof(tid) && memcmp(tid, uhf->snapshot.public_tid, sizeof(tid)) == 0;
    if(verified) {
        peek->public_confirmed = true;
        uhf->relock_pending = false;
    }
    return verified;
}

static bool seader_uhf_find_private_for_relock(void* context) {
    SeaderUhfPeekContext* peek = context;
    return seader_uhf_find_private_target(peek->uhf, peek->password);
}

static bool seader_uhf_write_public_once(void* context, uint16_t control) {
    SeaderUhfPeekContext* peek = context;
    SeaderUhf* uhf = peek->uhf;
    return seader_uhf_select_epc(uhf, uhf->snapshot.epc, uhf->snapshot.epc_len) &&
           seader_uhf_qt_write(
               uhf, peek->password, control, uhf->snapshot.epc, uhf->snapshot.epc_len);
}

static bool seader_uhf_write_public(void* context, uint16_t control) {
    SeaderUhfPeekContext* peek = context;
    SeaderUhf* uhf = peek->uhf;
    const SeaderUhfRelockTargetOps ops = {
        seader_uhf_find_private_for_relock, seader_uhf_write_public_once};
    const bool restored = seader_uhf_restore_public_target(
        peek,
        &ops,
        uhf->snapshot.epc,
        uhf->snapshot.epc_len,
        uhf->snapshot.public_epc,
        uhf->snapshot.public_epc_len,
        control);
    if(!restored) uhf->last_error = SeaderUhfErrorRestore;
    return restored;
}

static bool seader_uhf_peek_idle(void* context) {
    SeaderUhfPeekContext* peek = context;
    const bool idle = seader_uhf_rf_idle(peek->uhf);
    if(!idle) {
        peek->uhf->last_error = SeaderUhfErrorRfOff;
        SEADER_LOG_E(TAG, "RF off not confirmed");
    }
    return idle;
}

static void seader_uhf_peek_progress(void* context, SeaderUhfProgress phase) {
    SeaderUhf* uhf = ((SeaderUhfPeekContext*)context)->uhf;
    if(uhf->progress_callback) uhf->progress_callback(uhf->progress_context, phase);
}

static bool seader_uhf_transact(SeaderUhf* uhf, bool read_data) {
    if(uhf) {
        uhf->last_error = SeaderUhfErrorNone;
        uhf->last_qt_control = 0U;
    }
    if(!uhf || uhf->snapshot.epc_len == 0U ||
       uhf->snapshot.public_tid_len < SEADER_UHF_TID_HEADER_LEN ||
       uhf->snapshot.access_password_len != 4U) {
        if(uhf) uhf->last_error = SeaderUhfErrorOpen;
        return false;
    }
    const uint32_t password = ((uint32_t)uhf->snapshot.access_password[0] << 24U) |
                              ((uint32_t)uhf->snapshot.access_password[1] << 16U) |
                              ((uint32_t)uhf->snapshot.access_password[2] << 8U) |
                              uhf->snapshot.access_password[3];
    if(password == 0U || !seader_uhf_open_session(uhf)) {
        uhf->last_error = SeaderUhfErrorOpen;
        return false;
    }

    bool profile_ok = false;
    for(uint8_t attempt = 0U; attempt < 3U && !profile_ok; attempt++) {
        if(attempt > 0U) furi_delay_ms(50);
        profile_ok = seader_uhf_apply_ops_profile(uhf, true);
    }
    if(!profile_ok) {
        uhf->last_error = SeaderUhfErrorRadio;
        seader_uhf_restore_radio_profile(uhf);
        return false;
    }
    furi_delay_ms(20);

    uint8_t tid[SEADER_UHF_TID_MAX_LEN] = {0};
    uint8_t user[SEADER_UHF_USER_DATA_MAX_LEN] = {0};
    size_t tid_len = 0U;
    size_t user_len = 0U;
    SeaderUhfPeekContext context = {.uhf = uhf, .password = password};
    const SeaderUhfTransactionOps ops = {
        seader_uhf_peek_read_control,
        seader_uhf_peek_private,
        seader_uhf_verify_private,
        seader_uhf_peek_read_tid,
        seader_uhf_peek_read_user,
        seader_uhf_verify_public,
        seader_uhf_write_public,
        seader_uhf_peek_idle,
        seader_uhf_peek_progress,
    };
    bool public_confirmed = false;
    const bool ok = seader_uhf_run_private_transaction(
        &context,
        &ops,
        uhf->snapshot.starting_private,
        read_data,
        tid,
        sizeof(tid),
        &tid_len,
        user,
        sizeof(user),
        &user_len,
        &public_confirmed);
    SEADER_LOG_I(TAG, "private read: ok=%d rf_pending=%d", ok, uhf->relock_pending);
    const bool radio_restored = seader_uhf_restore_radio_profile(uhf);
    if(!radio_restored && uhf->last_error == SeaderUhfErrorNone)
        uhf->last_error = SeaderUhfErrorRadio;
    if(!ok) {
        if(uhf->last_error == SeaderUhfErrorNone) uhf->last_error = SeaderUhfErrorQtControl;
        return false;
    }
    if(read_data) {
        memcpy(uhf->snapshot.private_tid, tid, tid_len);
        uhf->snapshot.private_tid_len = tid_len;
        memcpy(uhf->snapshot.user_data, user, user_len);
        uhf->snapshot.user_data_len = user_len;
    }
    return radio_restored;
}

bool seader_uhf_read_private_data(SeaderUhf* uhf) {
    return seader_uhf_transact(uhf, true);
}

bool seader_uhf_relock_only(SeaderUhf* uhf) {
    return seader_uhf_transact(uhf, false);
}
