#include "metroflip_api.h"
#include "metroflip_card_view.h"
#include "../../metroflip_i.h"

/*
 * A list of app's private functions and objects to expose for plugins.
 * It is used to generate a table of symbols for import resolver to use.
 * TBD: automatically generate this table from app's header files
 */
static constexpr auto metroflip_api_table = sort(create_array_t<sym_entry>(
    // card view
    API_METHOD(metroflip_card_view_alloc, View*, (Metroflip*)),
    API_METHOD(metroflip_card_view_set_title, void, (View*, const char*)),
    API_METHOD(metroflip_card_view_add_page, uint8_t, (View*, const char*)),
    API_METHOD(
        metroflip_card_view_add_field,
        void,
        (View*, uint8_t, const char*, const char*, bool)),
    API_METHOD(metroflip_card_view_set_save, void, (View*, bool)),
    API_METHOD(metroflip_card_view_set_delete, void, (View*, bool)),
    API_METHOD(metroflip_card_view_show, void, (Metroflip*)),

    // metroflip stuff
    API_METHOD(metroflip_exit_widget_callback, void, (GuiButtonType, InputType, void*)),
    API_METHOD(metroflip_save_widget_callback, void, (GuiButtonType, InputType, void*)),
    API_METHOD(metroflip_app_blink_start, void, (Metroflip*)),
    API_METHOD(metroflip_app_blink_stop, void, (Metroflip*)),
    API_METHOD(locale_format_datetime_cat, void, (FuriString*, const DateTime*, bool)),
    API_METHOD(uid_to_string, void, (const uint8_t*, size_t, char*, size_t)),

    API_VARIABLE(I_RFIDDolphinReceive_97x61, Icon)));
