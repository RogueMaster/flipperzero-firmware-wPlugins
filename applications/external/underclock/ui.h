#pragma once

#include <gui/canvas.h>
#include "game.h"

#define UC_GUIDE_PAGES 24
#define UC_HIT_FRAMES  4
#define UC_BOSS_FRAMES 7

enum {
    UcGuideBasics = 0,
    UcGuideWarnings = 3,
    UcGuideLasers = 4,
    UcGuideCourier = 6,
    UcGuideFurnace = 12,
    UcGuideSwitchboard = 14,
    UcGuideBreaker = 16,
    UcGuideWorkshop = 20,
};

typedef enum {
    UcTitle,
    UcHelp,
    UcBoard,
    UcLift,
    UcPause,
    UcResult,
    UcAim,
    UcReward,
    UcLoadout,
    UcModeSelect,
    UcVictory,
    UcRecords,
    UcBriefing,
    UcConfirmEnd,
} UcScreen;

typedef struct {
    uint32_t generation;
    uint32_t best[UcDifficultyCount];
    uint8_t sound;
    uint8_t vibration;
    uint8_t briefed; // Previously reserved. Existing version 1 profiles still fit.
    uint8_t reserved;
} UcProfile;

typedef struct {
    UcGame game;
    UcScreen screen;
    int cursor;
    int paused_cursor;
    int help_page;
    UcDifficulty difficulty;
    UcProfile profile;
    uint8_t fx_frame;
    bool new_best;
    bool save_failed;
} UcUi;

void uc_draw(Canvas* canvas, const UcUi* ui);
