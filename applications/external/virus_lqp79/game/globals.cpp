#include "globals.h"

// globals ///////////////////////////////////////////////////////////////////

uint32_t scorePlayer;
uint8_t gameID;
uint8_t gameState = STATE_MENU_INTRO;
uint8_t gameType = STATE_GAME_NEW;
uint8_t globalCounter = 0;
bool soundEnabled = true;
bool exitRequested = false;
SaveData saveData;
bool saveDirty = false;

static uint8_t buttonsCurrent = 0;
static uint8_t buttonsPrevious = 0;
static uint32_t frameCounter = 0;
static uint32_t randomState = 1;

// function implementations //////////////////////////////////////////////////

// burp
// returns the value a given percent distance between start and goal
// percent is given in 4.4 fixed point
short burp(short start, short goal, unsigned char step) {
    short a = goal;
    short b = start;
    int8_t sign = 0;

    if(start > goal) {
        a = start;
        b = goal;
        sign = -1;
    } else if(start < goal) {
        sign = 1;
    }

    start += sign * (1 + ((a - b) * step) / 16);

    return start;
}

void inputNewFrame(uint8_t buttons) {
    frameCounter++;
    buttonsPrevious = buttonsCurrent;
    buttonsCurrent = buttons;
}

bool pressed(uint8_t mask) {
    return (buttonsCurrent & mask) == mask;
}

bool justPressed(uint8_t mask) {
    return !(buttonsPrevious & mask) && (buttonsCurrent & mask);
}

bool everyXFrames(uint8_t frames) {
    if(frames == 0) return false;
    return (frameCounter % frames) == 0;
}

void randomSeedValue(uint32_t seed) {
    randomState = seed ? seed : 1;
}

int32_t randomValue(int32_t max) {
    if(max <= 0) return 0;

    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;

    return (int32_t)((randomState & 0x7FFFFFFFu) % (uint32_t)max);
}

int32_t randomValue(int32_t min, int32_t max) {
    if(max <= min) return min;
    return min + randomValue(max - min);
}
