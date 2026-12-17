#include "../uhf_app_i.h"
#include "../uhf_module.h"

static const char* const on_off[] = {"Off", "On"};
static const char* const yes_no[] = {"No", "Yes"};

// Item order in the list; write toggles follow the module settings
enum {
    UHFSettingsItemBaudRate,
    UHFSettingsItemPower,
    UHFSettingsItemRegion,
    UHFSettingsItemHopping,
    UHFSettingsItemWriteFirst,
};

// One "Write <bank>" toggle per write mask bit
typedef struct {
    const char* label;
    WriteMask mask;
} UHFSettingsWriteItem;

static const UHFSettingsWriteItem uhf_settings_write_items[] = {
    {"Write EPC", WRITE_EPC},
    {"Write TID", WRITE_TID},
    {"Write User", WRITE_USER},
    {"Write RFU", WRITE_RFU},
};

static uint8_t uhf_settings_get_module_baudrate_index(M100Module* module) {
    for(uint8_t i = 0; i < BAUD_RATES_COUNT; i++) {
        if(BAUD_RATES[i] == module->uart->baudrate) return i;
    }
    return 0;
}

static uint8_t uhf_settings_get_module_power_index(M100Module* module) {
    for(uint8_t i = 0; i < POWER_DBM_COUNT; i++) {
        if(POWER_DBM[i] == module->transmitting_power) return i;
    }
    return 0;
}

static uint8_t uhf_settings_get_module_working_region_index(M100Module* module) {
    for(uint8_t i = 0; i < WORKING_REGIONS_COUNT; i++) {
        if(WORKING_REGIONS[i] == module->region) return i;
    }
    return 0;
}

static void uhf_settings_show_baudrate(VariableItem* item, M100Module* module) {
    char text_buf[12];
    snprintf(text_buf, sizeof(text_buf), "%lu", module->uart->baudrate);
    variable_item_set_current_value_index(item, uhf_settings_get_module_baudrate_index(module));
    variable_item_set_current_value_text(item, text_buf);
}

static void uhf_settings_show_power(VariableItem* item, M100Module* module) {
    char text_buf[12];
    snprintf(text_buf, sizeof(text_buf), "%udBm", module->transmitting_power);
    variable_item_set_current_value_index(item, uhf_settings_get_module_power_index(module));
    variable_item_set_current_value_text(item, text_buf);
}

static void uhf_settings_show_region(VariableItem* item, M100Module* module) {
    uint8_t index = uhf_settings_get_module_working_region_index(module);
    variable_item_set_current_value_index(item, index);
    variable_item_set_current_value_text(item, WORKING_REGIONS_STR[index]);
}

static void uhf_settings_show_hopping(VariableItem* item, M100Module* module) {
    variable_item_set_current_value_index(item, module->freq_hopping ? 1 : 0);
    variable_item_set_current_value_text(item, on_off[module->freq_hopping ? 1 : 0]);
}

// Setters apply the choice to the module, then show what the module actually has,
// so a rejected command snaps the item back to the previous value.

static void uhf_settings_set_module_baudrate(VariableItem* item) {
    M100Module* module = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    if(index < BAUD_RATES_COUNT) m100_set_baudrate(module, BAUD_RATES[index]);
    uhf_settings_show_baudrate(item, module);
}

static void uhf_settings_set_module_power(VariableItem* item) {
    M100Module* module = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    if(index < POWER_DBM_COUNT) m100_set_transmitting_power(module, POWER_DBM[index]);
    uhf_settings_show_power(item, module);
}

static void uhf_settings_set_module_working_region(VariableItem* item) {
    M100Module* module = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    if(index < WORKING_REGIONS_COUNT) m100_set_working_region(module, WORKING_REGIONS[index]);
    uhf_settings_show_region(item, module);
}

static void uhf_settings_set_module_hopping(VariableItem* item) {
    M100Module* module = variable_item_get_context(item);
    m100_set_freq_hopping(module, variable_item_get_current_value_index(item) == 1);
    uhf_settings_show_hopping(item, module);
}

static void uhf_settings_set_write_mask(VariableItem* item) {
    UHFApp* uhf_app = variable_item_get_context(item);
    M100Module* module = uhf_app->worker->module;
    for(size_t i = 0; i < COUNT_OF(uhf_settings_write_items); i++) {
        if(variable_item_list_get(uhf_app->variable_item_list, UHFSettingsItemWriteFirst + i) !=
           item)
            continue;
        uint8_t index = variable_item_get_current_value_index(item);
        if(index) {
            m100_enable_write_mask(module, uhf_settings_write_items[i].mask);
        } else {
            m100_disable_write_mask(module, uhf_settings_write_items[i].mask);
        }
        variable_item_set_current_value_text(item, yes_no[index]);
        break;
    }
}

void uhf_scene_settings_on_enter(void* ctx) {
    UHFApp* uhf_app = ctx;
    M100Module* uhf_module = uhf_app->worker->module;
    VariableItemList* variable_item_list = uhf_app->variable_item_list;
    VariableItem* item;

    item = variable_item_list_add(
        variable_item_list,
        "Baud Rate",
        BAUD_RATES_COUNT,
        uhf_settings_set_module_baudrate,
        uhf_module);
    uhf_settings_show_baudrate(item, uhf_module);

    item = variable_item_list_add(
        variable_item_list, "Power", POWER_DBM_COUNT, uhf_settings_set_module_power, uhf_module);
    uhf_settings_show_power(item, uhf_module);

    item = variable_item_list_add(
        variable_item_list,
        "Region",
        WORKING_REGIONS_COUNT,
        uhf_settings_set_module_working_region,
        uhf_module);
    uhf_settings_show_region(item, uhf_module);

    item = variable_item_list_add(
        variable_item_list, "Freq Hopping", 2, uhf_settings_set_module_hopping, uhf_module);
    uhf_settings_show_hopping(item, uhf_module);

    for(size_t i = 0; i < COUNT_OF(uhf_settings_write_items); i++) {
        uint8_t value_index =
            m100_is_write_mask_enabled(uhf_module, uhf_settings_write_items[i].mask) ? 1 : 0;
        item = variable_item_list_add(
            variable_item_list,
            uhf_settings_write_items[i].label,
            2,
            uhf_settings_set_write_mask,
            uhf_app);
        variable_item_set_current_value_index(item, value_index);
        variable_item_set_current_value_text(item, yes_no[value_index]);
    }

    view_dispatcher_switch_to_view(uhf_app->view_dispatcher, UHFViewVariableItemList);
}

bool uhf_scene_settings_on_event(void* ctx, SceneManagerEvent event) {
    UNUSED(ctx);
    UNUSED(event);
    return false;
}

void uhf_scene_settings_on_exit(void* ctx) {
    UHFApp* uhf_app = ctx;
    variable_item_list_set_selected_item(uhf_app->variable_item_list, 0);
    variable_item_list_reset(uhf_app->variable_item_list);
}
