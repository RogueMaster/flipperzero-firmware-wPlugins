#include "seader_i.h"
#include "board_power_lifecycle.h"
#include "hf_release_sequence.h"
#include "hf_read_lifecycle.h"
#include "picopass_sio.h"
#include "sam_startup_ui.h"
#include "trace_log.h"
#include "ui_memory_policy.h"
#include "resource_instrumentation.h"
#include "uhf_release_sequence.h"
#include "plugin_loader.h"
#include <furi_hal_region.h>
#ifdef SEADER_USB_TEST_MODE
#ifdef SEADER_ENABLE_RESOURCE_TRANSITION_LOG
#include <furi/core/memmgr_heap.h>
#endif
#include "usb_test_bridge.h"
#include "uhf_uart.h"
#endif

#define TAG "Seader"
const char seader_label_back[] = "Back";
const char seader_label_retry[] = "Retry";
const char seader_label_saved[] = "Saved";
const char seader_label_keep_tag[] = "Keep tag in field";
const char seader_label_relocked[] = "Tag relocked";
const char seader_label_retry_relock[] = "Retry relock";
const char seader_label_no_uhf_config[] = "SAM lacks UHF config";
const char seader_label_read_failed[] = "Read failed";

#define SEADER_PLUGIN_DIR                         APP_ASSETS_PATH("plugins")
#define SEADER_HF_PLUGIN_PATH                     APP_ASSETS_PATH("plugins/plugin_hf.fal")
#define SEADER_UHF_SETTINGS_PLUGIN_PATH           APP_ASSETS_PATH("plugins/plugin_uhf_settings.fal")
#define SEADER_UHF_SCAN_PLUGIN_PATH               APP_ASSETS_PATH("plugins/plugin_uhf_scan.fal")
#define SEADER_BOARD_BRINGUP_PLUGIN_PATH          APP_ASSETS_PATH("plugins/plugin_board_bringup.fal")
// A module that PC3 had switched off, from enable to its first answer (bench-validated).
#define SEADER_UHF_ENABLE_SETTLE_MS               500U
#define SEADER_BOARD_POWER_MONITOR_INTERVAL_TICKS 5U
#define SEADER_BOARD_POWER_HANDOFF_GRACE_MS       2000U
#define SEADER_HF_CONVERSATION_TIMEOUT_MS         3000U

typedef struct {
    volatile bool done;
    volatile bool detected;
} SeaderHfPicopassDetectContext;

static void seader_hf_worker_event_callback(uint32_t event, void* context);
static void seader_hf_teardown_blocking(Seader* seader);
static bool seader_hf_has_runtime(const Seader* seader);
static void seader_hf_read_reset(Seader* seader);
static void seader_hf_read_note_progress(Seader* seader);
static void seader_hf_read_fail(Seader* seader, SeaderHfReadFailureReason reason);
static bool seader_board_auto_recover_begin(Seader* seader);
static void seader_hf_mode_reset(Seader* seader);

static const SeaderPluginSpec seader_uhf_settings_spec = {
    UHF_SETTINGS_PLUGIN_APP_ID,
    UHF_SETTINGS_PLUGIN_API_VERSION,
    SEADER_UHF_SETTINGS_PLUGIN_PATH};

static const SeaderPluginSpec seader_board_bringup_spec = {
    BOARD_BRINGUP_PLUGIN_APP_ID,
    BOARD_BRINGUP_PLUGIN_API_VERSION,
    SEADER_BOARD_BRINGUP_PLUGIN_PATH};

static const SeaderPluginSpec seader_uhf_scan_spec = {
    UHF_SCAN_PLUGIN_APP_ID,
    UHF_SCAN_PLUGIN_API_VERSION,
    SEADER_UHF_SCAN_PLUGIN_PATH};

bool seader_uhf_settings_plugin_open(Seader* seader) {
    if(seader->uhf_settings_plugin) return true;
    seader->uhf_settings_plugin =
        seader_plugin_load(&seader_uhf_settings_spec, &seader->uhf_settings_manager);
    return seader->uhf_settings_plugin != NULL;
}

void seader_uhf_settings_plugin_close(Seader* seader) {
    seader_plugin_unload(&seader->uhf_settings_manager);
    seader->uhf_settings_plugin = NULL;
}

static void seader_uhf_settings_load(Seader* seader) {
    seader->uhf_settings = (SeaderUhfSettings){
        .region = SeaderUhfRegionUs,
        .power_cdbm = 2000U,
        .scan_power_cdbm = 2000U,
        .channel = SeaderUhfChannelAuto,
    };
    if(seader_uhf_settings_plugin_open(seader)) {
        seader->uhf_settings_plugin->load(&seader->uhf_settings, furi_hal_region_get_name());
        seader_uhf_settings_plugin_close(seader);
    }
}

#ifdef SEADER_USB_TEST_MODE
_Static_assert(SeaderSceneReadUhf == 7, "USB replay expects the original UHF scene ID");
_Static_assert(SeaderSceneReadUhfResult == 8, "USB replay expects the original result scene ID");
_Static_assert(SeaderSceneReadCardSuccess == 10, "USB replay expects the original card result ID");

static void seader_usb_test_control(void* context, uint8_t command) {
    Seader* seader = context;
    if(!seader || !seader->view_dispatcher) return;
    const uint32_t events[] = {
        0U,
        SeaderCustomEventTestReadSio,
        SeaderCustomEventTestReadEpc,
        SeaderCustomEventTestReadTid,
        SeaderCustomEventTestRelock,
    };
    if(command >= 1U && command <= 4U) {
        view_dispatcher_send_custom_event(seader->view_dispatcher, events[command]);
    } else if(command == 5U) {
        uint8_t status[19] = {
            (uint8_t)scene_manager_get_current_scene(seader->scene_manager),
            (uint8_t)seader->sam_state,
            (uint8_t)seader->snmp_probe.stage,
            (uint8_t)seader->mode_runtime,
            seader_test_bridge_faulted() ? 1U : 0U,
            seader->uart ? seader->uart->ccid.slots[0].sequence : 0U,
            seader->uart ? seader->uart->ccid.slots[1].sequence : 0U,
            seader->uart ? seader->uart->ccid.scan.passes_left : 0U,
            seader->uart && seader->uart->ccid.t1_unanswered ? 1U : 0U,
            seader->sam_present ? 1U : 0U,
            (uint8_t)seader->board_status,
        };
        size_t status_len = 11U;
#ifdef SEADER_ENABLE_RESOURCE_TRANSITION_LOG
        const uint32_t free_heap = memmgr_get_free_heap();
        const uint32_t max_free_block = memmgr_heap_get_max_free_block();
        for(size_t i = 0; i < 4U; ++i) {
            status[11U + i] = (uint8_t)(free_heap >> (8U * i));
            status[15U + i] = (uint8_t)(max_free_block >> (8U * i));
        }
        status_len = sizeof(status);
#endif
        seader_test_bridge_event(2U, status, status_len);
    } else if(command == 6U) {
        view_dispatcher_send_custom_event(seader->view_dispatcher, SeaderCustomEventTestExit);
    }
}
#endif

// Firmware allocators stop on OOM. Keep these lazy so inactive scenes cost no heap.
void seader_temp_strings_ensure(Seader* seader, size_t count) {
    furi_check(seader && count <= COUNT_OF(seader->temp_strings));
    for(size_t i = 0; i < count; i++) {
        if(!seader->temp_strings[i]) seader->temp_strings[i] = furi_string_alloc();
    }
}

void seader_temp_strings_release(Seader* seader, size_t count) {
    if(!seader || count > COUNT_OF(seader->temp_strings)) return;
    for(size_t i = 0; i < count; i++) {
        if(seader->temp_strings[i]) {
            furi_string_free(seader->temp_strings[i]);
            seader->temp_strings[i] = NULL;
        }
    }
}

Submenu* seader_get_submenu(Seader* seader) {
    furi_check(seader);

    if(!seader->submenu) {
        seader->submenu = submenu_alloc();

        view_dispatcher_add_view(
            seader->view_dispatcher, SeaderViewMenu, submenu_get_view(seader->submenu));
    }

    return seader->submenu;
}

void seader_release_submenu(Seader* seader) {
    if(!seader || !seader->submenu) {
        return;
    }

    view_dispatcher_remove_view(seader->view_dispatcher, SeaderViewMenu);
    submenu_free(seader->submenu);
    seader->submenu = NULL;
}

void seader_release_inactive_lazy_views(Seader* seader) {
    if(!seader) {
        return;
    }

    seader_release_submenu(seader);

    if(seader->text_input) {
        view_dispatcher_remove_view(seader->view_dispatcher, SeaderViewTextInput);
        text_input_free(seader->text_input);
        seader->text_input = NULL;
    }

    if(seader->text_box) {
        view_dispatcher_remove_view(seader->view_dispatcher, SeaderViewTextBox);
        text_box_free(seader->text_box);
        seader->text_box = NULL;
    }

    if(seader->text_box_store) {
        furi_string_free(seader->text_box_store);
        seader->text_box_store = NULL;
    }

    if(seader->widget) {
        view_dispatcher_remove_view(seader->view_dispatcher, SeaderViewWidget);
        widget_free(seader->widget);
        seader->widget = NULL;
    }
}

TextInput* seader_get_text_input(Seader* seader) {
    furi_check(seader);

    if(!seader->text_input) {
        seader->text_input = text_input_alloc();

        view_dispatcher_add_view(
            seader->view_dispatcher, SeaderViewTextInput, text_input_get_view(seader->text_input));
    }

    return seader->text_input;
}

TextBox* seader_get_text_box(Seader* seader) {
    furi_check(seader);

    if(!seader->text_box) {
        seader->text_box = text_box_alloc();

        view_dispatcher_add_view(
            seader->view_dispatcher, SeaderViewTextBox, text_box_get_view(seader->text_box));
    }

    return seader->text_box;
}

Widget* seader_get_widget(Seader* seader) {
    furi_check(seader);

    if(!seader->widget) {
        seader->widget = widget_alloc();

        view_dispatcher_add_view(
            seader->view_dispatcher, SeaderViewWidget, widget_get_view(seader->widget));
    }

    return seader->widget;
}

static void seader_board_runtime_clear_loss_pending(Seader* seader) {
    if(!seader) {
        return;
    }

    seader->board_power_loss_pending = false;
    seader->board_power_loss_started_at = 0U;
}

