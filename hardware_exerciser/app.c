#include "gpio.h"
#include "log.h"
#include "protocol.h"
#include "sd_bench.h"

#include <cli/cli_vcp.h>
#include <expansion/expansion.h>
#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_usb_cdc.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <input/input.h>
#include <flipper_format/flipper_format.h>
#include <lib/lfrfid/lfrfid_worker.h>
#include <lib/nfc/nfc.h>
#include <lib/nfc/nfc_device.h>
#include <lfrfid/protocols/lfrfid_protocols.h>
#include <nfc/nfc_poller.h>
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>
#include <toolbox/protocols/protocol_dict.h>
#include <lib/nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <lib/nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include <lib/nfc/protocols/iso14443_3a/iso14443_3a_poller_sync.h>
#include <lib/nfc/protocols/iso14443_4a/iso14443_4a.h>
#include <lib/nfc/protocols/iso14443_4a/iso14443_4a_poller.h>
#include <lib/nfc/protocols/iso15693_3/iso15693_3.h>
#include <lib/nfc/protocols/iso15693_3/iso15693_3_poller.h>
#include <lib/toolbox/simple_array.h>

/*
 * HardwareExerciser is a dual bridge:
 * - CDC0 terminates a small protocol carried inside CCID escape frames and forwards non-escape
 *   traffic to the SAM UART.
 * - CDC1 is a raw passthrough to the UHF UART.
 *
 * The app keeps protocol framing in this file and isolates wire helpers in protocol.c so host
 * tooling and host tests can validate the message layout independently from the firmware runtime.
 */
#define TAG "HardwareExerciser"

#define HE_BAUDRATE                     115200U
#define HE_UART_RX_BUF_SIZE             (CDC_DATA_SZ * 64U)
#define HE_CDC_ACC_BUF_SIZE             1024U
#define HE_ESCAPE_BODY_MAX              512U
#define HE_WAIT_TIMEOUT_MS              1000U
#define HE_14A_ATS_MAX                  64U
#define HE_BRIDGE_INIT_TIMEOUT_MS       2000U
#define HE_BRIDGE_STOP_TIMEOUT_MS       1000U
#define HE_BRIDGE_STOP_POLL_MS          10U
#define HE_CDC_TX_BUF_SIZE              (HE_ESCAPE_BODY_MAX + 32U)
#define HE_ESCAPE_PAYLOAD_BUF_SIZE      (HE_ESCAPE_BODY_MAX + 8U)
#define HE_ESCAPE_FRAME_BUF_SIZE        (HE_ESCAPE_BODY_MAX + 32U)
#define HE_SAM_BRIDGE_WORKER_STACK_SIZE (6U * 1024U)
#define HE_UHF_BRIDGE_WORKER_STACK_SIZE (2U * 1024U)
#define HE_UHF_UART_BAUDRATE            115200U
#define HE_UHF_RX_STREAM_MAX            384U
#define HE_UHF_RX_MAX                   96U
#define HE_UHF_PROBE_TIMEOUT_MS         500U
#define HE_UHF_PROBE_STEP_MS            5U
#define HE_UHF_POWER_SETTLE_MS          1000U
#define HE_UHF_ENABLE_SETTLE_MS         500U
#define HE_UHF_ALT_SETTLE_MS            2000U
#define HE_UHF_CLOSE_SETTLE_MS          20U
#define HE_UHF_DETECT_ATTEMPTS          3U
#define HE_UHF_DETECT_RETRY_MS          150U
#define HE_UHF_POWER_AVAILABLE_MV       4500U
#define HE_NO5V_REPORT_FILE             APP_DATA_PATH("uhf_no5v_last.txt")
#define HE_NO5V_RESPONSE_HEX_MAX        64U
#define HE_UHF_RX_EVIDENCE_MAX          32U
#define HE_UHF_RESET_DEFAULT_OFF_MS     1000U
#define HE_UHF_RESET_PIN_LOW_MS         50U
#if HE_DEBUG_TRACE
#define HE_DIAG_CAPACITY 128U
#endif

/* Cross-thread events delivered to the per-bridge worker thread. */
typedef enum {
    HeWorkerEvtStop = (1 << 0),
    HeWorkerEvtRxDone = (1 << 1),
    HeWorkerEvtCdcRx = (1 << 2),
    HeWorkerEvtCdcTxComplete = (1 << 3),
    HeWorkerEvtSessionReset = (1 << 4),
} HeWorkerEvt;

#define HE_WORKER_RX_EVENTS                                                              \
    (HeWorkerEvtStop | HeWorkerEvtRxDone | HeWorkerEvtCdcRx | HeWorkerEvtCdcTxComplete | \
     HeWorkerEvtSessionReset)

typedef enum {
    HeBridgeModeSamEscape = 0,
    HeBridgeModeUhfRaw,
} HeBridgeMode;

typedef enum {
    HeBridgeLifecycleStopped = 0,
    HeBridgeLifecycleStarting,
    HeBridgeLifecycleRunning,
    HeBridgeLifecycleStopping,
} HeBridgeLifecycle;

typedef enum {
    HeBridgeInitStatusOk = 0,
    HeBridgeInitStatusAllocFailed,
    HeBridgeInitStatusSerialBusy,
} HeBridgeInitStatus;

typedef enum {
    HeBridgeStopStatusIdle = 0,
    HeBridgeStopStatusOk,
    HeBridgeStopStatusAlreadyStopped,
    HeBridgeStopStatusSignalFailed,
    HeBridgeStopStatusTxBusy,
    HeBridgeStopStatusTimeout,
} HeBridgeStopStatus;

typedef struct HardwareExerciserApp HardwareExerciserApp;

typedef struct {
    FuriHalSerialHandle* handle;
    bool init_by_app;
    bool rx_active;
    uint8_t stream[HE_UHF_RX_STREAM_MAX];
    size_t stream_len;
} HeUhfProbeSession;

typedef enum {
    HeUhfPowerSequenceOtgThenEnable = 0,
    HeUhfPowerSequenceEnableThenOtg = 1,
} HeUhfPowerSequence;

typedef enum {
    HeUhfExchangeNotRun = 0,
    HeUhfExchangeOk,
    HeUhfExchangeNoRx,
    HeUhfExchangeBadFrame,
    HeUhfExchangeWrongFrame,
    HeUhfExchangeTimeout,
} HeUhfExchangeStatus;

typedef enum {
    HeNo5vOverallIdle = 0,
    HeNo5vOverallPass,
    HeNo5vOverallNotApplicable,
    HeNo5vOverallExternalVbusPresent,
    HeNo5vOverallNoPower,
    HeNo5vOverallNoModule,
    HeNo5vOverallExerciseFailed,
    HeNo5vOverallSaveFailed,
} HeNo5vOverall;

typedef enum {
    HeNo5vStepNotRun = 0,
    HeNo5vStepOk,
    HeNo5vStepFailed,
    HeNo5vStepTimeout,
} HeNo5vStepStatus;

typedef struct {
    uint8_t board_class;
    uint8_t pa4_high;
    uint8_t pc1_high;
    uint8_t pc0_high;
    uint8_t pc3_level;
    uint8_t otg_enabled;
    uint8_t otg_fault;
    uint16_t vbus_mv;
} HeBoardSnapshot;

typedef struct {
    HeUhfExchangeStatus status;
    uint16_t rx_bytes;
    uint16_t valid_frames;
    uint16_t wrong_frames;
    uint16_t checksum_failures;
    uint16_t bad_frames;
    uint8_t first_rx[HE_UHF_RX_EVIDENCE_MAX];
    uint8_t first_rx_len;
} HeUhfExchangeEvidence;

typedef struct {
    HeNo5vOverall overall;
    HeBoardSnapshot pre;
    HeBoardSnapshot post_enable;
    HeBoardSnapshot final;
    HeUhfPowerSequence power_sequence;
    bool external_vbus_present;
    bool power_available;
    bool power_owned;
    uint8_t presence;
    uint8_t family;
    uint8_t hardware_class;
    char hw_version[24];
    char sw_version[24];
    HeNo5vStepStatus version_status;
    HeNo5vStepStatus rf_off_1_status;
    HeNo5vStepStatus rf_on_status;
    HeNo5vStepStatus single_poll_status;
    HeNo5vStepStatus rf_off_2_status;
    HeNo5vStepStatus hibernate_status;
    bool saved;
    HeUhfExchangeEvidence version_exchange;
    uint8_t version_payload[HE_UHF_RX_MAX];
    size_t version_payload_len;
    uint8_t single_poll_payload[HE_UHF_RX_MAX];
    size_t single_poll_payload_len;
} HeNo5vResult;

/*
 * SAM-side protocol scratch is persistent and heap-owned.
 *
 * Keeping the CCID/HX accumulation and response buffers out of worker locals avoids large
 * transient stack usage in the bridge thread and keeps the raw UHF bridge transport-only.
 */
typedef struct {
    uint8_t cdc_accum[HE_CDC_ACC_BUF_SIZE];
    size_t cdc_accum_len;
    uint8_t escape_response_body[HE_ESCAPE_BODY_MAX];
    uint8_t escape_response_payload[HE_ESCAPE_PAYLOAD_BUF_SIZE];
    uint8_t escape_response_frame[HE_ESCAPE_FRAME_BUF_SIZE];
} HeSamProtocolContext;

typedef enum {
    HeDiagVcpRxCallback = 1,
    HeDiagVcpStateCallback,
    HeDiagUsbLockFailed,
    HeDiagUsbUnlockFailed,
    HeDiagUsbConfigBegin,
    HeDiagUsbConfigEnd,
    HeDiagCdcCallbacksBegin,
    HeDiagCdcCallbacksEnd,
    HeDiagSerialRxStartBegin,
    HeDiagSerialRxStartEnd,
    HeDiagSerialRxStopBegin,
    HeDiagSerialRxStopEnd,
    HeDiagSerialRelease,
    HeDiagCdcReceive,
    HeDiagCdcReceiveError,
    HeDiagCdcRxBatch,
    HeDiagCdcSend,
    HeDiagCdcSendSkipped,
    HeDiagFrameState,
    HeDiagEscapeDispatch,
    HeDiagNonEscapeForward,
    HeDiagSessionResetFailed,
    HeDiagSessionResetDrain,
    HeDiagCallbackIgnored,
    HeDiagSignalThread,
    HeDiagSignalThreadFailed,
    HeDiagThreadFlagError,
    HeDiagBridgeStopBegin,
    HeDiagBridgeStopEnd,
    HeDiagBridgeStopTimeout,
} HeDiagCode;

#if HE_DEBUG_TRACE
typedef struct {
    uint32_t seq;
    uint8_t vcp;
    uint8_t code;
    int32_t a;
    int32_t b;
} HeDiagEvent;
#endif

/*
 * Per-bridge runtime state.
 *
 * The worker thread owns UART RX processing, host CDC RX parsing, and sends data back to USB.
 */
typedef struct {
    HardwareExerciserApp* app;
    HeBridgeMode mode;
    HeSamProtocolContext* sam_protocol;
    uint8_t vcp_ch;
    uint8_t uart_ch;
    FuriThread* thread;
    FuriStreamBuffer* rx_stream;
    FuriSemaphore* tx_sem;
    FuriMutex* usb_mutex;
    FuriHalSerialHandle* serial_handle;
    bool serial_rx_started;
    bool serial_rx_dma;
    bool cdc_connected;
    bool cdc_callbacks_registered;
    FuriEventFlag* init_event;
    HeBridgeInitStatus init_status;
    HeBridgeStopStatus stop_status;
    HeBridgeLifecycle lifecycle;
    uint8_t cdc_tx_buf[HE_CDC_TX_BUF_SIZE];
    size_t cdc_tx_len;
    bool cdc_tx_in_flight;
    uint8_t uart_rx_buf[CDC_DATA_SZ];
    uint8_t uart_isr_buf[FURI_HAL_SERIAL_DMA_BUFFER_SIZE];
} HeBridge;

static bool he_bridge_start(HeBridge* bridge);
static bool he_bridge_stop(HeBridge* bridge);

/* App-wide state shared between the two bridges and the simple status UI. */
struct HardwareExerciserApp {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* event_queue;
    CliVcp* cli_vcp;
    Expansion* expansion;
    FuriHalUsbInterface* usb_prev;
    FuriMutex* hw_mutex;
    FuriMutex* usb_mutex;
    bool expansion_disabled;
    bool exit_requested;
    bool shutdown_requested;
    bool ui_dirty;
    bool startup_failed;
    bool shutdown_failed;
    uint8_t shutdown_failed_vcp;
    HeBridgeStopStatus shutdown_failed_status;
    bool uhf_power_enabled;
    bool uhf_power_owned;
    bool uhf_bridge_enabled;
    bool uhf_bridge_forced;
    uint8_t uhf_presence;
    HxUhfProfile uhf_profile;
    char uhf_hw_version[24];
    char uhf_sw_version[24];
    bool no5v_running;
    bool no5v_has_result;
    char no5v_phase[24];
    HeNo5vResult no5v_result;
#if HE_DEBUG_TRACE
    HeDiagEvent diag[HE_DIAG_CAPACITY];
    uint16_t diag_read;
    uint16_t diag_write;
    uint32_t diag_seq;
    uint32_t diag_dropped;
#endif
    HeGpioState gpio;
    HeSamProtocolContext sam_protocol;
    HeBridge sam_bridge;
    HeBridge uhf_bridge;
};

typedef struct {
    InputEvent input;
} HeAppEvent;

/* Context used while upgrading a 14A scan into ISO14443-4A ATS collection. */
typedef struct {
    FuriEventFlag* event;
    NfcPoller* poller;
    bool found;
    uint8_t uid[ISO14443_3A_MAX_UID_SIZE];
    size_t uid_len;
    uint8_t atqa[2];
    uint8_t sak;
    uint8_t ats[HE_14A_ATS_MAX];
    size_t ats_len;
} He14aScanContext;

/* Context for one-shot 14A transceive requests driven by the HX protocol. */
typedef struct {
    FuriEventFlag* event;
    NfcPoller* poller;
    const uint8_t* tx_data;
    size_t tx_len;
    uint8_t rx_data[HE_ESCAPE_BODY_MAX];
    size_t rx_len;
    HxStatus status;
} He14aTxRxContext;

/* Context for one-shot ISO15693 inventory/system-info reads. */
typedef struct {
    FuriEventFlag* event;
    NfcPoller* poller;
    bool found;
    uint8_t uid[ISO15693_3_UID_SIZE];
    size_t uid_len;
    Iso15693_3SystemInfo info;
} He15693ScanContext;

/* Context for one-shot ISO15693 transceive requests with caller-supplied FWT. */
typedef struct {
    FuriEventFlag* event;
    NfcPoller* poller;
    const uint8_t* tx_data;
    size_t tx_len;
    uint32_t fwt_fc;
    uint8_t rx_data[HE_ESCAPE_BODY_MAX];
    size_t rx_len;
    HxStatus status;
} He15693TxRxContext;

/* LF worker callback only needs to return the detected protocol id and completion signal. */
typedef struct {
    FuriEventFlag* event;
    ProtocolId protocol;
} HeLfReadContext;

/* Capability mask advertised by GetCaps. Keep this aligned with the dispatch table below. */
static const uint32_t he_caps =
    HX_CAP_PING | HX_CAP_GET_CAPS | HX_CAP_GET_STATUS | HX_CAP_HF14A_SCAN | HX_CAP_HF14A_TXRX |
    HX_CAP_HF15693_SCAN | HX_CAP_HF15693_TXRX | HX_CAP_LF_READ_DECODED | HX_CAP_GPIO_LIST_PINS |
    HX_CAP_GPIO_CONFIGURE | HX_CAP_GPIO_WRITE | HX_CAP_GPIO_READ | HX_CAP_GPIO_READ_ANALOG |
    HX_CAP_GPIO_VECTOR | HX_CAP_GPIO_RESET | HX_CAP_QUIT | HX_CAP_BOARD_SNAPSHOT |
    HX_CAP_UHF_POWER | HX_CAP_UHF_PROBE | HX_CAP_UHF_BRIDGE | HX_CAP_UHF_NO5V_TEST |
    HX_CAP_SD_BENCHMARK;

static const uint8_t he_uhf_cmd_hw_version[] = {0xBB, 0x00, 0x03, 0x00, 0x01, 0x00, 0x04, 0x7E};
static const uint8_t he_uhf_cmd_sw_version[] = {0xBB, 0x00, 0x03, 0x00, 0x01, 0x01, 0x05, 0x7E};
static const uint8_t he_uhf_cmd_hibernate[] = {0xBB, 0x00, 0x17, 0x00, 0x00, 0x17, 0x7E};
static const uint8_t he_uhf_cmd_rf_off[] = {0xBB, 0x00, 0xB0, 0x00, 0x01, 0x00, 0xB1, 0x7E};
static const uint8_t he_uhf_cmd_rf_on[] = {0xBB, 0x00, 0xB0, 0x00, 0x01, 0xFF, 0xB0, 0x7E};
static const uint8_t he_uhf_cmd_single_poll[] = {0xBB, 0x00, 0x22, 0x00, 0x00, 0x22, 0x7E};

#define HE_BRIDGE_INIT_READY_FLAG (1U << 0)

static const char* he_bridge_init_status_label(HeBridgeInitStatus status) {
    if(status == HeBridgeInitStatusSerialBusy) {
        return "UART busy";
    } else if(status == HeBridgeInitStatusAllocFailed) {
        return "alloc failed";
    }

    return "ready";
}

static const char* he_bridge_stop_status_label(HeBridgeStopStatus status) {
    switch(status) {
    case HeBridgeStopStatusOk:
        return "stopped";
    case HeBridgeStopStatusAlreadyStopped:
        return "already stopped";
    case HeBridgeStopStatusSignalFailed:
        return "signal failed";
    case HeBridgeStopStatusTxBusy:
        return "tx busy";
    case HeBridgeStopStatusTimeout:
        return "stop timeout";
    case HeBridgeStopStatusIdle:
    default:
        return "idle";
    }
}

static const char* he_thread_state_label(FuriThreadState state) {
    switch(state) {
    case FuriThreadStateStopped:
        return "stopped";
    case FuriThreadStateStopping:
        return "stopping";
    case FuriThreadStateStarting:
        return "starting";
    case FuriThreadStateRunning:
        return "running";
    default:
        return "unknown";
    }
}

