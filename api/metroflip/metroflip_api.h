/**
 * @file metroflip_api.h
 * @brief Application API example.
 *
 * This file contains an API that is internally implemented by the application
 * It is also exposed to plugins to allow them to use the application's API.
 */
#pragma once

#include <stdint.h>
#include "../../metroflip_i.h"
#include <gui/gui.h>
#include <gui/modules/widget_elements/widget_element.h>
#include "../calypso/calypso_i.h"
#include "../calypso/calypso_util.h"
#include <datetime.h>
#include <stdbool.h>

#include "metroflip_card_view.h"

#ifdef __cplusplus
extern "C" {
#endif

// metroflip

void metroflip_exit_widget_callback(GuiButtonType result, InputType type, void* context);
void metroflip_save_widget_callback(GuiButtonType result, InputType type, void* context);

void metroflip_app_blink_start(Metroflip* metroflip);

void metroflip_app_blink_stop(Metroflip* metroflip);

void locale_format_datetime_cat(FuriString* out, const DateTime* dt, bool time);

void uid_to_string(const uint8_t* uid, size_t uid_len, char* uid_str, size_t max_len);

extern const Icon I_RFIDDolphinReceive_97x61;
extern const Icon I_icon;
extern const Icon I_DolphinDone_80x58;
extern const Icon I_WarningDolphinFlip_45x42;
extern const Icon I_DolphinMafia_119x62;

/*******************/
#ifdef __cplusplus
}
#endif
