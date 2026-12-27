#include "cepas_ui.h"

#include <furi.h>
#include <gui/view_holder.h>
#include <gui/modules/popup.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_box.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/widget.h>

#define POPUP_MS      1500
#define BUTTON_HEIGHT 12

struct CepasUi {
    ViewHolder* holder;
    FuriSemaphore* closed;
    int32_t result;
    Submenu* submenu;
    Widget* widget;
    TextBox* text_box;
    DialogEx* dialog;
    Popup* popup;
    TextInput* text_input;
    VariableItemList* settings;
};

static void close_with(CepasUi* ui, int32_t result) {
    ui->result = result;
    furi_semaphore_release(ui->closed);
}

static void back_callback(void* context) {
    close_with(context, -1);
}

static void done_callback(void* context) {
    close_with(context, 0);
}

static void menu_callback(void* context, uint32_t index) {
    close_with(context, (int32_t)index);
}

static void button_callback(GuiButtonType button, InputType type, void* context) {
    UNUSED(button);
    if(type == InputTypeShort) close_with(context, 0);
}

static void dialog_callback(DialogExResult result, void* context) {
    close_with(context, (int32_t)result);
}

static void setting_callback(VariableItem* item) {
    const char* const* values = variable_item_get_context(item);
    variable_item_set_current_value_text(
        item, values[variable_item_get_current_value_index(item)]);
}

static int32_t show(CepasUi* ui, View* view) {
    furi_semaphore_acquire(ui->closed, 0);
    view_holder_set_view(ui->holder, view);
    furi_semaphore_acquire(ui->closed, FuriWaitForever);
    return ui->result;
}

CepasUi* cepas_ui_alloc(Gui* gui) {
    CepasUi* ui = malloc(sizeof(CepasUi));
    ui->closed = furi_semaphore_alloc(1, 0);
    ui->submenu = submenu_alloc();
    ui->widget = widget_alloc();
    ui->text_box = text_box_alloc();
    ui->dialog = dialog_ex_alloc();
    ui->popup = popup_alloc();
    ui->text_input = text_input_alloc();
    ui->settings = variable_item_list_alloc();
    ui->holder = view_holder_alloc();
    view_holder_set_back_callback(ui->holder, back_callback, ui);
    view_holder_attach_to_gui(ui->holder, gui);
    return ui;
}

void cepas_ui_free(CepasUi* ui) {
    cepas_ui_hide(ui);
    view_holder_free(ui->holder);
    variable_item_list_free(ui->settings);
    text_input_free(ui->text_input);
    popup_free(ui->popup);
    dialog_ex_free(ui->dialog);
    text_box_free(ui->text_box);
    widget_free(ui->widget);
    submenu_free(ui->submenu);
    furi_semaphore_free(ui->closed);
    free(ui);
}

void cepas_ui_hide(CepasUi* ui) {
    view_holder_set_view(ui->holder, NULL);
}

int32_t cepas_ui_menu(CepasUi* ui, const char* const* labels, size_t count, uint32_t selected) {
    submenu_reset(ui->submenu);
    for(size_t i = 0; i < count; i++)
        submenu_add_item(ui->submenu, labels[i], i, menu_callback, ui);
    submenu_set_selected_item(ui->submenu, selected);
    return show(ui, submenu_get_view(ui->submenu));
}

bool cepas_ui_text(CepasUi* ui, const char* text, const char* button) {
    widget_reset(ui->widget);
    widget_add_text_scroll_element(ui->widget, 0, 0, 128, button ? 64 - BUTTON_HEIGHT : 64, text);
    if(button)
        widget_add_button_element(ui->widget, GuiButtonTypeLeft, button, button_callback, ui);
    return show(ui, widget_get_view(ui->widget)) == 0;
}

void cepas_ui_hex(CepasUi* ui, const char* text) {
    text_box_reset(ui->text_box);
    text_box_set_font(ui->text_box, TextBoxFontHex);
    text_box_set_text(ui->text_box, text);
    show(ui, text_box_get_view(ui->text_box));
}

int32_t cepas_ui_ask(
    CepasUi* ui,
    const char* header,
    const char* text,
    const char* left,
    const char* right) {
    dialog_ex_reset(ui->dialog);
    dialog_ex_set_header(ui->dialog, header, 64, 0, AlignCenter, AlignTop);
    dialog_ex_set_text(ui->dialog, text, 64, 16, AlignCenter, AlignTop);
    dialog_ex_set_left_button_text(ui->dialog, left);
    dialog_ex_set_right_button_text(ui->dialog, right);
    dialog_ex_set_context(ui->dialog, ui);
    dialog_ex_set_result_callback(ui->dialog, dialog_callback);
    return show(ui, dialog_ex_get_view(ui->dialog));
}

void cepas_ui_popup(CepasUi* ui, const char* header, const char* text) {
    popup_reset(ui->popup);
    popup_set_header(ui->popup, header, 64, 14, AlignCenter, AlignBottom);
    popup_set_text(ui->popup, text, 64, 28, AlignCenter, AlignTop);
    popup_set_context(ui->popup, ui);
    popup_set_callback(ui->popup, done_callback);
    popup_set_timeout(ui->popup, POPUP_MS);
    popup_enable_timeout(ui->popup);
    show(ui, popup_get_view(ui->popup));
}

size_t cepas_ui_setting(
    CepasUi* ui,
    const char* label,
    const char* const* values,
    size_t count,
    size_t selected) {
    variable_item_list_reset(ui->settings);
    VariableItem* item =
        variable_item_list_add(ui->settings, label, count, setting_callback, (void*)values);
    variable_item_set_current_value_index(item, selected);
    setting_callback(item);
    show(ui, variable_item_list_get_view(ui->settings));
    return variable_item_get_current_value_index(item);
}

bool cepas_ui_name(
    CepasUi* ui,
    const char* header,
    char* name,
    size_t name_size,
    TextInputValidatorCallback validator,
    void* validator_context) {
    text_input_reset(ui->text_input);
    text_input_set_header_text(ui->text_input, header);
    text_input_set_result_callback(ui->text_input, done_callback, ui, name, name_size, true);
    text_input_set_validator(ui->text_input, validator, validator_context);
    return show(ui, text_input_get_view(ui->text_input)) == 0;
}
