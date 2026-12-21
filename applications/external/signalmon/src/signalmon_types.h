#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SIGNALMON_VERSION_MAJOR 1
#define SIGNALMON_VERSION_MINOR 3
#define SIGNALMON_SDK_INFO      "SDK 1.5.1 / API 88.2"

#define SIGNALMON_SAVE_MAGIC      0x4E4F4D53U /* "SMON" little-endian */
#define SIGNALMON_SAVE_VERSION_V1 1U
#define SIGNALMON_SAVE_VERSION_V2 2U
#define SIGNALMON_SAVE_VERSION    3U

#define SIGNALMON_SPECIES_COUNT    240U
#define SIGNALMON_PER_CATEGORY     60U
#define SIGNALMON_DISCOVERED_WORDS 8U /* 8*32 = 256 bits >= 240 species */
#define SIGNALMON_MAX_CREATURES    200U
#define SIGNALMON_TEAM_SIZE        3U
#define SIGNALMON_TRAINER_MAX_LEN  12U
#define SIGNALMON_NICK_MAX_LEN     12U
#define SIGNALMON_NO_SLOT          0xFFU

#define SIGNALMON_MAX_LEVEL        30U
#define SIGNALMON_ITEM_COUNT       3U
#define SIGNALMON_FORM_COUNT       3U
#define SIGNALMON_FORM_UPGRADED_LV 10U
#define SIGNALMON_FORM_ADVANCED_LV 20U

#define SIGNALMON_COOLDOWN_MS     4000U
#define SIGNALMON_SCAN_TIMEOUT_MS 25000U

#define SIGNALMON_SPRITE_W 24U
#define SIGNALMON_SPRITE_H 24U
#define SIGNALMON_ICON_W   12U
#define SIGNALMON_ICON_H   12U

#define SIGNALMON_SUBGHZ_FREQ_COUNT 4U

typedef enum {
    SignalmonCatNFC = 0,
    SignalmonCatRFID = 1,
    SignalmonCatIR = 2,
    SignalmonCatSubGHz = 3,
    SignalmonCatCount = 4,
} SignalmonCategory;

typedef enum {
    SignalmonRarityCommon = 0,
    SignalmonRarityUncommon = 1,
    SignalmonRarityRare = 2,
    SignalmonRarityEpic = 3,
    SignalmonRarityLegendary = 4,
    SignalmonRarityCount = 5,
} SignalmonRarity;

typedef enum {
    SignalmonFilterAll = 0,
    SignalmonFilterNFC = 1,
    SignalmonFilterRFID = 2,
    SignalmonFilterIR = 3,
    SignalmonFilterSubGHz = 4,
    SignalmonFilterFavorites = 5,
    SignalmonFilterCount = 6,
} SignalmonFilter;

typedef enum {
    SignalmonSortRecent = 0,
    SignalmonSortName = 1,
    SignalmonSortRarity = 2,
    SignalmonSortLevel = 3,
    SignalmonSortCount = 4,
} SignalmonSort;

typedef enum {
    SignalmonItemBerry = 0, /* Signal Berry: 10B, 10 XP */
    SignalmonItemSnack = 1, /* Energy Snack: 25B, 30 XP */
    SignalmonItemTreat = 2, /* Star Treat:   60B, 80 XP */
    SignalmonItemCount = 3,
} SignalmonItemId;

typedef enum {
    SignalmonFormBase = 0, /* Level 1+ */
    SignalmonFormUpgraded = 1, /* Level 10+ */
    SignalmonFormAdvanced = 2, /* Level 20+ */
} SignalmonForm;

typedef enum {
    SignalmonGoalDisc3 = 0,
    SignalmonGoalDisc6,
    SignalmonGoalDisc12,
    SignalmonGoalDisc240,
    SignalmonGoalNFC3,
    SignalmonGoalNFC6,
    SignalmonGoalRFID3,
    SignalmonGoalRFID6,
    SignalmonGoalIR3,
    SignalmonGoalIR6,
    SignalmonGoalSubG3,
    SignalmonGoalSubG6,
    SignalmonGoalFirstUpgrade,
    SignalmonGoalLevel10,
    SignalmonGoalLevel20,
    SignalmonGoalCount,
} SignalmonGoalId;

