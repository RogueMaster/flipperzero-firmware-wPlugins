#include "signalmon_game.h"
#include "signalmon_species.h"
#include <string.h>
#include <stdio.h>

static uint32_t g_rng_state = 0x51A7C0DEU;

void signalmon_rng_seed(uint32_t seed) {
    if(seed == 0) seed = 0x51A7C0DEU;
    g_rng_state = seed;
}

uint32_t signalmon_rng_next(uint32_t* rng_state) {
    uint32_t x = *rng_state;
    if(x == 0) x = 0x51A7C0DEU;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *rng_state = x;
    return x;
}

static uint32_t rng_rand(void) {
    return signalmon_rng_next(&g_rng_state);
}

void signalmon_game_init(SignalmonState* state) {
    memset(state, 0, sizeof(*state));
    state->save.magic = SIGNALMON_SAVE_MAGIC;
    state->save.version = SIGNALMON_SAVE_VERSION;
    state->save.next_instance_id = 1;
    state->save.next_obtained_order = 1;
    for(uint8_t i = 0; i < SIGNALMON_TEAM_SIZE; i++) {
        state->save.team_indices[i] = SIGNALMON_NO_SLOT;
    }
    strncpy(state->save.trainer_name, "Trainer", SIGNALMON_TRAINER_MAX_LEN);
    state->save.trainer_name[SIGNALMON_TRAINER_MAX_LEN] = '\0';
    state->save.settings.animations_enabled = 1;
    state->save.settings.sound_enabled = 1;
    state->save.settings.demo_mode = 0;
    state->screen = SignalmonScreenTitle;
    state->subghz_freq_idx = 1; /* 433.92 MHz default */
    state->last_revealed_idx = 0xFFFF;
    signalmon_rebuild_collection_view(state);
    signalmon_rebuild_pedia_view(state);
}

/* Exact rarity distribution: 55% + 25% + 14% + 5% + 1% = 100%. */
SignalmonRarity signalmon_roll_rarity(uint32_t roll_0_99) {
    uint32_t r = roll_0_99 % 100U;
    if(r < 55U) return SignalmonRarityCommon;
    if(r < 80U) return SignalmonRarityUncommon;
    if(r < 94U) return SignalmonRarityRare;
    if(r < 99U) return SignalmonRarityEpic;
    return SignalmonRarityLegendary;
}

uint16_t
    signalmon_pick_species(SignalmonCategory cat, SignalmonRarity rarity, uint32_t tie_breaker) {
    uint16_t matches[SIGNALMON_SPECIES_COUNT];
    uint16_t count = 0;
    for(uint16_t i = 0; i < SIGNALMON_SPECIES_COUNT; i++) {
        const SignalmonSpecies* sp = signalmon_species_get(i);
        if(sp->category == cat && sp->rarity == rarity) {
            matches[count++] = i;
        }
    }
    if(count == 0) {
        /* Fallback: any species in category */
        for(uint16_t i = 0; i < SIGNALMON_SPECIES_COUNT; i++) {
            const SignalmonSpecies* sp = signalmon_species_get(i);
            if(sp->category == cat) {
                matches[count++] = i;
            }
        }
    }
    if(count == 0) return 0;
    return matches[tie_breaker % count];
}

SignalmonInstance
    signalmon_create_instance(SignalmonState* state, uint16_t species_id, uint8_t is_starter) {
    const SignalmonSpecies* sp = signalmon_species_get(species_id);
    SignalmonInstance inst;
    memset(&inst, 0, sizeof(inst));
    inst.instance_id = state->save.next_instance_id++;
    inst.obtained_order = state->save.next_obtained_order++;
    inst.species_id = sp->id;
    inst.level = is_starter ? 5U : (uint8_t)(1U + (rng_rand() % 5U));

    /* Starters use exact balanced base stats; wild creatures get small natural variance (0..4). */
    uint16_t v_hp = is_starter ? 0 : (uint16_t)(rng_rand() % 5U);
    uint16_t v_atk = is_starter ? 0 : (uint16_t)(rng_rand() % 5U);
    uint16_t v_def = is_starter ? 0 : (uint16_t)(rng_rand() % 5U);
    uint16_t v_spd = is_starter ? 0 : (uint16_t)(rng_rand() % 5U);

    inst.hp = (uint16_t)(sp->base_hp + v_hp + (inst.level - 1U) * 2U);
    inst.atk = (uint16_t)(sp->base_atk + v_atk + (inst.level - 1U));
    inst.def = (uint16_t)(sp->base_def + v_def + (inst.level - 1U));
    inst.spd = (uint16_t)(sp->base_spd + v_spd + (inst.level - 1U));
    inst.active_form = SignalmonFormBase;
    inst.unlocked_forms_mask = signalmon_forms_mask_for_level(inst.level);
    return inst;
}

bool signalmon_species_is_discovered_bits(const uint32_t* mask, uint16_t species_id) {
    if(!mask || species_id >= SIGNALMON_SPECIES_COUNT) return false;
    return (mask[species_id / 32U] & (1UL << (species_id % 32U))) != 0;
}

void signalmon_species_mark_discovered_bits(uint32_t* mask, uint16_t species_id) {
    if(!mask || species_id >= SIGNALMON_SPECIES_COUNT) return;
    mask[species_id / 32U] |= (1UL << (species_id % 32U));
}

bool signalmon_is_species_discovered(const SignalmonState* state, uint16_t species_id) {
    if(species_id >= SIGNALMON_SPECIES_COUNT) return false;
    return signalmon_species_is_discovered_bits(state->save.discovered_mask, species_id);
}

uint16_t signalmon_discovered_count(const SignalmonState* state) {
    uint16_t count = 0;
    for(uint16_t i = 0; i < SIGNALMON_SPECIES_COUNT; i++) {
        if(signalmon_is_species_discovered(state, i)) count++;
    }
    return count;
}

uint8_t signalmon_owned_species_count(const SignalmonState* state, uint16_t species_id) {
    uint8_t count = 0;
    for(uint16_t i = 0; i < state->save.creature_count; i++) {
        if(state->save.creatures[i].species_id == species_id) count++;
    }
    return count;
}

