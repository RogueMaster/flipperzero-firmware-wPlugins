#pragma once

#include <nfc/nfc.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

/* Reads the ticket at the antenna. Returns false if it was moved away */
bool read_ultralight(Nfc* nfc, MfUltralightData* data);

/* Which paper ticket is it? Returns the name of its plugin, without the _plugin.fal suffix */
const char* ultralight_type(const MfUltralightData* data);
