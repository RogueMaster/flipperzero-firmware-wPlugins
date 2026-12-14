#include "scene_action_create_playlist.h"
#include "quac.h"
#include "scenes.h"
#include "../actions/playlist_limits.h"
#include "../actions/playlist_playback.h"

#include <toolbox/path.h>
#include <toolbox/stream/file_stream.h>

ARRAY_DEF(PlaylistEntryArray, FuriString*, FURI_STRING_OPLIST);

typedef enum {
    PlaylistMenu,
    PlaylistName,
    PlaylistPause,
    PlaylistEntryMenu,
} PlaylistMode;

enum {
    // Lower values are entry indices.
    PlaylistAddSignal = PLAYLIST_MAX_ENTRIES,
    PlaylistAddPause,
    PlaylistSave,
    PlaylistTextDone,
    PlaylistMoveUp,
    PlaylistMoveDown,
    PlaylistChangePause,
    PlaylistRemoveEntry,
    PlaylistBackToMenu,
};

struct PlaylistDraft {
    PlaylistEntryArray_t entries;
    FuriString* browser_path;
    FuriString* path;
    size_t bytes; // Serialized size, including one newline per entry
    size_t selected;
    bool dirty;
    PlaylistMode mode;
};

static bool
    playlist_set_entry(struct PlaylistDraft* draft, FuriString* previous, FuriString* entry) {
    if(!previous && PlaylistEntryArray_size(draft->entries) >= PLAYLIST_MAX_ENTRIES) return false;
    size_t bytes = draft->bytes + furi_string_size(entry) + 1;
    if(previous) bytes -= furi_string_size(previous) + 1;
    if(bytes > PLAYLIST_MAX_BYTES) return false;

    if(previous) {
        if(!strcmp(furi_string_get_cstr(previous), furi_string_get_cstr(entry))) return true;
        furi_string_set(previous, entry);
    } else {
        PlaylistEntryArray_push_back(draft->entries, entry);
    }
    draft->bytes = bytes;
    draft->dirty = true;
    return true;
}

static const char* playlist_pause_value(const FuriString* entry) {
    const char* text = furi_string_get_cstr(entry);
    text += strspn(text, " \t");
    if(!strncasecmp(text, "pause", 5) && (text[5] == ' ' || text[5] == '\t')) {
        return text + 5 + strspn(text + 5, " \t");
    }
    return NULL;
}

