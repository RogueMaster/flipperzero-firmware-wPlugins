#include "../subghz_wardriving_i.h"
#include "../helpers/subghz_wardriving_txrx_i.h"
#include <dolphin/dolphin.h>
#include <lib/subghz/protocols/bin_raw.h>

const NotificationSequence subghz_sequence_rx = {
    &message_green_255,

    &message_display_backlight_on,

    &message_vibro_on,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,

    &message_delay_50,
    NULL,
};

const NotificationSequence subghz_sequence_rx_locked = {
    &message_green_255,

    &message_display_backlight_on,

    &message_vibro_on,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,

    &message_delay_500,

    &message_display_backlight_off,
    NULL,
};

static const NotificationSequence subghz_sequence_tx_beep = {
    &message_vibro_on,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,
    &message_delay_50,
    NULL,
};

// Called with history_mutex held
static void subghz_scene_receiver_update_status(SubGhz* subghz) {
    const SubGhzRadioPreset preset = subghz_wardriving_txrx_get_preset(subghz->txrx);
    // The oldest signal makes room, so with that setting on the list never reads as full
    SubGhzReceiverStatus status = {
        .hopping = subghz_wardriving_txrx_hopper_get_state(subghz->txrx) != SubGhzHopperStateOFF,
        .bin_raw = subghz_bin_raw_is_on(subghz),
        .external = subghz_wardriving_txrx_radio_device_get(subghz->txrx) !=
                    SubGhzRadioDeviceTypeInternal,
        .repeater = subghz->last_settings->repeater_state,
        .room = subghz->last_settings->delete_old_signals ?
                    SubGhzHistoryRoomLeft :
                    subghz_wardriving_history_get_room(subghz->history),
        .gps = subghz_gps_get_report(subghz),
    };
    subghz_format_frequency(preset.frequency, status.frequency, sizeof(status.frequency));
    strlcpy(status.preset, furi_string_get_cstr(preset.name), sizeof(status.preset));
    subghz_view_receiver_set_status(subghz->subghz_receiver, &status);
}

static void subghz_scene_receiver_callback(SubGhzCustomEvent event, void* context) {
    furi_assert(context);
    SubGhz* subghz = context;
    view_dispatcher_send_custom_event(subghz->view_dispatcher, event);
}

static void repeater_stop_callback(void* context) {
    SubGhz* subghz = context;
    view_dispatcher_send_custom_event(subghz->view_dispatcher, SubGhzCustomEventViewRepeaterStop);
}

// Drop the oldest signals until the incoming one fits or that stops helping, see
// subghz_wardriving_history_needs_heap(). Returns true if one of them was still to be autosaved.
// Called with history_mutex held
static bool subghz_scene_receiver_delete_old_signals(SubGhz* subghz, uint8_t type) {
    size_t widest = 0; // no limit for the first one
    bool lost = false;
    while(subghz_wardriving_history_full(subghz->history, type)) {
        // The open signal is the one that Send and Save act on, so the next one goes instead
        const uint16_t count = subghz_wardriving_history_get_count(subghz->history);
        const uint16_t drop =
            count && (subghz_wardriving_history_get_id(subghz->history, 0) == subghz->open_id);
        if(drop >= count) break;

        const size_t free_block = memmgr_heap_get_max_free_block();
        if((free_block <= widest) &&
           !subghz_wardriving_history_needs_heap(subghz->history, type)) {
            break;
        }
        widest = free_block;
        lost |= subghz_wardriving_history_get_save_state(subghz->history, drop) ==
                SubGhzSaveStateQueued;
        subghz_wardriving_history_delete_item(subghz->history, drop);
    }
    return lost;
}

