#pragma once

#include "signalmon_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize state to fresh default (first-time experience). */
void signalmon_game_init(SignalmonState* state);

/* Deterministic/injectable PRNG for testing & firmware. */
uint32_t signalmon_rng_next(uint32_t* rng_state);
void signalmon_rng_seed(uint32_t seed);

/* Rarity roll: Common 55%, Uncommon 25%, Rare 14%, Epic 5%, Legendary 1%. */
SignalmonRarity signalmon_roll_rarity(uint32_t roll_0_99);

/* Pick a random species from a category matching the rolled rarity. */
uint16_t
    signalmon_pick_species(SignalmonCategory cat, SignalmonRarity rarity, uint32_t tie_breaker);

/* Build a fresh creature instance with slight natural stat variation. */
SignalmonInstance
    signalmon_create_instance(SignalmonState* state, uint16_t species_id, uint8_t is_starter);

/* Choose starter creature, mark Signalpedia, assign slot 1, save-ready. */
bool signalmon_choose_starter(SignalmonState* state, SignalmonCategory cat);

/* Check if a species has ever been discovered (persists even after release). */
bool signalmon_is_species_discovered(const SignalmonState* state, uint16_t species_id);
uint16_t signalmon_discovered_count(const SignalmonState* state);
uint8_t signalmon_owned_species_count(const SignalmonState* state, uint16_t species_id);

/* Check if creature index is in the active team; returns slot 0..2 or SIGNALMON_NO_SLOT. */
uint8_t signalmon_find_team_slot(const SignalmonState* state, uint16_t creature_idx);

/* Cooldown helpers (per category). */
bool signalmon_is_on_cooldown(const SignalmonState* state, SignalmonCategory cat, uint32_t now_ms);
uint32_t signalmon_cooldown_remaining_ms(
    const SignalmonState* state,
    SignalmonCategory cat,
    uint32_t now_ms);
void signalmon_start_cooldown(SignalmonState* state, SignalmonCategory cat, uint32_t now_ms);

/* Trigger an encounter (from Demo Mode using PRNG). */
void signalmon_trigger_encounter(
    SignalmonState* state,
    SignalmonCategory cat,
    bool is_demo,
    uint32_t now_ms);

/* Ephemeral one-way hashing helpers (used by scanner & deterministic encounters). */
uint32_t signalmon_hash_bytes(uint32_t seed, const uint8_t* data, size_t len);
uint32_t signalmon_hash_mix32(uint32_t h);

/* Map a stable ephemeral 32-bit signal hash deterministically to species & rarity.
 * Preserves 55/25/14/5/1% rarity distribution across distinct inputs.
 * Same stable item/signal -> same species & rarity every time. */
uint16_t signalmon_species_from_hash(
    SignalmonCategory cat,
    uint32_t signal_hash,
    SignalmonRarity* rarity_out);

/* Trigger a deterministic real-hardware encounter from an ephemeral 32-bit signal hash. */
void signalmon_trigger_deterministic_encounter(
    SignalmonState* state,
    SignalmonCategory cat,
    uint32_t signal_hash,
    uint32_t now_ms);

/* Resolve pending encounter: keep or convert duplicate to Signal Bits. */
bool signalmon_keep_pending(SignalmonState* state);
bool signalmon_convert_pending_to_bits(SignalmonState* state);

/* Collection filter/sort rebuild. */
void signalmon_rebuild_collection_view(SignalmonState* state);
void signalmon_rebuild_pedia_view(SignalmonState* state);

/* Display name helper (returns nickname if set, else species name). */
const char* signalmon_instance_display_name(const SignalmonInstance* inst);

/* Creature management. */
bool signalmon_toggle_favorite(SignalmonState* state, uint16_t creature_idx);
bool signalmon_can_release(
    const SignalmonState* state,
    uint16_t creature_idx,
    const char** reason_out);
bool signalmon_release_creature(
    SignalmonState* state,
    uint16_t creature_idx,
    const char** reason_out);
bool signalmon_can_convert_owned(
    const SignalmonState* state,
    uint16_t creature_idx,
    const char** reason_out);
bool signalmon_convert_owned_to_bits(
    SignalmonState* state,
    uint16_t creature_idx,
    const char** reason_out);
bool signalmon_rename_creature(SignalmonState* state, uint16_t creature_idx, const char* nickname);
bool signalmon_set_trainer_name(SignalmonState* state, const char* name);

/* Team management (enforces uniqueness across slots). */
bool signalmon_team_assign(SignalmonState* state, uint8_t slot, uint16_t creature_idx);
bool signalmon_team_remove_slot(SignalmonState* state, uint8_t slot);
bool signalmon_team_swap(SignalmonState* state, uint8_t slot_a, uint8_t slot_b);

/* Save checksum helpers (used by signalmon_save.c and host tests). */
uint32_t signalmon_save_compute_checksum(const SignalmonSaveData* save);
uint32_t signalmon_save_v1_compute_checksum(const SignalmonSaveDataV1* save);
bool signalmon_save_validate(const SignalmonSaveData* save);
bool signalmon_save_v1_validate(const SignalmonSaveDataV1* save);
void signalmon_save_finalize(SignalmonSaveData* save);
void signalmon_save_migrate_v1(const SignalmonSaveDataV1* v1, SignalmonSaveData* out);
uint32_t signalmon_save_v2_compute_checksum(const SignalmonSaveDataV2* save);
bool signalmon_save_v2_validate(const SignalmonSaveDataV2* save);
void signalmon_save_migrate_v2(const SignalmonSaveDataV2* v2, SignalmonSaveData* out);
bool signalmon_species_is_discovered_bits(const uint32_t* mask, uint16_t species_id);
void signalmon_species_mark_discovered_bits(uint32_t* mask, uint16_t species_id);

/* Collection Progression: XP, Levels, Upgrade Items, Shop, Forms, Goals */
uint32_t signalmon_xp_for_next_level(uint8_t level);
uint8_t signalmon_forms_mask_for_level(uint8_t level);
uint16_t signalmon_discovered_category_count(const SignalmonState* state, SignalmonCategory cat);
uint8_t signalmon_species_forms_unlocked_count(const SignalmonState* state, uint16_t species_id);
bool signalmon_has_any_upgrade_item(const SignalmonState* state);
bool signalmon_buy_item(SignalmonState* state, SignalmonItemId item, const char** reason_out);
void signalmon_preview_upgrade(
    const SignalmonInstance* inst,
    SignalmonItemId item,
    uint8_t* new_level_out,
    uint32_t* new_xp_out,
    uint8_t* new_forms_mask_out);
bool signalmon_apply_upgrade(
    SignalmonState* state,
    uint16_t creature_idx,
    SignalmonItemId item,
    uint32_t now_ms,
    const char** reason_out);
bool signalmon_set_creature_form(
    SignalmonState* state,
    uint16_t creature_idx,
    uint8_t form,
    const char** reason_out);

const char* signalmon_goal_title(SignalmonGoalId goal);
const char* signalmon_goal_reward_text(SignalmonGoalId goal);
void signalmon_goal_progress(
    const SignalmonState* state,
    SignalmonGoalId goal,
    uint16_t* cur_out,
    uint16_t* target_out);
SignalmonGoalStatus signalmon_goal_status(const SignalmonState* state, SignalmonGoalId goal);
uint8_t signalmon_goals_ready_count(const SignalmonState* state);
bool signalmon_claim_goal(SignalmonState* state, SignalmonGoalId goal, const char** reason_out);

#ifdef __cplusplus
}
#endif
