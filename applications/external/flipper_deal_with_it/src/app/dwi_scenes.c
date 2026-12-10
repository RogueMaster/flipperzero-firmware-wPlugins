#include "include/app/dwi_scenes.h"

#include "include/platform/dwi_storage.h"
#include "include/version.h"

#include <furi.h>

/* The menu, settings, about and error screens use the stock fonts, which have no accented
 * letters, so their Spanish strings are written without them. The generation view draws with
 * the app font and can use the full set. */
#define ABOUT_HEAD "\e#" APP_NAME " v" APP_VERSION "\n"
#define ABOUT_URL  APP_REPO_LINE_1 "\n" APP_REPO_LINE_2 "\n"

static const char* const strings[][DwiStrCount] = {
    [DwiLangEn] =
        {
            [DwiStrGenerate] = "Generate",
            [DwiStrSettings] = "Settings",
            [DwiStrAbout] = "About",
            [DwiStrLanguage] = "Language",
            [DwiStrSource] = "Source",
            [DwiStrMash] = "Mash OK!",
            [DwiStrPoint] = "Point a remote",
            [DwiStrListening] = "Listening...",
            [DwiStrAgain] = "again",
            [DwiStrAboutBody] = ABOUT_HEAD
            "By " APP_AUTHOR "\n\nGenerates simple entropy via Software, IR or Sub-GHz.\nReceive "
            "only: it never transmits.\n\nLicense: GPLv3\n" ABOUT_URL,
            [DwiStrCorpusError] = "Corpus error",
            [DwiStrNoCorpus] = "Corpus file not found",
            [DwiStrLine] = "Line",
            [DwiStrRadioBusy] = "Radio busy - pick another source",
            [DwiStrBadHeader] = "Bad header",
            [DwiStrMissingSection] = "Missing section",
            [DwiStrShortColumn] = "Column too short",
            [DwiStrTooMany] = "Too many pieces",
            [DwiStrBadText] = "Bad text",
            [DwiStrTooLong] = "Piece too long",
            [DwiStrNotInvariant] = "Piece 2 not invariant",
        },
    [DwiLangEs] =
        {
            [DwiStrGenerate] = "Generar",
            [DwiStrSettings] = "Ajustes",
            [DwiStrAbout] = "Acerca de",
            [DwiStrLanguage] = "Idioma",
            [DwiStrSource] = "Fuente",
            [DwiStrMash] = "¡Machaca OK!",
            [DwiStrPoint] = "Apunta un mando",
            [DwiStrListening] = "Escuchando...",
            [DwiStrAgain] = "otro",
            [DwiStrAboutBody] = ABOUT_HEAD
            "De " APP_AUTHOR "\n\nGenera azar sencillo con Software, IR o "
            "Sub-GHz.\nSolo escucha: nunca emite.\n\nLicencia: GPLv3\n" ABOUT_URL,
            [DwiStrCorpusError] = "Error de corpus",
            [DwiStrNoCorpus] = "Falta el archivo del corpus",
            [DwiStrLine] = "Fila",
            [DwiStrRadioBusy] = "Radio ocupada - elige otra fuente",
            [DwiStrBadHeader] = "Cabecera mal formada",
            [DwiStrMissingSection] = "Falta un apartado",
            [DwiStrShortColumn] = "Columna corta",
            [DwiStrTooMany] = "Demasiadas piezas",
            [DwiStrBadText] = "Texto incorrecto",
            [DwiStrTooLong] = "Pieza demasiado larga",
            [DwiStrNotInvariant] = "Pieza 2 no invariable",
        },
};

static const char* const language_names[] = {"English", "Spanish"};
static const char* const source_names[] = {"Software", "IR", "Sub-GHz"};

const char* dwi_str(const DwiApp* app, DwiStr id) {
    return strings[app->settings.lang][id];
}

static void send_event(DwiApp* app, uint32_t event) {
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

static void menu_item_cb(void* context, uint32_t index) {
    send_event(context, index);
}

static void menu_on_enter(void* context) {
    DwiApp* app = context;
    submenu_reset(app->submenu);
    submenu_add_item(
        app->submenu, dwi_str(app, DwiStrGenerate), DwiEventMenuGenerate, menu_item_cb, app);
    submenu_add_item(
        app->submenu, dwi_str(app, DwiStrSettings), DwiEventMenuSettings, menu_item_cb, app);
    submenu_add_item(
        app->submenu, dwi_str(app, DwiStrAbout), DwiEventMenuAbout, menu_item_cb, app);
    submenu_set_selected_item(
        app->submenu, scene_manager_get_scene_state(app->scene_manager, DwiSceneMenu));
    view_dispatcher_switch_to_view(app->view_dispatcher, DwiViewIdMenu);
}

static bool menu_on_event(void* context, SceneManagerEvent event) {
    DwiApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) {
        return false;
    }
    DwiScene next;
    switch(event.event) {
    case DwiEventMenuGenerate:
        next = DwiSceneGenerate;
        break;
    case DwiEventMenuSettings:
        next = DwiSceneSettings;
        break;
    case DwiEventMenuAbout:
        next = DwiSceneAbout;
        break;
    default:
        return false;
    }
    scene_manager_set_scene_state(app->scene_manager, DwiSceneMenu, event.event);
    scene_manager_next_scene(app->scene_manager, next);
    return true;
}

