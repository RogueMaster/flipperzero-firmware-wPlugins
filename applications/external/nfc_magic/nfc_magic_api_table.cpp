#include "nfc_magic_api_table.h"

#include <flipper_application/api_hashtable/api_hashtable.h>
#include <flipper_application/api_hashtable/compilesort.hpp>

#include "nfc_magic_app_i.h"
#include "helpers/nfc_magic_plan.h"

// The build checks the plugins against the firmware's API alone. So it warns about each function of this
// table that a plugin uses ("Symbols not resolved"), which is fine. A name in that warning that is not in
// this table is not: that plugin can't be loaded.
static constexpr auto nfc_magic_api_table = sort(create_array_t<sym_entry>(
    API_METHOD(magic_model_add_item, void, (MagicModel*, uint8_t, const char*, const char*)),
    API_METHOD(magic_model_select_item, void, (MagicModel*, uint32_t)),
    API_METHOD(
        magic_model_set_message,
        void,
        (MagicModel*, InkGlyph, const char*, const char*, const char*)),
    API_METHOD(magic_view_commit, void, (MagicView*)),
    API_METHOD(magic_view_get_screen, MagicScreen, (MagicView*)),
    API_METHOD(nfc_magic_app_blink_start, void, (NfcMagicApp*)),
    API_METHOD(nfc_magic_app_blink_stop, void, (NfcMagicApp*)),
    API_METHOD(nfc_magic_app_enter_write_uid, void, (NfcMagicApp*)),
    API_METHOD(nfc_magic_app_get_card_name, const char*, (const NfcMagicApp*)),
    API_METHOD(nfc_magic_app_get_write_uid_len, uint8_t, (const NfcMagicApp*)),
    API_METHOD(nfc_magic_app_is_working, bool, (NfcMagicApp*)),
    API_METHOD(nfc_magic_app_open_card_menu, MagicModel*, (NfcMagicApp*)),
    API_METHOD(
        nfc_magic_app_open_screen,
        MagicModel*,
        (NfcMagicApp*, MagicScreen, const char*, const char*)),
    API_METHOD(nfc_magic_app_show_card_search, void, (NfcMagicApp*, bool)),
    API_METHOD(nfc_magic_app_show_fail, void, (NfcMagicApp*, NfcMagicFailReason)),
    API_METHOD(nfc_magic_app_show_progress, void, (NfcMagicApp*, const char*, const char*, bool)),
    API_METHOD(nfc_magic_app_show_screen, void, (NfcMagicApp*)),
    API_METHOD(nfc_magic_app_show_success, void, (NfcMagicApp*, NfcMagicSuccess)),
    API_METHOD(nfc_magic_app_switch_to_card_menu, void, (NfcMagicApp*)),
    API_METHOD(nfc_magic_app_switch_to_start, void, (NfcMagicApp*)),
    API_METHOD(nfc_magic_app_start_job, void, (NfcMagicApp*, NfcMagicJob)),
    API_METHOD(nfc_magic_app_stop_job, void, (NfcMagicApp*)),
    API_METHOD(nfc_magic_app_update_progress, void, (NfcMagicApp*)),
    API_METHOD(nfc_magic_plan_make, MfcWritePlan, (const NfcMagicApp*, bool)),
    API_METHOD(mfc_write_plan_get_kept, uint16_t, (const MfcWritePlan*)),
    API_METHOD(nfc_magic_text_direct_write, const char*, (Gen4DirectWriteBlock0Mode)),
    API_METHOD(nfc_magic_text_shadow_mode, const char*, (Gen4ShadowMode)),
    API_METHOD(nfc_magic_text_uid, void, (char*, size_t, const uint8_t*, size_t)),
    API_METHOD(nfc_magic_uid_patch_mf_classic_block_0, void, (uint8_t*, const uint8_t*, uint8_t)),
    API_METHOD(nfc_magic_uid_patch_mf_ultralight_pages, void, (uint8_t*, const uint8_t*)),
    API_METHOD(gen2_check_uid_write, Gen2UidWriteStatus, (const MfClassicData*, uint8_t)),
    API_METHOD(gen2_find_reset_key, bool, (const MfClassicData*, uint8_t, MfClassicKeyType*)),
    API_METHOD(gen2_find_write_key, bool, (const MfClassicData*, uint8_t, MfClassicKeyType*)),
    API_METHOD(gen4_alloc, Gen4*, ()),
    API_METHOD(gen4_config_dump_size_is_valid, bool, (size_t)),
    API_METHOD(gen4_config_get_write_uid_len, uint8_t, (const Gen4Config*)),
    API_METHOD(gen4_config_is_shadow_mode_on, bool, (const Gen4Config*)),
    API_METHOD(gen4_config_size_is_known, bool, (const Gen4*)),
    API_METHOD(gen4_copy, void, (Gen4*, const Gen4*)),
    API_METHOD(gen4_free, void, (Gen4*)),
    API_METHOD(gen4_get_config_size_or_max, size_t, (const Gen4*)),
    API_METHOD(gen4_get_configuration_name, const char*, (const Gen4Config*)),
    API_METHOD(gen4_get_uid_len_num, const char*, (Gen4UIDLength)),
    API_METHOD(gen4_password_is_set, bool, (const Gen4Password*)),
    API_METHOD(gen4_password_reset, void, (Gen4Password*)),
    API_METHOD(gen4_reset, void, (Gen4*)),
    API_METHOD(uscuid_ul_data_is_writable, bool, (const UscuidUlData*))));

static_assert(!has_hash_collisions(nfc_magic_api_table), "API method hash collision");

constexpr HashtableApiInterface nfc_magic_hashtable_api_interface{
    {
        .api_version_major = 0,
        .api_version_minor = 0,
        .resolver_callback = &elf_resolve_from_hashtable,
    },
    nfc_magic_api_table.cbegin(),
    nfc_magic_api_table.cend(),
};

extern "C" const ElfApiInterface* const nfc_magic_api_interface =
    &nfc_magic_hashtable_api_interface;