static void seader_board_prepare_missing_state(Seader* seader, SeaderBoardStatus status) {
    if(!seader) {
        return;
    }

    seader->board_status = status;
    seader->sam_present = false;
    seader->uhf_probe_status = SeaderUhfProbeStatusHidden;
    seader_uhf_status_label_format(
        seader->uhf_probe_status,
        false,
        false,
        false,
        false,
        seader->uhf_status_label,
        sizeof(seader->uhf_status_label));
    seader_sam_key_label_format(
        false,
        SeaderSamKeyProbeStatusUnknown,
        NULL,
        0U,
        false,
        false,
        seader->sam_key_label,
        sizeof(seader->sam_key_label));
}

static bool seader_board_auto_recover_begin(Seader* seader) {
    if(!seader) {
        return false;
    }

    if(!seader->sam_present || seader->board_auto_recover_pending) {
        return false;
    }

    const bool resume_read = seader_hf_has_runtime(seader);
    seader->board_auto_recover_pending = true;
    seader->board_auto_recover_resume_read = resume_read;
    seader->board_auto_recover_read_type =
        resume_read ? seader_hf_mode_get_selected_read_type(seader) : SeaderCredentialTypeNone;

    SEADER_LOG_I(
        TAG, "Begin board auto recovery resume_read=%d", seader->board_auto_recover_resume_read);
    seader_board_runtime_clear_loss_pending(seader);
    seader_show_loading_popup(seader, true);

    if(seader->board_auto_recover_resume_read) {
        return seader_hf_request_teardown(seader, SeaderHfTeardownActionAutoRecover);
    }

    seader->board_status = SeaderBoardStatusRetryRequested;
    scene_manager_next_scene(seader->scene_manager, SeaderSceneStart);
    return true;
}

static void seader_hf_mode_reset(Seader* seader) {
    if(!seader) {
        return;
    }

    seader->hf_mode_ctx.selected_read_type = SeaderCredentialTypeNone;
    memset(
        seader->hf_mode_ctx.detected_card_types,
        0,
        sizeof(seader->hf_mode_ctx.detected_card_types));
    seader->hf_mode_ctx.detected_card_type_count = 0U;
    seader->hf_mode_active = false;
}

static bool seader_board_handle_runtime_power_lost(Seader* seader) {
    if(!seader) {
        return false;
    }

    SEADER_LOG_W(TAG, "Runtime board power lost");
    seader_board_runtime_clear_loss_pending(seader);
    seader->board_power_enabled = false;
    seader_show_loading_popup(seader, false);
    seader_board_prepare_missing_state(seader, SeaderBoardStatusPowerLost);
    seader_hf_read_fail(seader, SeaderHfReadFailureReasonBoardMissing);
    seader_sam_force_idle_for_recovery(seader);

    if(seader_hf_has_runtime(seader)) {
        return seader_hf_request_teardown(seader, SeaderHfTeardownActionBoardMissing);
    }

    if(seader->worker) {
        SeaderWorkerState worker_state = seader_worker_get_state(seader->worker);
        if(worker_state != SeaderWorkerStateReady && worker_state != SeaderWorkerStateNone &&
           worker_state != SeaderWorkerStateBroken) {
            seader_worker_stop(seader->worker);
        }
    }

    return scene_manager_search_and_switch_to_another_scene(
        seader->scene_manager, SeaderSceneSamMissing);
}

static void seader_hf_read_reset(Seader* seader) {
    if(!seader) {
        return;
    }

    seader->hf_read_state = SeaderHfReadStateIdle;
    seader->hf_read_failure_reason = SeaderHfReadFailureReasonNone;
    seader->hf_read_last_progress_tick = 0U;
}

static void seader_hf_read_note_progress(Seader* seader) {
    if(!seader) {
        return;
    }

    seader->hf_read_last_progress_tick = furi_get_tick();
}

static void seader_hf_read_fail(Seader* seader, SeaderHfReadFailureReason reason) {
    if(!seader) {
        return;
    }

    seader->hf_read_state = SeaderHfReadStateTerminalFail;
    seader->hf_read_failure_reason = reason;
    strlcpy(
        seader->read_error,
        seader_hf_read_failure_reason_text(reason),
        sizeof(seader->read_error));
}

static uint16_t seader_board_vbus_mv_from_volts(float vbus_voltage) {
    if(vbus_voltage <= 0.0f) {
        return 0U;
    }

    const float scaled_mv = (vbus_voltage * 1000.0f) + 0.5f;
    if(scaled_mv >= 65535.0f) {
        return UINT16_MAX;
    }

    return (uint16_t)scaled_mv;
}

static void seader_board_runtime_monitor_tick(Seader* seader) {
    // A board that makes its own supply from 3.3 V has no 5 V to lose.
    if(!seader || !seader->power || !seader->board_power_enabled ||
       seader->board.rail == SeaderBoardRailBoard ||
       seader->board_status == SeaderBoardStatusPowerLost) {
        return;
    }

    seader->board_power_monitor_tick_divider++;
    if(seader->board_power_monitor_tick_divider < SEADER_BOARD_POWER_MONITOR_INTERVAL_TICKS) {
        return;
    }
    seader->board_power_monitor_tick_divider = 0U;

    PowerInfo info;
    power_get_info(seader->power, &info);
    const uint16_t vbus_mv = seader_board_vbus_mv_from_volts(info.voltage_vbus);

    const bool otg_requested = power_is_otg_enabled(seader->power);
    const uint32_t now = furi_get_tick();
    const uint32_t elapsed =
        seader->board_power_loss_pending ? (now - seader->board_power_loss_started_at) : 0U;
    // The boost fault bit clears when read and is the power service's to read: on a fault
    // the service drops the 5 V request, which shows below as a lost rail.
    const bool otg_fault = false;

    const SeaderBoardRuntimePowerState runtime_state = seader_board_runtime_power_state(
        otg_requested,
        info.is_otg_enabled,
        vbus_mv,
        otg_fault,
        seader->board_power_loss_pending,
        elapsed,
        SEADER_BOARD_POWER_HANDOFF_GRACE_MS);
    const SeaderBoardRuntimeEventAction runtime_action = seader_board_runtime_event_action(
        runtime_state, seader->sam_present, seader->board_auto_recover_pending);

    if(runtime_state == SeaderBoardRuntimePowerStateHealthy) {
        seader_board_runtime_clear_loss_pending(seader);
        return;
    }

    if(runtime_state == SeaderBoardRuntimePowerStateGracePending) {
        if(!seader->board_power_loss_pending) {
            seader->board_power_loss_pending = true;
            seader->board_power_loss_started_at = now;
            SEADER_LOG_I(TAG, "Waiting for OTG handoff");
        }
    }

    if(runtime_action == SeaderBoardRuntimeEventActionWait ||
       runtime_action == SeaderBoardRuntimeEventActionNone) {
        return;
    }

    if(runtime_action == SeaderBoardRuntimeEventActionAutoRecover && seader->view_dispatcher) {
        view_dispatcher_send_custom_event(
            seader->view_dispatcher, SeaderCustomEventBoardAutoRecover);
        return;
    }

    if(runtime_action == SeaderBoardRuntimeEventActionBoardPowerLost && seader->view_dispatcher) {
        view_dispatcher_send_custom_event(
            seader->view_dispatcher, SeaderCustomEventBoardPowerLost);
    }
}

static void seader_board_set_sam_lines(void* context, bool attached) {
    Seader* seader = context;
    if(seader->uart) seader_uart_set_sam_lines(seader->uart, attached);
}

#ifdef SEADER_ENABLE_TRACE_LOG
static void seader_board_bringup_note(
    void* context,
    SeaderBoardBringupStep step,
    uint16_t detail,
    const SeaderBoardPowerSample* sample) {
    UNUSED(context);
    seader_trace(
        "Board",
        "step=%u detail=%u charger=%u usb=%u boost=%u req=%u vbus=%umV",
        step,
        detail,
        sample->valid,
        sample->external,
        sample->boosting,
        sample->requested,
        sample->vbus_mv);
}
#endif

/* PC3 reaches the UHF module's enable pin on a carrier board and nothing on the others. It
   is driven low only where bring-up found that it is not strapped to 3.3 V. */