static const char* he_no5v_overall_label(HeNo5vOverall overall) {
    switch(overall) {
    case HeNo5vOverallPass:
        return "PASS";
    case HeNo5vOverallNotApplicable:
        return "Not UHF carrier";
    case HeNo5vOverallExternalVbusPresent:
        return "External 5V present";
    case HeNo5vOverallNoPower:
        return "No UHF power";
    case HeNo5vOverallNoModule:
        return "No UHF module";
    case HeNo5vOverallExerciseFailed:
        return "Exercise failed";
    case HeNo5vOverallSaveFailed:
        return "Save failed";
    case HeNo5vOverallIdle:
    default:
        return "Not run";
    }
}

#if HE_DEBUG_TRACE
static const char* he_diag_code_label(HeDiagCode code) {
    switch(code) {
    case HeDiagVcpRxCallback:
        return "vcp_rx_cb";
    case HeDiagVcpStateCallback:
        return "vcp_state_cb";
    case HeDiagUsbLockFailed:
        return "usb_lock_failed";
    case HeDiagUsbUnlockFailed:
        return "usb_unlock_failed";
    case HeDiagUsbConfigBegin:
        return "usb_cfg_begin";
    case HeDiagUsbConfigEnd:
        return "usb_cfg_end";
    case HeDiagCdcCallbacksBegin:
        return "cdc_cb_begin";
    case HeDiagCdcCallbacksEnd:
        return "cdc_cb_end";
    case HeDiagSerialRxStartBegin:
        return "serial_rx_start_begin";
    case HeDiagSerialRxStartEnd:
        return "serial_rx_start_end";
    case HeDiagSerialRxStopBegin:
        return "serial_rx_stop_begin";
    case HeDiagSerialRxStopEnd:
        return "serial_rx_stop_end";
    case HeDiagSerialRelease:
        return "serial_release";
    case HeDiagCdcReceive:
        return "cdc_recv";
    case HeDiagCdcReceiveError:
        return "cdc_recv_err";
    case HeDiagCdcRxBatch:
        return "cdc_rx_batch";
    case HeDiagCdcSend:
        return "cdc_send";
    case HeDiagCdcSendSkipped:
        return "cdc_send_skip";
    case HeDiagFrameState:
        return "frame_state";
    case HeDiagEscapeDispatch:
        return "escape_dispatch";
    case HeDiagNonEscapeForward:
        return "non_escape_fwd";
    case HeDiagSessionResetFailed:
        return "session_reset_failed";
    case HeDiagSessionResetDrain:
        return "session_reset_drain";
    case HeDiagCallbackIgnored:
        return "cb_ignored";
    case HeDiagSignalThread:
        return "signal_thread";
    case HeDiagSignalThreadFailed:
        return "signal_thread_failed";
    case HeDiagThreadFlagError:
        return "thread_flag_error";
    case HeDiagBridgeStopBegin:
        return "bridge_stop_begin";
    case HeDiagBridgeStopEnd:
        return "bridge_stop_end";
    case HeDiagBridgeStopTimeout:
        return "bridge_stop_timeout";
    default:
        return "unknown";
    }
}

static void
    he_diag_record(HardwareExerciserApp* app, uint8_t vcp, HeDiagCode code, int32_t a, int32_t b) {
    if(!app) {
        return;
    }

    FURI_CRITICAL_ENTER();
    const uint16_t next = (uint16_t)((app->diag_write + 1U) % HE_DIAG_CAPACITY);
    if(next == app->diag_read) {
        app->diag_dropped++;
    } else {
        HeDiagEvent* event = &app->diag[app->diag_write];
        event->seq = ++app->diag_seq;
        event->vcp = vcp;
        event->code = (uint8_t)code;
        event->a = a;
        event->b = b;
        app->diag_write = next;
    }
    FURI_CRITICAL_EXIT();
}

static void he_diag_flush(HardwareExerciserApp* app) {
    if(!app) {
        return;
    }

    while(true) {
        HeDiagEvent event = {0};
        uint32_t dropped = 0U;
        bool has_event = false;

        FURI_CRITICAL_ENTER();
        dropped = app->diag_dropped;
        app->diag_dropped = 0U;
        if(app->diag_read != app->diag_write) {
            event = app->diag[app->diag_read];
            app->diag_read = (uint16_t)((app->diag_read + 1U) % HE_DIAG_CAPACITY);
            has_event = true;
        }
        FURI_CRITICAL_EXIT();

        if(dropped > 0U) {
            he_log_tag("HEDiag", "dropped=%lu", (unsigned long)dropped);
        }
        if(!has_event) {
            break;
        }

        he_log_tag(
            "HEDiag",
            "seq=%lu vcp=%u code=%s a=%ld b=%ld",
            (unsigned long)event.seq,
            event.vcp,
            he_diag_code_label((HeDiagCode)event.code),
            (long)event.a,
            (long)event.b);
    }
}
#else
static void
    he_diag_record(HardwareExerciserApp* app, uint8_t vcp, uint8_t code, int32_t a, int32_t b) {
    UNUSED(app);
    UNUSED(vcp);
    UNUSED(code);
    UNUSED(a);
    UNUSED(b);
}

static void he_diag_flush(HardwareExerciserApp* app) {
    UNUSED(app);
}
#endif

static bool he_bridge_is_running(const HeBridge* bridge) {
    return bridge && bridge->lifecycle == HeBridgeLifecycleRunning;
}

static bool he_bridge_is_active(const HeBridge* bridge) {
    return bridge && (bridge->lifecycle == HeBridgeLifecycleStarting ||
                      bridge->lifecycle == HeBridgeLifecycleRunning);
}

static HeSamProtocolContext* he_bridge_sam_protocol(HeBridge* bridge) {
    return bridge ? bridge->sam_protocol : NULL;
}

static const HeSamProtocolContext* he_bridge_sam_protocol_const(const HeBridge* bridge) {
    return bridge ? bridge->sam_protocol : NULL;
}

static uint32_t he_bridge_worker_stack_size(const HeBridge* bridge) {
    return (bridge && bridge->mode == HeBridgeModeSamEscape) ? HE_SAM_BRIDGE_WORKER_STACK_SIZE :
                                                               HE_UHF_BRIDGE_WORKER_STACK_SIZE;
}

#if HE_DEBUG_TRACE
static void he_log_thread_stack_space(const char* role, const HeBridge* bridge) {
    const FuriThreadId thread_id = furi_thread_get_current_id();
    if(!thread_id) {
        he_log_tag(
            "HEStack", "%s vcp=%u stack_space=unavailable", role, bridge ? bridge->vcp_ch : 0xffU);
        return;
    }

    he_log_tag(
        "HEStack",
        "%s vcp=%u stack_free=%lu",
        role,
        bridge ? bridge->vcp_ch : 0xffU,
        (unsigned long)furi_thread_get_stack_space(thread_id));
}
#else
static void he_log_thread_stack_space(const char* role, const HeBridge* bridge) {
    UNUSED(role);
    UNUSED(bridge);
}
#endif

static bool he_usb_lock(HeBridge* bridge) {
    if(!bridge || !bridge->usb_mutex) {
        he_diag_record(
            bridge ? bridge->app : NULL,
            bridge ? bridge->vcp_ch : 0xffU,
            HeDiagUsbLockFailed,
            -99,
            0);
        return false;
    }

    const FuriStatus status = furi_mutex_acquire(bridge->usb_mutex, HE_WAIT_TIMEOUT_MS);
    if(status != FuriStatusOk) {
        he_diag_record(
            bridge->app, bridge->vcp_ch, HeDiagUsbLockFailed, status, bridge->lifecycle);
        return false;
    }

    return true;
}

static bool he_usb_unlock(HeBridge* bridge) {
    if(!bridge || !bridge->usb_mutex) {
        he_diag_record(
            bridge ? bridge->app : NULL,
            bridge ? bridge->vcp_ch : 0xffU,
            HeDiagUsbUnlockFailed,
            -99,
            0);
        return false;
    }

    const FuriStatus status = furi_mutex_release(bridge->usb_mutex);
    if(status != FuriStatusOk) {
        he_diag_record(
            bridge->app, bridge->vcp_ch, HeDiagUsbUnlockFailed, status, bridge->lifecycle);
        return false;
    }

    return true;
}

static void
    he_bridge_thread_state_callback(FuriThread* thread, FuriThreadState state, void* context) {
    const HeBridge* bridge = context;
    he_log_tag(
        "HEBridge",
        "thread state vcp=%u thread=%p state=%s",
        bridge ? bridge->vcp_ch : 255U,
        thread,
        he_thread_state_label(state));
}

static void he_view_draw_callback(Canvas* canvas, void* context) {
    const HardwareExerciserApp* app = context;

    /* The UI is intentionally tiny: it only confirms bridge role, connection state, and failures. */
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "HardwareExerciser");
    if(app->startup_failed) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, 24, "Startup failed");
        if(app->sam_bridge.init_status != HeBridgeInitStatusOk) {
            canvas_draw_str(canvas, 2, 38, "SAM:");
            canvas_draw_str(
                canvas, 30, 38, he_bridge_init_status_label(app->sam_bridge.init_status));
        }
        if(app->uhf_bridge.init_status != HeBridgeInitStatusOk) {
            canvas_draw_str(canvas, 2, 50, "UHF:");
            canvas_draw_str(
                canvas, 30, 50, he_bridge_init_status_label(app->uhf_bridge.init_status));
        }
        canvas_draw_str(canvas, 2, 63, "Back to exit");
        return;
    }
    if(app->shutdown_failed) {
        char line[32];
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, 24, "Shutdown failed");
        snprintf(
            line,
            sizeof(line),
            "CDC%u: %s",
            app->shutdown_failed_vcp,
            he_bridge_stop_status_label(app->shutdown_failed_status));
        canvas_draw_str(canvas, 2, 38, line);
        canvas_draw_str(canvas, 2, 50, "App kept alive safely");
        canvas_draw_str(canvas, 2, 63, "Back to retry exit");
        return;
    }
    if(app->no5v_running || app->no5v_has_result) {
        char line[40];
        canvas_set_font(canvas, FontSecondary);
        if(app->no5v_running) {
            canvas_draw_str(canvas, 2, 24, "Battery UHF test");
            snprintf(line, sizeof(line), "Phase: %s", app->no5v_phase);
            canvas_draw_str(canvas, 2, 36, line);
            canvas_draw_str(canvas, 2, 50, "Please wait...");
            canvas_draw_str(canvas, 2, 63, "Running...");
            return;
        }

        canvas_draw_str(canvas, 2, 24, "No-5V UHF result");
        canvas_draw_str(canvas, 2, 36, he_no5v_overall_label(app->no5v_result.overall));
        snprintf(
            line,
            sizeof(line),
            "PC3 %u VBUS %umV",
            app->no5v_result.final.pc3_level,
            app->no5v_result.final.vbus_mv);
        canvas_draw_str(canvas, 2, 48, line);
        canvas_draw_str(
            canvas,
            2,
            60,
            app->no5v_result.saved ? "Saved. OK rerun Back exit" : "Not saved. OK rerun");
        return;
    }
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 24, "CDC0: SAM + Escape");
    char line[40];
    if(app->uhf_presence == HxUhfModulePresencePresent) {
        snprintf(
            line,
            sizeof(line),
            "UHF: %s",
            app->uhf_hw_version[0] ? app->uhf_hw_version : "present");
    } else if(app->uhf_presence == HxUhfModulePresenceAbsent) {
        snprintf(line, sizeof(line), "UHF: not detected");
    } else {
        snprintf(line, sizeof(line), "UHF: unknown");
    }
    canvas_draw_str(canvas, 2, 34, line);
    canvas_draw_str(canvas, 2, 44, app->uhf_bridge_enabled ? "CDC1: UHF Raw" : "CDC1: disabled");
    canvas_draw_str(
        canvas, 2, 54, app->sam_bridge.cdc_connected ? "SAM host: connected" : "SAM host: idle");
    canvas_draw_str(canvas, 2, 63, "OK no5V  Back exit");
}

static void he_view_input_callback(InputEvent* input_event, void* context) {
    HeAppEvent event = {.input = *input_event};
    furi_message_queue_put((FuriMessageQueue*)context, &event, FuriWaitForever);
}

static void he_bridge_release_tx_slot(HeBridge* bridge) {
    /* CDC writes are single-flight; disconnect/reset paths may need to unblock a waiting sender. */
    if(!bridge) {
        return;
    }

    bridge->cdc_tx_in_flight = false;
    bridge->cdc_tx_len = 0U;
    if(bridge->tx_sem && furi_semaphore_get_count(bridge->tx_sem) == 0U) {
        furi_semaphore_release(bridge->tx_sem);
    }
}

static void he_bridge_reset_cdc_accum(HeBridge* bridge) {
    HeSamProtocolContext* sam_protocol = he_bridge_sam_protocol(bridge);
    if(!sam_protocol) {
        return;
    }

    sam_protocol->cdc_accum_len = 0U;
    memset(sam_protocol->cdc_accum, 0, sizeof(sam_protocol->cdc_accum));
}

static void he_bridge_drain_rx_stream(HeBridge* bridge) {
    if(!bridge || !bridge->rx_stream) {
        return;
    }

    uint8_t discard[CDC_DATA_SZ];
    size_t total = 0U;
    while(true) {
        const size_t len =
            furi_stream_buffer_receive(bridge->rx_stream, discard, sizeof(discard), 0U);
        if(len == 0U) {
            break;
        }
        total += len;
    }

    he_diag_record(bridge->app, bridge->vcp_ch, HeDiagSessionResetDrain, total, bridge->lifecycle);
}

static void he_bridge_reset_session(HeBridge* bridge) {
    /* Drop partial host frames and stale UART bytes whenever the USB session is torn down. */
    he_log_tag("HEBridge", "session reset mode=%u vcp=%u", bridge->mode, bridge->vcp_ch);
    he_bridge_reset_cdc_accum(bridge);
    he_bridge_drain_rx_stream(bridge);
    if(bridge->mode == HeBridgeModeSamEscape) {
        he_gpio_reset_all(&bridge->app->gpio);
    }
}

static uint16_t he_vbus_mv_from_volts(float vbus_voltage) {
    if(vbus_voltage <= 0.0f) {
        return 0U;
    }

    const float scaled_mv = (vbus_voltage * 1000.0f) + 0.5f;
    if(scaled_mv >= 65535.0f) {
        return UINT16_MAX;
    }

    return (uint16_t)scaled_mv;
}

static uint16_t he_current_vbus_mv(void) {
    return he_vbus_mv_from_volts(furi_hal_power_get_usb_voltage());
}