static void playlist_menu_callback(void* context, uint32_t index) {
    App* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

static void playlist_text_callback(void* context) {
    playlist_menu_callback(context, PlaylistTextDone);
}

static void playlist_show_menu(App* app) {
    struct PlaylistDraft* draft = app->playlist_draft;
    draft->mode = PlaylistMenu;
    text_input_reset(app->text_input);
    submenu_reset(app->sub_menu);
    submenu_set_header(
        app->sub_menu, furi_string_empty(draft->path) ? "New IR playlist" : "Edit IR playlist");

    FuriString* label = furi_string_alloc();
    for(size_t i = 0; i < PlaylistEntryArray_size(draft->entries); ++i) {
        FuriString* entry = *PlaylistEntryArray_get(draft->entries, i);
        if(furi_string_empty(entry)) {
            furi_string_printf(label, "%u. (Blank line)", (unsigned)i + 1);
        } else if(playlist_pause_value(entry)) {
            furi_string_printf(label, "%u. %s ms", (unsigned)i + 1, furi_string_get_cstr(entry));
        } else {
            const char* filename = strrchr(furi_string_get_cstr(entry), '/');
            furi_string_printf(
                label,
                "%u. %s",
                (unsigned)i + 1,
                filename ? filename + 1 : furi_string_get_cstr(entry));
            furi_string_replace_all_str(label, "\"", "");
        }
        submenu_add_item(
            app->sub_menu, furi_string_get_cstr(label), i, playlist_menu_callback, app);
    }
    furi_string_free(label);

    submenu_add_item(
        app->sub_menu, "Add IR Signal", PlaylistAddSignal, playlist_menu_callback, app);
    submenu_add_item(app->sub_menu, "Add Pause", PlaylistAddPause, playlist_menu_callback, app);
    submenu_add_item(app->sub_menu, "Save Playlist", PlaylistSave, playlist_menu_callback, app);
    submenu_set_selected_item(
        app->sub_menu,
        draft->selected < PlaylistEntryArray_size(draft->entries) ? draft->selected :
                                                                    PlaylistAddSignal);
    view_dispatcher_switch_to_view(app->view_dispatcher, QView_SubMenu);
}

static void playlist_show_entry(App* app) {
    struct PlaylistDraft* draft = app->playlist_draft;
    draft->mode = PlaylistEntryMenu;
    submenu_reset(app->sub_menu);
    submenu_set_header(app->sub_menu, "Playlist entry");
    if(draft->selected > 0) {
        submenu_add_item(app->sub_menu, "Move Up", PlaylistMoveUp, playlist_menu_callback, app);
    }
    if(draft->selected + 1 < PlaylistEntryArray_size(draft->entries)) {
        submenu_add_item(
            app->sub_menu, "Move Down", PlaylistMoveDown, playlist_menu_callback, app);
    }
    if(playlist_pause_value(*PlaylistEntryArray_get(draft->entries, draft->selected))) {
        submenu_add_item(
            app->sub_menu, "Change Pause", PlaylistChangePause, playlist_menu_callback, app);
    }
    submenu_add_item(app->sub_menu, "Remove", PlaylistRemoveEntry, playlist_menu_callback, app);
    submenu_add_item(app->sub_menu, "Back", PlaylistBackToMenu, playlist_menu_callback, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, QView_SubMenu);
}

static bool playlist_confirm(App* app, const char* header, const char* text) {
    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, header, 64, 0, AlignCenter, AlignTop);
    dialog_message_set_text(message, text, 64, 20, AlignCenter, AlignTop);
    dialog_message_set_buttons(message, "Cancel", NULL, "OK");
    bool confirmed = dialog_message_show(app->dialog, message) == DialogMessageButtonRight;
    dialog_message_free(message);
    return confirmed;
}

static void playlist_add_signal(App* app) {
    struct PlaylistDraft* draft = app->playlist_draft;
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, ".ir", NULL);
    options.base_path = STORAGE_EXT_PATH_PREFIX;
    options.skip_assets = true;
    options.hide_dot_files = !app->settings.show_hidden;

    if(dialog_file_browser_show(app->dialog, draft->browser_path, draft->browser_path, &options)) {
        const char* path = furi_string_get_cstr(draft->browser_path);
        if(strcspn(path, "\"\r\n") != strlen(path) ||
           !furi_string_end_with_str(draft->browser_path, ".ir")) {
            dialog_message_show_storage_error(app->dialog, "Unsupported signal path");
        } else {
            FuriString* entry =
                furi_string_alloc_printf(strchr(path, ' ') ? "\"%s\"" : "%s", path);
            if(!playlist_set_entry(draft, NULL, entry)) {
                dialog_message_show_storage_error(app->dialog, PLAYLIST_LIMIT_ERROR);
            }
            furi_string_free(entry);
        }
    }
    draft->selected = SIZE_MAX;
    playlist_show_menu(app);
}

static bool playlist_text_validator(const char* text, FuriString* error, void* context) {
    App* app = context;
    if(app->playlist_draft->mode == PlaylistPause) {
        if(!playlist_positive_number(text)) {
            furi_string_set_str(error, "Enter milliseconds\nfrom 1 to 4294967295");
            return false;
        }
    } else {
        size_t length = strlen(text);
        if(!length || text[0] == '.' || text[0] == ' ' || text[length - 1] == '.' ||
           text[length - 1] == ' ' || strcspn(text, "/\\:*?\"<>|\r\n") != length ||
           !path_contains_only_ascii(text)) {
            furi_string_set_str(
                error, "Enter a valid name\nwithout a leading dot\nor path separators");
            return false;
        }
    }
    return true;
}

