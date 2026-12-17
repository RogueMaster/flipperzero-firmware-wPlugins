#include "../uhf_app_i.h"
#include <dolphin/dolphin.h>

/*
 *  ┌ 3 tags | RSSI dBm ─────┐   One row per EPC: its first and last 2 bytes
 *  │ E280..1234  -41        │   and the live RSSI (closer to 0 = closer,
 *  │ E280..5678  -63        │   "--" = out of range). The unit is in the
 *  │ 3000..5B6A  --         │   header: rows have no room. How often a tag
 *  └────────────────────────┘   was read shows under More -> Info.
 *  OK reads the highlighted tag in full; Back stops scanning.
 */

// EPC bytes shown at each end of a row; the tail is what tends to differ between tags
#define UHF_READ_MULTIPLE_HEAD_BYTES    2
#define UHF_READ_MULTIPLE_TAIL_BYTES    2
// Refresh the rows every N ticks (100 ms each) so the RSSI looks live
#define UHF_READ_MULTIPLE_REFRESH_TICKS 2

static size_t uhf_read_multiple_rows; // rows currently in the submenu
static uint32_t uhf_read_multiple_ticks;
static uint32_t uhf_read_multiple_selected;

static void uhf_scene_read_multiple_worker_callback(UHFWorkerEvent event, void* ctx) {
    UHFApp* uhf_app = ctx;
    if(event == UHFWorkerEventCardDetected) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, UHFCustomEventTagListChanged);
    }
}

static void uhf_scene_read_multiple_submenu_callback(void* ctx, uint32_t index) {
    UHFApp* uhf_app = ctx;
    view_dispatcher_send_custom_event(uhf_app->view_dispatcher, index);
}

static void uhf_scene_read_multiple_cat_hex(FuriString* out, const uint8_t* data, size_t size) {
    for(size_t i = 0; i < size; i++) {
        // a space between 16-bit words, matching how EPCs are shown elsewhere
        furi_string_cat_printf(out, (i && i % 2 == 0) ? " %02X" : "%02X", data[i]);
    }
}

static void uhf_scene_read_multiple_format_label(FuriString* out, const UHFTagListEntry* entry) {
    const UHFEpc* epc = &entry->epc;
    furi_string_reset(out);
    if(!epc->size) {
        furi_string_cat_str(out, "(no EPC)");
    } else if(epc->size <= UHF_READ_MULTIPLE_HEAD_BYTES + UHF_READ_MULTIPLE_TAIL_BYTES) {
        uhf_scene_read_multiple_cat_hex(out, epc->data, epc->size);
    } else {
        uhf_scene_read_multiple_cat_hex(out, epc->data, UHF_READ_MULTIPLE_HEAD_BYTES);
        furi_string_cat_str(out, "..");
        uhf_scene_read_multiple_cat_hex(
            out,
            epc->data + epc->size - UHF_READ_MULTIPLE_TAIL_BYTES,
            UHF_READ_MULTIPLE_TAIL_BYTES);
    }
    if(uhf_tag_list_entry_is_live(entry)) {
        furi_string_cat_printf(out, "  %d", entry->rssi);
    } else {
        furi_string_cat_str(out, "  --");
    }
}

// Add rows for new tags, update read counts and the header.
static void uhf_scene_read_multiple_refresh(UHFApp* uhf_app) {
    UHFTagList* list = uhf_app->worker->tag_list;
    Submenu* submenu = uhf_app->submenu;
    FuriString* text = furi_string_alloc();
    UHFTagListEntry entry;

    size_t count = uhf_tag_list_get_count(list);
    for(size_t i = 0; i < count && uhf_tag_list_get(list, i, &entry); i++) {
        uhf_scene_read_multiple_format_label(text, &entry);
        if(i < uhf_read_multiple_rows) {
            submenu_change_item_label(submenu, i, furi_string_get_cstr(text));
        } else {
            submenu_add_item(
                submenu,
                furi_string_get_cstr(text),
                i,
                uhf_scene_read_multiple_submenu_callback,
                uhf_app);
            uhf_read_multiple_rows++;
        }
    }

    if(count == 0) {
        furi_string_set(text, "Scanning for tags...");
    } else {
        // the rows' numbers are RSSI in dBm; there's no room to say so on each row
        furi_string_printf(
            text,
            "%u tag%s%s | RSSI dBm",
            (unsigned)count,
            count == 1 ? "" : "s",
            count >= UHF_TAG_LIST_MAX ? " max" : "");
    }
    submenu_set_header(submenu, furi_string_get_cstr(text));
    furi_string_free(text);
}

void uhf_scene_read_multiple_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;

    if(scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneReadMultiple) ==
       UHFReadMultipleFresh) {
        uhf_tag_list_reset(uhf_app->worker->tag_list);
        uhf_read_multiple_selected = 0;
        scene_manager_set_scene_state(
            uhf_app->scene_manager, UHFSceneReadMultiple, UHFReadMultipleResume);
        dolphin_deed(DolphinDeedNfcRead);
    }

    uhf_read_multiple_rows = 0;
    uhf_read_multiple_ticks = 0;
    uhf_scene_read_multiple_refresh(uhf_app);
    submenu_set_selected_item(uhf_app->submenu, uhf_read_multiple_selected);
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewMenu);

    uhf_worker_start(
        uhf_app->worker,
        UHFWorkerStateDetectMultiple,
        uhf_scene_read_multiple_worker_callback,
        uhf_app);
    uhf_blink_start(uhf_app);
}

bool uhf_scene_read_multiple_on_event(void* ctx, SceneManagerEvent event) {
    UHFApp* uhf_app = ctx;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeTick) {
        if(++uhf_read_multiple_ticks >= UHF_READ_MULTIPLE_REFRESH_TICKS) {
            uhf_read_multiple_ticks = 0;
            uhf_scene_read_multiple_refresh(uhf_app);
        }
    } else if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == UHFCustomEventTagListChanged) {
            if(uhf_read_multiple_rows == 0) {
                notification_message(uhf_app->notifications, &sequence_single_vibro);
            }
            uhf_scene_read_multiple_refresh(uhf_app);
            consumed = true;
        } else if(event.event < UHF_TAG_LIST_MAX) {
            UHFTagListEntry entry;
            if(uhf_tag_list_get(uhf_app->worker->tag_list, event.event, &entry)) {
                uhf_read_multiple_selected = event.event;
                uhf_worker_set_target(uhf_app->worker, &entry.epc);
                scene_manager_set_scene_state(
                    uhf_app->scene_manager, UHFSceneReadTag, UHFReadModeSelected);
                scene_manager_next_scene(uhf_app->scene_manager, UHFSceneReadTag);
            }
            consumed = true;
        }
    }
    // Back is left unconsumed and returns to the main menu
    return consumed;
}

void uhf_scene_read_multiple_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    // Stop worker (it sends the stop-polling command before exiting)
    uhf_worker_stop(uhf_app->worker);
    uhf_blink_stop(uhf_app);
    submenu_reset(uhf_app->submenu);
}
