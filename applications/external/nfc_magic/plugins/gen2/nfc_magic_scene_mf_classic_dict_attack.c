#include "../../nfc_magic_app_i.h"
#include "../../helpers/nfc_magic_plan.h"

#include <dolphin/dolphin.h>
#include <lib/nfc/protocols/mf_classic/mf_classic_poller.h>

#define TAG "NfcMagicMfClassicDictAttack"

// The cache holds at most one key A and one key B per sector, so a sector is worth two tries.
#define DICT_ATTACK_CACHE_KEYS_PER_SECTOR (2)

// Half a second. A card that lies still answers a new phase well before that.
#define DICT_ATTACK_TICKS_TO_CARD (5)

// Declared in chain order: prepare_view walks it forwards, eliding any phase whose key source is
// missing or empty, and on_event advances by one. Keep the order and the chain follows.
typedef enum {
    DictAttackStateKeyCacheInProgress,
    DictAttackStateUserDictInProgress,
    DictAttackStateSystemDictInProgress,
} DictAttackState;

// The dict attack owns exactly one key source at a time: a KeysDict for a dictionary phase, a
// MfcKeyCache for the key cache phase. Freeing through here and dropping the pointer keeps the phase
// chain and the scene's on_exit from freeing the same one twice.
static void nfc_dict_attack_free_keys(NfcMagicApp* instance) {
    furi_assert(instance);

    if(instance->nfc_dict_context.dict) {
        keys_dict_free(instance->nfc_dict_context.dict);
        instance->nfc_dict_context.dict = NULL;
    }
    if(instance->nfc_dict_context.key_cache) {
        mfc_key_cache_free(instance->nfc_dict_context.key_cache);
        instance->nfc_dict_context.key_cache = NULL;
    }
}

// Key source for the phase in progress. The cache answers only for the sector the poller is on:
// key A, then key B, then nothing, which is what moves the poller to the next sector. In this mode
// NextSector is the poller's only sector move, and both the NextSector and DataUpdate handlers
// carry that same poller field into current_sector, so it is the sector being asked about. Cached
// keys go out through RequestKey rather than into target_dev precisely so the poller has to
// authenticate with each one; see the on_enter comment below for what pre-found keys cost.
static bool nfc_dict_attack_get_next_key(NfcMagicApp* instance, MfClassicKey* key) {
    NfcMagicAppMfClassicDictAttackContext* dict_ctx = &instance->nfc_dict_context;

    if(dict_ctx->key_cache == NULL) {
        return keys_dict_get_next_key(dict_ctx->dict, key->data, sizeof(MfClassicKey));
    }

    while(dict_ctx->cache_key_index < DICT_ATTACK_CACHE_KEYS_PER_SECTOR) {
        const bool serve_key_a = (dict_ctx->cache_key_index++ == 0);
        const MfClassicKeyType key_type = serve_key_a ? MfClassicKeyTypeA : MfClassicKeyTypeB;
        if(mfc_key_cache_get_key(dict_ctx->key_cache, dict_ctx->current_sector, key_type, key)) {
            return true;
        }
    }

    return false;
}

// A dictionary is walked from the top for every sector and every key-attack return, so it gets
// rewound at both. The cache cursor is not: see the NextSector handler.
static void nfc_dict_attack_rewind_dict(NfcMagicApp* instance) {
    if(instance->nfc_dict_context.dict != NULL) {
        keys_dict_rewind(instance->nfc_dict_context.dict);
    }
}

// Whether the attack already settled a UID write either way: block 0 can take the new UID, or the
// card can never take it. More keys can still turn Locked into Ready, so that one isn't settled.
static bool
    nfc_dict_attack_uid_write_settled(const NfcMagicApp* instance, const MfClassicData* data) {
    const Gen2UidWriteStatus status = gen2_check_uid_write(data, instance->new_uid_len);
    return status == Gen2UidWriteReady || status == Gen2UidWriteWrongCard;
}

