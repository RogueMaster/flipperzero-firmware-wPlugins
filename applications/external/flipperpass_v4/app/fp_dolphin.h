#pragma once
#include <stdbool.h>
#include <stdint.h>

enum {
    FpDolphinWelcomeWidth = 54,
    FpDolphinUnlockWidth = 43,
    FpDolphinHeight = 39,
    FpDolphinWelcomeBytes = ((FpDolphinWelcomeWidth + 7) / 8) * FpDolphinHeight,
    FpDolphinUnlockBytes = ((FpDolphinUnlockWidth + 7) / 8) * FpDolphinHeight,
};

typedef struct {
    uint8_t welcome[FpDolphinWelcomeBytes];
    uint8_t unlocking[FpDolphinUnlockBytes];
    bool loaded;
} FpDolphin;

void fp_dolphin_load(FpDolphin* dolphin);
