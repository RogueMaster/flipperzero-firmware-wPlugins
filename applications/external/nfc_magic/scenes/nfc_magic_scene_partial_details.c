#include "../nfc_magic_app_i.h"
#include "../helpers/nfc_magic_partial.h"

// Every block, or page, that a partial write or wipe left as it was, with the reason.

void nfc_magic_scene_partial_details_on_enter(void* context) {
    NfcMagicApp* instance = context;

    NfcMagicPartial partial;
    nfc_magic_partial_get(instance, &partial);

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenText, partial.is_wipe ? "Not wiped" : "Not written", NULL);
    snprintf(
        model->info,
        sizeof(model->info),
        "%u %s",
        partial.kept,
        nfc_magic_text_unit(partial.is_pages, partial.kept));
    model->left = "Back";
    nfc_magic_partial_cat_details(instance, &partial, magic_view_get_text(instance->magic_view));
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_partial_details_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void nfc_magic_scene_partial_details_on_exit(void* context) {
    UNUSED(context);
}
