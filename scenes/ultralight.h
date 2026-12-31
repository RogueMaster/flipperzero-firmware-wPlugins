#pragma once

#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

/* Which paper ticket is it? Returns the name of its plugin, without the _plugin.fal suffix */
const char* ultralight_type(const MfUltralightData* data);
