#pragma once

#include <gui/gui.h>
#include <gui/modules/dialog_ex.h>
#include <gui/modules/text_input.h>

/* The firmware's own screens. Each call blocks until the user is done with the screen, which
 * then stays up until the next call or cepas_ui_hide. Strings must stay valid until then. */
typedef struct CepasUi CepasUi;

CepasUi* cepas_ui_alloc(Gui* gui);
void cepas_ui_free(CepasUi* ui);
void cepas_ui_hide(CepasUi* ui);

/* Returns the chosen index, or -1 for Back. */
int32_t cepas_ui_menu(CepasUi* ui, const char* const* labels, size_t count, uint32_t selected);
/* Scrolling text with the markup of widget_add_text_scroll_element and an optional left button.
 * Returns true if the button was pressed. */
bool cepas_ui_text(CepasUi* ui, const char* text, const char* button);
/* Scrolling hex text. */
void cepas_ui_hex(CepasUi* ui, const char* text);
/* Returns a DialogExResult, or -1 for Back. */
int32_t cepas_ui_ask(
    CepasUi* ui,
    const char* header,
    const char* text,
    const char* left,
    const char* right);
/* Closes by itself. */
void cepas_ui_popup(CepasUi* ui, const char* header, const char* text);
/* A setting changed with Left and Right. Returns the index of the value it was left at. */
size_t cepas_ui_setting(
    CepasUi* ui,
    const char* label,
    const char* const* values,
    size_t count,
    size_t selected);
/* Edits name. Returns false for Back. */
bool cepas_ui_name(
    CepasUi* ui,
    const char* header,
    char* name,
    size_t name_size,
    TextInputValidatorCallback validator,
    void* validator_context);