static void playlist_show_text(App* app, PlaylistMode mode) {
    app->playlist_draft->mode = mode;
    text_input_reset(app->text_input);
    text_input_set_header_text(
        app->text_input, mode == PlaylistPause ? "Pause (milliseconds):" : "Playlist name:");
    strlcpy(app->temp_cstr, mode == PlaylistPause ? "1000" : "", sizeof(app->temp_cstr));
    if(mode == PlaylistPause && app->playlist_draft->selected != SIZE_MAX) {
        FuriString* entry =
            *PlaylistEntryArray_get(app->playlist_draft->entries, app->playlist_draft->selected);
        const char* value = playlist_pause_value(entry);
        size_t length = value ? strspn(value, "0123456789") : 0;
        if(length && length < sizeof(app->temp_cstr)) {
            memcpy(app->temp_cstr, value, length);
            app->temp_cstr[length] = 0;
        }
    }
    text_input_set_result_callback(
        app->text_input, playlist_text_callback, app, app->temp_cstr, sizeof(app->temp_cstr), true);
    text_input_set_validator(app->text_input, playlist_text_validator, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, QView_TextInput);
}

static bool playlist_write(App* app, const FuriString* path) {
    File* file = storage_file_alloc(app->storage);
    bool created =
        storage_file_open(file, furi_string_get_cstr(path), FSAM_WRITE, FSOM_CREATE_NEW);
    bool success = created;
    if(created) {
        FuriString* line = furi_string_alloc();
        struct PlaylistDraft* draft = app->playlist_draft;
        for(size_t i = 0; success && i < PlaylistEntryArray_size(draft->entries); ++i) {
            FuriString* entry = *PlaylistEntryArray_get(draft->entries, i);
            furi_string_printf(line, "%s\n", furi_string_get_cstr(entry));
            size_t length = furi_string_size(line);
            success = storage_file_write(file, furi_string_get_cstr(line), length) == length;
        }
        furi_string_free(line);
        if(success) success = storage_file_sync(file);
    }
    if(!storage_file_close(file)) success = false;
    storage_file_free(file);

    if(created && !success) storage_common_remove(app->storage, furi_string_get_cstr(path));
    return success;
}

static FuriString* playlist_temporary_path_alloc(App* app, const char* extension) {
    FuriString* directory = furi_string_alloc();
    path_extract_dirname(furi_string_get_cstr(app->playlist_draft->path), directory);
    FuriString* name = furi_string_alloc();
    storage_get_next_filename(
        app->storage, furi_string_get_cstr(directory), ".quac_edit", extension, name, MAX_NAME_LEN);
    FuriString* path = furi_string_alloc_printf(
        "%s/%s%s", furi_string_get_cstr(directory), furi_string_get_cstr(name), extension);
    furi_string_free(directory);
    furi_string_free(name);
    return path;
}

static FS_Error playlist_move(App* app, const char* from, const char* to) {
    if(storage_common_exists(app->storage, to)) return FSE_EXIST;
    return storage_common_rename(app->storage, from, to);
}

static bool playlist_save(App* app) {
    struct PlaylistDraft* draft = app->playlist_draft;
    bool success = false;
    bool recovery_needed = false;
    if(furi_string_empty(draft->path)) {
        FuriString* path = furi_string_alloc_printf(
            "%s/%s", furi_string_get_cstr(app->items_view->path), app->temp_cstr);
        if(!furi_string_end_with_str(path, ".qpl")) furi_string_cat_str(path, ".qpl");
        success = playlist_write(app, path);
        furi_string_free(path);
    } else {
        FuriString* temporary = playlist_temporary_path_alloc(app, ".tmp");
        FuriString* backup = playlist_temporary_path_alloc(app, ".bak");
        if(playlist_write(app, temporary)) {
            const char* original = furi_string_get_cstr(draft->path);
            if(playlist_move(app, original, furi_string_get_cstr(backup)) == FSE_OK) {
                success = playlist_move(app, furi_string_get_cstr(temporary), original) == FSE_OK;
                if(success) {
                    storage_common_remove(app->storage, furi_string_get_cstr(backup));
                } else {
                    recovery_needed = playlist_move(app, furi_string_get_cstr(backup), original) !=
                                      FSE_OK;
                }
            }
            if(!success) storage_common_remove(app->storage, furi_string_get_cstr(temporary));
        }
        if(recovery_needed) {
            FuriString* error = furi_string_alloc_printf(
                "Save failed. Original\nplaylist backed up at:\n%s", furi_string_get_cstr(backup));
            dialog_message_show_storage_error(app->dialog, furi_string_get_cstr(error));
            furi_string_free(error);
        }
        furi_string_free(temporary);
        furi_string_free(backup);
    }
    if(!success && !recovery_needed) {
        dialog_message_show_storage_error(
            app->dialog,
            "Could not save playlist.\nCheck name / SD card.\nDraft kept; try again.");
    }
    return success;
}

