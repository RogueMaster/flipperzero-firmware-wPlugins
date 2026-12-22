#include "../seader_i.h"
#include "../uhf_settings_change.h"
#include <furi_hal_region.h>

static void seader_scene_uhf_settings_callback(void* context, uint32_t item) {
    Seader* seader = context;
    view_dispatcher_send_custom_event(seader->view_dispatcher, item);
}

static bool seader_scene_uhf_settings_apply(Seader* seader) {
    const bool applied = seader_uhf_session_begin(seader);
    seader_uhf_session_end(seader);
    return applied;
}

typedef struct {
    Seader* seader;
    SeaderUhfSettings previous;
    SeaderUhfSettings wanted;
} SeaderUhfSettingsEdit;

static bool seader_scene_uhf_settings_apply_profile(void* context, SeaderUhfProfile profile) {
    SeaderUhfSettingsEdit* edit = context;
    Seader* seader = edit->seader;
    seader->uhf_settings = profile == SeaderUhfProfilePrevious ? edit->previous : edit->wanted;
    if(profile == SeaderUhfProfileScanTrial)
        seader->uhf_settings.power_cdbm = edit->wanted.scan_power_cdbm;
    const bool applied = seader_scene_uhf_settings_apply(seader);
    seader->uhf_settings = edit->wanted;
    return applied;
}

static void
    seader_scene_uhf_settings_render(Seader* seader, uint32_t selected, const char* status) {
    Submenu* submenu = seader_get_submenu(seader);
    if(seader->uhf_settings_plugin) {
        seader->uhf_settings_plugin->render_menu(
            submenu,
            &seader->uhf_settings,
            seader_scene_uhf_settings_callback,
            seader,
            selected,
            seader->uhf_max_power_cdbm);
        if(status) submenu_set_header(submenu, status);
    } else {
        submenu_reset(submenu);
        submenu_set_header(submenu, "UHF Settings");
        submenu_add_item(
            submenu,
            "Settings unavailable",
            SeaderUhfSettingsItemCount,
            seader_scene_uhf_settings_callback,
            seader);
    }
    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewMenu);
}

void seader_scene_uhf_settings_on_enter(void* context) {
    Seader* seader = context;
    seader_uhf_session_end(seader);
    seader_uhf_settings_plugin_open(seader);
    seader_scene_uhf_settings_render(
        seader,
        scene_manager_get_scene_state(seader->scene_manager, SeaderSceneUhfSettings),
        NULL);
}

bool seader_scene_uhf_settings_on_event(void* context, SceneManagerEvent event) {
    Seader* seader = context;
    if(event.type != SceneManagerEventTypeCustom || !seader->uhf_settings_plugin ||
       event.event >= SeaderUhfSettingsItemCount)
        return false;

    SeaderUhfSettingsEdit edit = {.seader = seader, .previous = seader->uhf_settings};
    const uint32_t selected = event.event;
    scene_manager_set_scene_state(seader->scene_manager, SeaderSceneUhfSettings, selected);
    if(!seader->uhf_settings_plugin->select(
           &seader->uhf_settings,
           (SeaderUhfSettingsItem)selected,
           furi_hal_region_get_name(),
           seader->uhf_max_power_cdbm))
        return true;
    edit.wanted = seader->uhf_settings;

    submenu_set_header(seader_get_submenu(seader), "Applying UHF...");
    furi_delay_ms(20U);
    /* The settings and UHF plugins have separate lifetimes and never overlap. */
    seader_uhf_settings_plugin_close(seader);
    const SeaderUhfSettingsChange change = seader_uhf_settings_change(
        selected == SeaderUhfSettingsItemScanPower,
        seader_scene_uhf_settings_apply_profile,
        &edit);
    const char* status = NULL;
    if(change != SeaderUhfSettingsChangeApplied) {
        seader->uhf_settings = edit.previous;
        status = change == SeaderUhfSettingsChangeRejected ? "UHF apply failed" :
                                                             "UHF restore failed";
        notification_message(seader->notifications, &sequence_error);
    } else if(
        !seader_uhf_settings_plugin_open(seader) ||
        !seader->uhf_settings_plugin->save(&seader->uhf_settings)) {
        seader_uhf_settings_plugin_close(seader);
        seader->uhf_settings = edit.previous;
        const bool restored = seader_scene_uhf_settings_apply(seader);
        const bool saved = seader_uhf_settings_plugin_open(seader) &&
                           seader->uhf_settings_plugin->save(&edit.previous);
        status = restored && saved ? "UHF save failed" : "UHF restore failed";
        notification_message(seader->notifications, &sequence_error);
    }
    seader_uhf_settings_plugin_open(seader);
    seader_scene_uhf_settings_render(seader, selected, status);
    return true;
}

void seader_scene_uhf_settings_on_exit(void* context) {
    Seader* seader = context;
    if(seader->submenu) submenu_reset(seader->submenu);
    seader_uhf_settings_plugin_close(seader);
}