NfcCommand nfc_dict_attack_worker_callback(NfcGenericEvent event, void* context) {
    furi_assert(context);
    furi_assert(event.event_data);
    furi_assert(event.instance);
    furi_assert(event.protocol == NfcProtocolMfClassic);

    NfcCommand command = NfcCommandContinue;
    MfClassicPollerEvent* mfc_event = event.event_data;

    NfcMagicApp* instance = context;

    // Until it has asked for the mode, the poller of a new phase has none of the keys found so far
    if(!instance->nfc_dict_context.is_phase_running &&
       mfc_event->type != MfClassicPollerEventTypeCardDetected &&
       mfc_event->type != MfClassicPollerEventTypeCardLost &&
       mfc_event->type != MfClassicPollerEventTypeRequestMode) {
        instance->nfc_dict_context.is_phase_running = true;
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventDictAttackDataUpdate);
    }

    // A UID write stops as soon as it is settled: after a sector read (KeyAttackStart) or before
    // the next key is tried (RequestKey), two events whose command the poller honours. Otherwise a
    // write that key A already allows would wait for the whole dictionary to fail at key B.
    if(instance->write_uid_mode &&
       (mfc_event->type == MfClassicPollerEventTypeKeyAttackStart ||
        mfc_event->type == MfClassicPollerEventTypeRequestKey) &&
       nfc_dict_attack_uid_write_settled(instance, nfc_poller_get_data(instance->poller))) {
        if(mfc_event->type == MfClassicPollerEventTypeRequestKey) {
            mfc_event->data->key_request_data.key_provided = false;
        }
        nfc_device_set_data(
            instance->target_dev, NfcProtocolMfClassic, nfc_poller_get_data(instance->poller));
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventDictAttackComplete);
        return NfcCommandStop;
    }

    if(mfc_event->type == MfClassicPollerEventTypeCardDetected) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventCardDetected);
    } else if(mfc_event->type == MfClassicPollerEventTypeCardLost) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventCardLost);
    } else if(mfc_event->type == MfClassicPollerEventTypeRequestMode) {
        const MfClassicData* mfc_data = nfc_poller_get_data(instance->poller);

        if(nfc_device_get_protocol(instance->target_dev) == NfcProtocolInvalid) {
            FURI_LOG_D(TAG, "Setting MFC data to target device");
            nfc_device_set_data(instance->target_dev, NfcProtocolMfClassic, mfc_data);
        } else {
            FURI_LOG_D(TAG, "MFC data already set to target device");
            mfc_data = nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic);
        }

        FURI_LOG_D(TAG, "MFC type: %d", mfc_data->type);
        mfc_event->data->poller_mode.mode = MfClassicPollerModeDictAttackStandard;
        mfc_event->data->poller_mode.data = mfc_data;
        instance->nfc_dict_context.sectors_total =
            mf_classic_get_total_sectors_num(mfc_data->type);
        FURI_LOG_D(TAG, "Total sectors: %d", mf_classic_get_total_sectors_num(mfc_data->type));
        mf_classic_get_read_sectors_and_keys(
            mfc_data,
            &instance->nfc_dict_context.sectors_read,
            &instance->nfc_dict_context.keys_found);
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventDictAttackDataUpdate);
    } else if(mfc_event->type == MfClassicPollerEventTypeRequestKey) {
        MfClassicKey key = {};
        if(nfc_dict_attack_get_next_key(instance, &key)) {
            mfc_event->data->key_request_data.key = key;
            mfc_event->data->key_request_data.key_provided = true;
            instance->nfc_dict_context.dict_keys_current++;
            if(instance->nfc_dict_context.dict_keys_current % 10 == 0) {
                view_dispatcher_send_custom_event(
                    instance->view_dispatcher, NfcMagicAppCustomEventDictAttackDataUpdate);
            }
        } else {
            mfc_event->data->key_request_data.key_provided = false;
        }
    } else if(mfc_event->type == MfClassicPollerEventTypeDataUpdate) {
        MfClassicPollerEventDataUpdate* data_update = &mfc_event->data->data_update;
        instance->nfc_dict_context.sectors_read = data_update->sectors_read;
        instance->nfc_dict_context.keys_found = data_update->keys_found;
        instance->nfc_dict_context.current_sector = data_update->current_sector;
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventDictAttackDataUpdate);
    } else if(mfc_event->type == MfClassicPollerEventTypeNextSector && instance->write_uid_mode) {
        // A UID lives in block 0, so sector 0 is all this pass needs: the poller leaving it ends
        // the pass, sparing a full card's worth of dictionary walks. Whether the keys found are
        // enough, or the next phase has to try sector 0 again, is the scene's call.
        const MfClassicData* mfc_data = nfc_poller_get_data(instance->poller);
        nfc_device_set_data(instance->target_dev, NfcProtocolMfClassic, mfc_data);
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventDictAttackComplete);
        command = NfcCommandStop;
    } else if(mfc_event->type == MfClassicPollerEventTypeNextSector) {
        nfc_dict_attack_rewind_dict(instance);
        // The cache cursor is per-sector, and this is the only event that moves the sector. A key
        // attack returns the poller to the same one, so rewinding there would re-offer a key it
        // already tried and buy one more failed auth (~10 ms of radio) per sector.
        instance->nfc_dict_context.cache_key_index = 0;
        instance->nfc_dict_context.dict_keys_current = 0;
        instance->nfc_dict_context.current_sector =
            mfc_event->data->next_sector_data.current_sector;
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventDictAttackDataUpdate);
    } else if(mfc_event->type == MfClassicPollerEventTypeFoundKeyA) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventDictAttackDataUpdate);
    } else if(mfc_event->type == MfClassicPollerEventTypeFoundKeyB) {
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventDictAttackDataUpdate);
    } else if(mfc_event->type == MfClassicPollerEventTypeKeyAttackStart) {
        instance->nfc_dict_context.key_attack_current_sector =
            mfc_event->data->key_attack_data.current_sector;
        instance->nfc_dict_context.is_key_attack = true;
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventDictAttackDataUpdate);
    } else if(mfc_event->type == MfClassicPollerEventTypeKeyAttackStop) {
        nfc_dict_attack_rewind_dict(instance);
        instance->nfc_dict_context.is_key_attack = false;
        instance->nfc_dict_context.dict_keys_current = 0;
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventDictAttackDataUpdate);
    } else if(mfc_event->type == MfClassicPollerEventTypeSuccess) {
        const MfClassicData* mfc_data = nfc_poller_get_data(instance->poller);
        nfc_device_set_data(instance->target_dev, NfcProtocolMfClassic, mfc_data);
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicAppCustomEventDictAttackComplete);
        command = NfcCommandStop;
    }

    return command;
}

