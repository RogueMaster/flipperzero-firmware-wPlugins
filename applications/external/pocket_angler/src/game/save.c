// Pocket Angler - persistent save data.
//
// Byte-exact serialization so the device glue (and tests) can write/read
// SaveData without depending on struct padding or endianness.
//
// The layout is versioned and fixed-size (80 bytes in v3, 68 bytes in v1/v2).
// v1/v2 store the six species' best sizes at 34..45 and catch counts at 46..57
// (0 in v1). v3 keeps all of that and appends the loot state at 58..69:
// bait charges, owned lures, selected lure, trinket mask, equipped trinket,
// snag mask, trophy mask, selected bait. A v2 file migrates with defaults for
// the loot fields and byte 11 (bait_charges) copied into bait_count[BaitWorm].
// The `generation` counter orders the two on-disk slots (see main.c) so a torn
// write can never destroy the previous save.

#include "game.h"

#include <string.h>

_Static_assert(SPECIES_COUNT <= SAVE_SPECIES_MAX, "save file has too few species slots");
_Static_assert(SAVE_BYTES == 80u, "v3 save is 80 bytes");
_Static_assert(SAVE_BYTES >= SAVE_MIN_BYTES, "SAVE_BYTES smaller than the legacy layout");
_Static_assert(BaitCount == 4, "v3 reserves 4 bait charge bytes");
_Static_assert(TrinketCount <= 8, "trinket mask is 8 bits");
_Static_assert(LureCount <= 8, "lure mask is 8 bits");
_Static_assert(SnagCount <= 8, "snag mask is 8 bits");
_Static_assert(SPECIES_COUNT <= 8, "trophy mask is 8 bits");

#define SAVE_BEST_OFFSET   34u
#define SAVE_CAUGHT_OFFSET (SAVE_BEST_OFFSET + SAVE_SPECIES_MAX * 2u)

// v3 loot block: 58..69 (12 bytes), then 8 reserved bytes, then CRC at 78.
#define SAVE_BAIT_OFFSET       58u
#define SAVE_LURES_OFFSET      (SAVE_BAIT_OFFSET + BaitCount) // 62
#define SAVE_LURE_SEL_OFFSET   (SAVE_LURES_OFFSET + 1u) // 63
#define SAVE_TRINKETS_OFFSET   (SAVE_LURE_SEL_OFFSET + 1u) // 64..65
#define SAVE_TRINKET_EQ_OFFSET (SAVE_TRINKETS_OFFSET + 2u) // 66
#define SAVE_SNAGS_OFFSET      (SAVE_TRINKET_EQ_OFFSET + 1u) // 67
#define SAVE_TROPHIES_OFFSET   (SAVE_SNAGS_OFFSET + 1u) // 68
#define SAVE_BAIT_SEL_OFFSET   (SAVE_TROPHIES_OFFSET + 1u) // 69
// 70..77 reserved; bytes 70..71 now hold the per-save seabed loot seed (u16).
#define SAVE_LOOT_SEED_OFFSET  70u

#define SAVE_CRC_OFFSET    (SAVE_BYTES - 2u)
#define SAVE_V2_BYTES      68u
#define SAVE_V2_CRC_OFFSET (SAVE_V2_BYTES - 2u) // 66..67

#define LURE_MASK    ((uint8_t)((1u << LureCount) - 1u))
#define SNAG_MASK    ((uint8_t)((1u << SnagCount) - 1u))
#define TRINKET_MASK ((uint16_t)((1u << TrinketCount) - 1u))
#define TROPHY_MASK  ((uint8_t)((1u << SPECIES_COUNT) - 1u))

_Static_assert(
    SAVE_BYTES >= SAVE_CAUGHT_OFFSET + SAVE_SPECIES_MAX * 2u + 2u,
    "SAVE_BYTES too small");
