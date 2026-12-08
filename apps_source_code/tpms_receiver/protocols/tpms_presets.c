#include "tpms_presets.h"

#include <cc1101_regs.h>
#include <lib/flipper_format/flipper_format.h>
#include <string.h>

/* 20 kBaud, 2-FSK, 28.56 kHz deviation, 325 kHz RX BW (ProtoView TPMS1). */
static const uint8_t tpms_preset_fsk_20k_regs[] = {
    CC1101_IOCFG0,
    0x0D,
    CC1101_FSCTRL1,
    0x06,
    CC1101_PKTCTRL0,
    0x32,
    CC1101_PKTCTRL1,
    0x04,
    CC1101_MDMCFG0,
    0x00,
    CC1101_MDMCFG1,
    0x02,
    CC1101_MDMCFG2,
    0x04,
    CC1101_MDMCFG3,
    0x93,
    CC1101_MDMCFG4,
    0x59,
    CC1101_DEVIATN,
    0x41,
    CC1101_MCSM0,
    0x18,
    CC1101_FOCCFG,
    0x16,
    CC1101_AGCCTRL0,
    0x91,
    CC1101_AGCCTRL1,
    0x00,
    CC1101_AGCCTRL2,
    0x07,
    CC1101_WORCTRL,
    0xFB,
    CC1101_FREND0,
    0x10,
    CC1101_FREND1,
    0x56,
    0x00,
    0x00,
    0xC0,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
};

/* 10 kBaud, ASK/OOK, 650 kHz RX BW (ProtoView TPMS2). */
static const uint8_t tpms_preset_ook_10k_regs[] = {
    CC1101_IOCFG0,
    0x0D,
    CC1101_FIFOTHR,
    0x07,
    CC1101_PKTCTRL0,
    0x32,
    CC1101_FSCTRL1,
    0x06,
    CC1101_MDMCFG0,
    0x00,
    CC1101_MDMCFG1,
    0x00,
    CC1101_MDMCFG2,
    0x30,
    CC1101_MDMCFG3,
    0x93,
    CC1101_MDMCFG4,
    0x18,
    CC1101_MCSM0,
    0x18,
    CC1101_FOCCFG,
    0x18,
    CC1101_AGCCTRL0,
    0x91,
    CC1101_AGCCTRL1,
    0x00,
    CC1101_AGCCTRL2,
    0x07,
    CC1101_WORCTRL,
    0xFB,
    CC1101_FREND0,
    0x11,
    CC1101_FREND1,
    0xB6,
    0x00,
    0x00,
    0x00,
    0xC0,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
};

/* 20 kBaud, GFSK, 19.04 kHz deviation, 325 kHz RX BW (ProtoView TPMS3, good for Toyota). */
static const uint8_t tpms_preset_gfsk_20k_regs[] = {
    CC1101_IOCFG0,
    0x0D,
    CC1101_FSCTRL1,
    0x06,
    CC1101_PKTCTRL0,
    0x32,
    CC1101_PKTCTRL1,
    0x04,
    CC1101_MDMCFG0,
    0x00,
    CC1101_MDMCFG1,
    0x02,
    CC1101_MDMCFG2,
    0x10,
    CC1101_MDMCFG3,
    0x93,
    CC1101_MDMCFG4,
    0x59,
    CC1101_DEVIATN,
    0x34,
    CC1101_MCSM0,
    0x18,
    CC1101_FOCCFG,
    0x16,
    CC1101_AGCCTRL0,
    0x80,
    CC1101_AGCCTRL1,
    0x58,
    CC1101_AGCCTRL2,
    0x87,
    CC1101_WORCTRL,
    0xFB,
    CC1101_FREND0,
    0x10,
    CC1101_FREND1,
    0x56,
    0x00,
    0x00,
    0xC0,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
};

/* 40 kBaud, 2-FSK, 28.56 kHz deviation, 270 kHz RX BW (BMW Gen4/5, Audi, Mercedes 25 us). */
static const uint8_t tpms_preset_fsk_40k_regs[] = {
    CC1101_IOCFG0,
    0x0D,
    CC1101_FSCTRL1,
    0x06,
    CC1101_PKTCTRL0,
    0x32,
    CC1101_PKTCTRL1,
    0x04,
    CC1101_MDMCFG0,
    0x00,
    CC1101_MDMCFG1,
    0x02,
    CC1101_MDMCFG2,
    0x04,
    CC1101_MDMCFG3,
    0x93,
    CC1101_MDMCFG4,
    0x6A,
    CC1101_DEVIATN,
    0x41,
    CC1101_MCSM0,
    0x18,
    CC1101_FOCCFG,
    0x16,
    CC1101_AGCCTRL0,
    0x91,
    CC1101_AGCCTRL1,
    0x00,
    CC1101_AGCCTRL2,
    0x07,
    CC1101_WORCTRL,
    0xFB,
    CC1101_FREND0,
    0x10,
    CC1101_FREND1,
    0x56,
    0x00,
    0x00,
    0xC0,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
};

