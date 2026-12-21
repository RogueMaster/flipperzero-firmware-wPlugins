#include "interface.h"

#include <string.h>

void seader_uhf_settings_default_from_flipper_region(
    SeaderUhfSettings* settings,
    const char* flipper_region) {
    if(!settings) return;
    settings->region = SeaderUhfRegionUs;
    settings->power_cdbm = 2000U;
    settings->scan_power_cdbm = 2000U;
    settings->channel = SeaderUhfChannelAuto;
    if(!flipper_region) return;
    /* Flipper may report a country code instead of the generic EU region. */
    static const char* const european_countries =
        ",AT,BE,BG,CH,CY,CZ,DE,DK,EE,ES,FI,FR,GB,GR,HR,HU,IE,IS,IT,LI,LT,LU,LV,MT,NL,NO,PL,PT,RO,SE,SI,SK,UK,";
    char country[5] = {0};
    if(strlen(flipper_region) == 2U) {
        country[0] = ',';
        country[1] = flipper_region[0];
        country[2] = flipper_region[1];
        country[3] = ',';
    }
    if(strcmp(flipper_region, "EU") == 0 || (country[0] && strstr(european_countries, country)))
        settings->region = SeaderUhfRegionEu;
    else if(strcmp(flipper_region, "CN") == 0)
        settings->region = SeaderUhfRegionCn900;
    else if(strcmp(flipper_region, "KR") == 0)
        settings->region = SeaderUhfRegionKr;
    /* US, CA, JP and unknown country codes use the requested US fallback. */
}

void seader_uhf_settings_sio_profile(SeaderUhfSettings* settings) {
    if(!settings) return;
    settings->region = SeaderUhfRegionUs;
    settings->power_cdbm = 2000U;
    settings->channel = SeaderUhfChannelAuto;
}

void seader_uhf_settings_scan_profile(SeaderUhfSettings* settings) {
    if(!settings) return;
    settings->power_cdbm = settings->scan_power_cdbm;
}

uint8_t seader_uhf_settings_max_channel(uint8_t region) {
    switch(region) {
    case SeaderUhfRegionCn900:
    case SeaderUhfRegionCn800:
        return 19U;
    case SeaderUhfRegionUs:
        return 51U;
    case SeaderUhfRegionEu:
        return 14U;
    case SeaderUhfRegionKr:
        return 31U;
    default:
        return 0U;
    }
}

bool seader_uhf_settings_valid(const SeaderUhfSettings* settings) {
    if(!settings || settings->power_cdbm < SeaderUhfPowerMinCdbm ||
       settings->power_cdbm > SeaderUhfPowerMaxCdbm || settings->power_cdbm % 100U != 0U)
        return false;
    if(settings->scan_power_cdbm < SeaderUhfPowerMinCdbm ||
       settings->scan_power_cdbm > SeaderUhfPowerMaxCdbm || settings->scan_power_cdbm % 100U != 0U)
        return false;
    switch(settings->region) {
    case SeaderUhfRegionCn900:
    case SeaderUhfRegionUs:
    case SeaderUhfRegionEu:
    case SeaderUhfRegionCn800:
    case SeaderUhfRegionKr:
        break;
    default:
        return false;
    }
    return settings->channel == SeaderUhfChannelAuto ||
           settings->channel <= seader_uhf_settings_max_channel(settings->region);
}

bool seader_uhf_settings_select(
    SeaderUhfSettings* settings,
    SeaderUhfSettingsItem item,
    const char* flipper_region,
    uint16_t max_power_cdbm) {
    if(!settings) return false;
    if(!seader_uhf_settings_valid(settings))
        seader_uhf_settings_default_from_flipper_region(settings, flipper_region);
    switch(item) {
    case SeaderUhfSettingsItemRegion: {
        static const uint8_t regions[] = {
            SeaderUhfRegionUs,
            SeaderUhfRegionEu,
            SeaderUhfRegionCn900,
            SeaderUhfRegionCn800,
            SeaderUhfRegionKr,
        };
        size_t index = 0U;
        while(index < sizeof(regions) && regions[index] != settings->region)
            index++;
        settings->region = regions[(index + 1U) % sizeof(regions)];
        if(settings->channel != SeaderUhfChannelAuto &&
           settings->channel > seader_uhf_settings_max_channel(settings->region))
            settings->channel = SeaderUhfChannelAuto;
        return true;
    }
    case SeaderUhfSettingsItemPower:
        if(max_power_cdbm < SeaderUhfPowerMinCdbm || max_power_cdbm > SeaderUhfPowerMaxCdbm)
            return false;
        settings->power_cdbm = settings->power_cdbm >= max_power_cdbm ?
                                   SeaderUhfPowerMinCdbm :
                                   settings->power_cdbm + 100U;
        return true;
    case SeaderUhfSettingsItemScanPower:
        if(max_power_cdbm < SeaderUhfPowerMinCdbm || max_power_cdbm > SeaderUhfPowerMaxCdbm)
            return false;
        settings->scan_power_cdbm = settings->scan_power_cdbm >= max_power_cdbm ?
                                        SeaderUhfPowerMinCdbm :
                                        settings->scan_power_cdbm + 100U;
        return true;
    case SeaderUhfSettingsItemChannel:
        settings->channel = settings->channel == SeaderUhfChannelAuto ? 0U :
                            settings->channel < seader_uhf_settings_max_channel(settings->region) ?
                                                                        settings->channel + 1U :
                                                                        SeaderUhfChannelAuto;
        return true;
    case SeaderUhfSettingsItemReset:
        seader_uhf_settings_default_from_flipper_region(settings, flipper_region);
        return true;
    default:
        return false;
    }
}