static bool playlist_load(App* app, FuriString* error) {
    struct PlaylistDraft* draft = app->playlist_draft;
    Stream* file = file_stream_alloc(app->storage);
    FuriString* line = furi_string_alloc();
    FuriString* parsed_line = furi_string_alloc();
    FuriString* entry = furi_string_alloc();
    bool success =
        file_stream_open(file, furi_string_get_cstr(draft->path), FSAM_READ, FSOM_OPEN_EXISTING);
    if(success && stream_size(file) > PLAYLIST_MAX_BYTES) {
        furi_string_set_str(error, PLAYLIST_LIMIT_ERROR);
        success = false;
    }
    if(success) {
        while(stream_read_line(file, line)) {
            size_t length = furi_string_size(line);
            while(length && (furi_string_get_char(line, length - 1) == '\n' ||
                             furi_string_get_char(line, length - 1) == '\r')) {
                furi_string_left(line, --length);
            }
            furi_string_set(parsed_line, line);
            furi_string_trim(parsed_line);
            if(!furi_string_empty(parsed_line) && furi_string_get_char(parsed_line, 0) != '#') {
                uint32_t pause;
                if(!playlist_parse_ir_entry(parsed_line, entry, "", &pause, error)) {
                    success = false;
                    break;
                }
            }
            if(!playlist_set_entry(draft, NULL, line)) {
                furi_string_set_str(error, PLAYLIST_LIMIT_ERROR);
                success = false;
                break;
            }
        }
        draft->dirty = false;
        success = success && file_stream_get_error(file) == FSE_OK;
    }
    file_stream_close(file);
    stream_free(file);
    furi_string_free(entry);
    furi_string_free(parsed_line);
    furi_string_free(line);
    if(!success && furi_string_empty(error))
        furi_string_set_str(error, "Could not read playlist.");
    return success;
}

static void playlist_finish(App* app) {
    ItemsView* items = item_get_items_view_from_path(app, app->items_view->path);
    item_items_view_free(app->items_view);
    app->items_view = items;
    scene_manager_search_and_switch_to_previous_scene(app->scene_manager, QScene_Items);
}

void scene_action_create_playlist_on_enter(void* context) {
    App* app = context;
    struct PlaylistDraft* draft = malloc(sizeof(struct PlaylistDraft));
    PlaylistEntryArray_init(draft->entries);
    draft->browser_path = furi_string_alloc_set(app->items_view->path);
    draft->path = furi_string_alloc();
    draft->bytes = 0;
    draft->selected = SIZE_MAX;
    draft->dirty = false;
    app->playlist_draft = draft;
    if(scene_manager_get_scene_state(app->scene_manager, QScene_ActionCreatePlaylist) ==
       PlaylistEditorEdit) {
        furi_string_set(draft->path, app->temp_str);
        FuriString* error = furi_string_alloc();
        bool loaded = playlist_load(app, error);
        if(!loaded) dialog_message_show_storage_error(app->dialog, furi_string_get_cstr(error));
        furi_string_free(error);
        if(!loaded) {
            scene_manager_previous_scene(app->scene_manager);
            return;
        }
    }
    playlist_show_menu(app);
}