// Called with history_mutex held
static void subghz_scene_receiver_store(SubGhz* subghz, SubGhzProtocolDecoderBase* decoder_base) {
    SubGhzHistory* history = subghz->history;
    const bool ring = subghz->last_settings->delete_old_signals;
    const bool repeater = subghz->last_settings->repeater_state != SubGhzRepeaterStateOff;
    // One at a time: an event for each would fill the queue, and that stops this thread
    if(repeater && subghz_wardriving_history_get_count(history)) return;

    const uint8_t type = decoder_base->protocol->type;
    const SubGhzGeoPoint here = subghz_gps_get_report(subghz).here;
    SubGhzRadioPreset preset = subghz_wardriving_txrx_get_preset(subghz->txrx);

    bool lost = false;
    bool stored = subghz->last_settings->remove_duplicates && !repeater &&
                  subghz_wardriving_history_merge(history, decoder_base, &preset, here);
    if(!stored) {
        // Not to make up for the memory that an open settings screen takes: in Read they still fit
        if(ring &&
           !(subghz->settings_plugin && subghz_wardriving_history_needs_heap(history, type))) {
            lost = subghz_scene_receiver_delete_old_signals(subghz, type);
        }
        stored = subghz_wardriving_history_add_to_history(history, decoder_base, &preset, here);
        if(!stored) lost = true;
    }

    if(stored && repeater) {
        // Not shown, only sent once more
        view_dispatcher_send_custom_event(
            subghz->view_dispatcher, SubGhzCustomEventViewRepeaterStart);
        return;
    }

    if(stored && subghz->last_settings->autosave &&
       (decoder_base->protocol->flag & SubGhzProtocolFlag_Save)) {
        // Written on the next tick: the card would hold the decoder thread
        subghz_wardriving_history_set_save_state(
            history, subghz_wardriving_history_get_count(history) - 1, SubGhzSaveStateQueued);
    }

    subghz_view_receiver_set_rows(subghz->subghz_receiver, history);
    subghz_scene_receiver_update_status(subghz);

    // A full list says so itself. It does not with Delete Old Signals on, nor if there is room
    // left for others but not for a long Bin RAW signal. If only an open settings screen fills the
    // memory, the list is not full anymore when Read is back
    const bool says_so = subghz_list_is_full(subghz) &&
                         (!subghz->settings_plugin ||
                          subghz_wardriving_history_get_count(history) >= SUBGHZ_HISTORY_MAX);
    if(lost && !says_so) {
        subghz_view_receiver_show_message(
            subghz->subghz_receiver, "Signal lost", "no memory", true);
    }
    // Every signal that is lost buzzes, and so does the one that takes the last room
    if(lost || subghz_list_is_full(subghz)) {
        notification_message(subghz->notifications, &sequence_error);
    } else {
        subghz->state_notifications = SubGhzNotificationStateRxDone;
    }
}

static void subghz_scene_add_to_history_callback(
    SubGhzReceiver* receiver,
    SubGhzProtocolDecoderBase* decoder_base,
    void* context) {
    furi_assert(context);
    SubGhz* subghz = context;

    // The check can be moved to /lib/subghz/receiver.c, but may result in false positives
    if(subghz->last_settings->ignore_list_on &&
       subghz_ignore_list_get(subghz->ignore_list, decoder_base->protocol)) {
        subghz_view_receiver_show_message(
            subghz->subghz_receiver, "Ignored", decoder_base->protocol->name, false);
        // Bin RAW is recording the same signal and would list it, or repeat it. Only that
        // decoder is reset, the others may be halfway through a signal that is not ignored
        SubGhzProtocolDecoderBase* bin_raw =
            subghz_receiver_search_decoder_base_by_name(receiver, SUBGHZ_PROTOCOL_BIN_RAW_NAME);
        if(bin_raw) bin_raw->protocol->decoder->reset(bin_raw);
        return;
    }

    // All the frames of one press get here. Asked without the lock: autosave holds it while it
    // writes the first one, and the stream of pulses overflows if this thread waits for that
    if(!subghz_wardriving_history_is_echo(subghz->history, decoder_base)) {
        furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
        subghz_scene_receiver_store(subghz, decoder_base);
        furi_mutex_release(subghz->history_mutex);
    }
    subghz_receiver_reset(receiver);
}