typedef enum {
    SignalmonGoalInProgress = 0,
    SignalmonGoalReady = 1,
    SignalmonGoalClaimed = 2,
} SignalmonGoalStatus;

typedef enum {
    SignalmonUpgradeStageSelect = 0,
    SignalmonUpgradeStageAnim = 1,
    SignalmonUpgradeStageResult = 2,
} SignalmonUpgradeStage;

typedef enum {
    SignalmonScreenTitle = 0,
    SignalmonScreenStarter,
    SignalmonScreenTutorial,
    SignalmonScreenMainMenu,
    SignalmonScreenExplore,
    SignalmonScreenScan,
    SignalmonScreenDiscovery,
    SignalmonScreenDuplicate,
    SignalmonScreenCollection,
    SignalmonScreenDetail,
    SignalmonScreenUpgrade,
    SignalmonScreenTeam,
    SignalmonScreenSignalpedia,
    SignalmonScreenShop,
    SignalmonScreenGoals,
    SignalmonScreenSettings,
    SignalmonScreenConfirm,
    SignalmonScreenMessage,
    SignalmonScreenCount,
} SignalmonScreen;

typedef enum {
    SignalmonScanStateIdle = 0,
    SignalmonScanStateFreqSelect,
    SignalmonScanStateScanning,
    SignalmonScanStateCooldown,
    SignalmonScanStateDetected,
    SignalmonScanStateTimeout,
    SignalmonScanStateUnsupported,
    SignalmonScanStateUnidentified,
    SignalmonScanStateUnavailable,
} SignalmonScanState;

typedef enum {
    SignalmonDiscStageDetected = 0,
    SignalmonDiscStageAnimate = 1,
    SignalmonDiscStageSilhouette = 2,
    SignalmonDiscStageReveal = 3,
} SignalmonDiscStage;

typedef enum {
    SignalmonDetailTabInfo = 0,
    SignalmonDetailTabStats = 1,
    SignalmonDetailTabForms = 2,
    SignalmonDetailTabActions = 3,
    SignalmonDetailTabCount = 4,
} SignalmonDetailTab;

typedef enum {
    SignalmonConfirmNone = 0,
    SignalmonConfirmRelease,
    SignalmonConfirmConvertDetail,
    SignalmonConfirmConvertDuplicate,
    SignalmonConfirmBuyItem,
    SignalmonConfirmUseItem,
    SignalmonConfirmResetSave,
} SignalmonConfirmKind;

typedef enum {
    SignalmonSaveStatusOk = 0,
    SignalmonSaveStatusNotFound,
    SignalmonSaveStatusNoSD,
    SignalmonSaveStatusFull,
    SignalmonSaveStatusCorrupt,
    SignalmonSaveStatusRecoveredBackup,
    SignalmonSaveStatusMigratedV1,
    SignalmonSaveStatusMigratedV2,
    SignalmonSaveStatusWriteError,
} SignalmonSaveStatus;

typedef struct {
    uint16_t id;
    const char* name;
    SignalmonCategory category;
    SignalmonRarity rarity;
    uint16_t base_hp;
    uint16_t base_atk;
    uint16_t base_def;
    uint16_t base_spd;
    const char* desc;
} SignalmonSpecies;

typedef struct {
    uint8_t id;
    const char* name;
    const char* short_name;
    uint32_t price;
    uint32_t xp;
} SignalmonItemDef;

/* V1 structs kept strictly for safe byte-for-byte save migration. */
typedef struct {
    uint32_t instance_id;
    uint32_t obtained_order;
    uint32_t xp;
    uint16_t hp;
    uint16_t atk;
    uint16_t def;
    uint16_t spd;
    uint8_t species_id;
    uint8_t level;
    uint8_t is_favorite;
    uint8_t evo_stage;
    uint8_t move_ids[4];
    char nickname[SIGNALMON_NICK_MAX_LEN + 1];
} SignalmonInstanceV1;