static void menu_on_exit(void* context) {
    submenu_reset(((DwiApp*)context)->submenu);
}

static void language_changed(VariableItem* item) {
    DwiApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.lang = (DwiLang)index;
    variable_item_set_current_value_text(item, language_names[index]);
}

static void source_changed(VariableItem* item) {
    DwiApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.source = (DwiSource)index;
    variable_item_set_current_value_text(item, source_names[index]);
}

static void settings_on_enter(void* context) {
    DwiApp* app = context;
    variable_item_list_reset(app->settings_list);
    VariableItem* language = variable_item_list_add(
        app->settings_list,
        dwi_str(app, DwiStrLanguage),
        COUNT_OF(language_names),
        language_changed,
        app);
    variable_item_set_current_value_index(language, app->settings.lang);
    variable_item_set_current_value_text(language, language_names[app->settings.lang]);
    VariableItem* source = variable_item_list_add(
        app->settings_list,
        dwi_str(app, DwiStrSource),
        COUNT_OF(source_names),
        source_changed,
        app);
    variable_item_set_current_value_index(source, app->settings.source);
    variable_item_set_current_value_text(source, source_names[app->settings.source]);
    view_dispatcher_switch_to_view(app->view_dispatcher, DwiViewIdSettings);
}

static bool no_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

static void settings_on_exit(void* context) {
    DwiApp* app = context;
    dwi_storage_save_settings(&app->settings);
    variable_item_list_reset(app->settings_list);
}

static void about_on_enter(void* context) {
    DwiApp* app = context;
    widget_reset(app->message);
    widget_add_text_scroll_element(app->message, 0, 0, 128, 64, dwi_str(app, DwiStrAboutBody));
    view_dispatcher_switch_to_view(app->view_dispatcher, DwiViewIdMessage);
}

static void message_on_exit(void* context) {
    widget_reset(((DwiApp*)context)->message);
}

static void open_settings_cb(GuiButtonType type, InputType input, void* context) {
    if(type == GuiButtonTypeCenter && input == InputTypeShort) {
        send_event(context, DwiEventOpenSettings);
    }
}

static const char* corpus_status_str(const DwiApp* app, DwiCorpusStatus status) {
    return dwi_str(app, DwiStrBadHeader + (status - DwiCorpusBadHeader));
}

static void add_corpus_error(DwiApp* app) {
    FuriString* detail = furi_string_alloc();
    if(app->error == DwiErrorNoCorpus) {
        furi_string_set(detail, dwi_str(app, DwiStrNoCorpus));
    } else {
        furi_string_set(detail, corpus_status_str(app, app->corpus_result.status));
        if(app->corpus_result.line > 0) {
            furi_string_cat_printf(
                detail, "\n%s %lu", dwi_str(app, DwiStrLine), app->corpus_result.line);
        }
    }
    widget_add_string_element(
        app->message, 64, 2, AlignCenter, AlignTop, FontPrimary, dwi_str(app, DwiStrCorpusError));
    widget_add_text_box_element(
        app->message, 0, 18, 128, 46, AlignCenter, AlignTop, furi_string_get_cstr(detail), false);
    furi_string_free(detail);
}

static void error_on_enter(void* context) {
    DwiApp* app = context;
    widget_reset(app->message);
    if(app->error == DwiErrorRadio) {
        widget_add_text_box_element(
            app->message,
            0,
            0,
            128,
            44,
            AlignCenter,
            AlignCenter,
            dwi_str(app, DwiStrRadioBusy),
            false);
        widget_add_button_element(
            app->message, GuiButtonTypeCenter, dwi_str(app, DwiStrSettings), open_settings_cb, app);
    } else {
        add_corpus_error(app);
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, DwiViewIdMessage);
}

static bool error_on_event(void* context, SceneManagerEvent event) {
    DwiApp* app = context;
    if(event.type == SceneManagerEventTypeBack) {
        /* The generation scene underneath would only fail again. */
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, DwiSceneMenu);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom && event.event == DwiEventOpenSettings) {
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, DwiSceneMenu);
        scene_manager_next_scene(app->scene_manager, DwiSceneSettings);
        return true;
    }
    return false;
}

static void (*const on_enter_handlers[])(void*) = {
    menu_on_enter,
    dwi_scene_generate_on_enter,
    settings_on_enter,
    about_on_enter,
    error_on_enter,
};

static bool (*const on_event_handlers[])(void*, SceneManagerEvent) = {
    menu_on_event,
    dwi_scene_generate_on_event,
    no_event,
    no_event,
    error_on_event,
};

static void (*const on_exit_handlers[])(void*) = {
    menu_on_exit,
    dwi_scene_generate_on_exit,
    settings_on_exit,
    message_on_exit,
    message_on_exit,
};

const SceneManagerHandlers dwi_scene_handlers = {
    .on_enter_handlers = on_enter_handlers,
    .on_event_handlers = on_event_handlers,
    .on_exit_handlers = on_exit_handlers,
    .scene_num = DwiSceneCount,
};
