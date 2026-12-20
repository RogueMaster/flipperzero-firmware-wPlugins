#pragma once

#include "../seader_credential.h"

#define SEADER_SAVE_PLUGIN_ID      "plugin_save"
#define SEADER_SAVE_PLUGIN_VERSION 1

// All inputs are borrowed until write returns. Only Picopass uses the two extra blocks.
typedef struct {
    bool (*write)(
        SeaderCredential* cred,
        const char* name,
        const uint8_t* csn,
        const uint8_t* debit_key);
} SeaderSavePlugin;