typedef struct {
    uint8_t animations_enabled;
    uint8_t sound_enabled;
    uint8_t demo_mode;
    uint8_t reserved;
} SignalmonSettings;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t creature_count;
    uint32_t next_instance_id;
    uint32_t next_obtained_order;
    uint32_t signal_bits;
    uint32_t discovered_mask;
    uint8_t starter_chosen;
    uint8_t team_indices[SIGNALMON_TEAM_SIZE];
    char trainer_name[SIGNALMON_TRAINER_MAX_LEN + 1];
    SignalmonSettings settings;
    SignalmonInstanceV1 creatures[SIGNALMON_MAX_CREATURES];
    uint32_t checksum;
} SignalmonSaveDataV1;

/* V2 structs kept strictly for safe byte-for-byte save migration to v3. */
typedef struct {
    uint32_t instance_id;
    uint32_t obtained_order;
    uint32_t xp;
    uint16_t hp;
    uint16_t atk;
    uint16_t def;
    uint16_t spd;
    uint8_t species_id;
    uint8_t level;
    uint8_t is_favorite;
    uint8_t active_form;
    uint8_t unlocked_forms_mask;
    uint8_t move_ids[4];
    char nickname[SIGNALMON_NICK_MAX_LEN + 1];
} SignalmonInstanceV2;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t creature_count;
    uint32_t next_instance_id;
    uint32_t next_obtained_order;
    uint32_t signal_bits;
    uint32_t discovered_mask;
    uint32_t claimed_goals_mask;
    uint32_t total_upgrades;
    uint16_t item_counts[SIGNALMON_ITEM_COUNT];
    uint8_t species_forms_mask[24];
    uint8_t max_level_reached;
    uint8_t collector_badge;
    uint8_t starter_chosen;
    uint8_t team_indices[SIGNALMON_TEAM_SIZE];
    char trainer_name[SIGNALMON_TRAINER_MAX_LEN + 1];
    SignalmonSettings settings;
    SignalmonInstanceV2 creatures[SIGNALMON_MAX_CREATURES];
    uint32_t checksum;
} SignalmonSaveDataV2;

/* V3 creature instance (same fields as v2; species_id widened for 240 species). */
typedef struct {
    uint32_t instance_id;
    uint32_t obtained_order;
    uint32_t xp;
    uint16_t hp;
    uint16_t atk;
    uint16_t def;
    uint16_t spd;
    uint16_t species_id;
    uint8_t level;
    uint8_t is_favorite;
    uint8_t active_form; /* 0 = Base, 1 = Upgraded, 2 = Advanced */
    uint8_t unlocked_forms_mask; /* Bit 0 = Base, Bit 1 = Upgraded, Bit 2 = Advanced */
    uint8_t move_ids[4]; /* Reserved for future battle moves */
    char nickname[SIGNALMON_NICK_MAX_LEN + 1];
} SignalmonInstance;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t creature_count;
    uint32_t next_instance_id;
    uint32_t next_obtained_order;
    uint32_t signal_bits;
    uint32_t discovered_mask[SIGNALMON_DISCOVERED_WORDS]; /* Bit N = species N ever discovered */
    uint32_t claimed_goals_mask; /* Bit G = goal G already claimed */
    uint32_t total_upgrades; /* Total upgrade items used */
    uint16_t item_counts[SIGNALMON_ITEM_COUNT];
    uint8_t species_forms_mask[SIGNALMON_SPECIES_COUNT]; /* Persistent unlocked forms per species */
    uint8_t max_level_reached; /* Highest level ever reached (for goals) */
    uint8_t collector_badge; /* 1 = unlocked 240/240 Signalpedia badge */
    uint8_t starter_chosen;
    uint8_t team_indices[SIGNALMON_TEAM_SIZE]; /* Index into creatures[], or 0xFF */
    char trainer_name[SIGNALMON_TRAINER_MAX_LEN + 1];
    SignalmonSettings settings;
    SignalmonInstance creatures[SIGNALMON_MAX_CREATURES];
    uint32_t checksum;
} SignalmonSaveData;

