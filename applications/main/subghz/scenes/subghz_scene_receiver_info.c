#include "../subghz_i.h"

#include <lib/subghz/blocks/custom_btn.h>

#include "applications/main/subghz/helpers/subghz_txrx_i.h"
#include <lib/subghz/blocks/generic.h>
#include <lib/subghz/protocols/nice_flor_s.h>
#include <lib/subghz/protocols/public_api.h>

#define TAG "SubGhzSceneReceiverInfo"

static void subghz_scene_receiver_info_callback(SubGhzCustomEvent event, void* context) {
    furi_assert(context);
    SubGhz* subghz = context;
    view_dispatcher_send_custom_event(subghz->view_dispatcher, event);
}

SubGhzProtocolDecoderBase* subghz_scene_receiver_info_alloc_decoder_locked(SubGhz* subghz) {
    const uint16_t index = subghz->idx_menu_chosen;
    if(index >= subghz_history_get_item(subghz->history)) return NULL;

    const SubGhzProtocol* protocol = subghz_history_get_protocol(subghz->history, index);
    if(!protocol || !protocol->decoder || !protocol->decoder->alloc ||
       memmgr_heap_get_max_free_block() < 1024) {
        return NULL;
    }

    SubGhzProtocolDecoderBase* decoder = protocol->decoder->alloc(subghz->txrx->environment);
    if(!decoder) return NULL;
    if(subghz_protocol_decoder_base_deserialize(
           decoder, subghz_history_get_raw_data(subghz->history, index)) !=
       SubGhzProtocolStatusOk) {
        protocol->decoder->free(decoder);
        return NULL;
    }
    return decoder;
}

bool subghz_scene_receiver_info_can_save(SubGhzProtocolDecoderBase* decoder) {
    if(!(decoder->protocol->flag & SubGhzProtocolFlag_Save)) return false;
    return strcmp(decoder->protocol->name, SUBGHZ_PROTOCOL_NICE_FLOR_S_NAME) != 0 ||
           !subghz_protocol_decoder_nice_flor_s_is_o_code_no_ic(decoder);
}

void subghz_scene_receiver_info_resume_read(SubGhz* subghz) {
    if(subghz->txrx->txrx_state == SubGhzTxRxStateRx ||
       !scene_manager_has_previous_scene(subghz->scene_manager, SubGhzSceneReceiver)) {
        return;
    }

    subghz_txrx_set_preset_internal(
        subghz->txrx,
        subghz->last_settings->frequency,
        subghz->last_settings->preset_index,
        subghz->last_settings->tx_power);
    subghz_receiver_reset(subghz_txrx_get_receiver(subghz->txrx));
    subghz_txrx_rx_start(subghz->txrx);
    subghz_txrx_hopper_set_state(
        subghz->txrx,
        subghz->last_settings->enable_hopping ? SubGhzHopperStateRunning : SubGhzHopperStateOFF);
    subghz->state_notifications = subghz->history_full ? SubGhzNotificationStateIDLE :
                                                         SubGhzNotificationStateRx;
}

static bool subghz_scene_receiver_info_update_parser_locked(SubGhz* subghz) {
    // The live worker must already be stopped before loading its decoder for Save or Send.
    furi_assert(subghz->txrx->txrx_state != SubGhzTxRxStateRx);
    if((subghz->idx_menu_chosen < subghz_history_get_item(subghz->history)) &&
       subghz_txrx_load_decoder_by_name_protocol(
           subghz->txrx,
           subghz_history_get_protocol_name(subghz->history, subghz->idx_menu_chosen))) {
        if(subghz_protocol_decoder_base_deserialize(
               subghz_txrx_get_decoder(subghz->txrx),
               subghz_history_get_raw_data(subghz->history, subghz->idx_menu_chosen)) !=
           SubGhzProtocolStatusOk) {
            return false;
        }

        SubGhzRadioPreset* preset =
            subghz_history_get_radio_preset(subghz->history, subghz->idx_menu_chosen);

        subghz_txrx_set_preset(
            subghz->txrx,
            furi_string_get_cstr(preset->name),
            preset->frequency,
            NAN,
            NAN,
            preset->data,
            preset->data_size);

        return true;
    }
    return false;
}