static void nfc_magic_scene_mf_classic_dict_attack_update_view(NfcMagicApp* instance) {
    static const char* const phase_names[] = {
        [DictAttackStateKeyCacheInProgress] = "Saved keys",
        [DictAttackStateUserDictInProgress] = "User list",
        [DictAttackStateSystemDictInProgress] = "System list",
    };
    const NfcMagicAppMfClassicDictAttackContext* mfc_dict = &instance->nfc_dict_context;

    // Until the card answers there is nothing to count, so on_enter's request for it stays
    if(mfc_dict->sectors_total == 0) return;

    const MagicScreen screen = mfc_dict->is_card_lost ? MagicScreenMessage : MagicScreenKeySearch;
    const bool is_shown = (magic_view_get_screen(instance->magic_view) == screen);

    const uint32_t state =
        scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneMfClassicDictAttack);
    MagicModel* model =
        nfc_magic_app_open_screen(instance, screen, "Key search", phase_names[state]);
    model->left = "Stop";
    if(mfc_dict->is_phase_running || mfc_dict->is_card_lost) model->ok = "Skip";
    if(mfc_dict->is_card_lost) {
        magic_model_set_message(
            model, InkGlyphUnknown, "Card lost", "Hold it to the back,", "the search goes on");
    } else {
        model->search.reuse = mfc_dict->is_key_attack;
        model->search.sector = mfc_dict->is_key_attack ? mfc_dict->key_attack_current_sector :
                                                         mfc_dict->current_sector;
        model->search.key = mfc_dict->dict_keys_current;
        model->search.keys_listed = mfc_dict->dict_keys_total;
        model->search.keys_found = mfc_dict->keys_found;
        model->search.sectors_read = mfc_dict->sectors_read;
        model->search.sectors_total = mfc_dict->sectors_total;
    }

    if(is_shown) {
        magic_view_commit(instance->magic_view);
    } else {
        nfc_magic_app_show_screen(instance);
    }
}

