#pragma once

#include <gui/gui.h>
#include <storage/storage.h>
#include <desktop/desktop.h>
#include <dialogs/dialogs.h>
#include <expansion/expansion.h>
#include <notification/notification_app.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>
#include <power/power_service/power.h>

#include <gui/modules/variable_item_list.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/modules/byte_input.h>
#include <gui/modules/number_input.h>
#include <gui/modules/popup.h>
#include <gui/modules/dialog_ex.h>
#include <gui/modules/widget.h>

#include <cfw/asset_packs.h>
#include <loader/loader_main_menu_config_i.h>
#include <lib/subghz/subghz_setting.h>
#include <rgb_backlight.h>
#include <cfw/namespoof.h>
#include <dolphin/dolphin.h>
#include <dolphin/dolphin_i.h>
#include <dolphin/helpers/dolphin_state.h>
#include <cfw/settings.h>
#include <cfw/game_menu.h>
#include <desktop/views/desktop_view_slideshow.h>

#include <applications.h>
#include <assets_icons.h>
#include <flipper_application/flipper_application.h>
#include <furi.h>
#include <gui/view.h>
#include <lib/flipper_format/flipper_format.h>
#include <lib/toolbox/value_index.h>
#include <m-array.h>
#include <toolbox/stream/file_stream.h>

#include "helpers/passport_settings.h"
#include "scenes/cfw_app_scene.h"

ARRAY_DEF(CharList, char*)

#define DOLPHIN_MAX_XP (DOLPHIN_LEVELS[DOLPHIN_LEVEL_COUNT - 1] + 1)

typedef struct {
    Gui* gui;
    Storage* storage;
    Desktop* desktop;
    Dolphin* dolphin;
    DialogsApp* dialogs;
    Expansion* expansion;
    NotificationApp* notification;
    SceneManager* scene_manager;
    ViewDispatcher* view_dispatcher;

    VariableItemList* var_item_list;
    Submenu* submenu;
    TextInput* text_input;
    ByteInput* byte_input;
    NumberInput* number_input;
    Popup* popup;
    DialogEx* dialog_ex;
    Widget* widget;

    CharList_t asset_pack_names;
    uint8_t asset_pack_index;
    CharList_t mainmenu_app_labels;
    CharList_t mainmenu_app_exes;
    size_t mainmenu_app_index;
    MainMenuConfig mainmenu_config;
    uint32_t mainmenu_saved_start;
    CharList_t gamemenu_app_labels;
    CharList_t gamemenu_app_exes;
    size_t gamemenu_app_index;
    GameMenuSource gamemenu_source;
    bool gamemenu_apps_loaded;
    DesktopSettings desktop_settings;
    PassportSettings passport;
    bool subghz_use_defaults;
    FrequencyList_t subghz_static_freqs;
    uint8_t subghz_static_index;
    FrequencyList_t subghz_hopper_freqs;
    uint8_t subghz_hopper_index;
    bool subghz_extend;
    bool subghz_bypass;
    RgbColor lcd_color;
    RgbColor vgm_color;
    char device_name[FURI_HAL_VERSION_ARRAY_NAME_LENGTH];
    uint8_t spoof_mac[NAMESPOOF_MAC_LEN];
    uint8_t spoof_serial[NAMESPOOF_SERIAL_LEN];
    uint32_t dolphin_xp;
    uint32_t dolphin_angry;
    FuriString* version_tag;

    bool save_mainmenu_apps;
    bool save_gamemenu_apps;
    bool save_desktop;
    bool save_subghz_freqs;
    bool save_subghz;
    bool save_name;
    bool name_spoofed; // device_name is a user-set spoof, not the real OTP name
    bool save_xp;
    bool save_angry;
    bool save_dolphin;
    bool save_backlight;
    bool save_settings;
    bool apply_pack;
    bool show_slideshow;
    bool require_reboot;
} CFWApp;

typedef enum {
    CFWAppViewVarItemList,
    CFWAppViewSubmenu,
    CFWAppViewTextInput,
    CFWAppViewByteInput,
    CFWAppViewNumberInput,
    CFWAppViewPopup,
    CFWAppViewDialogEx,
    CFWAppViewWidget,
} CFWAppView;

bool cfw_app_apply(CFWApp* app);

bool cfw_app_bytes_any_set(const uint8_t* data, size_t size);

DialogMessageButton cfw_app_mainmenu_message(
    CFWApp* app,
    const char* header,
    const char* text,
    const char* left,
    const char* right);
bool cfw_app_add_mainmenu_app(CFWApp* app, FuriString* exe);
void cfw_app_load_mainmenu_apps(CFWApp* app);
void cfw_app_empty_mainmenu_apps(CFWApp* app);

bool cfw_app_push_gamemenu_app(CFWApp* app, const char* path);
void cfw_app_load_gamemenu_apps(CFWApp* app);
void cfw_app_empty_gamemenu_apps(CFWApp* app);
void cfw_app_gamemenu_save_error(CFWApp* app);