static void seader_board_drive_enable(Seader* seader, bool high) {
    if(!high && !seader->board.enable_low_allowed) {
        furi_hal_gpio_init(&gpio_ext_pc3, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    } else {
        furi_hal_gpio_write(&gpio_ext_pc3, high);
        furi_hal_gpio_init(&gpio_ext_pc3, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);
    }
    seader->uhf_enable_high = high;
}

static bool seader_board_is_replayed(void) {
#ifdef SEADER_USB_TEST_MODE
    return seader_test_bridge_replay_mode();
#else
    return false;
#endif
}

static void seader_board_uhf_enable(Seader* seader) {
    if(seader->uhf_enable_high || seader_board_is_replayed()) return;
    seader_board_drive_enable(seader, true);
    if(seader->board.enable_low_allowed &&
       seader->uhf_enable_controls != SeaderUhfEnableNotControlled)
        furi_delay_ms(SEADER_UHF_ENABLE_SETTLE_MS);
}

void seader_board_uhf_idle(Seader* seader) {
    if(seader_board_is_replayed()) return;
    seader_board_drive_enable(seader, false);
}

void seader_start_popup_set_stage(Seader* seader, SeaderStartupStage stage) {
    if(!seader || !seader->popup) {
        return;
    }

    Popup* popup = seader->popup;
    seader->startup_stage = stage;
    popup_set_header(popup, seader_startup_stage_header(stage), 64, 18, AlignCenter, AlignTop);

    const char* text = seader_startup_stage_text(stage);
    popup_set_text(popup, text, 64, 36, AlignCenter, AlignTop);
}

static void seader_board_prepare_external_bus(Seader* seader) {
    if(!seader || !seader->expansion || seader->expansion_disabled) {
        return;
    }

    expansion_disable(seader->expansion);
    seader->expansion_disabled = true;
}

static void seader_board_restore_external_bus(Seader* seader) {
    if(!seader || !seader->expansion || !seader->expansion_disabled) {
        return;
    }

    expansion_enable(seader->expansion);
    seader->expansion_disabled = false;
}

/* Powers and classifies the board with the bring-up plugin, which is loaded for this call
   only. With `recover` the 5 V rail is taken away first where the app holds it up. Runs at
   app start, and on the worker thread for a retry. */
static bool seader_board_bringup(Seader* seader, bool recover) {
    if(seader_board_is_replayed()) return true;

    seader_board_prepare_external_bus(seader);
    seader->board_power_enabled = false;
    seader->uhf_probed = false;
    PluginManager* manager = NULL;
    const PluginBoardBringup* plugin = seader_plugin_load(&seader_board_bringup_spec, &manager);
    bool ready = false;
    if(plugin) {
        const SeaderBoardBringupHost host = {
            .power = seader->power,
            .set_sam_lines = seader_board_set_sam_lines,
#ifdef SEADER_USB_TEST_MODE
            // the test bridge owns the UART once it is open and cannot float the lines
            .sam_lines_locked = seader->uart != NULL,
#endif
#ifdef SEADER_ENABLE_TRACE_LOG
            .note = seader_board_bringup_note,
#endif
            .context = seader,
        };
        ready = plugin->run(&host, recover, &seader->board);
    } else {
        SEADER_LOG_E(TAG, "Board bring-up plugin unavailable");
        seader->board.status = SeaderBoardStatusFaultPreEnable;
    }
    seader_plugin_unload(&manager);

    seader->uhf_enable_high = false;
    // A run that could not read the straps does not erase what an earlier one found.
    if(seader->board.board_class != SeaderBoardClassNone ||
       seader->board_class == SeaderBoardClassUnknown)
        seader->board_class = (SeaderBoardClass)seader->board.board_class;
    seader->board_status = (SeaderBoardStatus)seader->board.status;
    seader->board_power_enabled = ready;
    SEADER_LOG_I(
        TAG,
        "Board class=%u rail=%u status=%u ready=%d",
        seader->board_class,
        seader->board.rail,
        seader->board_status,
        ready);
    return ready;
}

static void seader_board_power_off(Seader* seader) {
    if(!seader) {
        return;
    }

    seader_board_drive_enable(seader, false);
    if(seader->power && seader->board.owns_5v) {
        power_enable_otg(seader->power, false);
    }
    seader->board.owns_5v = false;
    seader->board_power_enabled = false;
}

bool seader_board_prepare_sam_check(Seader* seader) {
    furi_assert(seader);
    bool ready = true;
    if(seader->board_recover_pending) {
        seader->board_recover_pending = false;
        ready = seader_board_bringup(seader, true);
    }
    if(ready) {
        if(seader->uart) seader->uart->ccid.bridge_seen = false;
        uint32_t now = furi_get_tick();
        seader->sam_check_tick = now ? now : 1U;
    }
    return ready;
}

bool seader_board_has_uhf(const Seader* seader) {
    return seader->uhf_probed && seader->uhf_present &&
           seader_plugin_settings_is_enabled(&seader->plugin_settings, SeaderPluginUhf);
}

void seader_board_probe_uhf(Seader* seader) {
    furi_assert(seader);
    // Another feature holds its plugin: the module cannot be asked now, so ask later.
    if(seader->uhf_probed || seader->mode_runtime != SeaderModeRuntimeNone ||
       seader->hf_plugin_manager || seader->uhf_scan_plugin_manager || seader->loclass.manager ||
       seader->reader)
        return;
    seader->uhf_probed = true;
    seader->uhf_present = false;
    if(!seader_board_class_supports_uhf(seader->board_class) ||
       (!seader->board_power_enabled && !seader_board_is_replayed()))
        return;

    seader->uhf_present = seader_uhf_session_begin(seader);
    seader_uhf_session_end(seader);
    if(!seader->board.enable_low_allowed) {
        seader->uhf_enable_controls = SeaderUhfEnableNotControlled;
    } else if(seader->uhf_present && seader->uhf_enable_controls == SeaderUhfEnableUnknown) {
        // Learned once, and only with a module to ask: PC3 is low again, so a module that
        // still answers is enabled some other way.
        seader->uhf_enable_hold = true;
        const bool answers = seader_uhf_session_begin(seader);
        seader->uhf_enable_hold = false;
        seader_uhf_session_end(seader);
        seader->uhf_enable_controls = answers ? SeaderUhfEnableNotControlled :
                                                SeaderUhfEnableControlled;
    }
    seader_board_uhf_idle(seader);
}

/* RF-off was not confirmed. Where PC3 is known to switch the module, that turns it off and
   the SAM keeps its supply; on any other board the rail is the only switch there is.
   Returns whether the rail was taken away. */
static bool seader_board_cut_uhf(Seader* seader) {
    if(seader->uhf_enable_controls == SeaderUhfEnableControlled) {
        seader_board_drive_enable(seader, false);
        return false;
    }
    seader_board_power_off(seader);
    return true;
}

static NfcCommand seader_hf_picopass_detect_callback(PicopassPollerEvent event, void* context) {
    SeaderHfPicopassDetectContext* detect_context = context;

    if(event.type == PicopassPollerEventTypeCardDetected ||
       event.type == PicopassPollerEventTypeSuccess) {
        detect_context->detected = true;
        detect_context->done = true;
        return NfcCommandStop;
    } else if(event.type == PicopassPollerEventTypeFail) {
        detect_context->done = true;
        return NfcCommandStop;
    }

    return NfcCommandContinue;
}

static void seader_hf_plugin_notify_event(void* host_ctx, uint32_t event) {
    Seader* seader = host_ctx;
    if(!seader || !seader->view_dispatcher) {
        SEADER_LOG_W(TAG, "Drop HF plugin event %lu without dispatcher", event);
        return;
    }
    view_dispatcher_send_custom_event(seader->view_dispatcher, event);
}

static void seader_hf_plugin_notify_worker_exit(void* host_ctx) {
    seader_hf_plugin_notify_event(host_ctx, SeaderCustomEventWorkerExit);
}

static bool seader_hf_plugin_begin_card_session(
    void* host_ctx,
    uint8_t sak,
    const uint8_t* uid,
    uint8_t uid_len,
    const uint8_t* ats,
    uint8_t ats_len) {
    Seader* seader = host_ctx;
    if(!seader || !seader->worker || !seader->credential || !uid || uid_len == 0U) {
        SEADER_LOG_E(
            TAG,
            "Drop HF card session invalid state seader=%p worker=%p cred=%p uid=%p uid_len=%u",
            (void*)seader,
            seader ? (void*)seader->worker : NULL,
            seader ? (void*)seader->credential : NULL,
            (const void*)uid,
            uid_len);
        return false;
    }

    const SeaderHfCardSessionDecision decision =
        seader_hf_read_on_card_detect(seader->hf_read_state, seader_sam_can_accept_card(seader));
    if(decision != SeaderHfCardSessionDecisionStartConversation) {
        seader_hf_read_fail(
            seader,
            seader_sam_can_accept_card(seader) ? SeaderHfReadFailureReasonInternalState :
                                                 SeaderHfReadFailureReasonSamBusy);
        seader_sam_force_idle_for_recovery(seader);
        if(seader->worker) {
            seader->worker->stage = SeaderPollerEventTypeFail;
        }
        return false;
    }

    if(seader_worker_card_detect(seader, sak, NULL, uid, uid_len, (uint8_t*)ats, ats_len) !=
       NfcCommandContinue) {
        seader_hf_read_fail(seader, SeaderHfReadFailureReasonInternalState);
        seader_sam_force_idle_for_recovery(seader);
        if(seader->worker) {
            seader->worker->stage = SeaderPollerEventTypeFail;
        }
        return false;
    }

    seader->hf_read_state = SeaderHfReadStateConversationStarting;
    seader_hf_read_note_progress(seader);
    seader_hf_plugin_notify_event(host_ctx, SeaderCustomEventPollerDetect);
    return true;
}

static void seader_hf_plugin_send_nfc_rx(void* host_ctx, uint8_t* buffer, size_t len) {
    Seader* seader = host_ctx;
    seader_send_nfc_rx(seader, buffer, len);
}

static void seader_hf_plugin_send_nfc_rx_status(
    void* host_ctx,
    uint8_t* buffer,
    size_t len,
    SeaderHfBridgeRfStatus status) {
    Seader* seader = host_ctx;
    seader_send_nfc_rx_status(seader, buffer, len, status);
}

static void seader_hf_plugin_run_conversation(void* host_ctx) {
    Seader* seader = host_ctx;
    if(!seader || !seader->worker) {
        SEADER_LOG_W(TAG, "Skip HF conversation without worker");
        return;
    }
    SEADER_LOG_D(TAG, "HF plugin run conversation stage=%d", seader->worker->stage);
    seader_worker_run_hf_conversation(seader);
}

static void seader_hf_plugin_set_stage(void* host_ctx, PluginHfStage stage) {
    Seader* seader = host_ctx;
    if(seader->worker) {
        switch(stage) {
        case PluginHfStageCardDetect:
            seader->worker->stage = SeaderPollerEventTypeCardDetect;
            break;
        case PluginHfStageConversation:
            seader->worker->stage = SeaderPollerEventTypeConversation;
            break;
        case PluginHfStageComplete:
            seader->worker->stage = SeaderPollerEventTypeComplete;
            break;
        case PluginHfStageSuccess:
            seader->worker->stage = SeaderPollerEventTypeSuccess;
            break;
        case PluginHfStageFail:
        default:
            seader->worker->stage = SeaderPollerEventTypeFail;
            break;
        }
    }
}

static PluginHfStage seader_hf_plugin_get_stage(void* host_ctx) {
    Seader* seader = host_ctx;
    if(!seader->worker) {
        return PluginHfStageFail;
    }

    switch(seader->worker->stage) {
    case SeaderPollerEventTypeCardDetect:
        return PluginHfStageCardDetect;
    case SeaderPollerEventTypeConversation:
        return PluginHfStageConversation;
    case SeaderPollerEventTypeComplete:
        return PluginHfStageComplete;
    case SeaderPollerEventTypeSuccess:
        return PluginHfStageSuccess;
    case SeaderPollerEventTypeFail:
    default:
        return PluginHfStageFail;
    }
}

static void seader_hf_plugin_set_credential_type(void* host_ctx, SeaderCredentialType type) {
    Seader* seader = host_ctx;
    seader->credential->type = type;
    seader->credential->sio_len = 0U;
    seader->credential->sio_start_block = 0U;
    seader->credential->isDesfireEV2 = false;
}

static SeaderCredentialType seader_hf_plugin_get_credential_type(void* host_ctx) {
    Seader* seader = host_ctx;
    return seader->credential->type;
}

static bool seader_hf_plugin_get_desfire_ev2(void* host_ctx) {
    Seader* seader = host_ctx;
    return seader->credential->isDesfireEV2;
}

static void seader_hf_plugin_set_desfire_ev2(void* host_ctx, bool is_desfire_ev2) {
    Seader* seader = host_ctx;
    seader->credential->isDesfireEV2 = is_desfire_ev2;
}

static void seader_hf_plugin_append_picopass_sio(
    void* host_ctx,
    uint8_t block_num,
    const uint8_t* data,
    size_t len) {
    Seader* seader = host_ctx;
    SeaderCredential* credential = seader->credential;

    if(!data || len == 0U || credential->type != SeaderCredentialTypePicopass) {
        return;
    }

    size_t sio_len = credential->sio_len;
    if(seader_picopass_sio_append(
           credential->sio,
           sizeof(credential->sio),
           &sio_len,
           &credential->sio_start_block,
           block_num,
           data,
           len)) {
        credential->sio_len = (uint8_t)sio_len;
    }
}

static void seader_hf_plugin_set_14a_sio(void* host_ctx, const uint8_t* data, size_t len) {
    Seader* seader = host_ctx;
    SeaderCredential* credential = seader->credential;

    if(!data || credential->type != SeaderCredentialType14A) {
        return;
    }

    const size_t copy_len = MIN(len, sizeof(credential->sio));
    memcpy(credential->sio, data, copy_len);
    credential->sio_len = copy_len;
}

static Nfc* seader_hf_plugin_get_nfc(void* host_ctx) {
    Seader* seader = host_ctx;
    return seader ? seader->nfc : NULL;
}

static NfcDevice* seader_hf_plugin_get_nfc_device(void* host_ctx) {
    Seader* seader = host_ctx;
    return seader ? seader->nfc_device : NULL;
}

static bool seader_hf_plugin_picopass_detect(void* host_ctx) {
    Seader* seader = host_ctx;
    bool detected = false;
    PicopassPoller* poller = picopass_poller_alloc(seader->nfc);
    SeaderHfPicopassDetectContext detect_context = {0};

    if(!poller) {
        SEADER_LOG_W(TAG, "Failed to allocate Picopass detect poller");
        return false;
    }

    picopass_poller_start(poller, seader_hf_picopass_detect_callback, &detect_context);
    for(uint8_t i = 0; i < 10 && !detect_context.done; i++) {
        furi_delay_ms(10);
    }

    picopass_poller_stop(poller);
    detected = detect_context.detected;
    picopass_poller_free(poller);

    return detected;
}

static bool seader_hf_plugin_picopass_start(
    void* host_ctx,
    PicopassPollerCallback callback,
    void* callback_ctx) {
    Seader* seader = host_ctx;

    if(seader->picopass_poller) {
        picopass_poller_stop(seader->picopass_poller);
        picopass_poller_free(seader->picopass_poller);
        seader->picopass_poller = NULL;
    }

    seader->picopass_poller = picopass_poller_alloc(seader->nfc);
    if(!seader->picopass_poller) {
        return false;
    }

    picopass_poller_start(seader->picopass_poller, callback, callback_ctx);
    return true;
}

static void seader_hf_plugin_picopass_stop(void* host_ctx) {
    Seader* seader = host_ctx;

    if(seader->picopass_poller) {
        picopass_poller_stop(seader->picopass_poller);
        picopass_poller_free(seader->picopass_poller);
        seader->picopass_poller = NULL;
    }
}

static uint8_t* seader_hf_plugin_picopass_get_csn(void* host_ctx) {
    Seader* seader = host_ctx;
    if(!seader->picopass_poller) {
        return NULL;
    }

    return picopass_poller_get_csn(seader->picopass_poller);
}

static bool seader_hf_plugin_picopass_transmit(
    void* host_ctx,
    BitBuffer* tx_buffer,
    BitBuffer* rx_buffer,
    uint32_t fwt_fc,
    SeaderHfBridgeRfStatus* status) {
    Seader* seader = host_ctx;
    if(!seader->picopass_poller || !tx_buffer || !rx_buffer) {
        if(status) {
            *status = SeaderHfBridgeRfStatusProtocol;
        }
        return false;
    }

    bool success = false;
    seader_trace_hex(
        TAG, "Picopass TX", bit_buffer_get_data(tx_buffer), bit_buffer_get_size_bytes(tx_buffer));
    PicopassError error =
        picopass_poller_send_frame(seader->picopass_poller, tx_buffer, rx_buffer, fwt_fc);
    if(status) {
        switch(error) {
        case PicopassErrorNone:
            *status = SeaderHfBridgeRfStatusSuccess;
            break;
        case PicopassErrorTimeout:
            *status = SeaderHfBridgeRfStatusTimeout;
            break;
        case PicopassErrorIncorrectCrc:
            *status = SeaderHfBridgeRfStatusCrc;
            break;
        case PicopassErrorProtocol:
        default:
            *status = SeaderHfBridgeRfStatusProtocol;
            break;
        }
    }
    if(error == PicopassErrorIncorrectCrc) {
        error = PicopassErrorNone;
    }

    if(error == PicopassErrorNone) {
        seader_trace_hex(
            TAG,
            "Picopass RX",
            bit_buffer_get_data(rx_buffer),
            bit_buffer_get_size_bytes(rx_buffer));
        success = true;
    } else {
        seader_trace(TAG, "Picopass status=%u", error);
    }

    return success;
}

static void seader_hf_plugin_set_read_error(void* host_ctx, const char* text) {
    Seader* seader = host_ctx;
    if(!text) {
        seader->read_error[0] = '\0';
        return;
    }
    strlcpy(seader->read_error, text, sizeof(seader->read_error));
}

static const PluginHfHostApi seader_hf_plugin_host_api = {
    .notify_worker_exit = seader_hf_plugin_notify_worker_exit,
    .begin_card_session = seader_hf_plugin_begin_card_session,
    .send_nfc_rx = seader_hf_plugin_send_nfc_rx,
    .send_nfc_rx_status = seader_hf_plugin_send_nfc_rx_status,
    .run_conversation = seader_hf_plugin_run_conversation,
    .set_stage = seader_hf_plugin_set_stage,
    .get_stage = seader_hf_plugin_get_stage,
    .set_credential_type = seader_hf_plugin_set_credential_type,
    .get_credential_type = seader_hf_plugin_get_credential_type,
    .get_desfire_ev2 = seader_hf_plugin_get_desfire_ev2,
    .set_desfire_ev2 = seader_hf_plugin_set_desfire_ev2,
    .append_picopass_sio = seader_hf_plugin_append_picopass_sio,
    .set_14a_sio = seader_hf_plugin_set_14a_sio,
    .get_nfc = seader_hf_plugin_get_nfc,
    .get_nfc_device = seader_hf_plugin_get_nfc_device,
    .picopass_detect = seader_hf_plugin_picopass_detect,
    .picopass_start = seader_hf_plugin_picopass_start,
    .picopass_stop = seader_hf_plugin_picopass_stop,
    .picopass_get_csn = seader_hf_plugin_picopass_get_csn,
    .picopass_transmit = seader_hf_plugin_picopass_transmit,
    .set_read_error = seader_hf_plugin_set_read_error,
};

static void seader_hf_worker_event_callback(uint32_t event, void* context) {
    Seader* seader = context;
    if(!seader || !seader->view_dispatcher) {
        return;
    }

    view_dispatcher_send_custom_event(seader->view_dispatcher, event);
}

static bool seader_hf_host_nfc_acquire(Seader* seader) {
    if(!seader) {
        return false;
    }

    if(seader->nfc && seader->nfc_device) {
        return true;
    }

    if(seader->nfc || seader->nfc_device) {
        SEADER_LOG_W(
            TAG,
            "Normalize partial host NFC state nfc=%p device=%p",
            (void*)seader->nfc,
            (void*)seader->nfc_device);
        if(seader->nfc_device) {
            nfc_device_free(seader->nfc_device);
            seader->nfc_device = NULL;
        }
        if(seader->nfc) {
            nfc_free(seader->nfc);
            seader->nfc = NULL;
        }
    }

    seader->nfc = nfc_alloc();
    seader->nfc_device = seader->nfc ? nfc_device_alloc() : NULL;
    if(!seader->nfc || !seader->nfc_device) {
        SEADER_LOG_E(
            TAG,
            "Failed to allocate host NFC objects nfc=%p device=%p",
            (void*)seader->nfc,
            (void*)seader->nfc_device);
        if(seader->nfc_device) {
            nfc_device_free(seader->nfc_device);
            seader->nfc_device = NULL;
        }
        if(seader->nfc) {
            nfc_free(seader->nfc);
            seader->nfc = NULL;
        }
        return false;
    }

    nfc_device_set_loading_callback(seader->nfc_device, seader_nfc_loading_callback, seader);
    return true;
}

static void seader_hf_host_nfc_release(void* context) {
    Seader* seader = context;
    if(!seader) {
        return;
    }

    if(seader->nfc_device) {
        nfc_device_free(seader->nfc_device);
        seader->nfc_device = NULL;
    }

    if(seader->nfc) {
        nfc_free(seader->nfc);
        seader->nfc = NULL;
    }
}

static void seader_hf_session_force_unloaded(Seader* seader) {
    if(!seader) {
        return;
    }

    seader->hf_plugin_ctx = NULL;
    seader->plugin_hf = NULL;
    seader->hf_plugin_manager = NULL;
    seader->poller = NULL;
    seader->picopass_poller = NULL;
    seader_runtime_finalize_hf_release(&seader->hf_session_state, &seader->mode_runtime);
}

static void seader_hf_release_plugin_stop(void* context) {
    Seader* seader = context;
    if(seader && seader->plugin_hf && seader->hf_plugin_ctx) {
        seader->plugin_hf->stop(seader->hf_plugin_ctx);
    }
}

static void seader_hf_release_host_poller(void* context) {
    Seader* seader = context;
    if(seader && seader->poller) {
        SEADER_LOG_I(TAG, "Stopping host NFC poller");
        nfc_poller_stop(seader->poller);
        nfc_poller_free(seader->poller);
        seader->poller = NULL;
    }
}

static void seader_hf_release_host_picopass(void* context) {
    Seader* seader = context;
    if(seader && seader->picopass_poller) {
        SEADER_LOG_I(TAG, "Stopping host Picopass poller");
        picopass_poller_stop(seader->picopass_poller);
        picopass_poller_free(seader->picopass_poller);
        seader->picopass_poller = NULL;
    }
    if(seader) {
    }
}

static void seader_hf_release_plugin_free(void* context) {
    Seader* seader = context;
    if(seader && seader->plugin_hf && seader->hf_plugin_ctx) {
        seader->plugin_hf->free(seader->hf_plugin_ctx);
    }
    if(seader) {
        seader->hf_plugin_ctx = NULL;
        seader->plugin_hf = NULL;
    }
}

static void seader_hf_release_plugin_manager(void* context) {
    Seader* seader = context;
    if(seader && seader->hf_plugin_manager) {
        SEADER_LOG_I(TAG, "Unloading HF plugin");
        plugin_manager_free(seader->hf_plugin_manager);
        seader->hf_plugin_manager = NULL;
    }
}

static void seader_hf_release_worker_reset(void* context) {
    Seader* seader = context;
    if(seader && seader->worker) {
        seader_worker_reset_poller_session(seader->worker);
    }
}

#ifdef SEADER_TEST_WATCHDOG
#include <stm32wbxx_ll_iwdg.h>

/* Hardware test builds only. If the Flipper locks up (interrupt storm, a thread spinning)
   the low-priority timer thread stops running, the watchdog is no longer fed and the
   Flipper reboots by itself after about 30 s, instead of needing Left+Back.
   The watchdog cannot be stopped once started: the Flipper also reboots about 30 s after
   the app exits. Never define this in a release build. */
static FuriTimer* seader_test_watchdog_timer = NULL;

static void seader_test_watchdog_feed(void* context) {
    UNUSED(context);
    /* Log before feeding, on purpose: one lock-up seen on hardware left the timer thread
       running while everything that logs was blocked. If the log call cannot return, the
       watchdog is not fed either. */
    FURI_LOG_I("SeaderWd", ".");
    LL_IWDG_ReloadCounter(IWDG);
}

static void seader_test_watchdog_start(void) {
    LL_IWDG_Enable(IWDG);
    LL_IWDG_EnableWriteAccess(IWDG);
    LL_IWDG_SetPrescaler(IWDG, LL_IWDG_PRESCALER_256);
    LL_IWDG_SetReloadCounter(IWDG, 0x0FFFU);
    while(!LL_IWDG_IsReady(IWDG)) {
    }
    LL_IWDG_ReloadCounter(IWDG);
    seader_test_watchdog_timer =
        furi_timer_alloc(seader_test_watchdog_feed, FuriTimerTypePeriodic, NULL);
    furi_timer_start(seader_test_watchdog_timer, furi_ms_to_ticks(1000));
    FURI_LOG_W(TAG, "TEST WATCHDOG ON: Flipper reboots 30 s after a lockup or app exit");
}
#endif

bool seader_custom_event_callback(void* context, uint32_t event) {
    furi_assert(context);
    Seader* seader = context;
#ifdef SEADER_USB_TEST_MODE
    if(event == SeaderCustomEventTestExit) {
        if(scene_manager_get_current_scene(seader->scene_manager) == SeaderSceneReadUhf)
            return true;
        scene_manager_stop(seader->scene_manager);
        view_dispatcher_stop(seader->view_dispatcher);
        return true;
    }
    if(event >= SeaderCustomEventTestReadSio && event <= SeaderCustomEventTestRelock) {
        const uint32_t current = scene_manager_get_current_scene(seader->scene_manager);
        const uint8_t command = (uint8_t)(event - SeaderCustomEventTestReadSio + 1U);
        if(current == SeaderSceneReadUhf) {
            const uint8_t status[] = {command, 0U};
            seader_test_bridge_event(1U, status, sizeof(status));
            return true;
        }
        seader->uhf_read_mode = event == SeaderCustomEventTestReadSio ? SeaderUhfReadModeSio :
                                event == SeaderCustomEventTestReadEpc ? SeaderUhfReadModeEpc :
                                event == SeaderCustomEventTestReadTid ? SeaderUhfReadModeTid :
                                                                        SeaderUhfReadModeRelock;
        const bool ready = seader_uhf_session_begin(seader);
        const uint8_t status[] = {command, ready ? 1U : 0U};
        seader_test_bridge_event(1U, status, sizeof(status));
        if(ready) scene_manager_next_scene(seader->scene_manager, SeaderSceneReadUhf);
        return true;
    }
#endif
    if(event == SeaderCustomEventBoardAutoRecover) {
        return seader_board_auto_recover_begin(seader);
    }
    if(event == SeaderCustomEventBoardPowerLost) {
        return seader_board_handle_runtime_power_lost(seader);
    }
    return scene_manager_handle_custom_event(seader->scene_manager, event);
}

bool seader_back_event_callback(void* context) {
    furi_assert(context);
    Seader* seader = context;
    return scene_manager_handle_back_event(seader->scene_manager);
}

void seader_tick_event_callback(void* context) {
    furi_assert(context);
    Seader* seader = context;
    seader_board_runtime_monitor_tick(seader);
    scene_manager_handle_tick_event(seader->scene_manager);
}

Seader* seader_alloc() {
    Seader* seader = malloc(sizeof(Seader));
    seader_trace_reset();

    seader->board_power_enabled = false;
    memset(&seader->board, 0, sizeof(seader->board));
    seader->board_recover_pending = false;
    seader->sam_check_tick = 0U;
    seader->uhf_probed = false;
    seader->uhf_present = false;
    seader->uhf_enable_high = false;
    seader->uhf_enable_hold = false;
    seader->uhf_enable_controls = SeaderUhfEnableUnknown;
    seader->uart = NULL;
    seader->expansion_disabled = false;
    seader->board_class = SeaderBoardClassUnknown;
    seader->board_status = SeaderBoardStatusUnknown;
    seader->startup_stage = SeaderStartupStageNone;
    seader->board_retry_remaining = 0U;
    seader->board_power_loss_pending = false;
    seader->board_auto_recover_pending = false;
    seader->board_auto_recover_resume_read = false;
    seader->board_auto_recover_read_type = SeaderCredentialTypeNone;
    seader->board_power_monitor_tick_divider = 0U;
    seader->board_power_loss_started_at = 0U;
    seader->expansion = furi_record_open(RECORD_EXPANSION);
    seader->power = furi_record_open(RECORD_POWER);
#ifdef SEADER_USB_TEST_MODE
    if(seader_test_bridge_replay_mode()) {
        seader->board_class = (SeaderBoardClass)seader_test_bridge_replay_board_class();
    } else {
#endif
        // before the UART takes PC1/PC0: the straps are read with the pins free
        if(!seader_board_bringup(seader, false)) {
            SEADER_LOG_W(TAG, "Shared board power enable failed");
        }
#ifdef SEADER_USB_TEST_MODE
    }
    if(!seader_test_bridge_open_live_serial())
        SEADER_LOG_E(TAG, "TEST physical serial setup failed");
#endif
    seader->is_debug_enabled = furi_hal_rtc_is_flag_set(FuriHalRtcFlagDebug);
    seader_plugin_settings_load(&seader->plugin_settings);
    seader->uhf_settings_manager = NULL;
    seader->uhf_settings_plugin = NULL;
    seader->uhf_max_power_cdbm = 2000U;
    seader_uhf_settings_load(seader);
    seader->samCommand = SamCommand_PR_NOTHING;
    seader->sam_state = SeaderSamStateIdle;
    seader->sam_intent = SeaderSamIntentNone;
    seader->sam_present = false;
    memset(seader->sam_version, 0, sizeof(seader->sam_version));
    seader->sam_key_probe_status = SeaderSamKeyProbeStatusUnknown;
    seader->uhf_probe_status = SeaderUhfProbeStatusHidden;
    seader_sam_key_label_format(
        false,
        seader->sam_key_probe_status,
        NULL,
        0U,
        false,
        false,
        seader->sam_key_label,
        sizeof(seader->sam_key_label));
    seader_uhf_status_label_format(
        seader->uhf_probe_status,
        false,
        false,
        false,
        false,
        seader->uhf_status_label,
        sizeof(seader->uhf_status_label));
    seader->snmp_plugin = NULL;
    seader->snmp_manager = NULL;
    seader->sam_startup_tick = 0U;
    seader_uhf_snmp_probe_init(&seader->snmp_probe);
    seader->nfc = NULL;
    seader->nfc_device = NULL;
    memset(&seader->hf_mode_ctx, 0, sizeof(seader->hf_mode_ctx));
    seader->hf_mode_active = false;

    seader->reader = NULL;
    seader_reader_settings_load(seader);

    seader->apdu_log = NULL;
    seader->worker = seader_worker_alloc();
    seader->view_dispatcher = view_dispatcher_alloc();
    seader->scene_manager = scene_manager_alloc(&seader_scene_handlers, seader);
    view_dispatcher_set_event_callback_context(seader->view_dispatcher, seader);
    view_dispatcher_set_custom_event_callback(
        seader->view_dispatcher, seader_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        seader->view_dispatcher, seader_back_event_callback);
    view_dispatcher_set_tick_event_callback(
        seader->view_dispatcher, seader_tick_event_callback, 100);

    seader->uart = seader_uart_alloc(seader);

    seader->credential = seader_credential_alloc();

    // Open GUI record
    seader->gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(
        seader->view_dispatcher, seader->gui, ViewDispatcherTypeFullscreen);

    // Open Notification record
    seader->notifications = furi_record_open(RECORD_NOTIFICATION);

    // Submenu is allocated lazily by menu scenes and can be released during HF reads.
    seader->submenu = NULL;

    // Popup
    seader->popup = popup_alloc();
    view_dispatcher_add_view(
        seader->view_dispatcher, SeaderViewPopup, popup_get_view(seader->popup));

    // Loading
    seader->loading = loading_alloc();
    view_dispatcher_add_view(
        seader->view_dispatcher, SeaderViewLoading, loading_get_view(seader->loading));

    // Text Input / TextBox / Widget are allocated lazily on first use.
    seader->text_input = NULL;
    seader->text_box = NULL;
    seader->text_box_store = NULL;
    seader->widget = NULL;

    // Scene strings are allocated lazily by the scenes that need them.
    memset(seader->temp_strings, 0, sizeof(seader->temp_strings));

    seader->plugin_manager = NULL;
    seader->plugin_wiegand = NULL;
    seader->hf_plugin_manager = NULL;
    seader->plugin_hf = NULL;
    seader->hf_plugin_ctx = NULL;
#ifdef SEADER_TEST_WATCHDOG
    seader_test_watchdog_start();
#endif
    seader->mode_runtime = SeaderModeRuntimeNone;
    seader->uhf_plugin_manager = NULL;
    seader->plugin_uhf = NULL;
    seader->uhf_plugin_ctx = NULL;
    seader->uhf_scan_plugin_manager = NULL;
    seader->plugin_uhf_scan = NULL;
    seader->uhf_scan_plugin_ctx = NULL;
    seader->uhf_read_mode = SeaderUhfReadModeNone;
    seader->uhf_result_len = 0U;
    seader->hf_session_state = SeaderHfSessionStateUnloaded;
    seader->hf_teardown_action = SeaderHfTeardownActionNone;
    seader_hf_read_reset(seader);
    seader->loading_popup_enabled = true;
    seader->start_scene_active = false;
    seader->start_sam_present = false;
    seader->sam_present_menu_guard_active = false;

    if(seader->is_debug_enabled) {
        SEADER_LOG_D(
            TAG,
            "Launch heap free=%zu min=%zu",
            memmgr_get_free_heap(),
            memmgr_get_minimum_free_heap());
    }

    return seader;
}

void seader_free(Seader* seader) {
    furi_assert(seader);

    seader->loading_popup_enabled = false;
    seader_hf_teardown_blocking(seader);
    seader_hf_mode_deactivate(seader);
    seader_worker_release(seader);
    seader_loclass_plugin_close(&seader->loclass);
    seader_uhf_scan_session_end(seader);
    seader_uhf_session_end(seader);
    seader_uhf_settings_plugin_close(seader);
#ifdef SEADER_TEST_WATCHDOG
    // the feed callback is app code: it must not be called after the app is unloaded
    if(seader_test_watchdog_timer) {
        furi_timer_stop(seader_test_watchdog_timer);
        furi_timer_free(seader_test_watchdog_timer);
        seader_test_watchdog_timer = NULL;
    }
#endif
    seader_wiegand_plugin_release(seader);

    seader_hf_host_nfc_release(seader);

    // 5 V from USB outlives the app: the SAM is not left on
    seader_ccid_power_off(seader->uart);
    seader_uart_free(seader->uart);
    seader_apdu_runner_cancel(seader);
    seader->uart = NULL;
    if(seader->worker) {
        seader_worker_free(seader->worker);
        seader->worker = NULL;
    }
    seader_board_power_off(seader);
    seader_board_restore_external_bus(seader);

    if(seader->power) {
        furi_record_close(RECORD_POWER);
        seader->power = NULL;
    }

    if(seader->expansion) {
        furi_record_close(RECORD_EXPANSION);
        seader->expansion = NULL;
    }

    seader_credential_free(seader->credential);
    seader->credential = NULL;

    // Submenu
    seader_release_submenu(seader);

    // Popup
    view_dispatcher_remove_view(seader->view_dispatcher, SeaderViewPopup);
    popup_free(seader->popup);

    // Loading
    view_dispatcher_remove_view(seader->view_dispatcher, SeaderViewLoading);
    loading_free(seader->loading);

    seader_release_inactive_lazy_views(seader);

    // Free reusable strings
    seader_temp_strings_release(seader, COUNT_OF(seader->temp_strings));

    // View Dispatcher
    view_dispatcher_free(seader->view_dispatcher);

    // Scene Manager
    scene_manager_free(seader->scene_manager);

    // GUI
    furi_record_close(RECORD_GUI);
    seader->gui = NULL;

    // Notifications
    furi_record_close(RECORD_NOTIFICATION);
    seader->notifications = NULL;

    free(seader);
}

static const NotificationSequence seader_sequence_blink_start_blue = {
    &message_blink_start_10,
    &message_blink_set_color_blue,
    &message_do_not_reset,
    NULL,
};

static const NotificationSequence seader_sequence_blink_stop = {
    &message_blink_stop,
    NULL,
};

void seader_blink_start(Seader* seader) {
    notification_message(seader->notifications, &seader_sequence_blink_start_blue);
}

void seader_blink_stop(Seader* seader) {
    notification_message(seader->notifications, &seader_sequence_blink_stop);
}

void seader_nfc_loading_callback(void* context, bool show) {
    Seader* seader = context;
    if(!seader || !seader->loading_popup_enabled || !seader->view_dispatcher) {
        return;
    }

    seader_show_loading_popup(seader, show);
}

void seader_show_loading_popup(void* context, bool show) {
    Seader* seader = context;
    if(!seader || !seader->loading_popup_enabled || !seader->view_dispatcher) {
        return;
    }

    if(show) {
        // Raise timer priority so that animations can play
        furi_timer_set_thread_priority(FuriTimerThreadPriorityElevated);
        view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewLoading);
    } else {
        // Restore default timer priority
        furi_timer_set_thread_priority(FuriTimerThreadPriorityNormal);
    }
}