uint8_t signalmon_find_team_slot(const SignalmonState* state, uint16_t creature_idx) {
    if(creature_idx >= state->save.creature_count) return SIGNALMON_NO_SLOT;
    for(uint8_t s = 0; s < SIGNALMON_TEAM_SIZE; s++) {
        if(state->save.team_indices[s] == creature_idx) return s;
    }
    return SIGNALMON_NO_SLOT;
}

bool signalmon_choose_starter(SignalmonState* state, SignalmonCategory cat) {
    if(state->save.starter_chosen) return false;
    if(cat >= SignalmonCatCount) return false;
    uint16_t sp_id = signalmon_starter_species_id(cat);
    SignalmonInstance starter = signalmon_create_instance(state, sp_id, 1);
    state->save.creatures[0] = starter;
    state->save.creature_count = 1;
    signalmon_species_mark_discovered_bits(state->save.discovered_mask, sp_id);
    state->save.species_forms_mask[sp_id] |= starter.unlocked_forms_mask;
    if(starter.level > state->save.max_level_reached) {
        state->save.max_level_reached = starter.level;
    }
    state->save.team_indices[0] = 0;
    state->save.starter_chosen = 1;
    signalmon_rebuild_collection_view(state);
    signalmon_rebuild_pedia_view(state);
    return true;
}

bool signalmon_is_on_cooldown(const SignalmonState* state, SignalmonCategory cat, uint32_t now_ms) {
    if(cat >= SignalmonCatCount) return false;
    return (int32_t)(state->cooldown_end_ms[cat] - now_ms) > 0;
}

uint32_t signalmon_cooldown_remaining_ms(
    const SignalmonState* state,
    SignalmonCategory cat,
    uint32_t now_ms) {
    if(!signalmon_is_on_cooldown(state, cat, now_ms)) return 0;
    return state->cooldown_end_ms[cat] - now_ms;
}

void signalmon_start_cooldown(SignalmonState* state, SignalmonCategory cat, uint32_t now_ms) {
    if(cat >= SignalmonCatCount) return;
    state->cooldown_end_ms[cat] = now_ms + SIGNALMON_COOLDOWN_MS;
}

uint32_t signalmon_hash_bytes(uint32_t seed, const uint8_t* data, size_t len) {
    uint32_t h = (seed == 0) ? 2166136261UL : seed;
    for(size_t i = 0; i < len; i++) {
        h ^= data[i];
        h *= 16777619UL;
    }
    return h;
}

uint32_t signalmon_hash_mix32(uint32_t h) {
    h ^= h >> 16;
    h *= 0x7FEB352DUL;
    h ^= h >> 15;
    h *= 0x846CA68BUL;
    h ^= h >> 16;
    return h;
}

uint16_t signalmon_species_from_hash(
    SignalmonCategory cat,
    uint32_t signal_hash,
    SignalmonRarity* rarity_out) {
    if(cat >= SignalmonCatCount) cat = SignalmonCatNFC;
    uint32_t h1 = signalmon_hash_mix32(signal_hash ^ ((uint32_t)cat * 0x9E3779B9UL));
    uint32_t h2 = signalmon_hash_mix32(h1 ^ 0x85EBCA6BUL);
    SignalmonRarity rarity = signalmon_roll_rarity(h1 % 100U);
    if(rarity_out) *rarity_out = rarity;
    return signalmon_pick_species(cat, rarity, h2);
}

static void finish_encounter_setup(
    SignalmonState* state,
    SignalmonCategory cat,
    uint16_t species_id,
    bool is_demo,
    uint32_t now_ms) {
    state->pending = signalmon_create_instance(state, species_id, 0);
    state->pending_is_new = signalmon_is_species_discovered(state, species_id) ? 0 : 1;
    state->pending_is_duplicate = (signalmon_owned_species_count(state, species_id) > 0) ? 1 : 0;
    state->pending_is_demo = is_demo ? 1 : 0;
    state->pending_storage_full = (state->save.creature_count >= SIGNALMON_MAX_CREATURES) ? 1 : 0;

    /* Mark Signalpedia discovered immediately on encounter reveal. */
    signalmon_species_mark_discovered_bits(state->save.discovered_mask, species_id);
    state->save.species_forms_mask[species_id] |= state->pending.unlocked_forms_mask;
    if(state->pending.level > state->save.max_level_reached) {
        state->save.max_level_reached = state->pending.level;
    }
    state->last_revealed_idx = 0xFFFF;
    state->disc_cursor = 0;
    state->dup_cursor = 0;

    /* Start cooldown so same physical item isn't triggered twice accidentally. */
    signalmon_start_cooldown(state, cat, now_ms);

    state->disc_stage_ms = now_ms;
    if(state->save.settings.animations_enabled) {
        state->disc_stage = SignalmonDiscStageDetected;
    } else {
        state->disc_stage = SignalmonDiscStageReveal;
    }
    state->screen = SignalmonScreenDiscovery;
}

void signalmon_trigger_encounter(
    SignalmonState* state,
    SignalmonCategory cat,
    bool is_demo,
    uint32_t now_ms) {
    if(cat >= SignalmonCatCount) cat = SignalmonCatNFC;
    SignalmonRarity rarity = signalmon_roll_rarity(rng_rand() % 100U);
    uint16_t species_id = signalmon_pick_species(cat, rarity, rng_rand());
    finish_encounter_setup(state, cat, species_id, is_demo, now_ms);
}

void signalmon_trigger_deterministic_encounter(
    SignalmonState* state,
    SignalmonCategory cat,
    uint32_t signal_hash,
    uint32_t now_ms) {
    if(cat >= SignalmonCatCount) cat = SignalmonCatNFC;
    uint16_t species_id = signalmon_species_from_hash(cat, signal_hash, NULL);
    finish_encounter_setup(state, cat, species_id, false, now_ms);
}

