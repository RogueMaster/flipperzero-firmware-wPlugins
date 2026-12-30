#pragma once

#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

#ifdef __cplusplus
extern "C" {
#endif

// What the detection found out about a USCUID-UL. The code that talks to one is in uscuid_ul_poller.h.

#define USCUID_UL_CONFIG_SIZE        (16)
// Failed pages are tracked as a bitmap (1 bit/page) so a Partial result can list every page
// that didn't take, in ascending order. Sized for the largest supported type (NTAG216, 231 pg).
#define USCUID_UL_MAX_PAGES          (231)
#define USCUID_UL_FAILED_BITMAP_SIZE ((USCUID_UL_MAX_PAGES + 7) / 8)

#define USCUID_UL_PWD_SIZE (4) // MFUL/NTAG password length

// Which magic backdoor wakeup the card answered. The poller probes A (40/43) then B
// (20/23) and records whichever ACKs; it does NOT read a wakeup-selector byte from config
// (detection happens before config is read). None == no backdoor answered.
typedef enum {
    UscuidUlWakeupNone,
    UscuidUlWakeupA,
    UscuidUlWakeupB,
} UscuidUlWakeup;

// Result of non-destructive detection / variation check.
typedef struct {
    bool is_uscuid_ul; // confirmed: config matched the magic framing (0x85, or 0x7A 0xFF backdoor-on)
    uint8_t config[USCUID_UL_CONFIG_SIZE];
    UscuidUlWakeup wakeup; // backdoor entry that answered (or None)
    MfUltralightType type; // preset byte cfg[7] (cfg[9] refines UL21 -> Ultra). Valid ONLY when
        // type_known; left at Origin otherwise -- gate reads of type/is_ultra on type_known.
    bool type_known; // preset byte recognised
    bool is_ultra; // UL21 + Mikron vendor (cfg[9]==0x34) -> display "UL21 (Ultra)"
    bool maybe_ul5; // unpersonalized UL-5 hint (UID prefix AA 55); detect-only, never writable
} UscuidUlData;

// UI label for the variant: "UL11", "UL21", "UL21 (Ultra)", "NTAG213/215/216",
// "UL-C (write N/A)", or "Unknown". Returns a static string.
const char* uscuid_ul_get_variant_name(const UscuidUlData* data);

// Compact name for a plain Ultralight type: "UL11"/"UL21"/"NTAG213/5/6"/"UL-C"/"Unknown".
const char* uscuid_ul_type_name(MfUltralightType type);

// True when this detected tag can be written: a confirmed USCUID-UL with a recognised,
// supported type. UL-C is display-only ("write N/A"); an unrecognised preset is not writable.
bool uscuid_ul_data_is_writable(const UscuidUlData* data);

#ifdef __cplusplus
}
#endif