static void nfc_magic_scene_mf_classic_dict_attack_prepare_view(NfcMagicApp* instance) {
    uint32_t state =
        scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneMfClassicDictAttack);
    if(state == DictAttackStateKeyCacheInProgress) {
        // A magic clone carries the original's UID, so the NFC app's cache entry for the original
        // is this card's keys as well -- and for a static encrypted nonce tag it is the only place
        // they exist, since neither shared dictionary ever sees them. A miss skips the phase
        // outright (no header, no poller pass), so a card that was never saved in the NFC app, and
        // one that never activated and so has no UID at all, run exactly as they did before.
        instance->nfc_dict_context.key_cache =
            mfc_key_cache_load(instance->storage, instance->card_uid, instance->card_uid_len);
        if(instance->nfc_dict_context.key_cache == NULL) {
            state = DictAttackStateUserDictInProgress;
        }
    }
    if(state == DictAttackStateUserDictInProgress) {
        do {
            if(!keys_dict_check_presence(NFC_APP_MF_CLASSIC_DICT_USER_PATH)) {
                state = DictAttackStateSystemDictInProgress;
                break;
            }

            instance->nfc_dict_context.dict = keys_dict_alloc(
                NFC_APP_MF_CLASSIC_DICT_USER_PATH, KeysDictModeOpenAlways, sizeof(MfClassicKey));
            if(keys_dict_get_total_keys(instance->nfc_dict_context.dict) == 0) {
                keys_dict_free(instance->nfc_dict_context.dict);
                state = DictAttackStateSystemDictInProgress;
                break;
            }
        } while(false);
    }
    if(state == DictAttackStateSystemDictInProgress) {
        instance->nfc_dict_context.dict = keys_dict_alloc(
            NFC_APP_MF_CLASSIC_DICT_SYSTEM_PATH, KeysDictModeOpenExisting, sizeof(MfClassicKey));
    }

    // The cache offers at most an A/B pair for the sector in hand, so the bar is fixed to that
    // pair rather than to the length of a dictionary it doesn't have.
    instance->nfc_dict_context.dict_keys_total =
        (instance->nfc_dict_context.key_cache != NULL) ?
            DICT_ATTACK_CACHE_KEYS_PER_SECTOR :
            keys_dict_get_total_keys(instance->nfc_dict_context.dict);
    instance->nfc_dict_context.dict_keys_current = 0;
    instance->nfc_dict_context.cache_key_index = 0;

    scene_manager_set_scene_state(
        instance->scene_manager, NfcMagicSceneMfClassicDictAttack, state);
    nfc_magic_scene_mf_classic_dict_attack_update_view(instance);

    // The worker thread picks its key source off key_cache, on_event picks the phase off the
    // scene state, and this is the only place both are written -- an early return here splits them.
    furi_assert(
        (instance->nfc_dict_context.key_cache != NULL) ==
        (state == DictAttackStateKeyCacheInProgress));
}

// Hand the scene to the next phase. Each phase runs its own poller pass, and prepare_view drops
// a phase whose key source is missing or empty, so the chain is key cache -> user dict -> system
// dict with either of the first two elided.
static void nfc_magic_scene_mf_classic_dict_attack_start_phase(
    NfcMagicApp* instance,
    DictAttackState next_state) {
    nfc_poller_stop(instance->poller);
    nfc_poller_free(instance->poller);
    nfc_dict_attack_free_keys(instance);
    instance->nfc_dict_context.is_phase_running = false;
    instance->nfc_dict_context.is_key_attack = false;
    instance->nfc_dict_context.current_sector = 0;
    // The new poller reports a lost card only once it has seen it
    instance->nfc_dict_context.ticks_to_card = DICT_ATTACK_TICKS_TO_CARD;
    scene_manager_set_scene_state(
        instance->scene_manager, NfcMagicSceneMfClassicDictAttack, next_state);
    nfc_magic_scene_mf_classic_dict_attack_prepare_view(instance);
    instance->poller = nfc_poller_alloc(instance->nfc, NfcProtocolMfClassic);
    nfc_poller_start(instance->poller, nfc_dict_attack_worker_callback, instance);
}

