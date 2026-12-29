#pragma once

// Match the target RadioInterface.cpp RDEF entries and each profile's own preset list.
// Exclude UNSET, licensed-only bands, LoRa 2.4 GHz and reserved protobuf entries.
static const struct {
    uint8_t id;
    const char* name;
} mt_regions[] =
    {
        {1, "US"},      {2, "EU_433"},  {3, "EU_868"},  {29, "EU_866"},  {32, "EU_N_868"},
        {4, "CN"},      {5, "JP"},      {6, "ANZ"},     {22, "ANZ_433"}, {7, "KR"},
        {8, "TW"},      {9, "RU"},      {10, "IN"},     {11, "NZ_865"},  {12, "TH"},
        {14, "UA_433"}, {16, "MY_433"}, {17, "MY_919"}, {18, "SG_923"},  {19, "PH_433"},
        {20, "PH_868"}, {21, "PH_915"}, {23, "KZ_433"}, {24, "KZ_863"},  {25, "NP_865"},
        {26, "BR_902"},
},
  mt_presets[] = {
      {0, "Long Fast"},
      {1, "Long Slow"},
      {7, "Long Moderate"},
      {3, "Medium Slow"},
      {4, "Medium Fast"},
      {5, "Short Slow"},
      {6, "Short Fast"},
      {8, "Short Turbo"},
      {9, "Long Turbo"},
      {16, "Medium Turbo"},
      {10, "Lite Fast"},
      {11, "Lite Slow"},
      {13, "Narrow Slow"},
      {12, "Narrow Fast"},
};

static inline bool mt_allowed(uint8_t region, uint8_t preset) {
    // Avoid implicit EU sibling-region swaps. Require an explicit region choice.
    if(region == 29) {
        return preset == 10 || preset == 11;
    }
    if(region == 32) {
        return preset == 12 || preset == 13;
    }
    if(!region || region == 13 || region == 15 || region > 26) {
        return false;
    }
    if(preset <= 7 && preset != 2) {
        return true;
    }
    return region != 3 && (preset == 8 || preset == 9 || preset == 16);
}

static inline uint8_t mt_preset_id(const Radio* r) {
    if(!r->lora_valid || r->lora_len > sizeof(r->lora)) {
        return UINT8_MAX;
    }
    uint32_t mode = field((Slice){r->lora, r->lora_len}, 16).num;
    return mode <= UINT8_MAX ? (uint8_t)mode : UINT8_MAX;
}

static inline size_t
    write_profile(Radio* r, uint8_t out[256], uint32_t id, uint8_t region, uint8_t preset) {
    if(!r->ready || !r->self || r->self == BROADCAST || !id || !r->lora_valid || !r->lora_len ||
       r->lora_len > sizeof(r->lora) || !mt_allowed(region, preset)) {
        return 0;
    }
    Slice s = {r->lora, r->lora_len};
    uint8_t* p = out + 32;
    while(s.n) {
        const uint8_t* start = s.p;
        Field f;
        if(!next_field(&s, &f)) {
            return 0;
        }
        unsigned tag = f.key >> 3;
        // Drop custom BW/SF/CR, channel_num and override_frequency. Retain calibration
        // (frequency_offset), TX state and all unknown fields byte for byte. AdminModule
        // enables TX itself only on the initial UNSET -> configured transition.
        if(tag <= 5 || tag == 7 || tag == 11 || tag == 14) {
            continue;
        }
        memcpy(p, start, s.p - start);
        p += s.p - start;
    }
    const uint8_t profile[] = {8, 1, 16, preset, 56, region};
    memcpy(p, profile, sizeof(profile));
    return mt_wrap_lora(r, out, id, (unsigned)(p - (out + 32)) + sizeof(profile));
}