_Static_assert(SAVE_BAIT_SEL_OFFSET + 1u <= SAVE_CRC_OFFSET, "loot block overlaps the CRC");
_Static_assert(SAVE_LOOT_SEED_OFFSET + 2u <= SAVE_CRC_OFFSET, "loot seed overlaps the CRC");

static uint16_t crc16_ccitt(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFFu;
    for(size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for(uint8_t b = 0; b < 8; b++) {
            if(crc & 0x8000u) {
                crc = (uint16_t)((crc << 1) ^ 0x1021u);
            } else {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

static void put_u16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)(v >> 8);
}

static void put_u32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)(v >> 24);
}

static uint16_t get_u16(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint8_t clamp_u8(uint8_t v, uint8_t lo, uint8_t hi) {
    if(v < lo) return lo;
    if(v > hi) return hi;
    return v;
}

static uint32_t loot_mix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}

uint16_t save_loot_seed_derive(const SaveData* save) {
    uint32_t h = 0x9E3779B9u;
    if(save != NULL) {
        h = loot_mix32(h ^ save->coins);
        h = loot_mix32(h ^ save->total_casts);
        h = loot_mix32(h ^ save->total_catches);
        h = loot_mix32(h ^ save->seen_mask);
    } else {
        h = loot_mix32(h);
    }
    uint16_t seed = (uint16_t)(h ^ (h >> 16));
    return seed != 0 ? seed : (uint16_t)0xA5A5u;
}

uint16_t save_loot_seed_advance(uint16_t seed) {
    // Different salt from save_loot_seed_derive so the trip chain and the
    // legacy-derived seed never coincide by construction.
    uint32_t h = loot_mix32(0x3C6EF372u ^ (uint32_t)seed);
    h = loot_mix32(h ^ 0x9E37u);
    uint16_t next = (uint16_t)(h ^ (h >> 16));
    return next != 0 ? next : (uint16_t)0x5A5Bu;
}

// ---------------------------------------------------------------------------
// Save data (serialized by hand: 80 bytes, little-endian, CRC-16 at the end)
//
//  0..3   "PANG"
//  4      version (3)
//  5      flags (bit0 = haptics OFF; 0 = haptics ON default; other bits 0)
//  6..7   generation (u16, bumped on every write; orders the A/B slots)
//  8      sound_on
//  9      rod_level
// 10      line_level
// 11      bait_count[BaitWorm] (legacy mirror of the v2 bait_charges byte)
// 12..15  coins
// 16..19  best_trip
// 20..21  best_cm
// 22..25  total_casts
// 26..29  total_catches
// 30..33  seen_mask
// 34..45  species_best_cm[SAVE_SPECIES_MAX]  (6 x u16)
// 46..57  species_caught[SAVE_SPECIES_MAX]   (6 x u16, v2; 0 in v1)
// 58..61  bait_count[BaitCount]              (v3; 0..BAIT_MAX each)
// 62      lures_mask                          (v3; bit per LureId owned)
// 63      lure_selected                       (v3; LureId)
// 64..65  trinkets_mask                       (v3; u16, bit per TrinketId)
// 66      trinket_equipped                    (v3; TrinketId or NO_TRINKET)
// 67      snags_mask                          (v3; bit per SnagId found)
// 68      trophies_mask                       (v3; bit per species mounted)
// 69      bait_selected                       (v3; BaitId)
// 70..71  loot_seed                           (v3; u16, nonzero seabed seed)
// 72..77  reserved (0)
// 78..79  crc16 over bytes 0..77
//
// A v1/v2 file is still 68 bytes with its CRC at 66..67; save_parse accepts
// either length, validates the CRC at the matching offset and migrates.
// ---------------------------------------------------------------------------

void save_defaults(SaveData* save) {
    memset(save, 0, sizeof(*save));
    save->sound_on = 1;
    save->rod_level = 1;
    save->line_level = 1;
    save->bait_selected = BaitWorm;
    save->lures_mask = (uint8_t)(1u << LureFloat);
    save->lure_selected = LureFloat;
    save->trinket_equipped = NO_TRINKET;
    // loot_seed starts 0 (save_defaults is the zero state); game_init derives
    // a fresh nonzero seed, and save_parse derives one for legacy saves.
    save->loot_seed = 0;
    save->loot_seed_derived = 0;
    save->haptics_on = 1; // default ON (file flag bit0 = 0)
}