// Decode what is set. If Bin RAW is off, this gives the 10K of its decoder back, but not with such a
// signal in the list: opening it needs a part of them, and a full heap could refuse that
static void subghz_scene_receiver_apply_bin_raw(SubGhz* subghz) {
    const bool on = subghz_bin_raw_is_on(subghz);
    subghz_wardriving_txrx_receiver_set_filter(
        subghz->txrx,
        on ? (SubGhzProtocolFlag_Decodable | SubGhzProtocolFlag_BinRAW) :
             SubGhzProtocolFlag_Decodable);
    if(on || !subghz->txrx->bin_raw_fed) return;

    // Without RX nothing else changes the list
    subghz_wardriving_txrx_stop(subghz->txrx);
    for(uint16_t i = 0; i < subghz_wardriving_history_get_count(subghz->history); i++) {
        if(subghz_wardriving_history_get_type_protocol(subghz->history, i) ==
           SubGhzProtocolTypeBinRAW) {
            return;
        }
    }
    subghz_wardriving_txrx_receiver_renew(subghz->txrx);
}

void subghz_scene_receiver_on_enter(void* context) {
    SubGhz* subghz = context;
    const bool start = subghz->rx_key_state == SubGhzRxKeyStateIDLE;
    if(start) {
        subghz_gps_reload(subghz);
        // The last Read may have left one behind
        subghz_view_receiver_drop_message(subghz->subghz_receiver);

        subghz->rx_key_state = SubGhzRxKeyStateStart;
    }

    // RX can still be running here, when this scene is returned to from a signal or from Config
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    // The repeater keeps no signals, nor those that came in while Config was open
    if(start || (subghz->last_settings->repeater_state != SubGhzRepeaterStateOff)) {
        subghz_wardriving_history_reset(subghz->history);
    }
    subghz_view_receiver_set_rows(subghz->subghz_receiver, subghz->history);
    if(subghz->open_id) {
        subghz_view_receiver_set_selected(subghz->subghz_receiver, subghz->open_id);
        subghz->open_id = 0;
    }
    furi_mutex_release(subghz->history_mutex);

    subghz_view_receiver_set_callback(
        subghz->subghz_receiver, subghz_scene_receiver_callback, subghz);
    subghz_wardriving_txrx_set_rx_callback(
        subghz->txrx, subghz_scene_add_to_history_callback, subghz);

    // Check if hopping was enabled
    if(subghz->last_settings->enable_hopping) {
        subghz_wardriving_txrx_hopper_set_state(subghz->txrx, SubGhzHopperStateRunning);
    } else {
        subghz_wardriving_txrx_hopper_set_state(subghz->txrx, SubGhzHopperStateOFF);
    }

    // Check if Sound was enabled, and restart the Speaker.
    subghz_wardriving_txrx_speaker_set_state(
        subghz->txrx,
        subghz->last_settings->enable_sound ? SubGhzSpeakerStateEnable :
                                              SubGhzSpeakerStateShutdown);

    //Set up a timer for the repeater (recycled favorites timeout TX timer!).
    if(!subghz->timer)
        subghz->timer = furi_timer_alloc(repeater_stop_callback, FuriTimerTypeOnce, subghz);

    subghz_scene_receiver_apply_bin_raw(subghz);
    subghz_rx_restart(subghz);

    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    // After RX has taken its heap, or a full list could read as having room
    subghz_scene_receiver_update_status(subghz);
    furi_mutex_release(subghz->history_mutex);

    subghz_view_receiver_set_lock(subghz->subghz_receiver, subghz->locked);

    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdReceiver);
}