bool signalmon_keep_pending(SignalmonState* state) {
    if(state->save.creature_count >= SIGNALMON_MAX_CREATURES) {
        state->pending_storage_full = 1;
        return false;
    }
    uint16_t idx = state->save.creature_count;
    state->save.creatures[idx] = state->pending;
    state->save.creature_count++;
    signalmon_species_mark_discovered_bits(state->save.discovered_mask, state->pending.species_id);
    state->last_revealed_idx = idx;
    signalmon_rebuild_collection_view(state);
    signalmon_rebuild_pedia_view(state);
    return true;
}

bool signalmon_convert_pending_to_bits(SignalmonState* state) {
    if(!state->pending_is_duplicate) return false;
    const SignalmonSpecies* sp = signalmon_species_get(state->pending.species_id);
    state->save.signal_bits += signalmon_duplicate_bits(sp->rarity);
    state->last_revealed_idx = 0xFFFF;
    return true;
}

const char* signalmon_instance_display_name(const SignalmonInstance* inst) {
    if(!inst) return "?";
    if(inst->nickname[0] != '\0') return inst->nickname;
    return signalmon_species_get(inst->species_id)->name;
}

static bool matches_filter(const SignalmonInstance* inst, SignalmonFilter filter) {
    const SignalmonSpecies* sp = signalmon_species_get(inst->species_id);
    switch(filter) {
    case SignalmonFilterAll:
        return true;
    case SignalmonFilterNFC:
        return sp->category == SignalmonCatNFC;
    case SignalmonFilterRFID:
        return sp->category == SignalmonCatRFID;
    case SignalmonFilterIR:
        return sp->category == SignalmonCatIR;
    case SignalmonFilterSubGHz:
        return sp->category == SignalmonCatSubGHz;
    case SignalmonFilterFavorites:
        return inst->is_favorite != 0;
    default:
        return true;
    }
}

static int compare_instances(const SignalmonState* state, uint16_t a, uint16_t b) {
    const SignalmonInstance* ia = &state->save.creatures[a];
    const SignalmonInstance* ib = &state->save.creatures[b];
    const SignalmonSpecies* sa = signalmon_species_get(ia->species_id);
    const SignalmonSpecies* sb = signalmon_species_get(ib->species_id);

    switch(state->col_sort) {
    case SignalmonSortRecent:
        if(ia->obtained_order != ib->obtained_order) {
            return (ia->obtained_order > ib->obtained_order) ? -1 : 1;
        }
        return (int)a - (int)b;
    case SignalmonSortName: {
        int c = strcmp(signalmon_instance_display_name(ia), signalmon_instance_display_name(ib));
        if(c != 0) return c;
        return (ia->instance_id < ib->instance_id) ? -1 : 1;
    }
    case SignalmonSortRarity:
        if(sa->rarity != sb->rarity) return (sa->rarity > sb->rarity) ? -1 : 1;
        return strcmp(sa->name, sb->name);
    case SignalmonSortLevel:
        if(ia->level != ib->level) return (ia->level > ib->level) ? -1 : 1;
        return (ia->obtained_order > ib->obtained_order) ? -1 : 1;
    default:
        return 0;
    }
}

void signalmon_rebuild_collection_view(SignalmonState* state) {
    uint16_t count = 0;
    for(uint16_t i = 0; i < state->save.creature_count; i++) {
        if(matches_filter(&state->save.creatures[i], state->col_filter)) {
            state->col_view_indices[count++] = i;
        }
    }
    /* Simple insertion sort (N <= 200, super fast & zero extra stack/heap). */
    for(uint16_t i = 1; i < count; i++) {
        uint16_t key = state->col_view_indices[i];
        int32_t j = (int32_t)i - 1;
        while(j >= 0 && compare_instances(state, state->col_view_indices[j], key) > 0) {
            state->col_view_indices[j + 1] = state->col_view_indices[j];
            j--;
        }
        state->col_view_indices[j + 1] = key;
    }
    state->col_view_count = count;
    if(count == 0) {
        state->col_cursor = 0;
        state->col_scroll = 0;
    } else if(state->col_cursor >= count) {
        state->col_cursor = count - 1;
    }
}

void signalmon_rebuild_pedia_view(SignalmonState* state) {
    uint16_t count = 0;
    for(uint16_t i = 0; i < SIGNALMON_SPECIES_COUNT; i++) {
        const SignalmonSpecies* sp = signalmon_species_get(i);
        bool ok = false;
        switch(state->pedia_filter) {
        case SignalmonFilterAll:
        case SignalmonFilterFavorites:
            ok = true;
            break;
        case SignalmonFilterNFC:
            ok = (sp->category == SignalmonCatNFC);
            break;
        case SignalmonFilterRFID:
            ok = (sp->category == SignalmonCatRFID);
            break;
        case SignalmonFilterIR:
            ok = (sp->category == SignalmonCatIR);
            break;
        case SignalmonFilterSubGHz:
            ok = (sp->category == SignalmonCatSubGHz);
            break;
        default:
            ok = true;
            break;
        }
        if(ok) state->pedia_view_ids[count++] = i;
    }
    state->pedia_view_count = count;
    if(count == 0) {
        state->pedia_cursor = 0;
        state->pedia_scroll = 0;
    } else if(state->pedia_cursor >= count) {
        state->pedia_cursor = count - 1;
    }
}

bool signalmon_toggle_favorite(SignalmonState* state, uint16_t creature_idx) {
    if(creature_idx >= state->save.creature_count) return false;
    state->save.creatures[creature_idx].is_favorite =
        state->save.creatures[creature_idx].is_favorite ? 0 : 1;
    return true;
}

bool signalmon_can_release(
    const SignalmonState* state,
    uint16_t creature_idx,
    const char** reason_out) {
    if(creature_idx >= state->save.creature_count) {
        if(reason_out) *reason_out = "Invalid creature.";
        return false;
    }
    if(state->save.creatures[creature_idx].is_favorite) {
        if(reason_out) *reason_out = "Unfavorite first!";
        return false;
    }
    if(signalmon_find_team_slot(state, creature_idx) != SIGNALMON_NO_SLOT) {
        if(reason_out) *reason_out = "Remove from team first!";
        return false;
    }
    if(reason_out) *reason_out = NULL;
    return true;
}

