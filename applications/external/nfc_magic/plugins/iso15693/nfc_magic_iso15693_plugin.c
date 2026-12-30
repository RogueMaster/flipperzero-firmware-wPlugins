#include "../../nfc_magic_app_i.h"

#include <flipper_application/flipper_application.h>

// Its write and wipe differ so much from the other cards' that they have a scene of their own
static const NfcMagicPluginScene nfc_magic_iso15693_scenes[] = {
    NFC_MAGIC_PLUGIN_SCENE(iso15693, Iso15693),
    NFC_MAGIC_PLUGIN_SCENE(iso15693_get_info, Iso15693GetInfo),
    NFC_MAGIC_PLUGIN_SCENE(iso15693_info, Iso15693Info),
    NFC_MAGIC_PLUGIN_SCENE(iso15693_write_input, Iso15693WriteInput),
    NFC_MAGIC_PLUGIN_SCENE(iso15693_write, Iso15693Write),
    NFC_MAGIC_PLUGIN_SCENE(iso15693_write_fail, Iso15693WriteFail),
    NFC_MAGIC_PLUGIN_SCENE(iso15693_partial_details, Iso15693PartialDetails),
};

static const NfcMagicPlugin nfc_magic_iso15693_plugin = {
    .scenes = nfc_magic_iso15693_scenes,
    .scenes_count = COUNT_OF(nfc_magic_iso15693_scenes),
};

NFC_MAGIC_PLUGIN_ENTRY(iso15693)