bool seader_wiegand_plugin_acquire(Seader* seader) {
    furi_assert(seader);

    if(!seader_plugin_settings_is_enabled(&seader->plugin_settings, SeaderPluginWiegand)) {
        return false;
    }

    if(seader->plugin_wiegand) {
        return true;
    }
    if(seader->plugin_manager) seader_plugin_unload(&seader->plugin_manager);

    SEADER_LOG_I(TAG, "Loading Wiegand plugin from %s", seader_wiegand_spec.path);
    seader->plugin_wiegand =
        (PluginWiegand*)seader_plugin_load(&seader_wiegand_spec, &seader->plugin_manager);
    if(!seader->plugin_wiegand) {
        SEADER_LOG_E(TAG, "Failed to load Wiegand plugin");
        return false;
    }

    SEADER_LOG_I(TAG, "Wiegand plugin loaded: %s", seader->plugin_wiegand->name);
    return true;
}

void seader_wiegand_plugin_release(Seader* seader) {
    furi_assert(seader);

    if(!seader->plugin_manager) {
        seader->plugin_wiegand = NULL;
        return;
    }

    SEADER_LOG_I(TAG, "Unloading Wiegand plugin");
    seader->plugin_wiegand = NULL;
    seader_plugin_unload(&seader->plugin_manager);
}