static void remove_creature_at(SignalmonState* state, uint16_t creature_idx) {
    for(uint16_t i = creature_idx; i + 1 < state->save.creature_count; i++) {
        state->save.creatures[i] = state->save.creatures[i + 1];
    }
    state->save.creature_count--;
    memset(&state->save.creatures[state->save.creature_count], 0, sizeof(SignalmonInstance));

    /* Adjust team indices after shifting. */
    for(uint8_t s = 0; s < SIGNALMON_TEAM_SIZE; s++) {
        if(state->save.team_indices[s] == creature_idx) {
            state->save.team_indices[s] = SIGNALMON_NO_SLOT;
        } else if(
            state->save.team_indices[s] != SIGNALMON_NO_SLOT &&
            state->save.team_indices[s] > creature_idx) {
            state->save.team_indices[s]--;
        }
    }
    /* Note: Signalpedia discovered_mask is intentionally preserved! */
    signalmon_rebuild_collection_view(state);
}

bool signalmon_release_creature(
    SignalmonState* state,
    uint16_t creature_idx,
    const char** reason_out) {
    if(!signalmon_can_release(state, creature_idx, reason_out)) return false;
    remove_creature_at(state, creature_idx);
    return true;
}

bool signalmon_can_convert_owned(
    const SignalmonState* state,
    uint16_t creature_idx,
    const char** reason_out) {
    if(!signalmon_can_release(state, creature_idx, reason_out)) return false;
    uint16_t sp_id = state->save.creatures[creature_idx].species_id;
    if(signalmon_owned_species_count(state, sp_id) <= 1) {
        if(reason_out) *reason_out = "Keep last copy!";
        return false;
    }
    if(reason_out) *reason_out = NULL;
    return true;
}

bool signalmon_convert_owned_to_bits(
    SignalmonState* state,
    uint16_t creature_idx,
    const char** reason_out) {
    if(!signalmon_can_convert_owned(state, creature_idx, reason_out)) return false;
    const SignalmonSpecies* sp =
        signalmon_species_get(state->save.creatures[creature_idx].species_id);
    state->save.signal_bits += signalmon_duplicate_bits(sp->rarity);
    remove_creature_at(state, creature_idx);
    return true;
}

bool signalmon_rename_creature(SignalmonState* state, uint16_t creature_idx, const char* nickname) {
    if(creature_idx >= state->save.creature_count) return false;
    if(!nickname) {
        state->save.creatures[creature_idx].nickname[0] = '\0';
        return true;
    }
    strncpy(state->save.creatures[creature_idx].nickname, nickname, SIGNALMON_NICK_MAX_LEN);
    state->save.creatures[creature_idx].nickname[SIGNALMON_NICK_MAX_LEN] = '\0';
    return true;
}

bool signalmon_set_trainer_name(SignalmonState* state, const char* name) {
    if(!name || name[0] == '\0') {
        strncpy(state->save.trainer_name, "Trainer", SIGNALMON_TRAINER_MAX_LEN);
    } else {
        strncpy(state->save.trainer_name, name, SIGNALMON_TRAINER_MAX_LEN);
    }
    state->save.trainer_name[SIGNALMON_TRAINER_MAX_LEN] = '\0';
    return true;
}

bool signalmon_team_assign(SignalmonState* state, uint8_t slot, uint16_t creature_idx) {
    if(slot >= SIGNALMON_TEAM_SIZE) return false;
    if(creature_idx >= state->save.creature_count) return false;
    /* Prevent duplicate instance in multiple team slots. */
    uint8_t existing = signalmon_find_team_slot(state, creature_idx);
    if(existing != SIGNALMON_NO_SLOT && existing != slot) {
        return false;
    }
    state->save.team_indices[slot] = (uint8_t)creature_idx;
    return true;
}

bool signalmon_team_remove_slot(SignalmonState* state, uint8_t slot) {
    if(slot >= SIGNALMON_TEAM_SIZE) return false;
    state->save.team_indices[slot] = SIGNALMON_NO_SLOT;
    return true;
}

bool signalmon_team_swap(SignalmonState* state, uint8_t slot_a, uint8_t slot_b) {
    if(slot_a >= SIGNALMON_TEAM_SIZE || slot_b >= SIGNALMON_TEAM_SIZE) return false;
    uint8_t tmp = state->save.team_indices[slot_a];
    state->save.team_indices[slot_a] = state->save.team_indices[slot_b];
    state->save.team_indices[slot_b] = tmp;
    return true;
}

/* FNV-1a 32-bit checksum over all bytes of SignalmonSaveData before the checksum field. */
uint32_t signalmon_save_compute_checksum(const SignalmonSaveData* save) {
    const uint8_t* data = (const uint8_t*)save;
    size_t len = offsetof(SignalmonSaveData, checksum);
    uint32_t hash = 2166136261UL;
    for(size_t i = 0; i < len; i++) {
        hash ^= data[i];
        hash *= 16777619UL;
    }
    return hash;
}

void signalmon_save_finalize(SignalmonSaveData* save) {
    save->magic = SIGNALMON_SAVE_MAGIC;
    save->version = SIGNALMON_SAVE_VERSION;
    save->checksum = signalmon_save_compute_checksum(save);
}

uint32_t signalmon_save_v1_compute_checksum(const SignalmonSaveDataV1* save) {
    const uint8_t* data = (const uint8_t*)save;
    size_t len = offsetof(SignalmonSaveDataV1, checksum);
    uint32_t hash = 2166136261UL;
    for(size_t i = 0; i < len; i++) {
        hash ^= data[i];
        hash *= 16777619UL;
    }
    return hash;
}

bool signalmon_save_v1_validate(const SignalmonSaveDataV1* save) {
    if(save->magic != SIGNALMON_SAVE_MAGIC) return false;
    if(save->version != SIGNALMON_SAVE_VERSION_V1) return false;
    if(save->creature_count > SIGNALMON_MAX_CREATURES) return false;
    if(save->checksum != signalmon_save_v1_compute_checksum(save)) return false;
    for(uint16_t i = 0; i < save->creature_count; i++) {
        if(save->creatures[i].species_id >= 24U) return false;
    }
    for(uint8_t s = 0; s < SIGNALMON_TEAM_SIZE; s++) {
        uint8_t idx = save->team_indices[s];
        if(idx != SIGNALMON_NO_SLOT && idx >= save->creature_count) return false;
    }
    return true;
}