size_t save_serialize(const SaveData* save, uint16_t generation, uint8_t* out) {
    memset(out, 0, SAVE_BYTES);
    out[0] = 'P';
    out[1] = 'A';
    out[2] = 'N';
    out[3] = 'G';
    out[4] = SAVE_VERSION;
    // Flags byte: bit0 is inverted haptics (0 = ON default for old saves).
    out[5] = save->haptics_on ? 0u : 1u;
    put_u16(out + 6, generation);
    out[8] = save->sound_on ? 1 : 0;
    out[9] = save->rod_level;
    out[10] = save->line_level;
    out[11] = clamp_u8(save->bait_count[BaitWorm], 0, BAIT_MAX);
    put_u32(out + 12, save->coins);
    put_u32(out + 16, save->best_trip);
    put_u16(out + 20, save->best_cm);
    put_u32(out + 22, save->total_casts);
    put_u32(out + 26, save->total_catches);
    put_u32(out + 30, save->seen_mask);
    for(uint8_t i = 0; i < SAVE_SPECIES_MAX; i++) {
        uint16_t best = i < SPECIES_COUNT ? save->species_best_cm[i] : 0;
        uint16_t caught = i < SPECIES_COUNT ? save->species_caught[i] : 0;
        put_u16(out + SAVE_BEST_OFFSET + i * 2, best);
        put_u16(out + SAVE_CAUGHT_OFFSET + i * 2, caught);
    }
    for(uint8_t i = 0; i < BaitCount; i++) {
        out[SAVE_BAIT_OFFSET + i] = clamp_u8(save->bait_count[i], 0, BAIT_MAX);
    }
    out[SAVE_LURES_OFFSET] = (uint8_t)(save->lures_mask & LURE_MASK);
    out[SAVE_LURE_SEL_OFFSET] = save->lure_selected;
    put_u16(out + SAVE_TRINKETS_OFFSET, (uint16_t)(save->trinkets_mask & TRINKET_MASK));
    out[SAVE_TRINKET_EQ_OFFSET] = save->trinket_equipped;
    out[SAVE_SNAGS_OFFSET] = (uint8_t)(save->snags_mask & SNAG_MASK);
    out[SAVE_TROPHIES_OFFSET] = (uint8_t)(save->trophies_mask & TROPHY_MASK);
    out[SAVE_BAIT_SEL_OFFSET] = save->bait_selected;
    put_u16(out + SAVE_LOOT_SEED_OFFSET, save->loot_seed);
    put_u16(out + SAVE_CRC_OFFSET, crc16_ccitt(out, SAVE_CRC_OFFSET));
    return SAVE_BYTES;
}

