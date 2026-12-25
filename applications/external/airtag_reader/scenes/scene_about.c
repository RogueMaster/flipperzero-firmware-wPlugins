#include "../airtag_reader_i.h"

#define ABOUT_TEXT                   \
    "\e#Reader for AirTag\n"         \
    "Version " FAP_VERSION "\n"      \
    "\n"                             \
    "Reads the NFC tag of AirTags\n" \
    "and other Find My items.\n"     \
    "\n"                             \
    "Hold the white side of the\n"   \
    "AirTag to Flipper's back.\n"    \
    "It needs a working battery.\n"  \
    "\n"                             \
    "A paired AirTag shares only\n"  \
    "an anonymous ID, which\n"       \
    "changes over time. This app\n"  \
    "cannot locate the AirTag or\n"  \
    "identify its owner.\n"          \
    "\n"                             \
    "Not affiliated with Apple.\n"   \
    "AirTag and Find My are\n"       \
    "trademarks of Apple Inc.\n"     \
    "\n"                             \
    "github.com/Kryptoxic/\n"        \
    "AirtagReader"

void airtag_reader_scene_about_on_enter(void* context) {
    AirtagReader* app = context;

    widget_add_text_scroll_element(app->widget, TEXT_AREA_FULL, ABOUT_TEXT);
    view_dispatcher_switch_to_view(app->view_dispatcher, AirtagReaderViewWidget);
}

bool airtag_reader_scene_about_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void airtag_reader_scene_about_on_exit(void* context) {
    AirtagReader* app = context;
    widget_reset(app->widget);
}
