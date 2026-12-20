#pragma once

typedef enum {
    SeaderCredentialTypeNone,
    SeaderCredentialTypePicopass,
    SeaderCredentialType14A,
    SeaderCredentialTypeMifareClassic,
    SeaderCredentialTypeVirtual,
    SeaderCredentialTypeConfig,
    // appended: the values above are shared with the HF plugin
    SeaderCredentialTypeUhf,
} SeaderCredentialType;