void signalmon_save_migrate_v1(const SignalmonSaveDataV1* v1, SignalmonSaveData* out) {
    memset(out, 0, sizeof(*out));
    out->magic = SIGNALMON_SAVE_MAGIC;
    out->version = SIGNALMON_SAVE_VERSION;
    out->creature_count = v1->creature_count;
    out->next_instance_id = v1->next_instance_id;
    out->next_obtained_order = v1->next_obtained_order;
    out->signal_bits = v1->signal_bits;
    memset(out->discovered_mask, 0, sizeof(out->discovered_mask));
    for(uint8_t sp = 0; sp < 24U; sp++) {
        if((v1->discovered_mask & (1UL << sp)) != 0) {
            signalmon_species_mark_discovered_bits(out->discovered_mask, sp);
        }
    }
    out->starter_chosen = v1->starter_chosen;
    memcpy(out->team_indices, v1->team_indices, sizeof(out->team_indices));
    memcpy(out->trainer_name, v1->trainer_name, sizeof(out->trainer_name));
    out->trainer_name[SIGNALMON_TRAINER_MAX_LEN] = '\0';
    out->settings = v1->settings;

    /* Mark Base form unlocked for every previously discovered species. */
    for(uint16_t sp = 0; sp < SIGNALMON_SPECIES_COUNT; sp++) {
        if(signalmon_species_is_discovered_bits(out->discovered_mask, sp)) {
            out->species_forms_mask[sp] |= (1U << SignalmonFormBase);
        }
    }

    /* Copy every creature preserving exact stats, variance, nicknames, favorites, and XP. */
    for(uint16_t i = 0; i < v1->creature_count; i++) {
        const SignalmonInstanceV1* src = &v1->creatures[i];
        SignalmonInstance* dst = &out->creatures[i];
        dst->instance_id = src->instance_id;
        dst->obtained_order = src->obtained_order;
        dst->xp = src->xp;
        dst->hp = src->hp;
        dst->atk = src->atk;
        dst->def = src->def;
        dst->spd = src->spd;
        dst->species_id = src->species_id;
        dst->level = (src->level == 0) ? 1U : src->level;
        if(dst->level > SIGNALMON_MAX_LEVEL) dst->level = SIGNALMON_MAX_LEVEL;
        dst->is_favorite = src->is_favorite;
        dst->active_form = SignalmonFormBase;
        dst->unlocked_forms_mask = signalmon_forms_mask_for_level(dst->level);
        memcpy(dst->move_ids, src->move_ids, sizeof(dst->move_ids));
        memcpy(dst->nickname, src->nickname, sizeof(dst->nickname));
        dst->nickname[SIGNALMON_NICK_MAX_LEN] = '\0';

        /* Update persistent Signalpedia form unlocks & highest level reached. */
        out->species_forms_mask[dst->species_id] |= dst->unlocked_forms_mask;
        if(dst->level > out->max_level_reached) {
            out->max_level_reached = dst->level;
        }
    }

    signalmon_save_finalize(out);
}

uint32_t signalmon_save_v2_compute_checksum(const SignalmonSaveDataV2* save) {
    const uint8_t* data = (const uint8_t*)save;
    size_t len = offsetof(SignalmonSaveDataV2, checksum);
    uint32_t hash = 2166136261UL;
    for(size_t i = 0; i < len; i++) {
        hash ^= data[i];
        hash *= 16777619UL;
    }
    return hash;
}

bool signalmon_save_v2_validate(const SignalmonSaveDataV2* save) {
    if(save->magic != SIGNALMON_SAVE_MAGIC) return false;
    if(save->version != SIGNALMON_SAVE_VERSION_V2) return false;
    if(save->creature_count > SIGNALMON_MAX_CREATURES) return false;
    if(save->checksum != signalmon_save_v2_compute_checksum(save)) return false;
    for(uint16_t i = 0; i < save->creature_count; i++) {
        if(save->creatures[i].species_id >= 24U) return false;
        if(save->creatures[i].level == 0 || save->creatures[i].level > SIGNALMON_MAX_LEVEL)
            return false;
        if(save->creatures[i].active_form >= SIGNALMON_FORM_COUNT) return false;
    }
    for(uint8_t s = 0; s < SIGNALMON_TEAM_SIZE; s++) {
        uint8_t idx = save->team_indices[s];
        if(idx != SIGNALMON_NO_SLOT && idx >= save->creature_count) return false;
    }
    return true;
}