bool seader_hf_plugin_acquire(Seader* seader) {
    furi_assert(seader);

    /* UHF maintenance and HF runtime are mutually exclusive mode owners. */
    if(seader->mode_runtime == SeaderModeRuntimeUHF ||
       seader->mode_runtime == SeaderModeRuntimeUHFScan || seader->uhf_plugin_manager ||
       seader->plugin_uhf || seader->uhf_scan_plugin_manager || seader->plugin_uhf_scan ||
       seader->loclass.manager || seader->reader) {
        SEADER_LOG_W(TAG, "Reject HF plugin acquire while another feature is loaded");
        return false;
    }

    if(seader->hf_session_state == SeaderHfSessionStateTearingDown) {
        SEADER_LOG_W(TAG, "Reject HF plugin acquire during teardown");
        return false;
    }

    /* Re-acquire is allowed only when the live runtime is already coherent. */
    if(seader->plugin_hf && seader->hf_plugin_ctx && seader->nfc && seader->nfc_device) {
        if(seader->hf_session_state == SeaderHfSessionStateUnloaded) {
            seader->hf_session_state = SeaderHfSessionStateLoaded;
        }
        seader->mode_runtime = SeaderModeRuntimeHF;
        return true;
    }

    /* Partial pointer state is always a bug; normalize through the single release path
       instead of trying to reason about each damaged combination inline. */
    if(seader->hf_plugin_manager || seader->plugin_hf || seader->hf_plugin_ctx || seader->nfc ||
       seader->nfc_device) {
        SEADER_LOG_W(
            TAG,
            "Normalize partial HF session manager=%p plugin=%p ctx=%p nfc=%p device=%p state=%d",
            (void*)seader->hf_plugin_manager,
            (void*)seader->plugin_hf,
            seader->hf_plugin_ctx,
            (void*)seader->nfc,
            (void*)seader->nfc_device,
            seader->hf_session_state);
        seader_hf_plugin_release(seader);
    }

    if(!seader_hf_host_nfc_acquire(seader)) {
        return false;
    }

    SEADER_LOG_I(TAG, "Loading HF plugin from %s", SEADER_HF_PLUGIN_PATH);
    const SeaderPluginSpec spec = {HF_PLUGIN_APP_ID, HF_PLUGIN_API_VERSION, SEADER_HF_PLUGIN_PATH};
    seader->plugin_hf = (PluginHf*)seader_plugin_load(&spec, &seader->hf_plugin_manager);
    if(!seader->plugin_hf) {
        SEADER_LOG_E(TAG, "Failed to load HF plugin");
        seader_hf_session_force_unloaded(seader);
        seader_hf_host_nfc_release(seader);
        return false;
    }

    seader->hf_plugin_ctx = seader->plugin_hf->alloc(&seader_hf_plugin_host_api, seader);
    if(!seader->hf_plugin_ctx) {
        SEADER_LOG_E(TAG, "Failed to allocate HF plugin context");
        seader_plugin_unload(&seader->hf_plugin_manager);
        seader_hf_session_force_unloaded(seader);
        seader_hf_host_nfc_release(seader);
        return false;
    }

    seader->hf_session_state = SeaderHfSessionStateLoaded;
    seader->mode_runtime = SeaderModeRuntimeHF;
    seader_resource_instrumentation_transition(SeaderResourceCheckpointHfLoad);
    SEADER_LOG_I(TAG, "HF plugin loaded: %s", seader->plugin_hf->name);
    return true;
}