static bool he_probe_pin_pulldown_high(const GpioPin* pin) {
    if(!pin) {
        return false;
    }

    furi_hal_gpio_init(pin, GpioModeInput, GpioPullDown, GpioSpeedLow);
    furi_delay_ms(2U);
    const bool is_high = furi_hal_gpio_read(pin);
    furi_hal_gpio_init(pin, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    return is_high;
}

static uint8_t he_detect_board_class(bool* pa4_high, bool* pc1_high, bool* pc0_high) {
    const bool pa4 = he_probe_pin_pulldown_high(&gpio_ext_pa4);
    bool pc1 = false;
    bool pc0 = false;

    if(!pa4) {
        pc1 = he_probe_pin_pulldown_high(&gpio_ext_pc1);
        pc0 = he_probe_pin_pulldown_high(&gpio_ext_pc0);
    }

    if(pa4_high) *pa4_high = pa4;
    if(pc1_high) *pc1_high = pc1;
    if(pc0_high) *pc0_high = pc0;
    return hx_board_classify(pa4, pc1, pc0);
}

static void he_uhf_set_enable_pin(bool enabled) {
    furi_hal_gpio_init(&gpio_ext_pc3, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);
    furi_hal_gpio_write(&gpio_ext_pc3, enabled);
}

static void he_uhf_release_enable_pin(void) {
    furi_hal_gpio_init(&gpio_ext_pc3, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
}

static size_t he_copy_ascii(char* dst, size_t dst_cap, const uint8_t* src, size_t src_len) {
    if(!dst || dst_cap == 0U || !src) {
        return 0U;
    }

    size_t out = 0U;
    for(size_t i = 0U; i < src_len && out + 1U < dst_cap; i++) {
        if(src[i] >= 0x20U && src[i] <= 0x7eU) {
            dst[out++] = (char)src[i];
        }
    }
    dst[out] = '\0';
    return out;
}

static void
    he_uhf_probe_rx_cb(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    HeUhfProbeSession* session = context;
    if(!session || !session->rx_active || !(event & FuriHalSerialRxEventData)) {
        return;
    }

    if(session->stream_len < sizeof(session->stream)) {
        session->stream[session->stream_len++] = furi_hal_serial_async_rx(handle);
    } else {
        memmove(session->stream, session->stream + 1U, sizeof(session->stream) - 1U);
        session->stream[sizeof(session->stream) - 1U] = furi_hal_serial_async_rx(handle);
    }

    while(furi_hal_serial_async_rx_available(handle)) {
        if(session->stream_len < sizeof(session->stream)) {
            session->stream[session->stream_len++] = furi_hal_serial_async_rx(handle);
        } else {
            memmove(session->stream, session->stream + 1U, sizeof(session->stream) - 1U);
            session->stream[sizeof(session->stream) - 1U] = furi_hal_serial_async_rx(handle);
        }
    };
}

static bool he_uhf_probe_session_open(HeUhfProbeSession* session) {
    if(!session || session->handle || furi_hal_serial_control_is_busy(FuriHalSerialIdUsart)) {
        return false;
    }

    session->handle = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(!session->handle) {
        return false;
    }

    session->init_by_app = !furi_hal_bus_is_enabled(FuriHalBusUSART1);
    if(session->init_by_app) {
        furi_hal_serial_init(session->handle, HE_UHF_UART_BAUDRATE);
    } else {
        furi_hal_serial_set_br(session->handle, HE_UHF_UART_BAUDRATE);
    }
    session->rx_active = true;
    session->stream_len = 0U;
    furi_hal_serial_async_rx_start(session->handle, he_uhf_probe_rx_cb, session, false);
    return true;
}

static void he_uhf_probe_session_close(HeUhfProbeSession* session) {
    if(!session || !session->handle) {
        return;
    }

    session->rx_active = false;
    furi_hal_serial_async_rx_stop(session->handle);
    if(session->init_by_app) {
        furi_hal_serial_deinit(session->handle);
    }
    furi_hal_serial_control_release(session->handle);
    memset(session, 0, sizeof(*session));
}

static void he_uhf_capture_rx_evidence(
    const HeUhfProbeSession* session,
    uint8_t expected_type,
    uint8_t expected_cmd,
    HeUhfExchangeEvidence* evidence) {
    if(!evidence) {
        return;
    }

    if(!session) {
        evidence->status = HeUhfExchangeTimeout;
        return;
    }

    memset(evidence, 0, sizeof(*evidence));
    evidence->status = HeUhfExchangeTimeout;
    evidence->rx_bytes = session->stream_len > UINT16_MAX ? UINT16_MAX :
                                                            (uint16_t)session->stream_len;
    evidence->first_rx_len = session->stream_len < sizeof(evidence->first_rx) ?
                                 (uint8_t)session->stream_len :
                                 (uint8_t)sizeof(evidence->first_rx);
    if(evidence->first_rx_len > 0U) {
        memcpy(evidence->first_rx, session->stream, evidence->first_rx_len);
    } else {
        evidence->status = HeUhfExchangeNoRx;
        return;
    }

    size_t offset = 0U;
    while(offset + 7U <= session->stream_len) {
        if(session->stream[offset] != 0xbbU) {
            evidence->bad_frames++;
            offset++;
            continue;
        }

        const size_t payload_len = ((size_t)session->stream[offset + 3U] << 8U) |
                                   session->stream[offset + 4U];
        const size_t frame_len = payload_len + 7U;
        if(offset + frame_len > session->stream_len) {
            evidence->bad_frames++;
            offset++;
            continue;
        }
        if(session->stream[offset + frame_len - 1U] != 0x7eU) {
            evidence->bad_frames++;
            offset++;
            continue;
        }
        if(hx_uhf_frame_checksum(session->stream + offset + 1U, frame_len - 3U) !=
           session->stream[offset + frame_len - 2U]) {
            evidence->checksum_failures++;
            offset++;
            continue;
        }

        evidence->valid_frames++;
        if(session->stream[offset + 1U] != expected_type ||
           session->stream[offset + 2U] != expected_cmd) {
            evidence->wrong_frames++;
        }
        offset += frame_len;
    }

    if(evidence->valid_frames > 0U && evidence->wrong_frames == evidence->valid_frames) {
        evidence->status = HeUhfExchangeWrongFrame;
    } else if(evidence->checksum_failures > 0U || evidence->bad_frames > 0U) {
        evidence->status = HeUhfExchangeBadFrame;
    }
}

static bool he_uhf_send_expect_timeout(
    HeUhfProbeSession* session,
    const uint8_t* tx,
    size_t tx_len,
    uint8_t expected_type,
    uint8_t expected_cmd,
    uint8_t* payload,
    size_t payload_cap,
    size_t* payload_len,
    HeUhfExchangeEvidence* evidence,
    uint16_t timeout_ms) {
    if(!session || !session->handle || !tx || tx_len == 0U || !payload || !payload_len) {
        return false;
    }

    session->stream_len = 0U;
    memset(session->stream, 0, sizeof(session->stream));
    if(evidence) {
        memset(evidence, 0, sizeof(*evidence));
        evidence->status = HeUhfExchangeNotRun;
    }
    furi_hal_serial_tx(session->handle, tx, tx_len);
    furi_hal_serial_tx_wait_complete(session->handle);

    uint32_t waited = 0U;
    while(waited <= timeout_ms) {
        if(hx_uhf_try_parse_frame(
               session->stream,
               session->stream_len,
               expected_type,
               expected_cmd,
               payload,
               payload_cap,
               payload_len)) {
            if(evidence) {
                he_uhf_capture_rx_evidence(session, expected_type, expected_cmd, evidence);
                evidence->status = HeUhfExchangeOk;
            }
            return true;
        }
        furi_delay_ms(HE_UHF_PROBE_STEP_MS);
        waited += HE_UHF_PROBE_STEP_MS;
    }

    if(evidence) {
        he_uhf_capture_rx_evidence(session, expected_type, expected_cmd, evidence);
    }
    return false;
}

static bool he_uhf_send_expect(
    HeUhfProbeSession* session,
    const uint8_t* tx,
    size_t tx_len,
    uint8_t expected_type,
    uint8_t expected_cmd,
    uint8_t* payload,
    size_t payload_cap,
    size_t* payload_len,
    HeUhfExchangeEvidence* evidence) {
    return he_uhf_send_expect_timeout(
        session,
        tx,
        tx_len,
        expected_type,
        expected_cmd,
        payload,
        payload_cap,
        payload_len,
        evidence,
        HE_UHF_PROBE_TIMEOUT_MS);
}

static void he_uhf_clear_cached_state(HardwareExerciserApp* app) {
    if(!app) {
        return;
    }
    app->uhf_presence = HxUhfModulePresenceUnknown;
    app->uhf_profile = hx_uhf_profile_from_versions(NULL, NULL);
    memset(app->uhf_hw_version, 0, sizeof(app->uhf_hw_version));
    memset(app->uhf_sw_version, 0, sizeof(app->uhf_sw_version));
}

static bool he_uhf_power_on_sequence_timed(
    HardwareExerciserApp* app,
    HeUhfPowerSequence sequence,
    uint16_t otg_settle_ms,
    uint16_t pc3_settle_ms) {
    if(!app) {
        return false;
    }
    if(app->uhf_power_enabled) {
        he_uhf_set_enable_pin(true);
        return true;
    }

    const bool otg_already_enabled = furi_hal_power_is_otg_enabled();
    const bool external_vbus_present = he_current_vbus_mv() >= HE_UHF_POWER_AVAILABLE_MV;
    app->uhf_power_owned = false;

    he_log_tag(
        "HEUHF",
        "power seq=%u start otg=%u ext_vbus=%u vbus_mv=%u otg_settle=%u pc3_settle=%u",
        sequence,
        otg_already_enabled ? 1U : 0U,
        external_vbus_present ? 1U : 0U,
        he_current_vbus_mv(),
        otg_settle_ms,
        pc3_settle_ms);

    if(sequence == HeUhfPowerSequenceOtgThenEnable) {
        he_uhf_set_enable_pin(false);
        if(!otg_already_enabled && !external_vbus_present) {
            (void)furi_hal_power_enable_otg();
        }
        furi_delay_ms(otg_settle_ms);
        app->uhf_power_owned = !otg_already_enabled && !external_vbus_present &&
                               furi_hal_power_is_otg_enabled();
        he_uhf_set_enable_pin(true);
        furi_delay_ms(pc3_settle_ms);
    } else {
        he_uhf_set_enable_pin(true);
        furi_delay_ms(pc3_settle_ms);
        if(!otg_already_enabled && !external_vbus_present) {
            (void)furi_hal_power_enable_otg();
        }
        furi_delay_ms(otg_settle_ms);
        app->uhf_power_owned = !otg_already_enabled && !external_vbus_present &&
                               furi_hal_power_is_otg_enabled();
    }

    const bool otg_enabled = furi_hal_power_is_otg_enabled();
    const uint16_t vbus_mv = he_current_vbus_mv();
    if(!otg_enabled && vbus_mv < HE_UHF_POWER_AVAILABLE_MV) {
        he_log_tag(
            "HEUHF",
            "power seq=%u no power otg=%u vbus_mv=%u",
            sequence,
            otg_enabled ? 1U : 0U,
            vbus_mv);
        he_uhf_set_enable_pin(false);
        app->uhf_power_enabled = false;
        app->uhf_power_owned = false;
        return false;
    }

    if(furi_hal_power_check_otg_fault()) {
        he_log_tag("HEUHF", "power seq=%u otg fault", sequence);
        he_uhf_set_enable_pin(false);
        if(app->uhf_power_owned && furi_hal_power_is_otg_enabled()) {
            furi_hal_power_disable_otg();
        }
        app->uhf_power_enabled = false;
        app->uhf_power_owned = false;
        return false;
    }

    app->uhf_power_enabled = true;
    he_log_tag(
        "HEUHF",
        "power seq=%u ok otg=%u owned=%u pc3=%u vbus_mv=%u",
        sequence,
        furi_hal_power_is_otg_enabled() ? 1U : 0U,
        app->uhf_power_owned ? 1U : 0U,
        furi_hal_gpio_read(&gpio_ext_pc3) ? 1U : 0U,
        he_current_vbus_mv());
    return true;
}

static bool he_uhf_power_on_sequence(HardwareExerciserApp* app, HeUhfPowerSequence sequence) {
    const uint16_t pc3_settle =
        sequence == HeUhfPowerSequenceOtgThenEnable ? HE_UHF_ENABLE_SETTLE_MS : 50U;
    const uint16_t otg_settle = sequence == HeUhfPowerSequenceOtgThenEnable ?
                                    HE_UHF_POWER_SETTLE_MS :
                                    HE_UHF_ALT_SETTLE_MS;
    return he_uhf_power_on_sequence_timed(app, sequence, otg_settle, pc3_settle);
}

static bool he_uhf_power_on(HardwareExerciserApp* app) {
    return he_uhf_power_on_sequence(app, HeUhfPowerSequenceOtgThenEnable);
}

static void he_uhf_power_off(HardwareExerciserApp* app) {
    if(!app) {
        return;
    }

    he_log_tag(
        "HEUHF",
        "power off enabled=%u owned=%u otg=%u pc3=%u vbus_mv=%u",
        app->uhf_power_enabled ? 1U : 0U,
        app->uhf_power_owned ? 1U : 0U,
        furi_hal_power_is_otg_enabled() ? 1U : 0U,
        furi_hal_gpio_read(&gpio_ext_pc3) ? 1U : 0U,
        he_current_vbus_mv());
    he_uhf_set_enable_pin(false);
    if(app->uhf_power_enabled && app->uhf_power_owned && furi_hal_power_is_otg_enabled()) {
        furi_hal_power_disable_otg();
    }
    app->uhf_power_enabled = false;
    app->uhf_power_owned = false;
    furi_delay_ms(HE_UHF_CLOSE_SETTLE_MS);
}

static void he_uhf_transport_reset(HardwareExerciserApp* app, uint16_t off_ms) {
    if(!app) {
        return;
    }

    he_log_tag(
        "HEUHF",
        "transport reset begin off_ms=%u bridge=%u otg=%u pc3=%u vbus_mv=%u",
        off_ms,
        app->uhf_bridge_enabled ? 1U : 0U,
        furi_hal_power_is_otg_enabled() ? 1U : 0U,
        furi_hal_gpio_read(&gpio_ext_pc3) ? 1U : 0U,
        he_current_vbus_mv());
    if(app->uhf_bridge_enabled) {
        (void)he_bridge_stop(&app->uhf_bridge);
        app->uhf_bridge_enabled = false;
        app->uhf_bridge_forced = false;
    }

    he_uhf_set_enable_pin(false);
    furi_delay_ms(HE_UHF_RESET_PIN_LOW_MS);
    if(furi_hal_power_is_otg_enabled()) {
        furi_hal_power_disable_otg();
    }
    app->uhf_power_enabled = false;
    app->uhf_power_owned = false;
    he_uhf_release_enable_pin();
    /* PC0/PC1 belong to the active SAM UART. Resetting all GPIO here
       disconnects that bridge before the host can receive a reply. */
    he_uhf_clear_cached_state(app);
    furi_delay_ms(off_ms);
    he_log_tag(
        "HEUHF",
        "transport reset end otg=%u pc3=%u vbus_mv=%u",
        furi_hal_power_is_otg_enabled() ? 1U : 0U,
        furi_hal_gpio_read(&gpio_ext_pc3) ? 1U : 0U,
        he_current_vbus_mv());
}

static bool he_uhf_hibernate(HardwareExerciserApp* app) {
    uint8_t payload[HE_UHF_RX_MAX] = {0};
    size_t payload_len = 0U;
    HeUhfProbeSession session = {0};
    bool ok = false;

    if(!app || !he_uhf_power_on(app)) {
        return false;
    }
    if(!he_uhf_probe_session_open(&session)) {
        he_uhf_power_off(app);
        return false;
    }

    (void)he_uhf_send_expect(
        &session,
        he_uhf_cmd_rf_off,
        sizeof(he_uhf_cmd_rf_off),
        0x01U,
        0xb0U,
        payload,
        sizeof(payload),
        &payload_len,
        NULL);
    furi_delay_ms(HE_UHF_CLOSE_SETTLE_MS);
    ok = he_uhf_send_expect(
        &session,
        he_uhf_cmd_hibernate,
        sizeof(he_uhf_cmd_hibernate),
        0x01U,
        0x17U,
        payload,
        sizeof(payload),
        &payload_len,
        NULL);
    he_uhf_probe_session_close(&session);
    he_uhf_power_off(app);
    return ok;
}

static bool he_uhf_probe_versions(
    uint8_t* hw_payload,
    size_t hw_payload_cap,
    size_t* hw_payload_len,
    uint8_t* sw_payload,
    size_t sw_payload_cap,
    size_t* sw_payload_len,
    HeUhfExchangeEvidence* first_hw_exchange) {
    bool detected = false;

    if(hw_payload_len) *hw_payload_len = 0U;
    if(sw_payload_len) *sw_payload_len = 0U;

    for(uint8_t attempt = 0U; attempt < HE_UHF_DETECT_ATTEMPTS; attempt++) {
        HeUhfProbeSession session = {0};
        if(!he_uhf_probe_session_open(&session)) {
            he_log_tag("HEUHF", "probe attempt=%u open failed", attempt + 1U);
            furi_delay_ms(HE_UHF_DETECT_RETRY_MS);
            continue;
        }

        HeUhfExchangeEvidence local_evidence = {0};
        HeUhfExchangeEvidence* evidence =
            first_hw_exchange ? ((attempt == 0U) ? first_hw_exchange : NULL) : &local_evidence;
        const bool hw_ok = he_uhf_send_expect(
            &session,
            he_uhf_cmd_hw_version,
            sizeof(he_uhf_cmd_hw_version),
            0x01U,
            0x03U,
            hw_payload,
            hw_payload_cap,
            hw_payload_len,
            evidence);
        he_log_tag(
            "HEUHF",
            "probe attempt=%u hw_ok=%u hw_len=%u ex=%u rx=%u valid=%u wrong=%u csum=%u bad=%u",
            attempt + 1U,
            hw_ok ? 1U : 0U,
            hw_payload_len ? (unsigned)*hw_payload_len : 0U,
            evidence ? evidence->status : 0U,
            evidence ? evidence->rx_bytes : 0U,
            evidence ? evidence->valid_frames : 0U,
            evidence ? evidence->wrong_frames : 0U,
            evidence ? evidence->checksum_failures : 0U,
            evidence ? evidence->bad_frames : 0U);
        furi_delay_ms(10U);
        const bool sw_ok = he_uhf_send_expect(
            &session,
            he_uhf_cmd_sw_version,
            sizeof(he_uhf_cmd_sw_version),
            0x01U,
            0x03U,
            sw_payload,
            sw_payload_cap,
            sw_payload_len,
            NULL);
        he_log_tag(
            "HEUHF",
            "probe attempt=%u sw_ok=%u sw_len=%u",
            attempt + 1U,
            sw_ok ? 1U : 0U,
            sw_payload_len ? (unsigned)*sw_payload_len : 0U);
        he_uhf_probe_session_close(&session);

        detected = hw_ok || sw_ok;
        if(detected) {
            break;
        }
        furi_delay_ms(HE_UHF_DETECT_RETRY_MS);
    }

    return detected;
}

static bool he_uhf_refresh_presence(HardwareExerciserApp* app) {
    uint8_t hw_payload[HE_UHF_RX_MAX] = {0};
    uint8_t sw_payload[HE_UHF_RX_MAX] = {0};
    size_t hw_payload_len = 0U;
    size_t sw_payload_len = 0U;
    bool detected = false;
    bool temporary_power = false;

    if(!app) {
        return false;
    }

    bool pa4_high = false;
    bool pc1_high = false;
    bool pc0_high = false;
    const uint8_t board_class = he_detect_board_class(&pa4_high, &pc1_high, &pc0_high);
    he_log_tag(
        "HEUHF",
        "refresh begin board=%u pa4=%u pc1=%u pc0=%u otg=%u pc3=%u vbus_mv=%u",
        board_class,
        pa4_high ? 1U : 0U,
        pc1_high ? 1U : 0U,
        pc0_high ? 1U : 0U,
        furi_hal_power_is_otg_enabled() ? 1U : 0U,
        furi_hal_gpio_read(&gpio_ext_pc3) ? 1U : 0U,
        he_current_vbus_mv());

    if(board_class != HxBoardClassUhfCarrier) {
        he_uhf_clear_cached_state(app);
        app->uhf_presence = HxUhfModulePresenceAbsent;
        he_log_tag("HEUHF", "refresh skip non-uhf board=%u", board_class);
        return false;
    }

    memset(app->uhf_hw_version, 0, sizeof(app->uhf_hw_version));
    memset(app->uhf_sw_version, 0, sizeof(app->uhf_sw_version));
    app->uhf_presence = HxUhfModulePresenceAbsent;
    app->uhf_profile = hx_uhf_profile_from_versions(NULL, NULL);

    temporary_power = !app->uhf_power_enabled;
    if(temporary_power) {
        he_uhf_transport_reset(app, HE_UHF_RESET_DEFAULT_OFF_MS);
    }
    if(!he_uhf_power_on(app)) {
        he_log_tag("HEUHF", "refresh primary power failed");
        return false;
    }

    he_log_tag("HEUHF", "refresh primary probe start");
    detected = he_uhf_probe_versions(
        hw_payload,
        sizeof(hw_payload),
        &hw_payload_len,
        sw_payload,
        sizeof(sw_payload),
        &sw_payload_len,
        NULL);

    if(!detected && temporary_power) {
        he_log_tag("HEUHF", "refresh primary probe failed; trying alt sequence");
        he_uhf_power_off(app);
        if(he_uhf_power_on_sequence(app, HeUhfPowerSequenceEnableThenOtg)) {
            he_log_tag("HEUHF", "refresh alt probe start");
            detected = he_uhf_probe_versions(
                hw_payload,
                sizeof(hw_payload),
                &hw_payload_len,
                sw_payload,
                sizeof(sw_payload),
                &sw_payload_len,
                NULL);
        } else {
            he_log_tag("HEUHF", "refresh alt power failed");
        }
    }

    if(!detected) {
        app->uhf_presence = HxUhfModulePresenceAbsent;
        if(temporary_power) {
            he_uhf_power_off(app);
        }
        he_log_tag("HEUHF", "refresh final absent");
        return false;
    }

    he_copy_ascii(app->uhf_hw_version, sizeof(app->uhf_hw_version), hw_payload, hw_payload_len);
    he_copy_ascii(app->uhf_sw_version, sizeof(app->uhf_sw_version), sw_payload, sw_payload_len);
    app->uhf_profile = hx_uhf_profile_from_versions(app->uhf_hw_version, app->uhf_sw_version);
    app->uhf_presence = HxUhfModulePresencePresent;
    he_log_tag(
        "HEUHF",
        "refresh final present hw=%s sw=%s family=%u class=%u",
        app->uhf_hw_version,
        app->uhf_sw_version,
        app->uhf_profile.family,
        app->uhf_profile.hardware_class);
    return true;
}

static void he_no5v_set_phase(HardwareExerciserApp* app, const char* phase) {
    if(!app) {
        return;
    }
    snprintf(app->no5v_phase, sizeof(app->no5v_phase), "%s", phase ? phase : "");
    app->ui_dirty = true;
    view_port_update(app->view_port);
}

static HeBoardSnapshot he_capture_board_snapshot(void) {
    HeBoardSnapshot snapshot = {0};
    bool pa4_high = false;
    bool pc1_high = false;
    bool pc0_high = false;

    snapshot.board_class = he_detect_board_class(&pa4_high, &pc1_high, &pc0_high);
    snapshot.pa4_high = pa4_high ? 1U : 0U;
    snapshot.pc1_high = pc1_high ? 1U : 0U;
    snapshot.pc0_high = pc0_high ? 1U : 0U;
    snapshot.pc3_level = furi_hal_gpio_read(&gpio_ext_pc3) ? 1U : 0U;
    snapshot.otg_enabled = furi_hal_power_is_otg_enabled() ? 1U : 0U;
    snapshot.otg_fault = furi_hal_power_check_otg_fault() ? 1U : 0U;
    snapshot.vbus_mv = he_current_vbus_mv();
    return snapshot;
}

static void he_no5v_copy_hex(const uint8_t* data, size_t data_len, char* out, size_t out_cap) {
    static const char hex[] = "0123456789abcdef";
    if(!out || out_cap == 0U) {
        return;
    }
    out[0] = '\0';
    if(!data || data_len == 0U) {
        return;
    }

    const size_t max_bytes = (out_cap - 1U) / 2U;
    const size_t bytes = data_len < max_bytes ? data_len : max_bytes;
    for(size_t i = 0U; i < bytes; i++) {
        out[i * 2U] = hex[data[i] >> 4U];
        out[i * 2U + 1U] = hex[data[i] & 0x0fU];
    }
    out[bytes * 2U] = '\0';
}

static bool he_no5v_write_uint32(FlipperFormat* file, const char* key, uint32_t value) {
    return flipper_format_write_uint32(file, key, &value, 1U);
}

static bool he_no5v_save_result(const HeNo5vResult* result) {
    if(!result) {
        return false;
    }

    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!storage) {
        return false;
    }

    storage_simply_mkdir(storage, STORAGE_APP_DATA_PATH_PREFIX);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    bool ok = false;
    char version_hex[(HE_NO5V_RESPONSE_HEX_MAX * 2U) + 1U] = {0};
    char poll_hex[(HE_NO5V_RESPONSE_HEX_MAX * 2U) + 1U] = {0};
    char first_rx_hex[(HE_UHF_RX_EVIDENCE_MAX * 2U) + 1U] = {0};

    he_no5v_copy_hex(
        result->version_payload, result->version_payload_len, version_hex, sizeof(version_hex));
    he_no5v_copy_hex(
        result->single_poll_payload, result->single_poll_payload_len, poll_hex, sizeof(poll_hex));
    he_no5v_copy_hex(
        result->version_exchange.first_rx,
        result->version_exchange.first_rx_len,
        first_rx_hex,
        sizeof(first_rx_hex));

    do {
        if(!file) break;
        if(!flipper_format_file_open_always(file, HE_NO5V_REPORT_FILE)) break;
        if(!flipper_format_write_header_cstr(file, "Hardware Exerciser UHF No5V", 1U)) break;
        if(!he_no5v_write_uint32(file, "Overall", result->overall)) break;
        if(!he_no5v_write_uint32(file, "Power Sequence", result->power_sequence)) break;
        if(!he_no5v_write_uint32(
               file, "External VBUS Present", result->external_vbus_present ? 1U : 0U))
            break;
        if(!he_no5v_write_uint32(file, "Power Available", result->power_available ? 1U : 0U))
            break;
        if(!he_no5v_write_uint32(file, "Power Owned", result->power_owned ? 1U : 0U)) break;
        if(!he_no5v_write_uint32(file, "Board Class", result->pre.board_class)) break;
        if(!he_no5v_write_uint32(file, "PA4 High", result->pre.pa4_high)) break;
        if(!he_no5v_write_uint32(file, "PC1 High", result->pre.pc1_high)) break;
        if(!he_no5v_write_uint32(file, "PC0 High", result->pre.pc0_high)) break;
        if(!he_no5v_write_uint32(file, "Pre PC3", result->pre.pc3_level)) break;
        if(!he_no5v_write_uint32(file, "Pre OTG", result->pre.otg_enabled)) break;
        if(!he_no5v_write_uint32(file, "Pre OTG Fault", result->pre.otg_fault)) break;
        if(!he_no5v_write_uint32(file, "Pre VBUS mV", result->pre.vbus_mv)) break;
        if(!he_no5v_write_uint32(file, "Post PC3", result->post_enable.pc3_level)) break;
        if(!he_no5v_write_uint32(file, "Post OTG", result->post_enable.otg_enabled)) break;
        if(!he_no5v_write_uint32(file, "Post OTG Fault", result->post_enable.otg_fault)) break;
        if(!he_no5v_write_uint32(file, "Post VBUS mV", result->post_enable.vbus_mv)) break;
        if(!he_no5v_write_uint32(file, "Final PC3", result->final.pc3_level)) break;
        if(!he_no5v_write_uint32(file, "Final OTG", result->final.otg_enabled)) break;
        if(!he_no5v_write_uint32(file, "Final OTG Fault", result->final.otg_fault)) break;
        if(!he_no5v_write_uint32(file, "Final VBUS mV", result->final.vbus_mv)) break;
        if(!he_no5v_write_uint32(file, "Presence", result->presence)) break;
        if(!he_no5v_write_uint32(file, "Family", result->family)) break;
        if(!he_no5v_write_uint32(file, "Hardware Class", result->hardware_class)) break;
        if(!flipper_format_write_string_cstr(file, "HW Version", result->hw_version)) break;
        if(!flipper_format_write_string_cstr(file, "SW Version", result->sw_version)) break;
        if(!he_no5v_write_uint32(file, "Version Step", result->version_status)) break;
        if(!he_no5v_write_uint32(file, "Version Exchange", result->version_exchange.status)) break;
        if(!he_no5v_write_uint32(file, "Version RX Bytes", result->version_exchange.rx_bytes))
            break;
        if(!he_no5v_write_uint32(
               file, "Version Valid Frames", result->version_exchange.valid_frames))
            break;
        if(!he_no5v_write_uint32(
               file, "Version Wrong Frames", result->version_exchange.wrong_frames))
            break;
        if(!he_no5v_write_uint32(
               file, "Version Checksum Failures", result->version_exchange.checksum_failures))
            break;
        if(!he_no5v_write_uint32(file, "Version Bad Frames", result->version_exchange.bad_frames))
            break;
        if(!he_no5v_write_uint32(file, "RF Off 1 Step", result->rf_off_1_status)) break;
        if(!he_no5v_write_uint32(file, "RF On Step", result->rf_on_status)) break;
        if(!he_no5v_write_uint32(file, "Single Poll Step", result->single_poll_status)) break;
        if(!he_no5v_write_uint32(file, "RF Off 2 Step", result->rf_off_2_status)) break;
        if(!he_no5v_write_uint32(file, "Hibernate Step", result->hibernate_status)) break;
        if(!flipper_format_write_string_cstr(file, "Version Payload Hex", version_hex)) break;
        if(!flipper_format_write_string_cstr(file, "Version First RX Hex", first_rx_hex)) break;
        if(!flipper_format_write_string_cstr(file, "Single Poll Payload Hex", poll_hex)) break;
        ok = true;
    } while(false);

    if(file) {
        flipper_format_free(file);
    }
    furi_record_close(RECORD_STORAGE);
    return ok;
}

static HeNo5vStepStatus he_no5v_send_step(
    HeUhfProbeSession* session,
    const uint8_t* command,
    size_t command_len,
    uint8_t expected_cmd,
    uint8_t* payload,
    size_t payload_cap,
    size_t* payload_len,
    HeUhfExchangeEvidence* evidence) {
    if(payload_len) {
        *payload_len = 0U;
    }
    return he_uhf_send_expect(
               session,
               command,
               command_len,
               0x01U,
               expected_cmd,
               payload,
               payload_cap,
               payload_len,
               evidence) ?
               HeNo5vStepOk :
               HeNo5vStepTimeout;
}

static size_t he_build_no5v_payload(const HeNo5vResult* result, uint8_t* out, size_t out_cap) {
    if(!result || !out || out_cap < 20U) {
        return 0U;
    }

    out[0] = (uint8_t)result->overall;
    out[1] = result->pre.board_class;
    out[2] = result->pre.pa4_high;
    out[3] = result->pre.pc1_high;
    out[4] = result->pre.pc0_high;
    out[5] = result->pre.pc3_level;
    out[6] = (uint8_t)(result->pre.vbus_mv & 0xffU);
    out[7] = (uint8_t)(result->pre.vbus_mv >> 8U);
    out[8] = result->post_enable.pc3_level;
    out[9] = (uint8_t)(result->post_enable.vbus_mv & 0xffU);
    out[10] = (uint8_t)(result->post_enable.vbus_mv >> 8U);
    out[11] = result->final.pc3_level;
    out[12] = (uint8_t)(result->final.vbus_mv & 0xffU);
    out[13] = (uint8_t)(result->final.vbus_mv >> 8U);
    out[14] = result->presence;
    out[15] = result->family;
    out[16] = result->hardware_class;
    out[17] = result->external_vbus_present ? 1U : 0U;
    out[18] = result->power_available ? 1U : 0U;
    out[19] = result->saved ? 1U : 0U;
    if(out_cap < 32U) {
        return 20U;
    }

    out[20] = (uint8_t)result->power_sequence;
    out[21] = (uint8_t)result->version_exchange.status;
    out[22] = (uint8_t)(result->version_exchange.rx_bytes & 0xffU);
    out[23] = (uint8_t)(result->version_exchange.rx_bytes >> 8U);
    out[24] = (uint8_t)(result->version_exchange.valid_frames & 0xffU);
    out[25] = (uint8_t)(result->version_exchange.valid_frames >> 8U);
    out[26] = (uint8_t)(result->version_exchange.wrong_frames & 0xffU);
    out[27] = (uint8_t)(result->version_exchange.wrong_frames >> 8U);
    out[28] = (uint8_t)(result->version_exchange.checksum_failures & 0xffU);
    out[29] = (uint8_t)(result->version_exchange.checksum_failures >> 8U);
    out[30] = (uint8_t)(result->version_exchange.bad_frames & 0xffU);
    out[31] = (uint8_t)(result->version_exchange.bad_frames >> 8U);
    return 32U;
}

static HeNo5vResult he_run_no5v_test(HardwareExerciserApp* app, bool update_ui) {
    HeNo5vResult result = {
        .overall = HeNo5vOverallExerciseFailed,
        .version_status = HeNo5vStepNotRun,
        .rf_off_1_status = HeNo5vStepNotRun,
        .rf_on_status = HeNo5vStepNotRun,
        .single_poll_status = HeNo5vStepNotRun,
        .rf_off_2_status = HeNo5vStepNotRun,
        .hibernate_status = HeNo5vStepNotRun,
        .presence = HxUhfModulePresenceUnknown,
    };
    HeUhfProbeSession session = {0};
    uint8_t scratch[HE_UHF_RX_MAX] = {0};
    size_t scratch_len = 0U;
    result.power_sequence = HeUhfPowerSequenceOtgThenEnable;

    if(update_ui) he_no5v_set_phase(app, "prepare");
    if(app->uhf_bridge_enabled) {
        (void)he_bridge_stop(&app->uhf_bridge);
        app->uhf_bridge_enabled = false;
        app->uhf_bridge_forced = false;
    }
    he_uhf_power_off(app);
    result.pre = he_capture_board_snapshot();
    result.external_vbus_present = result.pre.vbus_mv >= HE_UHF_POWER_AVAILABLE_MV;

    if(result.pre.board_class != HxBoardClassUhfCarrier) {
        result.overall = HeNo5vOverallNotApplicable;
        goto cleanup;
    }

    if(result.external_vbus_present) {
        result.overall = HeNo5vOverallExternalVbusPresent;
        goto cleanup;
    }

    if(update_ui) he_no5v_set_phase(app, "power");
    if(!he_uhf_power_on_sequence(app, result.power_sequence)) {
        result.overall = HeNo5vOverallNoPower;
        goto cleanup;
    }
    result.power_owned = app->uhf_power_owned;
    result.post_enable = he_capture_board_snapshot();
    result.power_available = result.post_enable.otg_enabled ||
                             result.post_enable.vbus_mv >= HE_UHF_POWER_AVAILABLE_MV;
    if(!result.power_available) {
        result.overall = HeNo5vOverallNoPower;
        goto cleanup;
    }

    if(update_ui) he_no5v_set_phase(app, "version");
    if(!he_uhf_probe_session_open(&session)) {
        result.overall = HeNo5vOverallExerciseFailed;
        goto cleanup;
    }

    result.version_status = he_no5v_send_step(
        &session,
        he_uhf_cmd_hw_version,
        sizeof(he_uhf_cmd_hw_version),
        0x03U,
        result.version_payload,
        sizeof(result.version_payload),
        &result.version_payload_len,
        &result.version_exchange);
    if(result.version_status != HeNo5vStepOk) {
        he_uhf_probe_session_close(&session);
        he_uhf_power_off(app);
        result.power_sequence = HeUhfPowerSequenceEnableThenOtg;
        if(update_ui) he_no5v_set_phase(app, "alt power");
        if(he_uhf_power_on_sequence(app, result.power_sequence)) {
            result.power_owned = app->uhf_power_owned;
            result.post_enable = he_capture_board_snapshot();
            result.power_available = result.post_enable.otg_enabled ||
                                     result.post_enable.vbus_mv >= HE_UHF_POWER_AVAILABLE_MV;
            if(he_uhf_probe_session_open(&session)) {
                if(update_ui) he_no5v_set_phase(app, "alt version");
                result.version_status = he_no5v_send_step(
                    &session,
                    he_uhf_cmd_hw_version,
                    sizeof(he_uhf_cmd_hw_version),
                    0x03U,
                    result.version_payload,
                    sizeof(result.version_payload),
                    &result.version_payload_len,
                    &result.version_exchange);
            }
        }
    }
    if(result.version_status != HeNo5vStepOk) {
        result.presence = HxUhfModulePresenceAbsent;
        result.overall = HeNo5vOverallNoModule;
        goto cleanup;
    }

    he_copy_ascii(
        result.hw_version,
        sizeof(result.hw_version),
        result.version_payload,
        result.version_payload_len);
    result.presence = HxUhfModulePresencePresent;

    if(he_no5v_send_step(
           &session,
           he_uhf_cmd_sw_version,
           sizeof(he_uhf_cmd_sw_version),
           0x03U,
           scratch,
           sizeof(scratch),
           &scratch_len,
           NULL) == HeNo5vStepOk) {
        he_copy_ascii(result.sw_version, sizeof(result.sw_version), scratch, scratch_len);
    }
    result.family = hx_uhf_profile_from_versions(result.hw_version, result.sw_version).family;
    result.hardware_class =
        hx_uhf_profile_from_versions(result.hw_version, result.sw_version).hardware_class;

    if(update_ui) he_no5v_set_phase(app, "rf off");
    result.rf_off_1_status = he_no5v_send_step(
        &session,
        he_uhf_cmd_rf_off,
        sizeof(he_uhf_cmd_rf_off),
        0xb0U,
        scratch,
        sizeof(scratch),
        &scratch_len,
        NULL);

    if(update_ui) he_no5v_set_phase(app, "rf on");
    result.rf_on_status = he_no5v_send_step(
        &session,
        he_uhf_cmd_rf_on,
        sizeof(he_uhf_cmd_rf_on),
        0xb0U,
        scratch,
        sizeof(scratch),
        &scratch_len,
        NULL);

    if(update_ui) he_no5v_set_phase(app, "single poll");
    result.single_poll_status = he_no5v_send_step(
        &session,
        he_uhf_cmd_single_poll,
        sizeof(he_uhf_cmd_single_poll),
        0x22U,
        result.single_poll_payload,
        sizeof(result.single_poll_payload),
        &result.single_poll_payload_len,
        NULL);

    if(update_ui) he_no5v_set_phase(app, "rf off");
    result.rf_off_2_status = he_no5v_send_step(
        &session,
        he_uhf_cmd_rf_off,
        sizeof(he_uhf_cmd_rf_off),
        0xb0U,
        scratch,
        sizeof(scratch),
        &scratch_len,
        NULL);

    if(update_ui) he_no5v_set_phase(app, "hibernate");
    result.hibernate_status = he_no5v_send_step(
        &session,
        he_uhf_cmd_hibernate,
        sizeof(he_uhf_cmd_hibernate),
        0x17U,
        scratch,
        sizeof(scratch),
        &scratch_len,
        NULL);

    result.overall =
        (result.rf_off_1_status == HeNo5vStepOk && result.rf_on_status == HeNo5vStepOk &&
         result.rf_off_2_status == HeNo5vStepOk && result.hibernate_status == HeNo5vStepOk) ?
            HeNo5vOverallPass :
            HeNo5vOverallExerciseFailed;

cleanup:
    if(session.handle) {
        he_uhf_probe_session_close(&session);
    }
    he_uhf_power_off(app);
    result.final = he_capture_board_snapshot();
    if(update_ui) he_no5v_set_phase(app, "save");
    result.saved = he_no5v_save_result(&result);
    if(!result.saved && result.overall == HeNo5vOverallPass) {
        result.overall = HeNo5vOverallSaveFailed;
    }
    app->uhf_presence = result.presence;
    app->uhf_profile.family = result.family;
    app->uhf_profile.hardware_class = result.hardware_class;
    snprintf(app->uhf_hw_version, sizeof(app->uhf_hw_version), "%s", result.hw_version);
    snprintf(app->uhf_sw_version, sizeof(app->uhf_sw_version), "%s", result.sw_version);
    return result;
}

static void he_bridge_signal_worker(HeBridge* bridge, uint32_t flags) {
    if(!bridge || !bridge->thread) {
        he_diag_record(
            bridge ? bridge->app : NULL,
            bridge ? bridge->vcp_ch : 0xffU,
            HeDiagSignalThreadFailed,
            (int32_t)flags,
            -1);
        return;
    }

    const FuriThreadId thread_id = furi_thread_get_id(bridge->thread);
    if(!thread_id) {
        he_diag_record(
            bridge->app,
            bridge->vcp_ch,
            HeDiagSignalThreadFailed,
            (int32_t)flags,
            bridge->lifecycle);
        return;
    }

    he_diag_record(
        bridge->app, bridge->vcp_ch, HeDiagSignalThread, (int32_t)flags, bridge->lifecycle);
    furi_thread_flags_set(thread_id, flags);
}

static void he_bridge_on_uart_rx_dma(
    FuriHalSerialHandle* handle,
    FuriHalSerialRxEvent event,
    size_t size,
    void* context) {
    HeBridge* bridge = context;

    if(event & (FuriHalSerialRxEventData | FuriHalSerialRxEventIdle)) {
        /* Drain all bytes the DMA engine reports before waking the bridge worker. */
        while(size > 0U) {
            const size_t request_size =
                size > FURI_HAL_SERIAL_DMA_BUFFER_SIZE ? FURI_HAL_SERIAL_DMA_BUFFER_SIZE : size;
            const size_t received =
                furi_hal_serial_dma_rx(handle, bridge->uart_isr_buf, request_size);
            if(received == 0U) {
                break;
            }

            furi_stream_buffer_send(bridge->rx_stream, bridge->uart_isr_buf, received, 0U);
            size -= received;
        }

        he_bridge_signal_worker(bridge, HeWorkerEvtRxDone);
    }
}

static void he_bridge_on_uart_rx_async(
    FuriHalSerialHandle* handle,
    FuriHalSerialRxEvent event,
    void* context) {
    HeBridge* bridge = context;

    if(!(event & FuriHalSerialRxEventData)) {
        return;
    }

    size_t used = 0U;
    bridge->uart_isr_buf[used++] = furi_hal_serial_async_rx(handle);
    while(used < sizeof(bridge->uart_isr_buf) && furi_hal_serial_async_rx_available(handle)) {
        bridge->uart_isr_buf[used++] = furi_hal_serial_async_rx(handle);
    }

    if(used > 0U) {
        furi_stream_buffer_send(bridge->rx_stream, bridge->uart_isr_buf, used, 0U);
        he_bridge_signal_worker(bridge, HeWorkerEvtRxDone);
    }
}

static void he_bridge_vcp_tx_complete(void* context) {
    HeBridge* bridge = context;
    if(!bridge) {
        return;
    }

    he_bridge_release_tx_slot(bridge);
    if(!he_bridge_is_running(bridge)) {
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCallbackIgnored, 1, bridge->lifecycle);
        return;
    }

    he_bridge_signal_worker(bridge, HeWorkerEvtCdcTxComplete);
}