void signalmon_save_migrate_v2(const SignalmonSaveDataV2* v2, SignalmonSaveData* out) {
    memset(out, 0, sizeof(*out));
    out->magic = SIGNALMON_SAVE_MAGIC;
    out->version = SIGNALMON_SAVE_VERSION;
    out->creature_count = v2->creature_count;
    out->next_instance_id = v2->next_instance_id;
    out->next_obtained_order = v2->next_obtained_order;
    out->signal_bits = v2->signal_bits;
    for(uint8_t sp = 0; sp < 24U; sp++) {
        if((v2->discovered_mask & (1UL << sp)) != 0) {
            signalmon_species_mark_discovered_bits(out->discovered_mask, sp);
        }
    }
    out->claimed_goals_mask = v2->claimed_goals_mask;
    out->total_upgrades = v2->total_upgrades;
    memcpy(out->item_counts, v2->item_counts, sizeof(out->item_counts));
    memcpy(out->species_forms_mask, v2->species_forms_mask, sizeof(v2->species_forms_mask));
    out->max_level_reached = v2->max_level_reached;
    out->collector_badge = v2->collector_badge;
    out->starter_chosen = v2->starter_chosen;
    memcpy(out->team_indices, v2->team_indices, sizeof(out->team_indices));
    memcpy(out->trainer_name, v2->trainer_name, sizeof(out->trainer_name));
    out->trainer_name[SIGNALMON_TRAINER_MAX_LEN] = '\0';
    out->settings = v2->settings;
    for(uint16_t i = 0; i < v2->creature_count; i++) {
        const SignalmonInstanceV2* src = &v2->creatures[i];
        SignalmonInstance* dst = &out->creatures[i];
        dst->instance_id = src->instance_id;
        dst->obtained_order = src->obtained_order;
        dst->xp = src->xp;
        dst->hp = src->hp;
        dst->atk = src->atk;
        dst->def = src->def;
        dst->spd = src->spd;
        dst->species_id = src->species_id;
        dst->level = (src->level == 0) ? 1U : src->level;
        if(dst->level > SIGNALMON_MAX_LEVEL) dst->level = SIGNALMON_MAX_LEVEL;
        dst->is_favorite = src->is_favorite;
        dst->active_form = src->active_form;
        if(dst->active_form >= SIGNALMON_FORM_COUNT) dst->active_form = SignalmonFormBase;
        dst->unlocked_forms_mask = src->unlocked_forms_mask |
                                   signalmon_forms_mask_for_level(dst->level);
        memcpy(dst->move_ids, src->move_ids, sizeof(dst->move_ids));
        memcpy(dst->nickname, src->nickname, sizeof(dst->nickname));
        dst->nickname[SIGNALMON_NICK_MAX_LEN] = '\0';
        out->species_forms_mask[dst->species_id] |= dst->unlocked_forms_mask;
        if(dst->level > out->max_level_reached) out->max_level_reached = dst->level;
    }
    for(uint16_t sp = 0; sp < SIGNALMON_SPECIES_COUNT; sp++) {
        if(signalmon_species_is_discovered_bits(out->discovered_mask, sp) &&
           out->species_forms_mask[sp] == 0) {
            out->species_forms_mask[sp] |= (1U << SignalmonFormBase);
        }
    }
    signalmon_save_finalize(out);
}

bool signalmon_save_validate(const SignalmonSaveData* save) {
    if(save->magic != SIGNALMON_SAVE_MAGIC) return false;
    if(save->version != SIGNALMON_SAVE_VERSION) return false;
    if(save->creature_count > SIGNALMON_MAX_CREATURES) return false;
    if(save->checksum != signalmon_save_compute_checksum(save)) return false;
    /* Sanity-check team indices, species IDs, levels, and forms. */
    for(uint16_t i = 0; i < save->creature_count; i++) {
        const SignalmonInstance* inst = &save->creatures[i];
        if(inst->species_id >= SIGNALMON_SPECIES_COUNT) return false;
        if(inst->level == 0 || inst->level > SIGNALMON_MAX_LEVEL) return false;
        if(inst->active_form >= SIGNALMON_FORM_COUNT) return false;
    }
    for(uint8_t s = 0; s < SIGNALMON_TEAM_SIZE; s++) {
        uint8_t idx = save->team_indices[s];
        if(idx != SIGNALMON_NO_SLOT && idx >= save->creature_count) return false;
    }
    return true;
}

/* ---------- Collection Progression (v1.2: 240 species) ---------- */

uint32_t signalmon_xp_for_next_level(uint8_t level) {
    if(level < 1U) level = 1U;
    return 10U + (5U * (uint32_t)level);
}

uint8_t signalmon_forms_mask_for_level(uint8_t level) {
    uint8_t mask = (1U << SignalmonFormBase);
    if(level >= SIGNALMON_FORM_UPGRADED_LV) mask |= (1U << SignalmonFormUpgraded);
    if(level >= SIGNALMON_FORM_ADVANCED_LV) mask |= (1U << SignalmonFormAdvanced);
    return mask;
}

uint16_t signalmon_discovered_category_count(const SignalmonState* state, SignalmonCategory cat) {
    uint16_t count = 0;
    for(uint16_t i = 0; i < SIGNALMON_SPECIES_COUNT; i++) {
        const SignalmonSpecies* sp = signalmon_species_get(i);
        if(sp->category == cat && signalmon_is_species_discovered(state, i)) {
            count++;
        }
    }
    return count;
}

uint8_t signalmon_species_forms_unlocked_count(const SignalmonState* state, uint16_t species_id) {
    if(species_id >= SIGNALMON_SPECIES_COUNT) return 0;
    uint8_t mask = state->save.species_forms_mask[species_id];
    uint8_t count = 0;
    for(uint8_t f = 0; f < SIGNALMON_FORM_COUNT; f++) {
        if((mask & (1U << f)) != 0) count++;
    }
    return count;
}

bool signalmon_has_any_upgrade_item(const SignalmonState* state) {
    for(uint8_t i = 0; i < SIGNALMON_ITEM_COUNT; i++) {
        if(state->save.item_counts[i] > 0) return true;
    }
    return false;
}

bool signalmon_buy_item(SignalmonState* state, SignalmonItemId item, const char** reason_out) {
    if(item >= SignalmonItemCount) {
        if(reason_out) *reason_out = "Invalid item.";
        return false;
    }
    const SignalmonItemDef* def = signalmon_item_get(item);
    if(state->save.signal_bits < def->price) {
        if(reason_out) *reason_out = "Not enough Bits.";
        return false;
    }
    if(state->save.item_counts[item] >= 999U) {
        if(reason_out) *reason_out = "Bag full (999).";
        return false;
    }
    state->save.signal_bits -= def->price;
    state->save.item_counts[item]++;
    if(reason_out) *reason_out = NULL;
    return true;
}

void signalmon_preview_upgrade(
    const SignalmonInstance* inst,
    SignalmonItemId item,
    uint8_t* new_level_out,
    uint32_t* new_xp_out,
    uint8_t* new_forms_mask_out) {
    uint8_t lv = inst->level;
    uint32_t xp = inst->xp;
    uint8_t mask = inst->unlocked_forms_mask | signalmon_forms_mask_for_level(lv);

    if(lv < SIGNALMON_MAX_LEVEL && item < SignalmonItemCount) {
        xp += signalmon_item_get(item)->xp;
        while(lv < SIGNALMON_MAX_LEVEL) {
            uint32_t need = signalmon_xp_for_next_level(lv);
            if(xp >= need) {
                xp -= need;
                lv++;
                mask |= signalmon_forms_mask_for_level(lv);
            } else {
                break;
            }
        }
        if(lv >= SIGNALMON_MAX_LEVEL) {
            lv = SIGNALMON_MAX_LEVEL;
            xp = 0;
        }
    }

    if(new_level_out) *new_level_out = lv;
    if(new_xp_out) *new_xp_out = xp;
    if(new_forms_mask_out) *new_forms_mask_out = mask;
}