static bool seader_hf_has_runtime(const Seader* seader) {
    return seader &&
           (seader->hf_plugin_manager || seader->plugin_hf || seader->hf_plugin_ctx ||
            seader->poller || seader->picopass_poller || seader->nfc || seader->nfc_device);
}

/* App shutdown uses the same teardown primitive as normal navigation. The only difference
   is that shutdown waits synchronously for the worker-owned teardown to finish. */
static void seader_hf_teardown_blocking(Seader* seader) {
    if(!seader || !seader_hf_has_runtime(seader)) {
        return;
    }

    seader_runtime_begin_hf_teardown(&seader->hf_session_state);
    if(!seader_worker_acquire(seader) || !seader->worker || !seader->uart) {
        SEADER_LOG_W(TAG, "HF blocking teardown fallback");
        seader_hf_plugin_release(seader);
        return;
    }

    seader_worker_stop(seader->worker);
    SEADER_LOG_I(TAG, "HF teardown blocking");
    seader_worker_start(seader->worker, SeaderWorkerStateHfTeardown, seader->uart, NULL, seader);
    seader_worker_join(seader->worker);
}

/* All HF runtime shutdown funnels through the canonical release sequence so stop/free/unload
   order cannot silently diverge between code paths. */
void seader_hf_plugin_release(Seader* seader) {
    furi_assert(seader);
    const bool had_runtime = seader_hf_has_runtime(seader);
    SeaderHfReleaseSequence release_sequence = {
        .context = seader,
        .hf_session_state = &seader->hf_session_state,
        .mode_runtime = &seader->mode_runtime,
        .plugin_stop = seader_hf_release_plugin_stop,
        .host_poller_release = seader_hf_release_host_poller,
        .host_picopass_release = seader_hf_release_host_picopass,
        .plugin_free = seader_hf_release_plugin_free,
        .plugin_manager_unload = seader_hf_release_plugin_manager,
        .host_nfc_release = seader_hf_host_nfc_release,
        .worker_reset = seader_hf_release_worker_reset,
    };
    seader_hf_release_sequence_run(&release_sequence);
    if(had_runtime) {
        seader_resource_instrumentation_transition(SeaderResourceCheckpointHfUnload);
    }
}