bool save_parse(const uint8_t* in, size_t len, SaveData* out, uint16_t* generation) {
    if(in == NULL || out == NULL) return false;
    if(len < SAVE_MIN_BYTES) return false;
    if(in[0] != 'P' || in[1] != 'A' || in[2] != 'N' || in[3] != 'G') return false;
    uint8_t version = in[4];
    if(version < 1 || version > SAVE_VERSION) return false;

    // v1/v2 are 68 bytes (CRC at 66..67); v3 is 80 bytes (CRC at 78..79).
    size_t crc_offset = version >= 3 ? SAVE_CRC_OFFSET : SAVE_V2_CRC_OFFSET;
    if(len < crc_offset + 2u) return false;
    if(crc16_ccitt(in, crc_offset) != get_u16(in + crc_offset)) return false;

    // Start from defaults so fields added in later versions keep sane values
    // when an older file is migrated.
    SaveData save;
    save_defaults(&save);

    if(version >= 2) {
        for(uint8_t i = 0; i < SPECIES_COUNT && i < SAVE_SPECIES_MAX; i++) {
            save.species_caught[i] = get_u16(in + SAVE_CAUGHT_OFFSET + i * 2);
        }
    }
    if(version >= 3) {
        for(uint8_t i = 0; i < BaitCount; i++) {
            save.bait_count[i] = clamp_u8(in[SAVE_BAIT_OFFSET + i], 0, BAIT_MAX);
        }
        save.lures_mask = (uint8_t)(in[SAVE_LURES_OFFSET] & LURE_MASK);
        save.lure_selected = in[SAVE_LURE_SEL_OFFSET];
        save.trinkets_mask = (uint16_t)(get_u16(in + SAVE_TRINKETS_OFFSET) & TRINKET_MASK);
        save.trinket_equipped = in[SAVE_TRINKET_EQ_OFFSET];
        save.snags_mask = (uint8_t)(in[SAVE_SNAGS_OFFSET] & SNAG_MASK);
        save.trophies_mask = (uint8_t)(in[SAVE_TROPHIES_OFFSET] & TROPHY_MASK);
        save.bait_selected = in[SAVE_BAIT_SEL_OFFSET];
    } else {
        // v1/v2: byte 11 is the single bait_charges counter (the worm stack).
        save.bait_count[BaitWorm] = clamp_u8(in[11], 0, BAIT_MAX);
    }

    save.sound_on = in[8] ? 1 : 0;
    // Byte 5 flags: bit0 = haptics OFF (0 = ON).  Old v1/v2/v3 saves have 0
    // there, so they migrate with haptics ON.
    save.haptics_on = (in[5] & 0x01u) ? 0u : 1u;
    save.rod_level = clamp_u8(in[9], 1, MAX_ROD_LEVEL);
    save.line_level = clamp_u8(in[10], 1, MAX_LINE_LEVEL);
    save.coins = get_u32(in + 12);
    save.best_trip = get_u32(in + 16);
    save.best_cm = get_u16(in + 20);
    save.total_casts = get_u32(in + 22);
    save.total_catches = get_u32(in + 26);
    save.seen_mask = get_u32(in + 30);
    for(uint8_t i = 0; i < SPECIES_COUNT && i < SAVE_SPECIES_MAX; i++) {
        save.species_best_cm[i] = get_u16(in + SAVE_BEST_OFFSET + i * 2);
    }

    // Sanitize the ids / masks so a corrupt or hand-edited file can never
    // point at a missing item or an out-of-range table entry.
    if(save.bait_selected >= BaitCount) save.bait_selected = BaitWorm;
    save.lures_mask |= (uint8_t)(1u << LureFloat); // the float is always owned
    if(save.lure_selected >= LureCount ||
       (save.lures_mask & (uint8_t)(1u << save.lure_selected)) == 0) {
        save.lure_selected = LureFloat;
    }
    if(save.trinket_equipped >= TrinketCount ||
       (save.trinkets_mask & (uint16_t)(1u << save.trinket_equipped)) == 0) {
        save.trinket_equipped = NO_TRINKET;
    }

    // v3 loot seed at bytes 70..71. A v1/v2 save has no loot block: derive a
    // deterministic nonzero seed from the counters read above and flag
    // loot_seed_derived so game_update / game_on_input raises save_dirty.
    // A v3 file with 0 at bytes 70..71 (written before the seed existed) is
    // left as 0 here (so a zero seed round-trips byte-comparably); the same
    // lazy derivation in game.c fills it in and sets save_dirty on first use.
    if(version < 3) {
        save.loot_seed = save_loot_seed_derive(&save);
        save.loot_seed_derived = 1;
    } else {
        save.loot_seed = get_u16(in + SAVE_LOOT_SEED_OFFSET);
        save.loot_seed_derived = 0;
    }

    *out = save;
    if(generation != NULL) *generation = get_u16(in + 6);
    return true;
}