bool signalmon_apply_upgrade(
    SignalmonState* state,
    uint16_t creature_idx,
    SignalmonItemId item,
    uint32_t now_ms,
    const char** reason_out) {
    if(creature_idx >= state->save.creature_count) {
        if(reason_out) *reason_out = "Invalid creature.";
        return false;
    }
    if(item >= SignalmonItemCount) {
        if(reason_out) *reason_out = "Invalid item.";
        return false;
    }
    SignalmonInstance* inst = &state->save.creatures[creature_idx];
    if(inst->level >= SIGNALMON_MAX_LEVEL) {
        if(reason_out) *reason_out = "MAX LEVEL!";
        return false;
    }
    if(state->save.item_counts[item] == 0) {
        if(reason_out) *reason_out = "No items left.";
        return false;
    }

    uint8_t old_lv = inst->level;
    uint8_t old_mask = inst->unlocked_forms_mask | signalmon_forms_mask_for_level(old_lv);
    uint8_t new_lv = old_lv;
    uint32_t new_xp = inst->xp;
    uint8_t new_mask = old_mask;

    signalmon_preview_upgrade(inst, item, &new_lv, &new_xp, &new_mask);

    uint8_t gained = (uint8_t)(new_lv - old_lv);
    state->save.item_counts[item]--;
    state->save.total_upgrades++;

    inst->level = new_lv;
    inst->xp = new_xp;
    inst->hp = (uint16_t)(inst->hp + (uint16_t)gained * 2U);
    inst->atk = (uint16_t)(inst->atk + (uint16_t)gained);
    inst->def = (uint16_t)(inst->def + (uint16_t)gained);
    inst->spd = (uint16_t)(inst->spd + (uint16_t)gained);
    inst->unlocked_forms_mask = new_mask;

    state->save.species_forms_mask[inst->species_id] |= new_mask;
    if(new_lv > state->save.max_level_reached) {
        state->save.max_level_reached = new_lv;
    }

    /* Record result summary for Upgrade animation/result screen. */
    state->upgrade_used_item = (uint8_t)item;
    state->upgrade_old_level = old_lv;
    state->upgrade_new_level = new_lv;
    state->upgrade_levels_gained = gained;
    state->upgrade_hp_gain = (uint16_t)gained * 2U;
    state->upgrade_atk_gain = (uint16_t)gained;
    state->upgrade_def_gain = (uint16_t)gained;
    state->upgrade_spd_gain = (uint16_t)gained;
    if((new_mask & (1U << SignalmonFormAdvanced)) && !(old_mask & (1U << SignalmonFormAdvanced))) {
        state->upgrade_new_form_unlocked = SignalmonFormAdvanced;
    } else if(
        (new_mask & (1U << SignalmonFormUpgraded)) &&
        !(old_mask & (1U << SignalmonFormUpgraded))) {
        state->upgrade_new_form_unlocked = SignalmonFormUpgraded;
    } else {
        state->upgrade_new_form_unlocked = 0;
    }

    state->upgrade_anim_ms = now_ms;
    state->upgrade_stage = state->save.settings.animations_enabled ? SignalmonUpgradeStageAnim :
                                                                     SignalmonUpgradeStageResult;

    signalmon_rebuild_collection_view(state);
    if(reason_out) *reason_out = NULL;
    return true;
}

bool signalmon_set_creature_form(
    SignalmonState* state,
    uint16_t creature_idx,
    uint8_t form,
    const char** reason_out) {
    if(creature_idx >= state->save.creature_count) {
        if(reason_out) *reason_out = "Invalid creature.";
        return false;
    }
    if(form >= SIGNALMON_FORM_COUNT) {
        if(reason_out) *reason_out = "Invalid form.";
        return false;
    }
    SignalmonInstance* inst = &state->save.creatures[creature_idx];
    uint8_t mask = inst->unlocked_forms_mask | signalmon_forms_mask_for_level(inst->level);
    inst->unlocked_forms_mask = mask;
    if((mask & (1U << form)) == 0) {
        if(reason_out) *reason_out = "Form locked!";
        return false;
    }
    inst->active_form = form;
    if(reason_out) *reason_out = NULL;
    return true;
}

const char* signalmon_goal_title(SignalmonGoalId goal) {
    switch(goal) {
    case SignalmonGoalDisc3:
        return "Find 3 spp.";
    case SignalmonGoalDisc6:
        return "Find 6 spp.";
    case SignalmonGoalDisc12:
        return "Find 12 spp.";
    case SignalmonGoalDisc240:
        return "Find all 240";
    case SignalmonGoalNFC3:
        return "10 NFC spp.";
    case SignalmonGoalNFC6:
        return "All 60 NFC";
    case SignalmonGoalRFID3:
        return "10 RFID spp.";
    case SignalmonGoalRFID6:
        return "All 60 RFID";
    case SignalmonGoalIR3:
        return "10 IR spp.";
    case SignalmonGoalIR6:
        return "All 60 IR";
    case SignalmonGoalSubG3:
        return "10 SubG spp.";
    case SignalmonGoalSubG6:
        return "All 60 SubG";
    case SignalmonGoalFirstUpgrade:
        return "1st upgrade";
    case SignalmonGoalLevel10:
        return "Reach Lv 10";
    case SignalmonGoalLevel20:
        return "Reach Lv 20";
    default:
        return "Goal";
    }
}