static void he_bridge_vcp_rx(void* context) {
    HeBridge* bridge = context;
    const HeSamProtocolContext* sam_protocol = he_bridge_sam_protocol_const(bridge);
    if(!he_bridge_is_running(bridge)) {
        he_diag_record(
            bridge ? bridge->app : NULL,
            bridge ? bridge->vcp_ch : 0xffU,
            HeDiagCallbackIgnored,
            2,
            bridge ? bridge->lifecycle : 0);
        return;
    }
    /*
     * USB wake/suspend state is not a reliable proxy for "a host is actively talking to this CDC
     * port". A successful RX callback proves the session is live enough to answer.
     */
    bridge->cdc_connected = true;
    he_diag_record(
        bridge->app,
        bridge->vcp_ch,
        HeDiagVcpRxCallback,
        sam_protocol ? (int32_t)sam_protocol->cdc_accum_len : 0,
        bridge->lifecycle);
    he_bridge_signal_worker(bridge, HeWorkerEvtCdcRx);
}

static void he_bridge_vcp_state(void* context, CdcState state) {
    HeBridge* bridge = context;
    if(!bridge) {
        return;
    }
    he_diag_record(bridge->app, bridge->vcp_ch, HeDiagVcpStateCallback, state, bridge->lifecycle);
    bridge->cdc_connected = (state == CdcStateConnected);
    if(state == CdcStateDisconnected) {
        he_bridge_release_tx_slot(bridge);
    }
    if(!he_bridge_is_active(bridge)) {
        bridge->app->ui_dirty = true;
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCallbackIgnored, 4, bridge->lifecycle);
        return;
    }
    if(state == CdcStateDisconnected) {
        /* A disappearing host must not leave partial frames or a blocked sender behind. */
        he_bridge_signal_worker(bridge, HeWorkerEvtSessionReset);
    }
    bridge->app->ui_dirty = true;
    he_bridge_signal_worker(bridge, HeWorkerEvtCdcTxComplete);
}