bool subghz_scene_receiver_info_update_parser(void* context) {
    SubGhz* subghz = context;
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    const bool parsed = subghz_scene_receiver_info_update_parser_locked(subghz);
    furi_mutex_release(subghz->history_mutex);
    return parsed;
}

static void subghz_scene_receiver_info_draw(SubGhz* subghz) {
    FuriString* frequency = furi_string_alloc();
    FuriString* modulation = furi_string_alloc();
    FuriString* text = furi_string_alloc();
    bool show_save = false;
    bool show_send = false;

    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    uint16_t index = subghz->idx_menu_chosen;
    uint16_t count = subghz_history_get_item(subghz->history);
    SubGhzProtocolDecoderBase* decoder = subghz_scene_receiver_info_alloc_decoder_locked(subghz);
    const bool parsed = decoder != NULL;
    if(parsed) {
        const SubGhzRadioPreset* preset = subghz_history_get_radio_preset(subghz->history, index);
        furi_string_printf(
            frequency,
            "%03ld.%02ld",
            preset->frequency / 1000000 % 1000,
            preset->frequency / 10000 % 100);
        furi_string_printf(modulation, "%.2s", furi_string_get_cstr(preset->name));
        subghz_protocol_decoder_base_get_string(decoder, text);

        const bool raw_only =
            (strcmp(decoder->protocol->name, SUBGHZ_PROTOCOL_NICE_FLOR_S_NAME) == 0) &&
            subghz_protocol_decoder_nice_flor_s_is_o_code_no_ic(decoder);
        show_save = subghz_scene_receiver_info_can_save(decoder);
        show_send = !raw_only && (decoder->protocol->flag & SubGhzProtocolFlag_Send) &&
                    decoder->protocol->encoder && decoder->protocol->encoder->deserialize;
        decoder->protocol->decoder->free(decoder);
    }
    furi_mutex_release(subghz->history_mutex);

    if(parsed) {
        subghz_view_receiver_info_set_data(
            subghz->subghz_receiver_info,
            furi_string_get_cstr(frequency),
            furi_string_get_cstr(modulation),
            furi_string_get_cstr(text),
            show_save,
            show_send,
            subghz->gps != NULL,
            index,
            count);
    } else {
        subghz_view_receiver_info_set_error(subghz->subghz_receiver_info, index, count);
    }
    furi_string_free(text);
    furi_string_free(modulation);
    furi_string_free(frequency);
}

// Decode RAW keeps the radio off: live signals would join the list decoded from the file
static void subghz_scene_receiver_info_resume_rx(SubGhz* subghz) {
    subghz->state_notifications = SubGhzNotificationStateIDLE;

    if(!scene_manager_has_previous_scene(subghz->scene_manager, SubGhzSceneDecodeRAW)) {
        subghz_txrx_rx_start(subghz->txrx);
        subghz_txrx_hopper_unpause(subghz->txrx);
        if(!subghz->history_full) {
            subghz->state_notifications = SubGhzNotificationStateRx;
        }
    }
}

void subghz_scene_receiver_info_on_enter(void* context) {
    SubGhz* subghz = context;

    subghz_custom_btns_reset();

    // The signal at idx_menu_chosen is open from here until the list is shown again. The
    // receiver scene has set this already; the Decode RAW list has not
    furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
    subghz->history_item_open = true;
    furi_mutex_release(subghz->history_mutex);

    subghz_view_receiver_info_set_callback(
        subghz->subghz_receiver_info, subghz_scene_receiver_info_callback, subghz);
    subghz_scene_receiver_info_draw(subghz);
    subghz_scene_receiver_info_resume_read(subghz);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdReceiverInfo);

    if(!subghz->history_full &&
       !scene_manager_has_previous_scene(subghz->scene_manager, SubGhzSceneDecodeRAW)) {
        subghz->state_notifications = SubGhzNotificationStateRx;
    }
}