typedef struct {
    SignalmonSaveData save;

    /* Transient UI/runtime state */
    SignalmonScreen screen;
    SignalmonScreen return_screen;
    SignalmonScreen message_return_screen;
    uint32_t anim_tick;

    /* Title / Starter / Tutorial */
    uint8_t menu_cursor;
    uint8_t starter_cursor;
    uint8_t starter_step; /* 0 = intro/name, 1 = pick starter, 2 = tutorial prompt */
    uint8_t tutorial_page;
    uint8_t tutorial_prompt_cursor;

    /* Explore & Scan */
    SignalmonCategory scan_category;
    SignalmonScanState scan_state;
    uint8_t subghz_freq_idx;
    uint32_t scan_start_ms;
    uint32_t cooldown_end_ms[SignalmonCatCount];
    uint8_t scan_is_demo;
    const char* scan_error_detail;

    /* Pending encounter (Discovery / Duplicate) */
    SignalmonInstance pending;
    uint8_t pending_is_new;
    uint8_t pending_is_duplicate;
    uint8_t pending_is_demo;
    uint8_t pending_storage_full;
    SignalmonDiscStage disc_stage;
    uint32_t disc_stage_ms;
    uint8_t disc_cursor;
    uint8_t dup_cursor;
    uint16_t last_revealed_idx; /* Index in save.creatures[], or 0xFFFF */

    /* Collection */
    SignalmonFilter col_filter;
    SignalmonSort col_sort;
    uint16_t col_view_indices[SIGNALMON_MAX_CREATURES];
    uint16_t col_view_count;
    uint16_t col_cursor;
    uint16_t col_scroll;
    uint8_t col_selecting_for_team;
    uint8_t col_team_target_slot;

    /* Detail */
    uint16_t detail_idx;
    SignalmonDetailTab detail_tab;
    uint8_t detail_action_cursor;
    uint8_t detail_form_cursor;

    /* Upgrade */
    uint8_t upgrade_cursor;
    SignalmonUpgradeStage upgrade_stage;
    uint32_t upgrade_anim_ms;
    uint8_t upgrade_used_item;
    uint8_t upgrade_levels_gained;
    uint8_t upgrade_old_level;
    uint8_t upgrade_new_level;
    uint8_t upgrade_new_form_unlocked; /* 0 = none, 1 = Upgraded, 2 = Advanced */
    uint16_t upgrade_hp_gain;
    uint16_t upgrade_atk_gain;
    uint16_t upgrade_def_gain;
    uint16_t upgrade_spd_gain;

    /* Shop */
    uint8_t shop_cursor;

    /* Goals */
    uint8_t goals_cursor;
    uint8_t goals_scroll;

    /* Main Menu scroll */
    uint8_t menu_scroll;

    /* Team */
    uint8_t team_cursor;
    uint8_t team_mode; /* 0 = browse slots, 1 = slot action menu */
    uint8_t team_action_cursor;
    uint8_t team_reordering;

    /* Signalpedia */
    SignalmonFilter pedia_filter;
    uint16_t pedia_view_ids[SIGNALMON_SPECIES_COUNT];
    uint16_t pedia_view_count;
    uint16_t pedia_cursor;
    uint16_t pedia_scroll;
    uint8_t pedia_show_detail;
    uint8_t pedia_grid_mode; /* 0 = List (default), 1 = Grid (optional) */

    /* Settings */
    uint8_t settings_cursor;

    /* Confirm / Message dialogs */
    SignalmonConfirmKind confirm_kind;
    SignalmonScreen confirm_return_screen;
    uint8_t confirm_cursor; /* 0 = Cancel/No, 1 = Confirm/Yes */
    char confirm_line1[28];
    char confirm_line2[28];
    char message_title[24];
    char message_line1[28];
    char message_line2[28];

    /* Save status notice */
    SignalmonSaveStatus last_save_status;
} SignalmonState;

#ifdef __cplusplus
}
#endif