/* Teardown completion is the single place that collapses HF UI/runtime mode back into
   ordinary app navigation. Scenes request teardown targets; they do not perform teardown. */
bool seader_hf_finish_teardown_action(Seader* seader) {
    if(!seader) {
        return false;
    }

    SEADER_LOG_I(TAG, "HF teardown complete action=%d", seader->hf_teardown_action);
    seader_show_loading_popup(seader, false);
    seader_hf_mode_reset(seader);

    const SeaderHfTeardownAction action = seader->hf_teardown_action;
    seader->hf_teardown_action = SeaderHfTeardownActionNone;

    switch(action) {
    case SeaderHfTeardownActionSamPresent:
        return scene_manager_search_and_switch_to_another_scene(
            seader->scene_manager, SeaderSceneSamPresent);
    case SeaderHfTeardownActionBoardMissing:
        return scene_manager_search_and_switch_to_another_scene(
            seader->scene_manager, SeaderSceneSamMissing);
    case SeaderHfTeardownActionAutoRecover:
        seader->board_status = SeaderBoardStatusRetryRequested;
        scene_manager_next_scene(seader->scene_manager, SeaderSceneStart);
        return true;
    case SeaderHfTeardownActionShowResult:
        scene_manager_next_scene(seader->scene_manager, SeaderSceneReadCardSuccess);
        return true;
    case SeaderHfTeardownActionShowConfigResult:
        scene_manager_next_scene(seader->scene_manager, SeaderSceneReadConfigCardSuccess);
        return true;
    case SeaderHfTeardownActionPrepareSave:
        scene_manager_next_scene(seader->scene_manager, SeaderSceneSaveName);
        return true;
    case SeaderHfTeardownActionRestartRead:
        if(!seader->uart->ccid.has_sam || seader_sam_is_starting_up(seader)) {
            // no ATR since the read failed, or start-up still running: the start scene first
            seader->start_sam_present = seader->uart->ccid.has_sam;
            seader->board_auto_recover_pending = true;
            seader->board_auto_recover_resume_read = true;
            scene_manager_next_scene(seader->scene_manager, SeaderSceneStart);
            return true;
        }
        scene_manager_next_scene(seader->scene_manager, SeaderSceneRead);
        return true;
    case SeaderHfTeardownActionStopApp:
        scene_manager_stop(seader->scene_manager);
        view_dispatcher_stop(seader->view_dispatcher);
        return true;
    case SeaderHfTeardownActionNone:
    default:
        return false;
    }
}

/* Requesting teardown is intentionally cheap: record the target, handle the no-runtime and
   already-tearing-down fast paths, and hand off actual release work to the worker. */
bool seader_hf_request_teardown(Seader* seader, SeaderHfTeardownAction action) {
    furi_assert(seader);

    SEADER_LOG_I(
        TAG,
        "HF teardown requested action=%d state=%d worker_state=%d",
        action,
        seader->hf_session_state,
        seader->worker ? seader_worker_get_state(seader->worker) : -1);

    seader->hf_teardown_action = action;
    if(!seader_hf_has_runtime(seader)) {
        seader->hf_session_state = SeaderHfSessionStateUnloaded;
        return seader_hf_finish_teardown_action(seader);
    }

    if(!seader_worker_acquire(seader)) {
        return seader_hf_finish_teardown_action(seader);
    }

    if(seader->hf_session_state == SeaderHfSessionStateTearingDown ||
       (seader->worker &&
        seader_worker_get_state(seader->worker) == SeaderWorkerStateHfTeardown)) {
        return true;
    }

    seader_runtime_begin_hf_teardown(&seader->hf_session_state);
    seader_worker_stop(seader->worker);
    seader_worker_start(
        seader->worker,
        SeaderWorkerStateHfTeardown,
        seader->uart,
        seader_hf_worker_event_callback,
        seader);
    return true;
}

/* The module shares the board's 5V rail and enable pin, which the board power code
   already holds on, and talks over USART while the SAM reader uses LPUART. */
static void seader_uhf_release_plugin_end(void* context) {
    Seader* seader = context;
    seader->plugin_uhf->end(seader->uhf_plugin_ctx);
}

static void seader_uhf_release_plugin_free(void* context) {
    Seader* seader = context;
    seader->plugin_uhf->free(seader->uhf_plugin_ctx);
}

static void seader_uhf_release_manager(void* context) {
    Seader* seader = context;
    plugin_manager_free(seader->uhf_plugin_manager);
}

static void seader_uhf_progress_event(void* context, SeaderUhfProgress phase) {
    Seader* seader = context;
    view_dispatcher_send_custom_event(
        seader->view_dispatcher, SeaderCustomEventUhfProgressBase + phase);
}

static bool seader_uhf_begin_with_settings(Seader* seader) {
    if(!seader->plugin_uhf->begin(seader->uhf_plugin_ctx)) return false;
    const SeaderUhfModuleProfile* profile =
        seader->plugin_uhf->get_profile(seader->uhf_plugin_ctx);
    seader->uhf_max_power_cdbm = profile &&
                                         (profile->hardware_class == SeaderUhfHardwareClass26dBm ||
                                          profile->hardware_class == SeaderUhfHardwareClass30dBm) ?
                                     2600U :
                                     2000U;
    return seader->plugin_uhf->set_radio_settings(seader->uhf_plugin_ctx, &seader->uhf_settings);
}

bool seader_uhf_session_begin(Seader* seader) {
    furi_assert(seader);
#ifndef SEADER_USB_TEST_MODE
    if(!seader_plugin_settings_is_enabled(&seader->plugin_settings, SeaderPluginUhf)) return false;
#endif
    if(seader->mode_runtime == SeaderModeRuntimeHF ||
       seader->mode_runtime == SeaderModeRuntimeUHFScan || seader->hf_plugin_manager ||
       seader->plugin_hf || seader->uhf_scan_plugin_manager || seader->plugin_uhf_scan ||
       seader->loclass.manager || seader->reader) {
        SEADER_LOG_W(TAG, "Reject UHF plugin acquire while another feature is loaded");
        return false;
    }
    if(!seader->uhf_enable_hold) seader_board_uhf_enable(seader);

    if(seader->plugin_uhf && seader->uhf_plugin_ctx) {
        seader->mode_runtime = SeaderModeRuntimeUHF;
        if(seader_uhf_begin_with_settings(seader)) return true;
        seader_uhf_session_end(seader);
        return false;
    }

    if(seader->uhf_plugin_manager || seader->plugin_uhf || seader->uhf_plugin_ctx) {
        seader_uhf_session_end(seader);
    }

    seader_resource_instrumentation_checkpoint(SeaderResourceCheckpointUhfLoad);
    seader->plugin_uhf = seader_plugin_load(&seader_uhf_spec, &seader->uhf_plugin_manager);
    if(!seader->plugin_uhf) {
        SEADER_LOG_E(TAG, "Failed to load UHF plugin");
        seader_uhf_session_end(seader);
        return false;
    }
#ifdef SEADER_USB_TEST_MODE
    static const SeaderUhfTestTransport test_transport = {
        .send = seader_test_bridge_virtual_tx,
        .bind = seader_test_bridge_bind_uhf,
        .unbind = seader_test_bridge_unbind_uhf,
    };
    seader->plugin_uhf->set_test_transport(&test_transport);
#endif
    seader->uhf_plugin_ctx = seader->plugin_uhf->alloc();
    if(seader->uhf_plugin_ctx) {
        seader->plugin_uhf->set_progress_callback(
            seader->uhf_plugin_ctx, seader_uhf_progress_event, seader);
    }
    if(!seader->uhf_plugin_ctx || !seader_uhf_begin_with_settings(seader)) {
        SEADER_LOG_E(TAG, "Failed to start UHF plugin");
        seader_uhf_session_end(seader);
        return false;
    }

    seader->mode_runtime = SeaderModeRuntimeUHF;
    seader_resource_instrumentation_checkpoint(SeaderResourceCheckpointUhfReady);
    SEADER_LOG_I(TAG, "UHF plugin loaded: %s", seader->plugin_uhf->name);
    return true;
}

