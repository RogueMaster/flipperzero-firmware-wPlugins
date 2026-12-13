#include "../uhf_app_i.h"

/*
 *  EPC Bank          12 bytes
 *  ─────────────────────────
 *  PC 3000  CRC 1A2B       ▲
 *  E280 1160 6000 0209     █  (Up/Down scrolls)
 *  1234 5678               ▼
 *  ◀ User              TID ▶   (Left/Right switches bank)
 */

typedef enum {
    UHFTagInfoEPC,
    UHFTagInfoTID,
    UHFTagInfoUser,
    UHFTagInfoCount,
} UHFTagInfo;

static const char* const uhf_tag_info_titles[UHFTagInfoCount] = {
    "EPC Bank",
    "TID Bank",
    "User Bank"};
static const char* const uhf_tag_info_names[UHFTagInfoCount] = {"EPC", "TID", "User"};

void uhf_scene_device_info_widget_callback(GuiButtonType result, InputType type, void* context) {
    UHFApp* uhf_app = context;
    if(type == InputTypeShort) {
        view_dispatcher_send_custom_event(uhf_app->view_dispatcher, result);
    }
}

static void uhf_scene_device_info_render(UHFApp* uhf_app) {
    UHFTag* uhf_tag = uhf_app->uhf_device->uhf_tag_wrapper->uhf_tag;
    Widget* widget = uhf_app->widget;
    UHFTagInfo bank = scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneDeviceInfo);
    if(bank >= UHFTagInfoCount) bank = UHFTagInfoEPC;

    const uint8_t* data;
    size_t size;
    switch(bank) {
    case UHFTagInfoTID:
        data = uhf_tag_get_tid(uhf_tag);
        size = uhf_tag_get_tid_size(uhf_tag);
        break;
    case UHFTagInfoUser:
        data = uhf_tag_get_user(uhf_tag);
        size = uhf_tag_get_user_size(uhf_tag);
        break;
    default:
        data = uhf_tag_get_epc(uhf_tag);
        size = uhf_tag_get_epc_size(uhf_tag);
        break;
    }

    FuriString* temp_str = furi_string_alloc();
    widget_reset(widget);

    widget_add_string_element(
        widget, 2, 1, AlignLeft, AlignTop, FontPrimary, uhf_tag_info_titles[bank]);
    furi_string_printf(temp_str, "%u bytes", (unsigned)size);
    widget_add_string_element(
        widget, 126, 2, AlignRight, AlignTop, FontSecondary, furi_string_get_cstr(temp_str));
    widget_add_line_element(widget, 0, 12, 127, 12);

    furi_string_reset(temp_str);
    if(bank == UHFTagInfoEPC) {
        furi_string_cat_str(temp_str, "\e*");
        uhf_format_pc_crc(temp_str, uhf_tag);
        if(size) furi_string_push_back(temp_str, '\n');
    }
    if(size) {
        uhf_format_hex_words(temp_str, data, size);
    } else if(bank != UHFTagInfoEPC) {
        furi_string_cat_str(temp_str, "\ecEmpty or not readable");
    }
    widget_add_text_scroll_element(
        widget, UHF_HEX_SCROLL_X, 15, UHF_HEX_SCROLL_WIDTH, 34, furi_string_get_cstr(temp_str));

    UHFTagInfo prev = (bank + UHFTagInfoCount - 1) % UHFTagInfoCount;
    UHFTagInfo next = (bank + 1) % UHFTagInfoCount;
    widget_add_button_element(
        widget,
        GuiButtonTypeLeft,
        uhf_tag_info_names[prev],
        uhf_scene_device_info_widget_callback,
        uhf_app);
    widget_add_button_element(
        widget,
        GuiButtonTypeRight,
        uhf_tag_info_names[next],
        uhf_scene_device_info_widget_callback,
        uhf_app);

    furi_string_free(temp_str);
}

void uhf_scene_device_info_on_enter(void* context) {
    UHFApp* uhf_app = context;
    scene_manager_set_scene_state(uhf_app->scene_manager, UHFSceneDeviceInfo, UHFTagInfoEPC);
    uhf_scene_device_info_render(uhf_app);
    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewWidget);
}

bool uhf_scene_device_info_on_event(void* context, SceneManagerEvent event) {
    UHFApp* uhf_app = context;
    bool consumed = false;
    if(event.type == SceneManagerEventTypeCustom &&
       (event.event == GuiButtonTypeLeft || event.event == GuiButtonTypeRight)) {
        uint32_t bank = scene_manager_get_scene_state(uhf_app->scene_manager, UHFSceneDeviceInfo);
        bank = (event.event == GuiButtonTypeRight) ? bank + 1 : bank + UHFTagInfoCount - 1;
        scene_manager_set_scene_state(
            uhf_app->scene_manager, UHFSceneDeviceInfo, bank % UHFTagInfoCount);
        uhf_scene_device_info_render(uhf_app);
        consumed = true;
    }
    // Back is left unconsumed and returns to the previous menu
    return consumed;
}

void uhf_scene_device_info_on_exit(void* context) {
    UHFApp* uhf_app = context;

    // Clear views
    widget_reset(uhf_app->widget);
}
