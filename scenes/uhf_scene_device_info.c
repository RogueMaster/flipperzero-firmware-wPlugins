#include "../uhf_app_i.h"

/*
 *  EPC Bank          12 bytes
 *  ─────────────────────────
 *  PC 3000  CRC 1A2B       ▲
 *  E280 1160 6000 0209     █  (Up/Down scrolls)
 *  1234 5678               ▼
 *  ◀ RFU               TID ▶   (Left/Right switches bank)
 *
 *  PC/CRC, MDID/TMN and the passwords are rows of their own above the scroll box,
 *  because its text can't mix bold labels with plain values.
 *  The RFU page decodes the kill and access passwords (TDS 9.2), then shows
 *  any chip-specific words after them as hex.
 */

typedef enum {
    UHFTagInfoEPC,
    UHFTagInfoTID,
    UHFTagInfoUser,
    UHFTagInfoRFU,
    UHFTagInfoCount,
} UHFTagInfo;

// Characters of bold text that fit across the scroll box
#define UHF_CHIP_LINE_CHARS 18

// Rows and scroll box between the title and the buttons
#define UHF_INFO_TOP        15
#define UHF_INFO_BOTTOM     49
#define UHF_INFO_ROW_HEIGHT 11

static const char* const uhf_tag_info_titles[UHFTagInfoCount] =
    {"EPC Bank", "TID Bank", "User Bank", "RFU Bank"};
static const char* const uhf_tag_info_names[UHFTagInfoCount] = {"EPC", "TID", "User", "RFU"};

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
    case UHFTagInfoRFU:
        data = uhf_tag_get_rfu(uhf_tag);
        size = uhf_tag_get_rfu_size(uhf_tag);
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
    uint8_t y = UHF_INFO_TOP;
    if(bank == UHFTagInfoEPC) {
        uhf_widget_add_pc_crc(widget, y, uhf_tag);
        y += UHF_INFO_ROW_HEIGHT;
    }
    UHFTagChip chip;
    if(bank == UHFTagInfoTID && uhf_tag_get_chip(uhf_tag, &chip)) {
        if(chip.vendor && chip.model &&
           strlen(chip.vendor) + 1 + strlen(chip.model) <= UHF_CHIP_LINE_CHARS) {
            furi_string_printf(temp_str, "\e#%s %s\n", chip.vendor, chip.model);
        } else if(chip.vendor && chip.model) {
            // too wide for one bold line: model first, vendor under it
            furi_string_printf(temp_str, "\e#%s\n%s\n", chip.model, chip.vendor);
        } else if(chip.vendor) {
            furi_string_printf(temp_str, "\e#%s\n", chip.vendor);
        } else {
            furi_string_set(temp_str, "\e#Unknown chip\n");
        }
        char value[4];
        snprintf(value, sizeof(value), "%03X", chip.mdid & 0xFFF);
        uhf_widget_add_field(widget, 2, 32, y, "MDID", value);
        snprintf(value, sizeof(value), "%03X", chip.tmn & 0xFFF);
        uhf_widget_add_field(widget, 58, 86, y, "TMN", value);
        y += UHF_INFO_ROW_HEIGHT;
    }
    if(bank == UHFTagInfoRFU) {
        const uint8_t* kill = uhf_tag_get_kill_pwd(uhf_tag);
        const uint8_t* access = uhf_tag_get_access_pwd(uhf_tag);
        const char* const labels[] = {"Kill", "Access"};
        const uint8_t* const passwords[] = {kill, access};
        for(size_t i = 0; i < COUNT_OF(passwords); i++) {
            if(!passwords[i]) continue;
            char value[10];
            snprintf(
                value,
                sizeof(value),
                "%02X%02X %02X%02X",
                passwords[i][0],
                passwords[i][1],
                passwords[i][2],
                passwords[i][3]);
            uhf_widget_add_field(widget, 2, 42, y, labels[i], value);
            y += UHF_INFO_ROW_HEIGHT;
        }
        // whatever the decoded passwords didn't cover: chip-specific words, or a
        // partial password if the bank couldn't be read that far
        size_t shown = access ? 2 * UHF_PASSWORD_BYTES : (kill ? UHF_PASSWORD_BYTES : 0);
        if(size > shown) {
            uhf_format_hex_words(temp_str, data + shown, size - shown);
        } else if(!size) {
            furi_string_cat_str(temp_str, "\ecLocked or not read");
        }
    } else if(size) {
        uhf_format_hex_words(temp_str, data, size);
    } else if(bank != UHFTagInfoEPC) {
        furi_string_cat_str(temp_str, "\ecEmpty or not readable");
    }
    // How often the scan heard this tag. Only while that scan is in the scene
    // history: the list is kept after leaving it, and a saved tag with the same
    // EPC would otherwise show a stale count.
    UHFTagListEntry entry;
    if(bank == UHFTagInfoEPC &&
       scene_manager_has_previous_scene(uhf_app->scene_manager, UHFSceneReadMultiple) &&
       uhf_tag_list_find(uhf_app->worker->tag_list, uhf_tag_get_epc_id(uhf_tag), &entry)) {
        furi_string_cat_printf(
            temp_str, "\nSeen %u time%s in scan", entry.count, entry.count == 1 ? "" : "s");
    }
    if(!furi_string_empty(temp_str)) {
        widget_add_text_scroll_element(
            widget,
            UHF_HEX_SCROLL_X,
            y,
            UHF_HEX_SCROLL_WIDTH,
            UHF_INFO_BOTTOM - y,
            furi_string_get_cstr(temp_str));
    }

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