void seader_uhf_session_end(Seader* seader) {
    furi_assert(seader);
    seader->uhf_read_mode = SeaderUhfReadModeNone;
    const SeaderUhfReleaseSequence sequence = {
        .context = seader,
        .plugin_active = seader->plugin_uhf && seader->uhf_plugin_ctx,
        .manager_active = seader->uhf_plugin_manager != NULL,
        .plugin_end = seader_uhf_release_plugin_end,
        .plugin_free = seader_uhf_release_plugin_free,
        .manager_unload = seader_uhf_release_manager,
    };
    seader_uhf_release_sequence_run(&sequence);
    seader->uhf_plugin_ctx = NULL;
    seader->plugin_uhf = NULL;
    seader->uhf_plugin_manager = NULL;
    if(seader->mode_runtime == SeaderModeRuntimeUHF) {
        seader->mode_runtime = SeaderModeRuntimeNone;
    }
    if(seader->uhf_enable_high && !seader->uhf_enable_hold) seader_board_uhf_idle(seader);
    seader_resource_instrumentation_checkpoint(SeaderResourceCheckpointUhfUnload);
}

static void seader_uhf_scan_exit(void* context) {
    Seader* seader = context;
    view_dispatcher_send_custom_event(seader->view_dispatcher, SeaderCustomEventUhfScanExit);
}

static void seader_uhf_scan_rf_fault(void* context) {
    Seader* seader = context;
    // Called on the scan worker; the power pins are driven from the GUI thread.
    view_dispatcher_send_custom_event(seader->view_dispatcher, SeaderCustomEventUhfScanRfFault);
}

void seader_uhf_scan_power_cut(Seader* seader) {
    furi_assert(seader);
    seader_board_cut_uhf(seader);
}

bool seader_uhf_scan_session_begin(Seader* seader) {
    furi_assert(seader);
    seader->read_error[0] = '\0';
    if(!seader_board_class_supports_uhf(seader->board_class) ||
       !seader_plugin_settings_is_enabled(&seader->plugin_settings, SeaderPluginUhf) ||
       seader->mode_runtime != SeaderModeRuntimeNone || seader->hf_plugin_manager ||
       seader->uhf_plugin_manager || seader->uhf_settings_manager || seader->reader) {
        strlcpy(seader->read_error, "UHF busy or unavailable", sizeof(seader->read_error));
        return false;
    }

    seader_board_uhf_enable(seader);
    seader->plugin_uhf_scan =
        seader_plugin_load(&seader_uhf_scan_spec, &seader->uhf_scan_plugin_manager);
    if(!seader->plugin_uhf_scan) {
        strlcpy(seader->read_error, "Scan plugin unavailable", sizeof(seader->read_error));
        seader_board_uhf_idle(seader);
        return false;
    }
    seader->uhf_scan_plugin_ctx = seader->plugin_uhf_scan->alloc(
        &seader->uhf_settings, seader_uhf_scan_exit, seader_uhf_scan_rf_fault, seader);
    if(!seader->uhf_scan_plugin_ctx ||
       !seader->plugin_uhf_scan->begin(seader->uhf_scan_plugin_ctx)) {
        if(seader->uhf_scan_plugin_ctx && seader->plugin_uhf_scan->last_error) {
            strlcpy(
                seader->read_error,
                seader->plugin_uhf_scan->last_error(seader->uhf_scan_plugin_ctx),
                sizeof(seader->read_error));
        }
        if(!seader->read_error[0])
            strlcpy(seader->read_error, "Scan startup failed", sizeof(seader->read_error));
        seader_uhf_scan_session_end(seader);
        return false;
    }

    View* view = seader->plugin_uhf_scan->get_view(seader->uhf_scan_plugin_ctx);
    if(!view) {
        strlcpy(seader->read_error, "Scan view unavailable", sizeof(seader->read_error));
        seader_uhf_scan_session_end(seader);
        return false;
    }
    view_dispatcher_add_view(seader->view_dispatcher, SeaderViewUhfScan, view);
    seader->mode_runtime = SeaderModeRuntimeUHFScan;
    return true;
}

void seader_uhf_scan_session_end(Seader* seader) {
    furi_assert(seader);
    // check_id reports that an ID is free; remove the view only while registered.
    if(!view_dispatcher_check_id(seader->view_dispatcher, SeaderViewUhfScan)) {
        view_dispatcher_remove_view(seader->view_dispatcher, SeaderViewUhfScan);
    }
    if(seader->plugin_uhf_scan && seader->uhf_scan_plugin_ctx) {
        seader->plugin_uhf_scan->request_stop(seader->uhf_scan_plugin_ctx);
        if(!seader->plugin_uhf_scan->free(seader->uhf_scan_plugin_ctx) &&
           seader_board_cut_uhf(seader)) {
            // An unacknowledged RF-off requires a board reset before any further read.
            view_dispatcher_send_custom_event(
                seader->view_dispatcher, SeaderCustomEventBoardPowerLost);
        }
    }
    seader->uhf_scan_plugin_ctx = NULL;
    seader->plugin_uhf_scan = NULL;
    seader_plugin_unload(&seader->uhf_scan_plugin_manager);
    if(seader->mode_runtime == SeaderModeRuntimeUHFScan)
        seader->mode_runtime = SeaderModeRuntimeNone;
    if(seader->uhf_enable_high) seader_board_uhf_idle(seader);
}

bool seader_worker_acquire(Seader* seader) {
    furi_assert(seader);

    if(seader->worker) {
        return true;
    }

    seader->worker = seader_worker_alloc();
    return seader->worker != NULL;
}

// released worker: the scene shown still learns of a SAM taken out, put back or unsupported
static void seader_released_worker_callback(uint32_t event, void* context) {
    Seader* seader = context;
    if(event == SeaderWorkerEventSamPresent || event == SeaderWorkerEventSamWrong ||
       event == SeaderWorkerEventSamMissing) {
        view_dispatcher_send_custom_event(seader->view_dispatcher, event);
    }
}

void seader_worker_release(Seader* seader) {
    furi_assert(seader);

    if(!seader->worker) {
        return;
    }

    seader_worker_stop(seader->worker);
    seader->worker->callback = seader_released_worker_callback;
    seader->worker->context = seader;
    seader_worker_change_state(seader->worker, SeaderWorkerStateReady);
}

bool seader_hf_mode_activate(Seader* seader) {
    furi_assert(seader);

    if(seader->hf_mode_active) {
        return true;
    }

    seader_hf_mode_reset(seader);
    seader->hf_mode_active = true;
    seader->hf_mode_ctx.selected_read_type = SeaderCredentialTypeNone;
    return true;
}

void seader_hf_mode_deactivate(Seader* seader) {
    furi_assert(seader);

    seader_hf_mode_reset(seader);
}

SeaderCredentialType seader_hf_mode_get_selected_read_type(const Seader* seader) {
    return seader && seader->hf_mode_active ? seader->hf_mode_ctx.selected_read_type :
                                              SeaderCredentialTypeNone;
}

void seader_hf_mode_set_selected_read_type(Seader* seader, SeaderCredentialType type) {
    if(!seader || !seader->hf_mode_active) {
        SEADER_LOG_W(
            TAG,
            "Ignoring HF selected read type update without mode context seader=%p active=%d type=%d",
            seader,
            seader ? (int)seader->hf_mode_active : 0,
            type);
        return;
    }
    seader->hf_mode_ctx.selected_read_type = type;
}

void seader_hf_mode_set_detected_types(
    Seader* seader,
    const SeaderCredentialType* types,
    size_t count) {
    if(!seader || !seader->hf_mode_active) {
        SEADER_LOG_W(
            TAG,
            "Ignoring HF detected types update without mode context seader=%p active=%d count=%zu",
            seader,
            seader ? (int)seader->hf_mode_active : 0,
            count);
        return;
    }

    if(count > SEADER_MAX_DETECTED_CARD_TYPES) {
        count = SEADER_MAX_DETECTED_CARD_TYPES;
    }

    memset(
        seader->hf_mode_ctx.detected_card_types,
        0,
        sizeof(seader->hf_mode_ctx.detected_card_types));
    if(types && count > 0U) {
        memcpy(seader->hf_mode_ctx.detected_card_types, types, count * sizeof(types[0]));
    }
    seader->hf_mode_ctx.detected_card_type_count = count;
}

size_t seader_hf_mode_get_detected_type_count(const Seader* seader) {
    return seader && seader->hf_mode_active ? seader->hf_mode_ctx.detected_card_type_count : 0U;
}

const SeaderCredentialType* seader_hf_mode_get_detected_types(const Seader* seader) {
    return seader && seader->hf_mode_active ? seader->hf_mode_ctx.detected_card_types : NULL;
}

void seader_hf_mode_clear_detected_types(Seader* seader) {
    seader_hf_mode_set_detected_types(seader, NULL, 0U);
}

int32_t seader_app(void* p) {
    UNUSED(p);
#ifdef SEADER_USB_TEST_MODE
    if(!seader_test_bridge_start()) {
        seader_test_bridge_stop();
        return 255;
    }
    uint32_t wait_ms = 0U;
    while(!seader_test_bridge_ready() && wait_ms < 60000U) {
        furi_delay_ms(50U);
        wait_ms += 50U;
    }
    if(!seader_test_bridge_ready()) {
        seader_test_bridge_dump_startup();
        seader_test_bridge_stop();
        return 254;
    }
#endif
    seader_resource_instrumentation_init();
    Seader* seader = seader_alloc();
#ifdef SEADER_USB_TEST_MODE
    seader_test_bridge_bind_app(seader, seader_usb_test_control);
    const uint8_t replay_board_class = (uint8_t)seader->board_class;
    seader_test_bridge_event(7U, &replay_board_class, sizeof(replay_board_class));
#endif

    seader_resource_instrumentation_checkpoint(SeaderResourceCheckpointAppReady);

    scene_manager_next_scene(seader->scene_manager, SeaderSceneStart);

    view_dispatcher_run(seader->view_dispatcher);

#ifdef SEADER_USB_TEST_MODE
    seader_test_bridge_bind_app(NULL, NULL);
#endif
    seader_free(seader);
#ifdef SEADER_USB_TEST_MODE
    seader_test_bridge_stop();
#endif
    seader_resource_instrumentation_checkpoint(SeaderResourceCheckpointAppStop);
    seader_resource_instrumentation_report();
    seader_resource_instrumentation_deinit();

    return 0;
}
