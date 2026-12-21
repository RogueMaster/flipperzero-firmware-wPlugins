#pragma once

#include <storage/storage.h>

/* Load/save the link-cable pinout. Same file and format as flipper-gblink's
 * gblink_pinconf_load/save, which never free their FlipperFormat. */
void pkb_pinconf_load(Storage* storage, void* gblink);
void pkb_pinconf_save(Storage* storage, void* gblink);
