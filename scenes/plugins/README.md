# How to add a card

1. A scene finds out which card it is, reads it into `app->nfc_device` and sets `app->card_type` to the name of a plugin.
   For a card at the antenna this is `metroflip_scene_auto.c`, for a saved one `metroflip_scene_load.c`.
2. The parse scene loads `<name>_plugin.fal`. The plugin adds pages to the card view, nothing else.

So a new card is a plugin that shows it, and a line that recognises it. Saving, deleting and opening saved files work without
any more code.

## The plugin

```c
#include "common/card_plugin.h"

#include <bit_lib.h>

static bool example_show(View* view, const NfcDeviceData* data) {
    const MfClassicData* card = data;
    if(!mf_classic_is_block_read(card, 4)) return false; // another card, or not readable
    const uint8_t* block = card->block[4].data;

    uint8_t page = metroflip_card_view_add_page(view, "Card Info");
    card_add_money(view, page, "Balance", "$", bit_lib_bytes_to_num_le(block, 2)); // in cents
    card_add(view, page, "Card Number", "%lu", (uint32_t)bit_lib_bytes_to_num_be(&block[4], 4));
    return true;
}

const CardPlugin card_plugin = {
    .title = "Example",
    .protocol = NfcProtocolMfClassic,
    .show = example_show,
};
```

And in `application.fam`:

```python
App(
    appid="example_plugin",
    apptype=FlipperAppType.PLUGIN,
    entry_point="card_plugin_ep",
    requires=["metroflip"],
    sources=["scenes/plugins/example.c", "scenes/plugins/common/card_*.c"],
    fal_embedded=True,
)
```

`common/card_fields.h` has the functions for money, dates and names from a list, `common/card_file.h` those for the files
of a DESFire card. A label has up to 19 characters, a value up to 31, and about 25 fit on a line of the screen.

## Where the card is recognised

| **Card** | **What to do** |
|---|---|
| MIFARE Classic, all cards have the same keys | A new `CardType` before `CARD_TYPE_LAST_WITH_KEYS` in `scenes/keys.h`. In `scenes/keys.c`: one of its keys in `simple_checks`, the plugin in `card_types`. All keys go to `files/keys/<plugin>.keys`, in the format of the files there |
| MIFARE Classic, each card has other keys | The app takes the keys that the NFC app has found, it keeps them when the card is saved there. The plugin `classic` tries its cards on the data: a `ClassicCard` in `common/classic_example.c`, listed in `classic.c` |
| MIFARE DESFire | One line in `files/desfire/cards.txt`: the id of the application, the plugin, and 0 (1 = known, but locked). If only the number can be read: a line in the table of `number.c` |
| MIFARE Ultralight | `scenes/ultralight.c` |
| Card with a processor (ISO 14443-4) | A `ChipApplication` with its commands and a function that shows the answers, listed in `atr.c`, see `common/chip_card.h` |
| Calypso | A `CalypsoDecoder` in `api/calypso/transit`, listed in `calypso.c`, and the name of the network in `api/calypso/calypso_util.c` |
| FeliCa | `metroflip_scene_auto.c` and `metroflip_scene_load.c` tell the cards apart by their services |

Then add its name to `metroflip_scene_supported.c`, the README and the changelog.

## Good to know

- Long lists, like the names of stations, belong to `files`: they stay on the SD card. A line is `id,name`, and
  `card_add_station` finds it. If they come from another project, its licence belongs to `CREDITS.md`
- Everything in the main app stays in memory all the time, a plugin only while its card is shown
- The names of the plugins have no space. A `card_type` with a space is a card without a plugin, it gets the page
  "Unsupported" with this name
- `app->card_type` must not point to the memory of the plugin
- A plugin can only use the functions of the firmware and those in `api/metroflip/metroflip_api_table_i.h`. If one is
  missing, the build only warns, and the plugin does not start on the device
- Momentum and Unleashed do not have all functions of the official firmware, and the names of some are different. If
  the main app needs one that is missing, it does not start at all. `targets/f7/api_symbols.csv` in the sources of a
  firmware lists what it has: look there before you use a function that is new to Metroflip
- Nobody wants to show the name on their card to others: the app only says if a card is personal