bool subghz_scene_receiver_info_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == SubGhzCustomEventSceneReceiverInfoTxStart) {
            // Send already stops RX. Join the worker before loading the selected signal.
            subghz_txrx_hopper_pause(subghz->txrx);
            subghz_txrx_stop(subghz->txrx);
            if(!subghz_scene_receiver_info_update_parser(subghz)) {
                subghz_scene_receiver_info_resume_read(subghz);
                return true;
            }
            const SubGhzRadioPreset preset = subghz_txrx_get_preset(subghz->txrx);
            subghz_txrx_set_tx_power(preset.data, preset.data_size, subghz->tx_power);
            // key concept: we start endless TX until user release OK button, and after this we send last
            // protocols repeats - this guarantee that one press OK will
            // be guarantee send the required minimum protocol data packets
            // for all of this we use subghz_block_generic_global.endless_tx in protocols _yield function.
            subghz->state_notifications = SubGhzNotificationStateTx;
            subghz_block_generic_global.endless_tx = true;
            // Looked up under the lock but sent outside it: starting TX stops RX, which
            // joins the worker thread, and that thread may be waiting for the lock. The
            // entry cannot go in the meantime, it is the open one
            furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
            FlipperFormat* fff_data =
                subghz_history_get_raw_data(subghz->history, subghz->idx_menu_chosen);
            furi_mutex_release(subghz->history_mutex);
            if(!subghz_tx_start(subghz, fff_data)) {
                subghz_block_generic_global.endless_tx = false;
                subghz_scene_receiver_info_resume_rx(subghz);
            }
            return true;
        } else if(event.event == SubGhzCustomEventSceneReceiverInfoTxStop) {
            //CC1101 Stop Tx -> next tick event Start RX
            // user release OK
            // we switch off endless_tx - that mean protocols yield finish endless transmission,
            // send upload "repeat=xx" times, and after will be stoped by the tick event down in this code
            // A failed start has no transmitter to wait for on button release.
            if(subghz->state_notifications == SubGhzNotificationStateTx) {
                subghz->state_notifications = SubGhzNotificationStateTxWait;
            }
            subghz_block_generic_global.endless_tx = false;

            return true;
        } else if(event.event == SubGhzCustomEventSceneReceiverInfoSave) {
            //CC1101 Stop RX -> Save
            subghz->state_notifications = SubGhzNotificationStateIDLE;
            subghz_txrx_hopper_set_state(subghz->txrx, SubGhzHopperStateOFF);

            subghz_txrx_stop(subghz->txrx);
            if(subghz_scene_receiver_info_update_parser(subghz) &&
               subghz_scene_receiver_info_can_save(subghz_txrx_get_decoder(subghz->txrx))) {
                subghz_file_name_clear(subghz);

                subghz->save_datetime =
                    subghz_history_get_datetime(subghz->history, subghz->idx_menu_chosen);
                subghz->save_datetime_set = true;
                scene_manager_next_scene(subghz->scene_manager, SubGhzSceneSaveName);
            } else {
                subghz_scene_receiver_info_resume_read(subghz);
            }
            return true;
        } else if(
            event.event == SubGhzCustomEventSceneReceiverInfoPrev ||
            event.event == SubGhzCustomEventSceneReceiverInfoNext) {
            if(subghz->state_notifications == SubGhzNotificationStateTx ||
               subghz->state_notifications == SubGhzNotificationStateTxWait) {
                return true;
            }

            furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
            const uint16_t count = subghz_history_get_item(subghz->history);
            const uint16_t previous = subghz->idx_menu_chosen;
            if(count == 0) {
                subghz->idx_menu_chosen = 0;
            } else if(previous >= count) {
                subghz->idx_menu_chosen = count - 1;
            } else if(event.event == SubGhzCustomEventSceneReceiverInfoPrev && previous > 0) {
                subghz->idx_menu_chosen--;
            } else if(event.event == SubGhzCustomEventSceneReceiverInfoNext && previous + 1 < count) {
                subghz->idx_menu_chosen++;
            }
            const bool changed = previous != subghz->idx_menu_chosen;
            furi_mutex_release(subghz->history_mutex);
            if(changed) {
                subghz_txrx_reset_dynamic_and_custom_btns(subghz->txrx);
                subghz_scene_receiver_info_draw(subghz);
            }
            return true;
        } else if(event.event == SubGhzCustomEventSceneReceiverInfoMore) {
            scene_manager_next_scene(subghz->scene_manager, SubGhzSceneSignalInspector);
            return true;
        } else if(event.event == SubGhzCustomEventSceneReceiverInfoSats) {
            if(subghz->gps) {
                scene_manager_set_scene_state(subghz->scene_manager, SubGhzSceneShowGps, false);
                scene_manager_next_scene(subghz->scene_manager, SubGhzSceneShowGps);
                return true;
            } else {
                return false;
            }
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        // Poll before hopping; this screen has no device indicator to refresh.
        subghz_txrx_radio_device_poll_active(subghz->txrx);
        if(subghz_txrx_hopper_get_state(subghz->txrx) != SubGhzHopperStateOFF) {
            subghz_txrx_hopper_update(subghz->txrx, subghz->last_settings->hopping_threshold);
        }
        furi_mutex_acquire(subghz->history_mutex, FuriWaitForever);
        const uint16_t index = subghz->idx_menu_chosen;
        const uint16_t count = subghz_history_get_item(subghz->history);
        furi_mutex_release(subghz->history_mutex);
        subghz_view_receiver_info_set_index(subghz->subghz_receiver_info, index, count);

        switch(subghz->state_notifications) {
        case SubGhzNotificationStateTx:
            notification_message(subghz->notifications, &sequence_blink_magenta_10);
            break;
        case SubGhzNotificationStateRx:
            if(subghz->gps) {
                if(subghz->gps->satellites > 0) {
                    notification_message(subghz->notifications, &sequence_blink_green_10);
                } else {
                    notification_message(subghz->notifications, &sequence_blink_red_10);
                }
            } else {
                notification_message(subghz->notifications, &sequence_blink_cyan_10);
            }
            break;
        case SubGhzNotificationStateRxDone:
            notification_message(subghz->notifications, &sequence_blink_green_100);
            subghz->state_notifications = SubGhzNotificationStateRx;
            break;
        case SubGhzNotificationStateTxWait:
            // we wait until hardware TX finished and after stop TX and start RX, else just blink led
            if(!subghz_devices_is_async_complete_tx(subghz->txrx->radio_device)) {
                notification_message(subghz->notifications, &sequence_blink_magenta_10);
            } else {
                subghz_txrx_stop(subghz->txrx);
                // update screen
                subghz_scene_receiver_info_draw(subghz);

                subghz_scene_receiver_info_resume_rx(subghz);
            }
            break;
        default:
            break;
        }
    }
    return false;
}

void subghz_scene_receiver_info_on_exit(void* context) {
    SubGhz* subghz = context;

    // Left while sending: no release or tick follows, and Decode RAW does not stop the radio
    if((subghz->state_notifications == SubGhzNotificationStateTx) ||
       (subghz->state_notifications == SubGhzNotificationStateTxWait)) {
        subghz->state_notifications = SubGhzNotificationStateIDLE;
        subghz_txrx_stop(subghz->txrx);
    }

    subghz_view_receiver_info_reset(subghz->subghz_receiver_info);
    subghz_txrx_reset_dynamic_and_custom_btns(subghz->txrx);
}