void nfc_magic_scene_mf_classic_dict_attack_on_enter(void* context) {
    NfcMagicApp* instance = context;

    // Re-read the card fresh each op. The dict attack seeds the poller from target_dev and the
    // poller trusts pre-found keys (skips re-auth), so keys cached by a prior write/wipe would be
    // replayed -- writing/wiping with the wrong keys. Runs once per op, so the phase chain's own
    // reuse below (target_dev carried between passes) is unaffected.
    nfc_device_clear(instance->target_dev);

    scene_manager_set_scene_state(
        instance->scene_manager,
        NfcMagicSceneMfClassicDictAttack,
        DictAttackStateKeyCacheInProgress);
    nfc_magic_app_show_card_search(instance, true);
    nfc_magic_scene_mf_classic_dict_attack_prepare_view(instance);
    nfc_magic_app_blink_start(instance);
    notification_message(instance->notifications, &sequence_display_backlight_enforce_on);

    instance->poller = nfc_poller_alloc(instance->nfc, NfcProtocolMfClassic);
    nfc_poller_start(instance->poller, nfc_dict_attack_worker_callback, instance);
}

static void nfc_magic_scene_mf_classic_dict_attack_notify_read(NfcMagicApp* instance) {
    if(mf_classic_is_card_read(nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic))) {
        notification_message(instance->notifications, &sequence_success);
    } else {
        notification_message(instance->notifications, &sequence_semi_success);
    }
}

// A UID write skips the question about the whole card and a whole dump: only sector 0 matters here,
// and a failure says which way it fell short.
static void nfc_magic_scene_mf_classic_dict_attack_proceed_to_write_uid(NfcMagicApp* instance) {
    const MfClassicData* target = nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic);

    switch(gen2_check_uid_write(target, instance->new_uid_len)) {
    case Gen2UidWriteReady:
        scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWrite);
        break;
    case Gen2UidWriteNotRead:
        nfc_magic_app_show_fail(instance, NfcMagicFailReasonUidNotRead);
        break;
    case Gen2UidWriteLocked:
        nfc_magic_app_show_fail(instance, NfcMagicFailReasonUidLocked);
        break;
    case Gen2UidWriteWrongCard:
        nfc_magic_app_show_fail(instance, NfcMagicFailReasonUidWrongCard);
        break;
    }
}

static void nfc_magic_scene_mf_classic_dict_attack_proceed_to_write(NfcMagicApp* instance) {
    if(instance->write_uid_mode) {
        nfc_magic_scene_mf_classic_dict_attack_proceed_to_write_uid(instance);
        return;
    }

    const bool is_wipe = instance->gen2_poller_is_wipe_mode;
    const MfcWritePlan plan = nfc_magic_plan_make(instance, is_wipe);
    const uint16_t kept = mfc_write_plan_get_kept(&plan);

    // Every block needs a key, so without one that opens it the run can only fail. Skip the question
    // (which implies a workable "proceed") and report the real reason directly -- ahead of the
    // read-success cue/deed below, which would otherwise chirp success on a dead run.
    if(instance->nfc_dict_context.keys_found == 0) {
        nfc_magic_app_show_fail(
            instance, is_wipe ? NfcMagicFailReasonWipeNoKeys : NfcMagicFailReasonWriteNoKeys);
        return;
    }
    if(kept == plan.blocks_total) {
        nfc_magic_app_show_fail(
            instance, is_wipe ? NfcMagicFailReasonWipeNoBlocks : NfcMagicFailReasonWriteNoBlocks);
        return;
    }

    nfc_magic_scene_mf_classic_dict_attack_notify_read(instance);
    dolphin_deed(DolphinDeedNfcReadSuccess);

    if(is_wipe) {
        scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWipeConfirm);
    } else if(kept || instance->protocol != NfcMagicProtocolGen2) {
        // A plain MIFARE Classic card is always asked about: nothing so far has told whether its
        // block 0 can be written
        scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWriteConfirm);
    } else {
        scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWrite);
    }
}

