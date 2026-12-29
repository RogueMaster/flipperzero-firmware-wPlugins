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
void metroflip_delete_widget_callback(GuiButtonType result, InputType type, void* context);

void metroflip_app_blink_start(Metroflip* metroflip);

void metroflip_app_blink_stop(Metroflip* metroflip);

int bit_slice_to_dec(const char* bit_representation, int start, int end);

void byte_to_binary(uint8_t byte, char* bits);

void locale_format_datetime_cat(FuriString* out, const DateTime* dt, bool time);

bool mf_classic_key_cache_load(MfClassicKeyCache* instance, const uint8_t* uid, size_t uid_len);

bool mf_classic_key_cache_get_next_key(
    MfClassicKeyCache* instance,
    uint8_t* sector_num,
    MfClassicKey* key,
    MfClassicKeyType* key_type);

void mf_classic_key_cache_reset(MfClassicKeyCache* instance);

KeyfileManager manage_keyfiles(
    char uid_str[],
    const uint8_t* uid,
    size_t uid_len,
    MfClassicKeyCache* instance,
    uint64_t key_mask_a_required,
    uint64_t key_mask_b_required);

void uid_to_string(const uint8_t* uid, size_t uid_len, char* uid_str, size_t max_len);

void handle_keyfile_case(
    Metroflip* app,
    const char* message_title,
    const char* log_message,
    FuriString* parsed_data,
    char card_type[]);

extern uint8_t read_file[5];
extern uint8_t apdu_success[2];
extern uint8_t select_app[8];

extern const Icon I_RFIDDolphinReceive_97x61;
extern const Icon I_icon;
extern const Icon I_DolphinDone_80x58;
extern const Icon I_WarningDolphinFlip_45x42;
extern const Icon I_DolphinMafia_119x62;

/*******************/
#ifdef __cplusplus
}
#endif