bool scene_action_create_playlist_on_event(void* context, SceneManagerEvent event) {
    App* app = context;
    struct PlaylistDraft* draft = app->playlist_draft;
    if(event.type == SceneManagerEventTypeBack) {
        if(draft->mode != PlaylistMenu) {
            if(draft->mode == PlaylistPause && draft->selected != SIZE_MAX)
                playlist_show_entry(app);
            else
                playlist_show_menu(app);
            return true;
        }
        return draft->dirty &&
               !playlist_confirm(app, "Discard playlist?", "Unsaved entries\nwill be lost.");
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == PlaylistTextDone &&
       (draft->mode == PlaylistPause || draft->mode == PlaylistName)) {
        FuriString* error = furi_string_alloc();
        bool valid = playlist_text_validator(app->temp_cstr, error, app);
        if(!valid) dialog_message_show_storage_error(app->dialog, furi_string_get_cstr(error));
        furi_string_free(error);
        if(!valid) return true;

        if(draft->mode == PlaylistPause) {
            FuriString* previous = draft->selected == SIZE_MAX ?
                                       NULL :
                                       *PlaylistEntryArray_get(draft->entries, draft->selected);
            const char* value = previous ? playlist_pause_value(previous) : NULL;
            size_t digits = value ? strspn(value, "0123456789") : 0;
            FuriString* entry = furi_string_alloc_printf(
                "pause %s%s", app->temp_cstr, digits ? value + digits : "");
            bool saved = playlist_set_entry(draft, previous, entry);
            furi_string_free(entry);
            if(!saved) {
                dialog_message_show_storage_error(app->dialog, PLAYLIST_LIMIT_ERROR);
                return true;
            }
            playlist_show_menu(app);
        } else if(playlist_save(app)) {
            playlist_finish(app);
        }
        return true;
    }
    if(draft->mode == PlaylistEntryMenu) {
        switch(event.event) {
        case PlaylistMoveUp:
            if(draft->selected > 0) {
                PlaylistEntryArray_swap_at(draft->entries, draft->selected, draft->selected - 1);
                --draft->selected;
                draft->dirty = true;
            }
            break;
        case PlaylistMoveDown:
            if(draft->selected + 1 < PlaylistEntryArray_size(draft->entries)) {
                PlaylistEntryArray_swap_at(draft->entries, draft->selected, draft->selected + 1);
                ++draft->selected;
                draft->dirty = true;
            }
            break;
        case PlaylistChangePause:
            playlist_show_text(app, PlaylistPause);
            return true;
        case PlaylistRemoveEntry:
            if(playlist_confirm(app, "Remove entry?", "Remove this entry\nfrom the playlist?")) {
                FuriString* entry = *PlaylistEntryArray_get(draft->entries, draft->selected);
                draft->bytes -= furi_string_size(entry) + 1;
                PlaylistEntryArray_remove_v(draft->entries, draft->selected, draft->selected + 1);
                draft->selected = SIZE_MAX;
                draft->dirty = true;
            }
            break;
        default:
            break;
        }
        playlist_show_menu(app);
        return true;
    }
    if(draft->mode != PlaylistMenu) return true;

    switch(event.event) {
    case PlaylistAddSignal:
        playlist_add_signal(app);
        break;
    case PlaylistAddPause:
        draft->selected = SIZE_MAX;
        playlist_show_text(app, PlaylistPause);
        break;
    case PlaylistSave:
        if(!furi_string_empty(draft->path)) {
            if(!draft->dirty || playlist_save(app)) playlist_finish(app);
        } else if(PlaylistEntryArray_size(draft->entries)) {
            playlist_show_text(app, PlaylistName);
        } else {
            dialog_message_show_storage_error(app->dialog, "Add an entry first.");
        }
        break;
    default:
        if(event.event < PlaylistEntryArray_size(draft->entries)) {
            draft->selected = event.event;
            playlist_show_entry(app);
        }
        break;
    }
    return true;
}

void scene_action_create_playlist_on_exit(void* context) {
    App* app = context;
    if(!app->playlist_draft) return;
    submenu_reset(app->sub_menu);
    text_input_reset(app->text_input);
    PlaylistEntryArray_clear(app->playlist_draft->entries);
    furi_string_free(app->playlist_draft->browser_path);
    furi_string_free(app->playlist_draft->path);
    free(app->playlist_draft);
    app->playlist_draft = NULL;
}