static void subghz_scene_receiver_repeater_stop(SubGhz* subghz) {
    if(subghz->rx_key_state != SubGhzRxKeyStateTX) return;
    furi_timer_stop(subghz->timer);
    subghz_wardriving_txrx_stop(subghz->txrx);
    subghz_wardriving_history_reset(subghz->history);
    subghz_view_receiver_set_rows(subghz->subghz_receiver, subghz->history);
    subghz->rx_key_state = SubGhzRxKeyStateStart;
    subghz_rx_restart(subghz);
}

static void subghz_scene_receiver_leave(SubGhz* subghz) {
    subghz_scene_receiver_repeater_stop(subghz);
    subghz_radio_stop(subghz);
    subghz_wardriving_txrx_hopper_set_state(subghz->txrx, SubGhzHopperStateOFF);
    subghz_wardriving_txrx_set_rx_callback(subghz->txrx, NULL, subghz);
    // Or the last one would count as not saved
    subghz_autosave(subghz);

    // The repeater only has the one it was about to send
    if((subghz->last_settings->repeater_state == SubGhzRepeaterStateOff) &&
       subghz_wardriving_history_get_unsaved(subghz->history)) {
        scene_manager_next_scene(subghz->scene_manager, SubGhzSceneNeedSaving);
    } else {
        // A send from a file needs the heap that the signals hold
        subghz_wardriving_history_reset(subghz->history);
        scene_manager_search_and_switch_to_previous_scene(subghz->scene_manager, SubGhzSceneStart);
    }
}

static void subghz_scene_receiver_repeater_start(SubGhz* subghz) {
    subghz_wardriving_txrx_stop(subghz->txrx);
    subghz->rx_key_state = SubGhzRxKeyStateTX;

    const uint16_t count = subghz_wardriving_history_get_count(subghz->history);
    if(count == 0) {
        // It came in while Config was open, and the list was cleared since
        subghz_scene_receiver_repeater_stop(subghz);
        return;
    }
    FlipperFormat* key_repeat_data =
        subghz_wardriving_history_get_raw_data(subghz->history, count - 1);

    uint32_t tmpTe = 300;
    if(flipper_format_rewind(key_repeat_data)) {
        flipper_format_read_uint32(key_repeat_data, "TE", &tmpTe, 1);
    }

    // The radio may have hopped on since
    subghz_signal_tune(subghz, count - 1);
    const SubGhzTxRxStartTxState state =
        subghz_wardriving_txrx_tx_start(subghz->txrx, key_repeat_data);
    if(state != SubGhzTxRxStartTxStateOk) {
        subghz_view_receiver_show_message(
            subghz->subghz_receiver, "Not sent", subghz_tx_error_text(state), true);
        notification_message(subghz->notifications, &sequence_error);
        subghz_scene_receiver_repeater_stop(subghz);
        return;
    }
    subghz->state_notifications = SubGhzNotificationStateTx;
    notification_message(subghz->notifications, &subghz_sequence_tx_beep);

    const uint32_t repeater = subghz->last_settings->repeater_state;
    uint32_t repeats = (tmpTe > 1000) ? 1 : 3;
    if(repeater == SubGhzRepeaterStateOnLong) repeats *= 2;
    if(repeater == SubGhzRepeaterStateOnShort) repeats = 1;
    furi_timer_start(subghz->timer, repeats * tmpTe);
}

// From here on new signals can neither replace it nor push it out
static void subghz_scene_receiver_open_picked(SubGhz* subghz) {
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    uint16_t idx;
    subghz->open_id = subghz_view_receiver_get_picked(subghz->subghz_receiver);
    if(!subghz_wardriving_history_find(subghz->history, subghz->open_id, &idx)) {
        subghz->open_id = 0;
    }
    furi_mutex_release(subghz->history_mutex);
}