const char* signalmon_goal_reward_text(SignalmonGoalId goal) {
    switch(goal) {
    case SignalmonGoalDisc3:
        return "+20B";
    case SignalmonGoalDisc6:
        return "+40B";
    case SignalmonGoalDisc12:
        return "+80B";
    case SignalmonGoalDisc240:
        return "+1000B+Badge";
    case SignalmonGoalNFC3:
    case SignalmonGoalRFID3:
    case SignalmonGoalIR3:
    case SignalmonGoalSubG3:
        return "+50B";
    case SignalmonGoalNFC6:
    case SignalmonGoalRFID6:
    case SignalmonGoalIR6:
    case SignalmonGoalSubG6:
        return "+200B";
    case SignalmonGoalFirstUpgrade:
        return "+1 Berry";
    case SignalmonGoalLevel10:
        return "+40B";
    case SignalmonGoalLevel20:
        return "+200B";
    default:
        return "";
    }
}

void signalmon_goal_progress(
    const SignalmonState* state,
    SignalmonGoalId goal,
    uint16_t* cur_out,
    uint16_t* target_out) {
    uint16_t cur = 0;
    uint16_t target = 1;
    uint8_t max_lv = state->save.max_level_reached;
    for(uint16_t i = 0; i < state->save.creature_count; i++) {
        if(state->save.creatures[i].level > max_lv) {
            max_lv = state->save.creatures[i].level;
        }
    }

    switch(goal) {
    case SignalmonGoalDisc3:
        cur = signalmon_discovered_count(state);
        target = 3;
        break;
    case SignalmonGoalDisc6:
        cur = signalmon_discovered_count(state);
        target = 6;
        break;
    case SignalmonGoalDisc12:
        cur = signalmon_discovered_count(state);
        target = 12;
        break;
    case SignalmonGoalDisc240:
        cur = signalmon_discovered_count(state);
        target = SIGNALMON_SPECIES_COUNT;
        break;
    case SignalmonGoalNFC3:
        cur = signalmon_discovered_category_count(state, SignalmonCatNFC);
        target = 10;
        break;
    case SignalmonGoalNFC6:
        cur = signalmon_discovered_category_count(state, SignalmonCatNFC);
        target = SIGNALMON_PER_CATEGORY;
        break;
    case SignalmonGoalRFID3:
        cur = signalmon_discovered_category_count(state, SignalmonCatRFID);
        target = 10;
        break;
    case SignalmonGoalRFID6:
        cur = signalmon_discovered_category_count(state, SignalmonCatRFID);
        target = SIGNALMON_PER_CATEGORY;
        break;
    case SignalmonGoalIR3:
        cur = signalmon_discovered_category_count(state, SignalmonCatIR);
        target = 10;
        break;
    case SignalmonGoalIR6:
        cur = signalmon_discovered_category_count(state, SignalmonCatIR);
        target = SIGNALMON_PER_CATEGORY;
        break;
    case SignalmonGoalSubG3:
        cur = signalmon_discovered_category_count(state, SignalmonCatSubGHz);
        target = 10;
        break;
    case SignalmonGoalSubG6:
        cur = signalmon_discovered_category_count(state, SignalmonCatSubGHz);
        target = SIGNALMON_PER_CATEGORY;
        break;
    case SignalmonGoalFirstUpgrade:
        cur = (state->save.total_upgrades > 0) ? 1 : 0;
        target = 1;
        break;
    case SignalmonGoalLevel10:
        cur = max_lv;
        target = 10;
        break;
    case SignalmonGoalLevel20:
        cur = max_lv;
        target = 20;
        break;
    default:
        break;
    }

    if(cur > target) cur = target;
    if(cur_out) *cur_out = cur;
    if(target_out) *target_out = target;
}

SignalmonGoalStatus signalmon_goal_status(const SignalmonState* state, SignalmonGoalId goal) {
    if(goal >= SignalmonGoalCount) return SignalmonGoalInProgress;
    if((state->save.claimed_goals_mask & (1UL << (uint32_t)goal)) != 0) {
        return SignalmonGoalClaimed;
    }
    uint16_t cur = 0, target = 1;
    signalmon_goal_progress(state, goal, &cur, &target);
    return (cur >= target) ? SignalmonGoalReady : SignalmonGoalInProgress;
}

uint8_t signalmon_goals_ready_count(const SignalmonState* state) {
    uint8_t count = 0;
    for(uint8_t g = 0; g < SignalmonGoalCount; g++) {
        if(signalmon_goal_status(state, (SignalmonGoalId)g) == SignalmonGoalReady) {
            count++;
        }
    }
    return count;
}

bool signalmon_claim_goal(SignalmonState* state, SignalmonGoalId goal, const char** reason_out) {
    if(goal >= SignalmonGoalCount) {
        if(reason_out) *reason_out = "Invalid goal.";
        return false;
    }
    SignalmonGoalStatus st = signalmon_goal_status(state, goal);
    if(st == SignalmonGoalClaimed) {
        if(reason_out) *reason_out = "Already claimed.";
        return false;
    }
    if(st == SignalmonGoalInProgress) {
        if(reason_out) *reason_out = "Not complete yet.";
        return false;
    }

    state->save.claimed_goals_mask |= (1UL << (uint32_t)goal);
    switch(goal) {
    case SignalmonGoalDisc3:
        state->save.signal_bits += 20U;
        break;
    case SignalmonGoalDisc6:
        state->save.signal_bits += 40U;
        break;
    case SignalmonGoalDisc12:
        state->save.signal_bits += 80U;
        break;
    case SignalmonGoalDisc240:
        state->save.signal_bits += 1000U;
        state->save.collector_badge = 1U;
        break;
    case SignalmonGoalNFC3:
    case SignalmonGoalRFID3:
    case SignalmonGoalIR3:
    case SignalmonGoalSubG3:
        state->save.signal_bits += 50U;
        break;
    case SignalmonGoalNFC6:
    case SignalmonGoalRFID6:
    case SignalmonGoalIR6:
    case SignalmonGoalSubG6:
        state->save.signal_bits += 200U;
        break;
    case SignalmonGoalFirstUpgrade:
        if(state->save.item_counts[SignalmonItemBerry] < 999U) {
            state->save.item_counts[SignalmonItemBerry]++;
        }
        break;
    case SignalmonGoalLevel10:
        state->save.signal_bits += 40U;
        break;
    case SignalmonGoalLevel20:
        state->save.signal_bits += 75U;
        break;
    default:
        break;
    }

    if(reason_out) *reason_out = NULL;
    return true;
}