// One statement of the chain: the enum's order is the phase order, and there is nothing left to
// look for once every sector is read and both its keys are known. Stopping there matters because
// each further phase restarts the poller and reloads its dictionary -- the system one is ~67 KB
// read on this thread -- which a cache hit that finished the card would otherwise pay for twice.
// Only the cache phase can finish a card outright, so the dictionary chain is unchanged. A UID
// write is the exception: any phase ends the chain once the UID write is settled.
static void nfc_magic_scene_mf_classic_dict_attack_advance(NfcMagicApp* instance, uint32_t state) {
    const MfClassicData* target = nfc_device_get_data(instance->target_dev, NfcProtocolMfClassic);
    // A UID write is done once it is settled, whichever phase got it there.
    const bool done =
        instance->write_uid_mode ?
            nfc_dict_attack_uid_write_settled(instance, target) :
            ((state == DictAttackStateKeyCacheInProgress) && mf_classic_is_card_read(target));

    if(state == DictAttackStateSystemDictInProgress || done) {
        nfc_magic_scene_mf_classic_dict_attack_proceed_to_write(instance);
    } else {
        nfc_magic_scene_mf_classic_dict_attack_start_phase(instance, (DictAttackState)(state + 1));
    }
}

bool nfc_magic_scene_mf_classic_dict_attack_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    NfcMagicAppMfClassicDictAttackContext* dict_ctx = &instance->nfc_dict_context;
    bool consumed = false;

    uint32_t state =
        scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneMfClassicDictAttack);
    if(event.type == SceneManagerEventTypeCustom) {
        const bool is_phase_running = dict_ctx->is_phase_running;
        if(event.event == NfcMagicAppCustomEventDictAttackComplete) {
            // One of a phase that was skipped in the meantime isn't about this one
            if(is_phase_running) nfc_magic_scene_mf_classic_dict_attack_advance(instance, state);
            consumed = true;
        } else if(
            event.event == NfcMagicAppCustomEventCardDetected ||
            event.event == NfcMagicAppCustomEventCardLost) {
            dict_ctx->is_card_lost = (event.event == NfcMagicAppCustomEventCardLost);
            dict_ctx->ticks_to_card = 0;
            nfc_magic_scene_mf_classic_dict_attack_update_view(instance);
            consumed = true;
        } else if(event.event == NfcMagicAppCustomEventDictAttackDataUpdate) {
            nfc_magic_scene_mf_classic_dict_attack_update_view(instance);
            consumed = true;
        } else if(event.event == MagicViewEventOk) {
            if(is_phase_running) {
                nfc_device_set_data(
                    instance->target_dev,
                    NfcProtocolMfClassic,
                    nfc_poller_get_data(instance->poller));
            }
            if(dict_ctx->is_card_lost) {
                // Skipping once the card is gone means the user is done, not that they want the
                // next phase started on a card that isn't there.
                nfc_magic_scene_mf_classic_dict_attack_proceed_to_write(instance);
            } else if(is_phase_running) {
                // Not so on the second press of two quick ones: the next phase has just begun
                nfc_magic_scene_mf_classic_dict_attack_advance(instance, state);
            }
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        if(dict_ctx->ticks_to_card && --dict_ctx->ticks_to_card == 0) {
            dict_ctx->is_card_lost = true;
            nfc_magic_scene_mf_classic_dict_attack_update_view(instance);
        }
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_mf_classic_dict_attack_on_exit(void* context) {
    NfcMagicApp* instance = context;

    nfc_poller_stop(instance->poller);
    nfc_poller_free(instance->poller);

    scene_manager_set_scene_state(
        instance->scene_manager,
        NfcMagicSceneMfClassicDictAttack,
        DictAttackStateKeyCacheInProgress);

    nfc_dict_attack_free_keys(instance);

    memset(&instance->nfc_dict_context, 0, sizeof(instance->nfc_dict_context));

    nfc_magic_app_blink_stop(instance);
    notification_message(instance->notifications, &sequence_display_backlight_enforce_auto);
}