static void subghz_scene_receiver_delete_picked(SubGhz* subghz) {
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    const uint16_t id = subghz_view_receiver_get_picked(subghz->subghz_receiver);
    uint16_t idx;
    if(subghz_wardriving_history_find(subghz->history, id, &idx)) {
        subghz_wardriving_history_delete_item(subghz->history, idx);
        subghz_view_receiver_set_rows(subghz->subghz_receiver, subghz->history);
        subghz_scene_receiver_update_status(subghz);
    }
    furi_mutex_release(subghz->history_mutex);
}

static void subghz_scene_receiver_tick(SubGhz* subghz) {
    if(subghz->rx_key_state == SubGhzRxKeyStateTX) {
        // The repeater
        notification_message(subghz->notifications, &sequence_blink_magenta_10);
        return;
    }
    const bool sending = subghz_signal_tick(subghz);
    subghz_view_receiver_set_sending(subghz->subghz_receiver, sending);
    if(sending) return;
    subghz->open_id = 0;
    if(subghz_view_receiver_take_held(subghz->subghz_receiver)) {
        subghz_scene_receiver_delete_picked(subghz);
    }

    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz_scene_receiver_update_status(subghz);
    furi_mutex_release(subghz->history_mutex);

    const float rssi = subghz_wardriving_txrx_radio_device_get_rssi(subghz->txrx);
    subghz_receiver_rssi(subghz->subghz_receiver, rssi);
    // Feeding it is what makes it take its 10k of capture buffers
    if(subghz_bin_raw_is_on(subghz)) {
        subghz->txrx->bin_raw_fed = true;
        SubGhzProtocolDecoderBase* bin_raw = subghz_receiver_search_decoder_base_by_name(
            subghz_wardriving_txrx_get_receiver(subghz->txrx), SUBGHZ_PROTOCOL_BIN_RAW_NAME);
        subghz_protocol_decoder_bin_raw_data_input_rssi(
            (SubGhzProtocolDecoderBinRAW*)bin_raw, rssi);
    }
}

bool subghz_scene_receiver_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeBack) {
        subghz_scene_receiver_leave(subghz);
        return true;
    } else if(event.type == SceneManagerEventTypeTick) {
        subghz_scene_receiver_tick(subghz);
        return false;
    }

    switch(event.event) {
    case SubGhzCustomEventViewReceiverOK:
        subghz_scene_receiver_open_picked(subghz);
        if(subghz->open_id) {
            scene_manager_next_scene(subghz->scene_manager, SubGhzSceneReceiverInfo);
            dolphin_deed(DolphinDeedSubGhzReceiverInfo);
        }
        return true;
    case SubGhzCustomEventViewReceiverOKLong:
        subghz_scene_receiver_open_picked(subghz);
        if(subghz->open_id && subghz_signal_send(subghz)) {
            subghz_view_receiver_set_sending(subghz->subghz_receiver, true);
            notification_message(subghz->notifications, &subghz_sequence_tx_beep);
        } else {
            subghz->open_id = 0;
        }
        return true;
    case SubGhzCustomEventViewReceiverOKRelease:
        subghz_signal_release(subghz);
        return true;
    case SubGhzCustomEventViewReceiverConfig:
        scene_manager_next_scene(subghz->scene_manager, SubGhzSceneReceiverConfig);
        return true;
    case SubGhzCustomEventViewReceiverOffDisplay:
        notification_message(subghz->notifications, &sequence_display_backlight_off);
        return true;
    case SubGhzCustomEventViewReceiverUnlock:
        subghz->locked = false;
        return true;
    case SubGhzCustomEventViewRepeaterStart:
        subghz_scene_receiver_repeater_start(subghz);
        return true;
    case SubGhzCustomEventViewRepeaterStop:
        subghz_scene_receiver_repeater_stop(subghz);
        return true;
    default:
        return false;
    }
}

void subghz_scene_receiver_on_exit(void* context) {
    SubGhz* subghz = context;
    // Not every scene ends a repeat or a send, so neither may outlive this one. RX may go on behind
    // the next
    subghz_scene_receiver_repeater_stop(subghz);
    subghz_signal_stop(subghz);
}