static void he_bridge_vcp_ctrl_line(void* context, CdcCtrlLine state) {
    UNUSED(context);
    UNUSED(state);
}

static void he_bridge_vcp_line_config(void* context, struct usb_cdc_line_coding* config) {
    UNUSED(context);
    UNUSED(config);
}

static const CdcCallbacks he_bridge_cdc_callbacks = {
    .tx_ep_callback = he_bridge_vcp_tx_complete,
    .rx_ep_callback = he_bridge_vcp_rx,
    .state_callback = he_bridge_vcp_state,
    .ctrl_line_callback = he_bridge_vcp_ctrl_line,
    .config_callback = he_bridge_vcp_line_config,
};

static bool he_bridge_send_cdc(HeBridge* bridge, const uint8_t* data, size_t len) {
    if(!he_bridge_is_running(bridge) || len == 0U) {
        he_diag_record(
            bridge ? bridge->app : NULL,
            bridge ? bridge->vcp_ch : 0xffU,
            HeDiagCdcSendSkipped,
            len,
            bridge ? bridge->lifecycle : 0);
        return false;
    }

    if(len > sizeof(bridge->cdc_tx_buf)) {
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcSendSkipped, -1, len);
        return false;
    }

    size_t offset = 0U;
    while(offset < len) {
        /* The Flipper CDC API is asynchronous; use a semaphore so only one packet is in flight. */
        if(furi_semaphore_acquire(bridge->tx_sem, HE_WAIT_TIMEOUT_MS) != FuriStatusOk) {
            return false;
        }

        const size_t remaining = len - offset;
        const size_t chunk_len = remaining > (size_t)CDC_DATA_SZ ? (size_t)CDC_DATA_SZ : remaining;

        /* Both bridges share the USB device, so guard callback registration and endpoint access. */
        if(!he_usb_lock(bridge)) {
            he_bridge_release_tx_slot(bridge);
            return false;
        }

        memcpy(bridge->cdc_tx_buf, data + offset, chunk_len);
        bridge->cdc_tx_len = chunk_len;
        bridge->cdc_tx_in_flight = true;
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcSend, chunk_len, (int32_t)offset);
        furi_hal_cdc_send(bridge->vcp_ch, bridge->cdc_tx_buf, chunk_len);
        if(!he_usb_unlock(bridge)) {
            return false;
        }

        offset += chunk_len;
    }

    return true;
}

static bool he_bridge_forward_frame_to_uart(HeBridge* bridge, const uint8_t* data, size_t len) {
    if(!bridge->serial_handle || len == 0U) {
        return false;
    }

    furi_hal_serial_tx(bridge->serial_handle, data, len);
    /* The caller reuses its CDC buffer immediately after this returns. */
    furi_hal_serial_tx_wait_complete(bridge->serial_handle);
    he_log_tag("HEBridge", "forward uart ch=%u len=%u", bridge->uart_ch, (unsigned)len);
    return true;
}

static void he_bridge_forward_uart_to_cdc(HeBridge* bridge) {
    /* Keep draining UART RX until CDC backpressure or an empty stream says to stop. */
    while(bridge->cdc_connected) {
        const size_t len = furi_stream_buffer_receive(
            bridge->rx_stream, bridge->uart_rx_buf, sizeof(bridge->uart_rx_buf), 0U);

        if(len == 0U) {
            break;
        }

        if(!he_bridge_send_cdc(bridge, bridge->uart_rx_buf, len)) {
            break;
        }
    }
}

static size_t he_flatten_14a_ats(const Iso14443_4aData* iso4, uint8_t* out, size_t out_cap) {
    size_t ats_len = 0U;
    uint32_t tk_count = 0U;

    if(!iso4 || !out || out_cap == 0U || iso4->ats_data.tl <= 1U) {
        return 0U;
    }

    if(iso4->ats_data.t1_tk != NULL) {
        tk_count = simple_array_get_count(iso4->ats_data.t1_tk);
    }

    if(out_cap < iso4->ats_data.tl) {
        return 0U;
    }

    /* Rebuild the complete ATS blob, including TL, so the host sees standard ATS bytes. */
    out[ats_len++] = iso4->ats_data.tl;
    out[ats_len++] = iso4->ats_data.t0;
    if(iso4->ats_data.t0 & (1U << 4)) out[ats_len++] = iso4->ats_data.ta_1;
    if(iso4->ats_data.t0 & (1U << 5)) out[ats_len++] = iso4->ats_data.tb_1;
    if(iso4->ats_data.t0 & (1U << 6)) out[ats_len++] = iso4->ats_data.tc_1;
    if(tk_count > 0U) {
        const uint8_t* tk = simple_array_cget_data(iso4->ats_data.t1_tk);
        memcpy(out + ats_len, tk, tk_count);
        ats_len += tk_count;
    }

    return ats_len == iso4->ats_data.tl ? ats_len : 0U;
}

static HxStatus he_map_14a_error(Iso14443_3aError error) {
    if(error == Iso14443_3aErrorNone) {
        return HxStatusOk;
    } else if(error == Iso14443_3aErrorTimeout) {
        return HxStatusTimeout;
    } else if(error == Iso14443_3aErrorNotPresent) {
        return HxStatusNotFound;
    }

    return HxStatusIoError;
}

static NfcCommand he_14a_ats_callback(NfcGenericEvent event, void* context) {
    He14aScanContext* scan = context;
    const Iso14443_4aPollerEvent* iso_event = event.event_data;

    /* The callback is only used to opportunistically collect ATS after a successful 14A scan. */
    if(event.protocol == NfcProtocolIso14443_4a && iso_event &&
       iso_event->type == Iso14443_4aPollerEventTypeReady) {
        const Iso14443_4aData* data = nfc_poller_get_data(scan->poller);
        if(data) {
            const uint8_t* uid = iso14443_4a_get_uid(data, &scan->uid_len);
            if(uid && scan->uid_len <= sizeof(scan->uid)) {
                memcpy(scan->uid, uid, scan->uid_len);
                scan->ats_len = he_flatten_14a_ats(data, scan->ats, sizeof(scan->ats));
            }
        }
    }

    furi_event_flag_set(scan->event, 1U);
    return NfcCommandStop;
}

static NfcCommand he_14a_txrx_callback(NfcGenericEvent event, void* context) {
    He14aTxRxContext* txrx = context;
    const Iso14443_3aPollerEvent* iso_event = event.event_data;
    BitBuffer* tx_buffer = NULL;
    BitBuffer* rx_buffer = NULL;

    /* A ready event means the poller is active and a tag is present for a single exchange. */
    if(event.protocol != NfcProtocolIso14443_3a || !iso_event ||
       iso_event->type != Iso14443_3aPollerEventTypeReady) {
        txrx->status = HxStatusNotFound;
        furi_event_flag_set(txrx->event, 1U);
        return NfcCommandStop;
    }

    tx_buffer = bit_buffer_alloc(txrx->tx_len);
    rx_buffer = bit_buffer_alloc(HE_ESCAPE_BODY_MAX);
    if(!tx_buffer || !rx_buffer) {
        txrx->status = HxStatusIoError;
        goto done;
    }

    bit_buffer_append_bytes(tx_buffer, txrx->tx_data, txrx->tx_len);
    const Iso14443_3aError error = iso14443_3a_poller_txrx(
        (Iso14443_3aPoller*)event.instance, tx_buffer, rx_buffer, ISO14443_3A_FDT_LISTEN_FC);
    if(error == Iso14443_3aErrorNone) {
        /* Copy out of BitBuffer before freeing it so the synchronous caller owns the response. */
        txrx->rx_len = bit_buffer_get_size_bytes(rx_buffer);
        if(txrx->rx_len <= sizeof(txrx->rx_data)) {
            memcpy(txrx->rx_data, bit_buffer_get_data(rx_buffer), txrx->rx_len);
            txrx->status = HxStatusOk;
        } else {
            txrx->status = HxStatusIoError;
        }
    } else {
        txrx->status = he_map_14a_error(error);
    }

done:
    if(tx_buffer) bit_buffer_free(tx_buffer);
    if(rx_buffer) bit_buffer_free(rx_buffer);
    furi_event_flag_set(txrx->event, 1U);
    return NfcCommandStop;
}

static NfcCommand he_15693_scan_callback(NfcGenericEvent event, void* context) {
    He15693ScanContext* scan = context;
    const Iso15693_3PollerEvent* iso_event = event.event_data;

    /* ISO15693 scan piggybacks on the poller-ready callback to snapshot UID and system info. */
    if(event.protocol == NfcProtocolIso15693_3 && iso_event &&
       iso_event->type == Iso15693_3PollerEventTypeReady) {
        const Iso15693_3Data* data = nfc_poller_get_data(scan->poller);
        if(data) {
            const uint8_t* uid = iso15693_3_get_uid(data, &scan->uid_len);
            if(uid && scan->uid_len <= sizeof(scan->uid)) {
                memcpy(scan->uid, uid, scan->uid_len);
                scan->info = data->system_info;
                scan->found = true;
            }
        }
    }

    furi_event_flag_set(scan->event, 1U);
    return NfcCommandStop;
}

static NfcCommand he_15693_txrx_callback(NfcGenericEvent event, void* context) {
    He15693TxRxContext* txrx = context;
    const Iso15693_3PollerEvent* iso_event = event.event_data;
    BitBuffer* tx_buffer = NULL;
    BitBuffer* rx_buffer = NULL;

    /* The HX request already carries the raw frame, so only timing and copy-out happen here. */
    if(event.protocol != NfcProtocolIso15693_3 || !iso_event ||
       iso_event->type != Iso15693_3PollerEventTypeReady) {
        txrx->status = HxStatusNotFound;
        furi_event_flag_set(txrx->event, 1U);
        return NfcCommandStop;
    }

    tx_buffer = bit_buffer_alloc(txrx->tx_len);
    rx_buffer = bit_buffer_alloc(HE_ESCAPE_BODY_MAX);
    if(!tx_buffer || !rx_buffer) {
        txrx->status = HxStatusIoError;
        goto done;
    }

    bit_buffer_append_bytes(tx_buffer, txrx->tx_data, txrx->tx_len);
    const Iso15693_3Error error = iso15693_3_poller_send_frame(
        (Iso15693_3Poller*)event.instance, tx_buffer, rx_buffer, txrx->fwt_fc);
    if(error == Iso15693_3ErrorNone) {
        txrx->rx_len = bit_buffer_get_size_bytes(rx_buffer);
        if(txrx->rx_len <= sizeof(txrx->rx_data)) {
            memcpy(txrx->rx_data, bit_buffer_get_data(rx_buffer), txrx->rx_len);
            txrx->status = HxStatusOk;
        } else {
            txrx->status = HxStatusIoError;
        }
    } else if(error == Iso15693_3ErrorTimeout) {
        txrx->status = HxStatusTimeout;
    } else {
        txrx->status = HxStatusIoError;
    }

done:
    if(tx_buffer) bit_buffer_free(tx_buffer);
    if(rx_buffer) bit_buffer_free(rx_buffer);
    furi_event_flag_set(txrx->event, 1U);
    return NfcCommandStop;
}

static void he_lf_read_callback(LFRFIDWorkerReadResult result, ProtocolId proto, void* context) {
    HeLfReadContext* lf = context;
    if(result == LFRFIDWorkerReadDone) {
        lf->protocol = proto;
    }
    /* Signal the exact LF worker outcome so the synchronous caller can time out or continue. */
    furi_event_flag_set(lf->event, 1U << result);
}

static HxStatus
    he_handle_ping(const HxRequest* request, uint8_t* out, size_t out_cap, size_t* out_len) {
    /* Ping is a transport sanity check, so it echoes the request body verbatim. */
    return hx_copy_response_body(request->body, request->body_len, out, out_cap, out_len) ?
               HxStatusOk :
               HxStatusInvalidRequest;
}

static HxStatus he_handle_get_caps(uint8_t* out, size_t out_cap, size_t* out_len) {
    if(out_cap < 4U) {
        *out_len = 0U;
        return HxStatusIoError;
    }
    /* Capabilities are returned little-endian to match the protocol helper and host tooling. */
    out[0] = (uint8_t)(he_caps & 0xffU);
    out[1] = (uint8_t)((he_caps >> 8) & 0xffU);
    out[2] = (uint8_t)((he_caps >> 16) & 0xffU);
    out[3] = (uint8_t)((he_caps >> 24) & 0xffU);
    *out_len = 4U;
    return HxStatusOk;
}

static HxStatus
    he_handle_get_status(HardwareExerciserApp* app, uint8_t* out, size_t out_cap, size_t* out_len) {
    if(out_cap < 8U) {
        *out_len = 0U;
        return HxStatusIoError;
    }
    /* Report host connection state separately from UART ownership so setup failures are visible. */
    out[0] = app->sam_bridge.cdc_connected ? 1U : 0U;
    out[1] = app->uhf_bridge.cdc_connected ? 1U : 0U;
    out[2] = app->sam_bridge.serial_handle ? 1U : 0U;
    out[3] = app->uhf_bridge.serial_handle ? 1U : 0U;
    out[4] = app->uhf_presence;
    out[5] = app->uhf_bridge_enabled ? 1U : 0U;
    out[6] = app->uhf_bridge_forced ? 1U : 0U;
    out[7] = app->uhf_power_enabled ? 1U : 0U;
    *out_len = 8U;
    return HxStatusOk;
}

static HxStatus he_handle_get_board_snapshot(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    bool pa4_high = false;
    bool pc1_high = false;
    bool pc0_high = false;

    if(!app || !request || request->body_len != 0U) {
        return HxStatusInvalidRequest;
    }

    const uint8_t board_class = he_detect_board_class(&pa4_high, &pc1_high, &pc0_high);
    const uint8_t pc3_level = furi_hal_gpio_read(&gpio_ext_pc3) ? 1U : 0U;
    const size_t len = hx_build_board_snapshot_payload(
        board_class,
        pa4_high ? 1U : 0U,
        pc1_high ? 1U : 0U,
        pc0_high ? 1U : 0U,
        pc3_level,
        furi_hal_power_is_otg_enabled() ? 1U : 0U,
        furi_hal_power_check_otg_fault() ? 1U : 0U,
        he_current_vbus_mv(),
        out,
        out_cap);
    if(len == 0U) {
        return HxStatusIoError;
    }

    *out_len = len;
    return HxStatusOk;
}