/* 40 kBaud, ASK/OOK, 650 kHz RX BW (TRW OOK, EezTire, Jansite TY468, iMars T240 50 us). */
static const uint8_t tpms_preset_ook_40k_regs[] = {
    CC1101_IOCFG0,
    0x0D,
    CC1101_FIFOTHR,
    0x07,
    CC1101_PKTCTRL0,
    0x32,
    CC1101_FSCTRL1,
    0x06,
    CC1101_MDMCFG0,
    0x00,
    CC1101_MDMCFG1,
    0x00,
    CC1101_MDMCFG2,
    0x30,
    CC1101_MDMCFG3,
    0x93,
    CC1101_MDMCFG4,
    0x1A,
    CC1101_MCSM0,
    0x18,
    CC1101_FOCCFG,
    0x18,
    CC1101_AGCCTRL0,
    0x91,
    CC1101_AGCCTRL1,
    0x00,
    CC1101_AGCCTRL2,
    0x07,
    CC1101_WORCTRL,
    0xFB,
    CC1101_FREND0,
    0x11,
    CC1101_FREND1,
    0xB6,
    0x00,
    0x00,
    0x00,
    0xC0,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
};

/* 4.8 kBaud, 2-FSK, 12.7 kHz deviation, 270 kHz RX BW (preloaded on OFW if absent). */
static const uint8_t tpms_preset_fm12k_regs[] = {
    CC1101_IOCFG0,
    0x0D,
    CC1101_FSCTRL1,
    0x06,
    CC1101_PKTCTRL0,
    0x32,
    CC1101_PKTCTRL1,
    0x04,
    CC1101_MDMCFG0,
    0x00,
    CC1101_MDMCFG1,
    0x02,
    CC1101_MDMCFG2,
    0x04,
    CC1101_MDMCFG3,
    0x83,
    CC1101_MDMCFG4,
    0x67,
    CC1101_DEVIATN,
    0x30,
    CC1101_MCSM0,
    0x18,
    CC1101_FOCCFG,
    0x16,
    CC1101_AGCCTRL0,
    0x91,
    CC1101_AGCCTRL1,
    0x00,
    CC1101_AGCCTRL2,
    0x07,
    CC1101_WORCTRL,
    0xFB,
    CC1101_FREND0,
    0x10,
    CC1101_FREND1,
    0x56,
    0x00,
    0x00,
    0xC0,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
};

typedef struct {
    const char* name;
    const uint8_t* data;
    size_t size;
} TpmsPresetDef;

static const TpmsPresetDef tpms_preloaded_presets[] = {
    {"TPMS_FSK", tpms_preset_fsk_20k_regs, sizeof(tpms_preset_fsk_20k_regs)},
    {"TPMS_OOK", tpms_preset_ook_10k_regs, sizeof(tpms_preset_ook_10k_regs)},
    {"TPMS_GFSK", tpms_preset_gfsk_20k_regs, sizeof(tpms_preset_gfsk_20k_regs)},
    {"FSK40k", tpms_preset_fsk_40k_regs, sizeof(tpms_preset_fsk_40k_regs)},
    {"OOK40k", tpms_preset_ook_40k_regs, sizeof(tpms_preset_ook_40k_regs)},
    {"FM12K", tpms_preset_fm12k_regs, sizeof(tpms_preset_fm12k_regs)},
};

void tpms_presets_preload(SubGhzSetting* setting) {
    furi_assert(setting);
    for(size_t i = 0; i < COUNT_OF(tpms_preloaded_presets); i++) {
        const TpmsPresetDef* def = &tpms_preloaded_presets[i];
        if(subghz_setting_get_inx_preset_by_name(setting, def->name) >= 0) continue;

        FlipperFormat* fff = flipper_format_string_alloc();
        if(flipper_format_write_hex(fff, "Custom_preset_data", def->data, def->size) &&
           flipper_format_rewind(fff)) {
            subghz_setting_load_custom_preset(setting, def->name, fff);
        }
        flipper_format_free(fff);
    }
}

bool tpms_preset_is_ook(const uint8_t* preset_data) {
    if(!preset_data) return false;
    for(size_t i = 0; i < 64 && preset_data[i] != 0; i += 2) {
        if(preset_data[i] == CC1101_MDMCFG2) {
            return (preset_data[i + 1] & 0x70) == 0x30;
        }
    }
    return false;
}

const char* tpms_preset_short_label(const char* preset_name) {
    if(!preset_name) return "--";
    if(strcmp(preset_name, "TPMS_FSK") == 0) return "TF";
    if(strcmp(preset_name, "TPMS_OOK") == 0) return "TO";
    if(strcmp(preset_name, "TPMS_GFSK") == 0) return "TG";
    if(strcmp(preset_name, "FSK40k") == 0) return "F4";
    if(strcmp(preset_name, "OOK40k") == 0) return "O4";
    return NULL;
}
