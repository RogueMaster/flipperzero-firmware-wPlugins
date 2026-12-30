#pragma once

#include "../../nfc_magic_app_i.h"

// Stops and frees the poller, and keeps what it changed: the password and the settings that the menu
// shows, a retry needs and Write UID goes by.
void nfc_magic_gen4_stop(NfcMagicApp* instance);