/* Raw charger registers, to compare with a meter on the 5 V pin: 0x0B status, 0x0E battery,
   0x0F system, 0x11 VBUS. The fault register 0x0C clears when read and belongs to the power
   service, so it is left alone. */
static HxStatus he_handle_get_charger_snapshot(
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    static const uint8_t registers[] = {0x0BU, 0x0EU, 0x0FU, 0x11U};

    if(!request || request->body_len != 0U) {
        return HxStatusInvalidRequest;
    }
    if(out_cap < 2U + sizeof(registers)) {
        return HxStatusIoError;
    }

    bool read = true;
    furi_hal_i2c_acquire(&furi_hal_i2c_handle_power);
    for(size_t i = 0U; i < sizeof(registers); i++) {
        out[1U + i] = 0U;
        read = read && furi_hal_i2c_read_reg_8(
                           &furi_hal_i2c_handle_power, 0xD6U, registers[i], &out[1U + i], 50U);
    }
    furi_hal_i2c_release(&furi_hal_i2c_handle_power);
    out[0] = read ? 1U : 0U;
    out[1U + sizeof(registers)] = furi_hal_power_is_otg_enabled() ? 1U : 0U;
    *out_len = 2U + sizeof(registers);
    return HxStatusOk;
}

static HxStatus he_handle_uhf_power(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    HxUhfPowerRequest parsed = {0};

    if(!app || !hx_parse_uhf_power_request(request->body, request->body_len, &parsed)) {
        return HxStatusInvalidRequest;
    }

    HxStatus status = HxStatusOk;
    if(parsed.action == HxUhfPowerActionOff) {
        if(app->uhf_bridge_enabled && !he_bridge_stop(&app->uhf_bridge)) {
            status = HxStatusIoError;
        } else {
            app->uhf_bridge_enabled = false;
            app->uhf_bridge_forced = false;
            he_uhf_power_off(app);
        }
    } else if(parsed.action == HxUhfPowerActionOn) {
        status = he_uhf_power_on(app) ? HxStatusOk : HxStatusIoError;
    } else if(parsed.action == HxUhfPowerActionHibernate) {
        if(app->uhf_bridge_enabled && !he_bridge_stop(&app->uhf_bridge)) {
            status = HxStatusIoError;
        } else {
            app->uhf_bridge_enabled = false;
            app->uhf_bridge_forced = false;
            status = he_uhf_hibernate(app) ? HxStatusOk : HxStatusIoError;
        }
    }

    const size_t len = hx_build_uhf_power_payload(
        app->uhf_power_enabled ? 1U : 0U,
        furi_hal_power_is_otg_enabled() ? 1U : 0U,
        furi_hal_power_check_otg_fault() ? 1U : 0U,
        he_current_vbus_mv(),
        out,
        out_cap);
    if(len == 0U) {
        return HxStatusIoError;
    }

    *out_len = len;
    return status;
}

static HxStatus he_handle_uhf_probe(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    if(!app || !request || request->body_len != 0U) {
        return HxStatusInvalidRequest;
    }

    const bool restart_bridge = app->uhf_bridge_enabled;
    const bool forced = app->uhf_bridge_forced;
    if(app->uhf_bridge_enabled && !he_bridge_stop(&app->uhf_bridge)) {
        return HxStatusIoError;
    }
    app->uhf_bridge_enabled = false;

    const bool detected = he_uhf_refresh_presence(app);
    HxStatus status = detected ? HxStatusOk : HxStatusNotFound;

    if(restart_bridge && (detected || forced)) {
        app->uhf_bridge_forced = forced;
        if((detected || he_uhf_power_on(app)) && he_bridge_start(&app->uhf_bridge)) {
            app->uhf_bridge_enabled = true;
        } else {
            app->uhf_bridge_enabled = false;
            status = HxStatusIoError;
        }
    }

    const size_t len = hx_build_uhf_probe_payload(
        app->uhf_presence,
        app->uhf_profile.family,
        app->uhf_profile.hardware_class,
        app->uhf_hw_version,
        app->uhf_sw_version,
        out,
        out_cap);
    if(len == 0U) {
        return HxStatusIoError;
    }

    *out_len = len;
    return status;
}

static HxStatus he_handle_uhf_bridge_control(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    HxUhfBridgeControlRequest parsed = {0};

    if(!app || !hx_parse_uhf_bridge_control_request(request->body, request->body_len, &parsed)) {
        return HxStatusInvalidRequest;
    }

    HxStatus status = HxStatusOk;
    if(parsed.action == HxUhfBridgeActionDisable) {
        if(app->uhf_bridge_enabled && !he_bridge_stop(&app->uhf_bridge)) {
            status = HxStatusIoError;
        } else {
            app->uhf_bridge_enabled = false;
            app->uhf_bridge_forced = false;
        }
    } else {
        const bool force = parsed.action == HxUhfBridgeActionForceEnable;
        if(!force && app->uhf_presence != HxUhfModulePresencePresent) {
            (void)he_uhf_refresh_presence(app);
        }

        if(!force && app->uhf_presence != HxUhfModulePresencePresent) {
            status = HxStatusNotFound;
        } else if(app->uhf_bridge_enabled) {
            app->uhf_bridge_forced = force;
        } else if(he_uhf_power_on(app) && he_bridge_start(&app->uhf_bridge)) {
            app->uhf_bridge_enabled = true;
            app->uhf_bridge_forced = force;
        } else {
            app->uhf_bridge_enabled = false;
            status = HxStatusIoError;
        }
    }

    const size_t len = hx_build_uhf_bridge_payload(
        app->uhf_bridge_enabled ? 1U : 0U,
        app->uhf_bridge_forced ? 1U : 0U,
        app->uhf_presence == HxUhfModulePresencePresent ? 1U : 0U,
        out,
        out_cap);
    if(len == 0U) {
        return HxStatusIoError;
    }

    *out_len = len;
    return status;
}

static HxStatus he_handle_uhf_no5v_test(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    if(!app || !request || request->body_len != 0U) {
        return HxStatusInvalidRequest;
    }

    const HeNo5vResult result = he_run_no5v_test(app, false);
    const size_t len = he_build_no5v_payload(&result, out, out_cap);
    if(len == 0U) {
        return HxStatusIoError;
    }

    *out_len = len;
    return result.overall == HeNo5vOverallPass ? HxStatusOk : HxStatusIoError;
}

static HxStatus he_handle_gpio_list_pins(
    HardwareExerciserApp* app,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    if(out_len) {
        *out_len = 0U;
    }
    return he_gpio_list_pins(&app->gpio, out, out_cap, out_len);
}

static HxStatus he_handle_gpio_configure(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    return he_gpio_configure(&app->gpio, request, out, out_cap, out_len);
}

static HxStatus he_handle_gpio_write(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    return he_gpio_write(&app->gpio, request, out, out_cap, out_len);
}

static HxStatus he_handle_gpio_read(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    return he_gpio_read(&app->gpio, request, out, out_cap, out_len);
}

static HxStatus he_handle_gpio_read_analog(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    return he_gpio_read_analog(&app->gpio, request, out, out_cap, out_len);
}

static HxStatus he_handle_gpio_vector_capture(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    return he_gpio_vector_capture(&app->gpio, request, out, out_cap, out_len);
}

static HxStatus
    he_handle_gpio_reset(HardwareExerciserApp* app, uint8_t* out, size_t out_cap, size_t* out_len) {
    UNUSED(out);
    UNUSED(out_cap);
    if(out_len) {
        *out_len = 0U;
    }
    he_gpio_reset_all(&app->gpio);
    return HxStatusOk;
}

static HxStatus
    he_handle_quit(HardwareExerciserApp* app, const HxRequest* request, size_t* out_len) {
    if(!app || !request || request->body_len != 0U || !out_len) {
        return HxStatusInvalidRequest;
    }

    app->exit_requested = true;
    *out_len = 0U;
    he_log("quit requested over hx protocol");
    return HxStatusOk;
}

static HxStatus
    he_handle_hf14a_scan(HardwareExerciserApp* app, uint8_t* out, size_t out_cap, size_t* out_len) {
    Nfc* nfc = NULL;
    NfcPoller* poller = NULL;
    FuriEventFlag* event = NULL;
    He14aScanContext scan = {0};
    HxStatus status = HxStatusIoError;
    Iso14443_3aData iso3_data = {};
    Iso14443_3aError iso3_error;

    UNUSED(app);
    /* First do a synchronous 14A identify pass, then optionally re-enter as 4A to collect ATS. */
    nfc = nfc_alloc();
    if(!nfc) {
        goto cleanup;
    }

    iso3_error = iso14443_3a_poller_sync_read(nfc, &iso3_data);
    status = he_map_14a_error(iso3_error);
    if(status != HxStatusOk) {
        goto cleanup;
    }

    const uint8_t* uid = iso14443_3a_get_uid(&iso3_data, &scan.uid_len);
    if(!uid || scan.uid_len > sizeof(scan.uid)) {
        status = HxStatusIoError;
        goto cleanup;
    }
    memcpy(scan.uid, uid, scan.uid_len);
    iso14443_3a_get_atqa(&iso3_data, scan.atqa);
    scan.sak = iso14443_3a_get_sak(&iso3_data);
    scan.found = true;

    if(iso14443_3a_supports_iso14443_4(&iso3_data)) {
        scan.ats_len = 0U;
        poller = nfc_poller_alloc(nfc, NfcProtocolIso14443_4a);
        event = furi_event_flag_alloc();
        if(!poller || !event) {
            status = HxStatusIoError;
            goto cleanup;
        }

        scan.event = event;
        scan.poller = poller;
        nfc_poller_start(poller, he_14a_ats_callback, &scan);
        const uint32_t flags =
            furi_event_flag_wait(event, 1U, FuriFlagWaitAny, HE_WAIT_TIMEOUT_MS);
        nfc_poller_stop(poller);
        if(flags == FuriFlagErrorTimeout) {
            /* ATS is optional for scan success; timeout falls back to UID/ATQA/SAK only. */
            scan.ats_len = 0U;
        }
    }

    const size_t response_len = hx_build_hf14a_scan_payload(
        scan.uid, scan.uid_len, scan.atqa, scan.sak, scan.ats, scan.ats_len, out, out_cap);
    if(response_len == 0U) {
        status = HxStatusIoError;
        goto cleanup;
    }
    *out_len = response_len;
    status = HxStatusOk;

cleanup:
    if(event) furi_event_flag_free(event);
    if(poller) nfc_poller_free(poller);
    if(nfc) nfc_free(nfc);
    return status;
}

static HxStatus he_handle_hf14a_txrx(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    Nfc* nfc = NULL;
    NfcPoller* poller = NULL;
    FuriEventFlag* event = NULL;
    He14aTxRxContext txrx = {0};
    HxStatus status = HxStatusIoError;

    UNUSED(app);
    if(request->body_len == 0U) {
        /* The host must provide at least one raw frame byte to transmit. */
        return HxStatusInvalidRequest;
    }

    nfc = nfc_alloc();
    if(!nfc) {
        goto cleanup;
    }

    poller = nfc_poller_alloc(nfc, NfcProtocolIso14443_3a);
    event = furi_event_flag_alloc();
    if(!poller || !event) {
        goto cleanup;
    }

    txrx.event = event;
    txrx.poller = poller;
    txrx.tx_data = request->body;
    txrx.tx_len = request->body_len;
    txrx.status = HxStatusNotFound;
    /* The callback executes exactly one exchange and signals completion back through event flags. */
    nfc_poller_start(poller, he_14a_txrx_callback, &txrx);
    const uint32_t flags = furi_event_flag_wait(event, 1U, FuriFlagWaitAny, HE_WAIT_TIMEOUT_MS);
    nfc_poller_stop(poller);
    if(flags == FuriFlagErrorTimeout) {
        status = HxStatusTimeout;
        goto cleanup;
    }

    if(txrx.status == HxStatusOk) {
        if(!hx_copy_response_body(txrx.rx_data, txrx.rx_len, out, out_cap, out_len)) {
            status = HxStatusIoError;
            goto cleanup;
        }
    }
    status = txrx.status;

cleanup:
    if(event) furi_event_flag_free(event);
    if(poller) nfc_poller_free(poller);
    if(nfc) nfc_free(nfc);
    return status;
}

static HxStatus he_handle_hf15693_scan(
    HardwareExerciserApp* app,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    Nfc* nfc = NULL;
    NfcPoller* poller = NULL;
    FuriEventFlag* event = NULL;
    He15693ScanContext scan = {0};
    HxStatus status = HxStatusIoError;

    UNUSED(app);
    nfc = nfc_alloc();
    if(!nfc) {
        goto cleanup;
    }

    poller = nfc_poller_alloc(nfc, NfcProtocolIso15693_3);
    event = furi_event_flag_alloc();
    if(!poller || !event) {
        goto cleanup;
    }

    scan.event = event;
    scan.poller = poller;
    /* The poller callback snapshots the discovered tag and system-info fields into scan. */
    nfc_poller_start(poller, he_15693_scan_callback, &scan);
    const uint32_t flags = furi_event_flag_wait(event, 1U, FuriFlagWaitAny, HE_WAIT_TIMEOUT_MS);
    nfc_poller_stop(poller);
    if(flags == FuriFlagErrorTimeout) {
        status = HxStatusTimeout;
        goto cleanup;
    }
    if(!scan.found) {
        status = HxStatusNotFound;
        goto cleanup;
    }

    const size_t response_len = 5U + scan.uid_len;
    if(response_len > out_cap) {
        status = HxStatusIoError;
        goto cleanup;
    }

    out[0] = (uint8_t)scan.uid_len;
    memcpy(out + 1U, scan.uid, scan.uid_len);
    out[1U + scan.uid_len] = scan.info.flags;
    out[2U + scan.uid_len] = scan.info.block_size;
    out[3U + scan.uid_len] = (uint8_t)(scan.info.block_count & 0xffU);
    out[4U + scan.uid_len] = (uint8_t)((scan.info.block_count >> 8) & 0xffU);
    *out_len = response_len;
    status = HxStatusOk;

cleanup:
    if(event) furi_event_flag_free(event);
    if(poller) nfc_poller_free(poller);
    if(nfc) nfc_free(nfc);
    return status;
}

static HxStatus he_handle_hf15693_txrx(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    Nfc* nfc = NULL;
    NfcPoller* poller = NULL;
    FuriEventFlag* event = NULL;
    He15693TxRxContext txrx = {0};
    HxStatus status = HxStatusIoError;

    UNUSED(app);
    if(request->body_len < 5U) {
        /* Body is encoded as fwt_fc_le32 followed by at least one outbound frame byte. */
        return HxStatusInvalidRequest;
    }

    nfc = nfc_alloc();
    if(!nfc) {
        goto cleanup;
    }

    poller = nfc_poller_alloc(nfc, NfcProtocolIso15693_3);
    event = furi_event_flag_alloc();
    if(!poller || !event) {
        goto cleanup;
    }

    txrx.event = event;
    txrx.poller = poller;
    txrx.fwt_fc = ((uint32_t)request->body[0]) | ((uint32_t)request->body[1] << 8) |
                  ((uint32_t)request->body[2] << 16) | ((uint32_t)request->body[3] << 24);
    txrx.tx_data = request->body + 4U;
    txrx.tx_len = request->body_len - 4U;
    txrx.status = HxStatusNotFound;
    nfc_poller_start(poller, he_15693_txrx_callback, &txrx);
    const uint32_t flags = furi_event_flag_wait(event, 1U, FuriFlagWaitAny, HE_WAIT_TIMEOUT_MS);
    nfc_poller_stop(poller);
    if(flags == FuriFlagErrorTimeout) {
        status = HxStatusTimeout;
        goto cleanup;
    }

    if(txrx.status == HxStatusOk) {
        if(!hx_copy_response_body(txrx.rx_data, txrx.rx_len, out, out_cap, out_len)) {
            status = HxStatusIoError;
            goto cleanup;
        }
    }
    status = txrx.status;

cleanup:
    if(event) furi_event_flag_free(event);
    if(poller) nfc_poller_free(poller);
    if(nfc) nfc_free(nfc);
    return status;
}

static HxStatus he_handle_lf_read_decoded(
    HardwareExerciserApp* app,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    ProtocolDict* dict = NULL;
    LFRFIDWorker* worker = NULL;
    FuriEventFlag* event = NULL;
    HeLfReadContext context = {0};
    FuriString* rendered = NULL;
    uint8_t* protocol_data = NULL;
    HxStatus status = HxStatusIoError;

    UNUSED(app);
    dict = protocol_dict_alloc(lfrfid_protocols, LFRFIDProtocolMax);
    worker = dict ? lfrfid_worker_alloc(dict) : NULL;
    event = furi_event_flag_alloc();
    if(!dict || !worker || !event) {
        goto cleanup;
    }

    context.event = event;
    context.protocol = PROTOCOL_NO;
    lfrfid_worker_start_thread(worker);
    /* LF decode runs asynchronously and returns the matched protocol plus rendered protocol data. */
    lfrfid_worker_read_start(worker, LFRFIDWorkerReadTypeAuto, he_lf_read_callback, &context);
    const uint32_t flags = furi_event_flag_wait(
        event, 1U << LFRFIDWorkerReadDone, FuriFlagWaitAny, HE_WAIT_TIMEOUT_MS);
    lfrfid_worker_stop(worker);
    lfrfid_worker_stop_thread(worker);
    if(flags == FuriFlagErrorTimeout) {
        status = HxStatusTimeout;
        goto cleanup;
    }
    if(context.protocol == PROTOCOL_NO) {
        status = HxStatusNotFound;
        goto cleanup;
    }

    const char* name = protocol_dict_get_name(dict, context.protocol);
    const size_t name_len = strlen(name);
    const size_t data_len = protocol_dict_get_data_size(dict, context.protocol);
    rendered = furi_string_alloc();
    protocol_data = malloc(data_len);
    if(!rendered || !protocol_data || name_len > 255U || data_len > 255U) {
        goto cleanup;
    }

    protocol_dict_get_data(dict, context.protocol, protocol_data, data_len);
    protocol_dict_render_data(dict, rendered, context.protocol);
    const char* rendered_text = furi_string_get_cstr(rendered);
    const size_t rendered_len = strlen(rendered_text);
    if(rendered_len > 255U) {
        goto cleanup;
    }

    const size_t response_len = 4U + name_len + data_len + rendered_len;
    if(response_len > out_cap) {
        goto cleanup;
    }

    out[0] = (uint8_t)context.protocol;
    out[1] = (uint8_t)name_len;
    out[2] = (uint8_t)data_len;
    out[3] = (uint8_t)rendered_len;
    /* Pack name, binary data, and rendered text into one self-describing response blob. */
    memcpy(out + 4U, name, name_len);
    memcpy(out + 4U + name_len, protocol_data, data_len);
    memcpy(out + 4U + name_len + data_len, rendered_text, rendered_len);
    *out_len = response_len;
    status = HxStatusOk;

cleanup:
    if(protocol_data) free(protocol_data);
    if(rendered) furi_string_free(rendered);
    if(event) furi_event_flag_free(event);
    if(worker) lfrfid_worker_free(worker);
    if(dict) protocol_dict_free(dict);
    return status;
}

static HxStatus he_dispatch_request(
    HardwareExerciserApp* app,
    const HxRequest* request,
    uint8_t* out,
    size_t out_cap,
    size_t* out_len) {
    *out_len = 0U;

    /* Cheap metadata opcodes bypass the hardware mutex so they are always available. */
    if(request->opcode == HxOpcodePing) {
        return he_handle_ping(request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeGetCaps) {
        return he_handle_get_caps(out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeGetStatus) {
        return he_handle_get_status(app, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeGpioListPins) {
        if(request->body_len != 0U) {
            return HxStatusInvalidRequest;
        }
        return he_handle_gpio_list_pins(app, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeQuit) {
        return he_handle_quit(app, request, out_len);
    } else if(request->opcode == HxOpcodeAbort) {
        return request->body_len == 0U ? HxStatusUnsupported : HxStatusInvalidRequest;
    }

    if(furi_mutex_acquire(app->hw_mutex, 0U) != FuriStatusOk) {
        /* Hardware-facing opcodes are intentionally single-flight across both bridges. */
        return HxStatusBusy;
    }

    HxStatus status = HxStatusUnsupported;
    if(request->opcode == HxOpcodeHf14aScan) {
        status = he_handle_hf14a_scan(app, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeHf14aTxRx) {
        status = he_handle_hf14a_txrx(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeHf15693Scan) {
        status = he_handle_hf15693_scan(app, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeHf15693TxRx) {
        status = he_handle_hf15693_txrx(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeLfReadDecoded) {
        status = he_handle_lf_read_decoded(app, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeGetBoardSnapshot) {
        status = he_handle_get_board_snapshot(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeGetChargerSnapshot) {
        status = he_handle_get_charger_snapshot(request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeUhfPower) {
        status = he_handle_uhf_power(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeUhfProbe) {
        status = he_handle_uhf_probe(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeUhfBridgeControl) {
        status = he_handle_uhf_bridge_control(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeUhfNo5vTest) {
        status = he_handle_uhf_no5v_test(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeSdBenchmark) {
        status = request->body_len == 0U ? he_sd_benchmark(out, out_cap, out_len) :
                                           HxStatusInvalidRequest;
    } else if(request->opcode == HxOpcodeGpioConfigure) {
        status = he_handle_gpio_configure(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeGpioWrite) {
        status = he_handle_gpio_write(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeGpioRead) {
        status = he_handle_gpio_read(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeGpioReadAnalog) {
        status = he_handle_gpio_read_analog(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeGpioVectorCapture) {
        status = he_handle_gpio_vector_capture(app, request, out, out_cap, out_len);
    } else if(request->opcode == HxOpcodeGpioReset) {
        status = request->body_len == 0U ? he_handle_gpio_reset(app, out, out_cap, out_len) :
                                           HxStatusInvalidRequest;
    }

    furi_mutex_release(app->hw_mutex);
    return status;
}

static bool
    he_bridge_handle_escape_frame(HeBridge* bridge, const uint8_t* frame, size_t frame_len) {
    HeSamProtocolContext* sam_protocol = he_bridge_sam_protocol(bridge);
    const size_t payload_len = ((size_t)frame[3]) | ((size_t)frame[4] << 8) |
                               ((size_t)frame[5] << 16) | ((size_t)frame[6] << 24);
    const uint8_t* payload = frame + 12U;
    HxRequest request = {0};
    size_t response_body_len = 0U;
    uint8_t opcode = 0U;
    HxStatus status;

    if(payload_len >= 4U) {
        opcode = payload[3];
    }
    he_log_tag(
        "HEBridge",
        "escape frame vcp=%u frame_len=%u opcode=0x%02x",
        bridge->vcp_ch,
        (unsigned)frame_len,
        opcode);
    if(!sam_protocol) {
        return false;
    }

    /* Malformed frames still get a structured response when the opcode byte can be recovered. */
    if(!hx_validate_lrc(frame, frame_len) ||
       !hx_parse_request_payload(payload, payload_len, &request)) {
        status = HxStatusInvalidRequest;
    } else {
        opcode = request.opcode;
        status = he_dispatch_request(
            bridge->app,
            &request,
            sam_protocol->escape_response_body,
            sizeof(sam_protocol->escape_response_body),
            &response_body_len);
    }

    size_t payload_size = hx_build_response_payload(
        opcode,
        status,
        sam_protocol->escape_response_body,
        response_body_len,
        sam_protocol->escape_response_payload,
        sizeof(sam_protocol->escape_response_payload));
    if(payload_size == 0U) {
        /* If response assembly fails, fall back to a minimal IoError envelope. */
        response_body_len = 0U;
        payload_size = hx_build_response_payload(
            opcode,
            HxStatusIoError,
            NULL,
            0U,
            sam_protocol->escape_response_payload,
            sizeof(sam_protocol->escape_response_payload));
    }

    const size_t frame_size = payload_size == 0U ?
                                  0U :
                                  hx_build_ccid_escape_response(
                                      frame,
                                      frame_len,
                                      sam_protocol->escape_response_payload,
                                      payload_size,
                                      sam_protocol->escape_response_frame,
                                      sizeof(sam_protocol->escape_response_frame));
    return frame_size > 0U &&
           he_bridge_send_cdc(bridge, sam_protocol->escape_response_frame, frame_size);
}

static void he_bridge_parse_sam_cdc_accum(HeBridge* bridge) {
    HeSamProtocolContext* sam_protocol = he_bridge_sam_protocol(bridge);
    if(!bridge || !sam_protocol) {
        return;
    }

    while(sam_protocol->cdc_accum_len > 0U) {
        size_t frame_len = 0U;
        const HxFrameState state = hx_ccid_frame_state(
            sam_protocol->cdc_accum,
            sam_protocol->cdc_accum_len,
            sizeof(sam_protocol->cdc_accum),
            &frame_len);
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagFrameState, state, frame_len);

        if(state == HxFrameStateDesync || state == HxFrameStateInvalidLength) {
            /* Resynchronize one byte at a time until the framing preamble is found again. */
            memmove(
                sam_protocol->cdc_accum,
                sam_protocol->cdc_accum + 1U,
                sam_protocol->cdc_accum_len - 1U);
            sam_protocol->cdc_accum_len--;
            continue;
        }

        if(state == HxFrameStateNeedMore) {
            if(sam_protocol->cdc_accum_len == sizeof(sam_protocol->cdc_accum)) {
                /* Full buffer with no complete frame means the oldest byte cannot be trusted. */
                memmove(
                    sam_protocol->cdc_accum,
                    sam_protocol->cdc_accum + 1U,
                    sam_protocol->cdc_accum_len - 1U);
                sam_protocol->cdc_accum_len--;
                continue;
            }
            break;
        }

        if(hx_ccid_is_escape_frame(sam_protocol->cdc_accum, frame_len)) {
            /* Escape frames terminate locally and become HX protocol operations. */
            he_diag_record(bridge->app, bridge->vcp_ch, HeDiagEscapeDispatch, frame_len, 0);
            he_bridge_handle_escape_frame(bridge, sam_protocol->cdc_accum, frame_len);
        } else {
            /* Ordinary CCID traffic is transparent and continues to the SAM UART. */
            he_diag_record(bridge->app, bridge->vcp_ch, HeDiagNonEscapeForward, frame_len, 0);
            he_bridge_forward_frame_to_uart(bridge, sam_protocol->cdc_accum, frame_len);
        }

        memmove(
            sam_protocol->cdc_accum,
            sam_protocol->cdc_accum + frame_len,
            sam_protocol->cdc_accum_len - frame_len);
        sam_protocol->cdc_accum_len -= frame_len;
    }
}

static void
    he_bridge_maybe_resignal_cdc_rx(HeBridge* bridge, size_t received, size_t request_size) {
    const bool should_resignal = (received == CDC_DATA_SZ) && (request_size == CDC_DATA_SZ) &&
                                 bridge->cdc_connected && he_bridge_is_running(bridge);
    he_diag_record(
        bridge ? bridge->app : NULL,
        bridge ? bridge->vcp_ch : 0xffU,
        HeDiagCdcRxBatch,
        (int32_t)received,
        should_resignal ? 1 : 0);
    if(should_resignal) {
        he_bridge_signal_worker(bridge, HeWorkerEvtCdcRx);
    }
}

static void he_bridge_handle_cdc_rx(HeBridge* bridge) {
    HeSamProtocolContext* sam_protocol = he_bridge_sam_protocol(bridge);
    if(!he_bridge_is_running(bridge)) {
        he_diag_record(
            bridge ? bridge->app : NULL,
            bridge ? bridge->vcp_ch : 0xffU,
            HeDiagCallbackIgnored,
            3,
            bridge ? bridge->lifecycle : 0);
        return;
    }

    if(bridge->mode == HeBridgeModeUhfRaw) {
        const size_t request_size = sizeof(bridge->uart_rx_buf);
        if(!he_usb_lock(bridge)) {
            return;
        }
        const int32_t len =
            furi_hal_cdc_receive(bridge->vcp_ch, bridge->uart_rx_buf, request_size);
        he_usb_unlock(bridge);
        if(len <= 0) {
            he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcReceiveError, len, 0);
            he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcRxBatch, 0, 0);
            return;
        }
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcReceive, len, 0);
        /* CDC1 never parses frames; every byte goes straight to the UHF UART. */
        he_bridge_forward_frame_to_uart(bridge, bridge->uart_rx_buf, (size_t)len);
        he_bridge_maybe_resignal_cdc_rx(bridge, (size_t)len, request_size);
        return;
    }

    if(!sam_protocol) {
        return;
    }

    /*
     * Each worker wakeup owns at most one USB packet. Returning to the event loop between packets
     * lets disconnect/session-reset events run before another blocking receive is attempted.
     */
    he_bridge_parse_sam_cdc_accum(bridge);

    const size_t remaining = sizeof(sam_protocol->cdc_accum) - sam_protocol->cdc_accum_len;
    if(remaining == 0U) {
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcRxBatch, -1, 0);
        return;
    }

    const size_t request_size = remaining > CDC_DATA_SZ ? CDC_DATA_SZ : remaining;
    if(!he_usb_lock(bridge)) {
        return;
    }
    const int32_t len = furi_hal_cdc_receive(
        bridge->vcp_ch, sam_protocol->cdc_accum + sam_protocol->cdc_accum_len, request_size);
    he_usb_unlock(bridge);
    if(len <= 0) {
        he_diag_record(
            bridge->app, bridge->vcp_ch, HeDiagCdcReceiveError, len, sam_protocol->cdc_accum_len);
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcRxBatch, 0, 0);
        return;
    }

    he_diag_record(
        bridge->app, bridge->vcp_ch, HeDiagCdcReceive, len, sam_protocol->cdc_accum_len);
    sam_protocol->cdc_accum_len += (size_t)len;
    he_bridge_parse_sam_cdc_accum(bridge);
    he_bridge_maybe_resignal_cdc_rx(bridge, (size_t)len, request_size);
}

static int32_t he_bridge_worker(void* context) {
    HeBridge* bridge = context;

    he_log_tag(
        "HEBridge",
        "worker start mode=%u vcp=%u uart=%u",
        bridge->mode,
        bridge->vcp_ch,
        bridge->uart_ch);
    bridge->lifecycle = HeBridgeLifecycleStarting;
    bridge->init_status = HeBridgeInitStatusAllocFailed;
    bridge->stop_status = HeBridgeStopStatusIdle;
    bridge->rx_stream = furi_stream_buffer_alloc(HE_UART_RX_BUF_SIZE, 1U);
    bridge->tx_sem = furi_semaphore_alloc(1U, 1U);
    bridge->serial_handle = furi_hal_serial_control_acquire(bridge->uart_ch);
    he_log_tag(
        "HEBridge",
        "worker alloc rx_stream=%u tx_sem=%u serial=%u",
        bridge->rx_stream != NULL,
        bridge->tx_sem != NULL,
        bridge->serial_handle != NULL);
    if(!bridge->rx_stream || !bridge->tx_sem || !bridge->usb_mutex) {
        bridge->init_status = HeBridgeInitStatusAllocFailed;
        goto init_failed;
    }
    if(!bridge->serial_handle) {
        bridge->init_status = HeBridgeInitStatusSerialBusy;
        goto init_failed;
    }

    /* The UART side must be live before CDC callbacks are installed and allowed to enqueue work. */
    he_log_tag(
        "HEBridge", "serial init ch=%u baud=%lu", bridge->uart_ch, (unsigned long)HE_BAUDRATE);
    furi_hal_serial_init(bridge->serial_handle, HE_BAUDRATE);
    if(bridge->uart_ch == FuriHalSerialIdUsart) {
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagSerialRxStartBegin, bridge->uart_ch, 0);
        furi_hal_serial_async_rx_start(
            bridge->serial_handle, he_bridge_on_uart_rx_async, bridge, false);
        bridge->serial_rx_started = true;
        bridge->serial_rx_dma = false;
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagSerialRxStartEnd, bridge->uart_ch, 0);
        he_log_tag("HEBridge", "async rx started uart=%u", bridge->uart_ch);
    } else {
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagSerialRxStartBegin, bridge->uart_ch, 1);
        furi_hal_serial_dma_rx_start(
            bridge->serial_handle, he_bridge_on_uart_rx_dma, bridge, false);
        bridge->serial_rx_started = true;
        bridge->serial_rx_dma = true;
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagSerialRxStartEnd, bridge->uart_ch, 1);
        he_log_tag("HEBridge", "dma rx started uart=%u", bridge->uart_ch);
    }
    he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcCallbacksBegin, 1, bridge->lifecycle);
    furi_hal_cdc_set_callbacks(bridge->vcp_ch, (CdcCallbacks*)&he_bridge_cdc_callbacks, bridge);
    bridge->cdc_callbacks_registered = true;
    he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcCallbacksEnd, 1, bridge->lifecycle);
    bridge->lifecycle = HeBridgeLifecycleRunning;
    he_log_tag("HEBridge", "cdc callbacks registered vcp=%u", bridge->vcp_ch);
    he_bridge_signal_worker(bridge, HeWorkerEvtCdcRx);
    bridge->init_status = HeBridgeInitStatusOk;
    he_log_tag("HEBridge", "worker ready vcp=%u", bridge->vcp_ch);
    furi_event_flag_set(bridge->init_event, HE_BRIDGE_INIT_READY_FLAG);

    while(1) {
        const uint32_t events =
            furi_thread_flags_wait(HE_WORKER_RX_EVENTS, FuriFlagWaitAny, FuriWaitForever);

        if(events & FuriFlagError) {
            he_diag_record(bridge->app, bridge->vcp_ch, HeDiagThreadFlagError, events, 0);
            break;
        }

        if(events & HeWorkerEvtStop) {
            break;
        }

        if(events & HeWorkerEvtSessionReset) {
            he_bridge_reset_session(bridge);
        }

        if(events & HeWorkerEvtCdcRx) {
            he_bridge_handle_cdc_rx(bridge);
        }

        if(events & (HeWorkerEvtRxDone | HeWorkerEvtCdcTxComplete)) {
            /* New UART bytes or a completed USB transfer both unblock more UART->CDC forwarding. */
            he_bridge_forward_uart_to_cdc(bridge);
        }
    }

    /* Teardown order matters: stop callbacks and TX thread before releasing UART resources. */
    bridge->lifecycle = HeBridgeLifecycleStopping;
    if(bridge->cdc_callbacks_registered) {
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcCallbacksBegin, 0, bridge->lifecycle);
        furi_hal_cdc_set_callbacks(bridge->vcp_ch, NULL, NULL);
        bridge->cdc_callbacks_registered = false;
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcCallbacksEnd, 0, bridge->lifecycle);
    }
    bridge->cdc_connected = false;
    he_bridge_release_tx_slot(bridge);
    if(bridge->serial_handle) {
        if(bridge->serial_rx_started) {
            if(bridge->serial_rx_dma) {
                he_diag_record(
                    bridge->app, bridge->vcp_ch, HeDiagSerialRxStopBegin, bridge->uart_ch, 1);
                he_log_tag("HEBridge", "stopping dma rx uart=%u", bridge->uart_ch);
                furi_hal_serial_dma_rx_stop(bridge->serial_handle);
                he_diag_record(
                    bridge->app, bridge->vcp_ch, HeDiagSerialRxStopEnd, bridge->uart_ch, 1);
            } else {
                he_diag_record(
                    bridge->app, bridge->vcp_ch, HeDiagSerialRxStopBegin, bridge->uart_ch, 0);
                he_log_tag("HEBridge", "stopping async rx uart=%u", bridge->uart_ch);
                furi_hal_serial_async_rx_stop(bridge->serial_handle);
                he_diag_record(
                    bridge->app, bridge->vcp_ch, HeDiagSerialRxStopEnd, bridge->uart_ch, 0);
            }
            bridge->serial_rx_started = false;
        }
        he_log_tag("HEBridge", "serial deinit uart=%u", bridge->uart_ch);
        furi_hal_serial_deinit(bridge->serial_handle);
        furi_hal_serial_control_release(bridge->serial_handle);
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagSerialRelease, bridge->uart_ch, 0);
        bridge->serial_handle = NULL;
    }
    if(bridge->rx_stream) {
        furi_stream_buffer_free(bridge->rx_stream);
        bridge->rx_stream = NULL;
    }
    if(bridge->tx_sem) {
        furi_semaphore_free(bridge->tx_sem);
        bridge->tx_sem = NULL;
    }
    bridge->lifecycle = HeBridgeLifecycleStopped;
    he_log_tag("HEBridge", "worker stop vcp=%u", bridge->vcp_ch);
    he_log_thread_stack_space("worker_exit", bridge);
    return 0;

init_failed:
    he_log_tag(
        "HEBridge", "worker init failed vcp=%u status=%u", bridge->vcp_ch, bridge->init_status);
    /* Mirror the normal cleanup path so partial startup cannot leak callbacks or UART ownership. */
    bridge->lifecycle = HeBridgeLifecycleStopping;
    if(bridge->cdc_callbacks_registered) {
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcCallbacksBegin, 0, bridge->lifecycle);
        furi_hal_cdc_set_callbacks(bridge->vcp_ch, NULL, NULL);
        bridge->cdc_callbacks_registered = false;
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagCdcCallbacksEnd, 0, bridge->lifecycle);
    }
    bridge->cdc_connected = false;
    furi_event_flag_set(bridge->init_event, HE_BRIDGE_INIT_READY_FLAG);
    if(bridge->serial_handle) {
        furi_hal_serial_control_release(bridge->serial_handle);
        he_diag_record(bridge->app, bridge->vcp_ch, HeDiagSerialRelease, bridge->uart_ch, 1);
        bridge->serial_handle = NULL;
    }
    if(bridge->rx_stream) {
        furi_stream_buffer_free(bridge->rx_stream);
        bridge->rx_stream = NULL;
    }
    if(bridge->tx_sem) {
        furi_semaphore_free(bridge->tx_sem);
        bridge->tx_sem = NULL;
    }
    bridge->lifecycle = HeBridgeLifecycleStopped;
    he_log_thread_stack_space("worker_init_failed", bridge);
    return -1;
}

static bool he_bridge_start(HeBridge* bridge) {
    he_log_tag("HEBridge", "bridge start requested mode=%u vcp=%u", bridge->mode, bridge->vcp_ch);
    bridge->lifecycle = HeBridgeLifecycleStarting;
    bridge->stop_status = HeBridgeStopStatusIdle;
    bridge->init_event = furi_event_flag_alloc();
    bridge->thread = furi_thread_alloc_ex(
        "HeBridge", he_bridge_worker_stack_size(bridge), he_bridge_worker, bridge);
    he_log_tag(
        "HEBridge",
        "bridge start alloc vcp=%u init_event=%u thread=%u",
        bridge->vcp_ch,
        bridge->init_event != NULL,
        bridge->thread != NULL);
    if(!bridge->init_event || !bridge->thread) {
        bridge->init_status = HeBridgeInitStatusAllocFailed;
        if(bridge->thread) {
            furi_thread_free(bridge->thread);
            bridge->thread = NULL;
        }
        if(bridge->init_event) {
            furi_event_flag_free(bridge->init_event);
            bridge->init_event = NULL;
        }
        return false;
    }
    furi_thread_set_state_callback(bridge->thread, he_bridge_thread_state_callback);
    furi_thread_set_state_context(bridge->thread, bridge);
    furi_thread_set_priority(bridge->thread, FuriThreadPriorityHigh);
    he_log_tag(
        "HEBridge",
        "bridge start preflight vcp=%u uart_busy=%u",
        bridge->vcp_ch,
        furi_hal_serial_control_is_busy(bridge->uart_ch) ? 1U : 0U);
    he_log_tag("HEBridge", "bridge start before thread start vcp=%u", bridge->vcp_ch);
    furi_thread_start(bridge->thread);
    he_log_tag(
        "HEBridge",
        "bridge start after thread start vcp=%u state=%s",
        bridge->vcp_ch,
        he_thread_state_label(furi_thread_get_state(bridge->thread)));
    /* Startup is synchronous from the app's perspective: wait for the worker to report readiness. */
    const uint32_t init_flags = furi_event_flag_wait(
        bridge->init_event, HE_BRIDGE_INIT_READY_FLAG, FuriFlagWaitAny, HE_BRIDGE_INIT_TIMEOUT_MS);
    he_log_tag(
        "HEBridge",
        "bridge start after wait vcp=%u flags=0x%08lx state=%s",
        bridge->vcp_ch,
        (unsigned long)init_flags,
        he_thread_state_label(furi_thread_get_state(bridge->thread)));
    furi_event_flag_free(bridge->init_event);
    bridge->init_event = NULL;
    if(!(init_flags & HE_BRIDGE_INIT_READY_FLAG)) {
        bridge->init_status = HeBridgeInitStatusAllocFailed;
        he_log_tag("HEBridge", "bridge start timeout vcp=%u", bridge->vcp_ch);
        he_bridge_signal_worker(bridge, HeWorkerEvtStop);
        furi_thread_join(bridge->thread);
        furi_thread_free(bridge->thread);
        bridge->thread = NULL;
        return false;
    }
    if(bridge->init_status != HeBridgeInitStatusOk) {
        he_log_tag(
            "HEBridge",
            "bridge start failed vcp=%u status=%u",
            bridge->vcp_ch,
            bridge->init_status);
        furi_thread_join(bridge->thread);
        furi_thread_free(bridge->thread);
        bridge->thread = NULL;
        return false;
    }
    he_log_tag("HEBridge", "bridge start ok vcp=%u", bridge->vcp_ch);
    return true;
}

static bool he_bridge_wait_for_stop(HeBridge* bridge, uint32_t timeout_ms) {
    if(!bridge || !bridge->thread) {
        return true;
    }

    uint32_t waited = 0U;
    while(waited < timeout_ms) {
        if(furi_thread_get_state(bridge->thread) == FuriThreadStateStopped) {
            return true;
        }

        furi_delay_ms(HE_BRIDGE_STOP_POLL_MS);
        waited += HE_BRIDGE_STOP_POLL_MS;
    }

    return furi_thread_get_state(bridge->thread) == FuriThreadStateStopped;
}

static bool he_bridge_wait_for_tx_idle(HeBridge* bridge, uint32_t timeout_ms) {
    if(!bridge || !bridge->cdc_tx_in_flight) {
        return true;
    }

    uint32_t waited = 0U;
    while(waited < timeout_ms) {
        if(!bridge->cdc_tx_in_flight) {
            return true;
        }

        furi_delay_ms(HE_BRIDGE_STOP_POLL_MS);
        waited += HE_BRIDGE_STOP_POLL_MS;
    }

    return !bridge->cdc_tx_in_flight;
}

static bool he_bridge_stop(HeBridge* bridge) {
    if(!bridge->thread) {
        bridge->stop_status = HeBridgeStopStatusAlreadyStopped;
        return true;
    }

    if(!he_bridge_wait_for_tx_idle(bridge, HE_BRIDGE_STOP_TIMEOUT_MS)) {
        bridge->stop_status = HeBridgeStopStatusTxBusy;
        he_diag_record(
            bridge->app,
            bridge->vcp_ch,
            HeDiagBridgeStopTimeout,
            bridge->stop_status,
            bridge->lifecycle);
        he_log_tag("HEBridge", "bridge tx drain timeout vcp=%u", bridge->vcp_ch);
        return false;
    }

    bridge->lifecycle = HeBridgeLifecycleStopping;
    bridge->stop_status = HeBridgeStopStatusIdle;
    he_diag_record(
        bridge->app, bridge->vcp_ch, HeDiagBridgeStopBegin, bridge->mode, bridge->uart_ch);
    he_log_tag("HEBridge", "bridge stop requested vcp=%u", bridge->vcp_ch);
    he_bridge_signal_worker(bridge, HeWorkerEvtStop);
    if(furi_thread_get_state(bridge->thread) != FuriThreadStateStopped &&
       furi_thread_get_id(bridge->thread) == NULL) {
        bridge->stop_status = HeBridgeStopStatusSignalFailed;
        he_diag_record(
            bridge->app,
            bridge->vcp_ch,
            HeDiagBridgeStopEnd,
            bridge->stop_status,
            bridge->lifecycle);
        he_log_tag("HEBridge", "bridge stop signal failed vcp=%u", bridge->vcp_ch);
        return false;
    }
    he_log_tag("HEBridge", "waiting for worker join vcp=%u", bridge->vcp_ch);
    if(!he_bridge_wait_for_stop(bridge, HE_BRIDGE_STOP_TIMEOUT_MS)) {
        bridge->stop_status = HeBridgeStopStatusTimeout;
        he_diag_record(
            bridge->app,
            bridge->vcp_ch,
            HeDiagBridgeStopTimeout,
            bridge->stop_status,
            bridge->lifecycle);
        he_log_tag(
            "HEBridge",
            "bridge stop timeout vcp=%u state=%s",
            bridge->vcp_ch,
            he_thread_state_label(furi_thread_get_state(bridge->thread)));
        return false;
    }
    furi_thread_join(bridge->thread);
    furi_thread_free(bridge->thread);
    bridge->thread = NULL;
    bridge->stop_status = HeBridgeStopStatusOk;
    he_diag_record(
        bridge->app, bridge->vcp_ch, HeDiagBridgeStopEnd, bridge->stop_status, bridge->lifecycle);
    he_log_tag("HEBridge", "bridge stop complete vcp=%u", bridge->vcp_ch);
    return true;
}

static void he_app_note_shutdown_failure(
    HardwareExerciserApp* app,
    const HeBridge* bridge,
    HeBridgeStopStatus status) {
    app->shutdown_failed = true;
    app->shutdown_failed_vcp = bridge ? bridge->vcp_ch : 0xffU;
    app->shutdown_failed_status = status;
    app->shutdown_requested = false;
    app->exit_requested = false;
    app->ui_dirty = true;
}

static bool he_app_shutdown(HardwareExerciserApp* app) {
    he_log("normal shutdown path");
    if(!he_bridge_stop(&app->uhf_bridge)) {
        he_app_note_shutdown_failure(app, &app->uhf_bridge, app->uhf_bridge.stop_status);
        return false;
    }
    app->uhf_bridge_enabled = false;
    app->uhf_bridge_forced = false;
    he_uhf_power_off(app);

    if(!he_bridge_stop(&app->sam_bridge)) {
        he_app_note_shutdown_failure(app, &app->sam_bridge, app->sam_bridge.stop_status);
        return false;
    }

    he_log("restoring usb config");
    he_diag_record(app, 0xffU, HeDiagUsbConfigBegin, 0, 0);
    furi_hal_usb_set_config(app->usb_prev, NULL);
    he_diag_record(app, 0xffU, HeDiagUsbConfigEnd, 0, 1);
    he_log("re-enabling cli vcp");
    cli_vcp_enable(app->cli_vcp);
    he_log("usb config restored and cli enabled");
    app->shutdown_failed = false;
    return true;
}

static HardwareExerciserApp* he_app_alloc(void) {
    he_log("app alloc begin");
    HardwareExerciserApp* app = calloc(1U, sizeof(HardwareExerciserApp));
    if(!app) {
        he_log("app alloc failed");
        return NULL;
    }

    app->gui = furi_record_open(RECORD_GUI);
    app->cli_vcp = furi_record_open(RECORD_CLI_VCP);
    app->expansion = furi_record_open(RECORD_EXPANSION);
    app->event_queue = furi_message_queue_alloc(8U, sizeof(HeAppEvent));
    app->view_port = view_port_alloc();
    app->hw_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->usb_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    if(!app->event_queue || !app->view_port || !app->hw_mutex || !app->usb_mutex ||
       !he_gpio_init(&app->gpio)) {
        he_log(
            "app alloc partial failure event_queue=%u view_port=%u hw_mutex=%u usb_mutex=%u",
            app->event_queue != NULL,
            app->view_port != NULL,
            app->hw_mutex != NULL,
            app->usb_mutex != NULL);
        if(app->view_port) view_port_free(app->view_port);
        if(app->event_queue) furi_message_queue_free(app->event_queue);
        if(app->hw_mutex) furi_mutex_free(app->hw_mutex);
        if(app->usb_mutex) furi_mutex_free(app->usb_mutex);
        if(app->expansion) furi_record_close(RECORD_EXPANSION);
        furi_record_close(RECORD_CLI_VCP);
        furi_record_close(RECORD_GUI);
        free(app);
        return NULL;
    }

    if(app->expansion) {
        he_log("disabling expansion");
        expansion_disable(app->expansion);
        app->expansion_disabled = true;
    }

    view_port_draw_callback_set(app->view_port, he_view_draw_callback, app);
    view_port_input_callback_set(app->view_port, he_view_input_callback, app->event_queue);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    /* CDC0 fronts the SAM path and handles local escape requests. */
    app->sam_bridge.app = app;
    app->sam_bridge.mode = HeBridgeModeSamEscape;
    app->sam_bridge.sam_protocol = &app->sam_protocol;
    app->sam_bridge.vcp_ch = 0U;
    app->sam_bridge.uart_ch = FuriHalSerialIdLpuart;
    app->sam_bridge.usb_mutex = app->usb_mutex;

    /* CDC1 is intentionally simpler: it is a raw host-to-UHF serial bridge. */
    app->uhf_bridge.app = app;
    app->uhf_bridge.mode = HeBridgeModeUhfRaw;
    app->uhf_bridge.sam_protocol = NULL;
    app->uhf_bridge.vcp_ch = 1U;
    app->uhf_bridge.uart_ch = FuriHalSerialIdUsart;
    app->uhf_bridge.usb_mutex = app->usb_mutex;
    app->ui_dirty = true;
    he_log("app alloc complete");
    return app;
}

static void he_app_free(HardwareExerciserApp* app) {
    he_log("app free begin");
    he_uhf_power_off(app);
    he_gpio_free(&app->gpio);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_message_queue_free(app->event_queue);
    furi_mutex_free(app->hw_mutex);
    furi_mutex_free(app->usb_mutex);
    if(app->expansion_disabled && app->expansion) {
        he_log("re-enabling expansion");
        expansion_enable(app->expansion);
        app->expansion_disabled = false;
    }
    if(app->expansion) {
        furi_record_close(RECORD_EXPANSION);
    }
    furi_record_close(RECORD_CLI_VCP);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t hardware_exerciser_app(void* p) {
    UNUSED(p);

    he_log_reset();
    he_log("app entry");
    HardwareExerciserApp* app = he_app_alloc();
    if(!app) {
        he_log("app alloc returned null");
        return 255;
    }
    app->usb_prev = furi_hal_usb_get_config();
    he_log("captured previous usb config=%p", app->usb_prev);
    furi_hal_usb_unlock();
    he_log("usb unlock complete");
    cli_vcp_disable(app->cli_vcp);
    he_log("cli vcp disabled");
    /* Switch the device into dual CDC mode so both bridges are available to the host at once. */
    he_log("setting dual cdc config");
    he_diag_record(app, 0xffU, HeDiagUsbConfigBegin, 1, 0);
    const bool usb_config_ok = furi_hal_usb_set_config(&usb_cdc_dual, NULL);
    he_diag_record(app, 0xffU, HeDiagUsbConfigEnd, usb_config_ok ? 1 : 0, 0);
    if(!usb_config_ok) {
        he_log("dual cdc config failed");
        cli_vcp_enable(app->cli_vcp);
        app->startup_failed = true;
        app->ui_dirty = true;
        he_diag_flush(app);
        while(true) {
            HeAppEvent event = {0};
            if(furi_message_queue_get(app->event_queue, &event, 100U) == FuriStatusOk) {
                if(event.input.type == InputTypeLong && event.input.key == InputKeyBack) {
                    break;
                }
            }
            if(app->ui_dirty) {
                view_port_update(app->view_port);
                app->ui_dirty = false;
            }
        }
        he_app_free(app);
        return 255;
    }
    he_log("dual cdc config applied");

    const bool sam_started = he_bridge_start(&app->sam_bridge);
    bool uhf_started = false;
    if(sam_started && he_uhf_refresh_presence(app)) {
        uhf_started = he_bridge_start(&app->uhf_bridge);
        app->uhf_bridge_enabled = uhf_started;
        app->uhf_bridge_forced = false;
    }
    he_log("bridge start results sam=%u uhf=%u", sam_started, uhf_started);
    if(!sam_started || (app->uhf_presence == HxUhfModulePresencePresent && !uhf_started)) {
        /* Fall back to a status screen instead of exiting immediately so startup errors are visible. */
        const bool uhf_stopped = he_bridge_stop(&app->uhf_bridge);
        const bool sam_stopped = he_bridge_stop(&app->sam_bridge);
        app->uhf_bridge_enabled = false;
        app->uhf_bridge_forced = false;
        he_uhf_power_off(app);
        if(!uhf_stopped) {
            he_app_note_shutdown_failure(app, &app->uhf_bridge, app->uhf_bridge.stop_status);
        } else if(!sam_stopped) {
            he_app_note_shutdown_failure(app, &app->sam_bridge, app->sam_bridge.stop_status);
        }
        he_diag_record(app, 0xffU, HeDiagUsbConfigBegin, 0, 0);
        if(!app->shutdown_failed) {
            furi_hal_usb_set_config(app->usb_prev, NULL);
        }
        he_diag_record(app, 0xffU, HeDiagUsbConfigEnd, 0, 1);
        if(!app->shutdown_failed) {
            cli_vcp_enable(app->cli_vcp);
        }
        app->startup_failed = !app->shutdown_failed;
        app->ui_dirty = true;
        he_log("startup failed, restored previous usb config");
        view_port_update(app->view_port);
    }

    while(1) {
        he_diag_flush(app);
        if(app->ui_dirty) {
            view_port_update(app->view_port);
            app->ui_dirty = false;
        }
        HeAppEvent event = {0};
        if(furi_message_queue_get(app->event_queue, &event, 100U) == FuriStatusOk) {
            if(event.input.type == InputTypeLong && event.input.key == InputKeyBack) {
                if(app->shutdown_failed) {
                    he_log("retrying failed shutdown from back button");
                } else {
                    he_log("back button exit requested");
                }
                app->shutdown_requested = true;
            } else if(
                event.input.type == InputTypeShort && event.input.key == InputKeyOk &&
                !app->startup_failed && !app->shutdown_failed && !app->no5v_running) {
                if(furi_mutex_acquire(app->hw_mutex, 0U) == FuriStatusOk) {
                    app->no5v_running = true;
                    app->no5v_has_result = false;
                    he_no5v_set_phase(app, "start");
                    app->no5v_result = he_run_no5v_test(app, true);
                    app->no5v_running = false;
                    app->no5v_has_result = true;
                    snprintf(app->no5v_phase, sizeof(app->no5v_phase), "done");
                    app->ui_dirty = true;
                    furi_mutex_release(app->hw_mutex);
                }
            }
        }
        if(app->exit_requested) {
            he_log("processing requested quit");
            app->shutdown_requested = true;
        }
        if(app->shutdown_requested) {
            if(he_app_shutdown(app)) {
                break;
            }
        }
    }
    he_diag_flush(app);
    he_app_free(app);
    he_log("app exit");
    return 0;
}
