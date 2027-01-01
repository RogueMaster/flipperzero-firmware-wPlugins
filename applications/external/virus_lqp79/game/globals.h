#ifndef GLOBALS_H
#define GLOBALS_H

#include <stdbool.h>
#include <stdint.h>

#include "render.h"

// constants /////////////////////////////////////////////////////////////////

#define BTN_UP    0x01
#define BTN_DOWN  0x02
#define BTN_LEFT  0x04
#define BTN_RIGHT 0x08
#define BTN_A     0x10
#define BTN_B     0x20

//define menu states (on main menu)
#define STATE_MENU_INTRO   0
#define STATE_MENU_MAIN    1
#define STATE_MENU_HELP    2
#define STATE_MENU_PLAY    3
#define STATE_MENU_INFO    4
#define STATE_MENU_SOUNDFX 5

//define game states (on main menu)

#define STATE_GAME_PREPARE_LEVEL 6
#define STATE_GAME_NEXT_LEVEL    7
#define STATE_GAME_PLAYING       8
#define STATE_GAME_OVER          9
#define STATE_GAME_PAUSE         10
#define STATE_GAME_END           11

#define STATE_GAME_NEW      12
#define STATE_GAME_CONTINUE 13
#define STATE_GAME_MAYHEM   14

// structures ////////////////////////////////////////////////////////////////

struct SaveData {
    uint8_t marker;
    uint8_t health;
    int16_t level;
    uint32_t score;
};

// globals ///////////////////////////////////////////////////////////////////

extern uint8_t gameState;
extern uint8_t gameType;
extern uint32_t scorePlayer;
extern uint8_t globalCounter;
extern bool soundEnabled;
extern bool exitRequested;
extern SaveData saveData;
extern bool saveDirty;

// method prototypes /////////////////////////////////////////////////////////

short burp(short start, short goal, unsigned char step);

void inputNewFrame(uint8_t buttons);
bool pressed(uint8_t mask);
bool justPressed(uint8_t mask);
bool everyXFrames(uint8_t frames);

void randomSeedValue(uint32_t seed);
int32_t randomValue(int32_t max);
int32_t randomValue(int32_t min, int32_t max);

void platformTone(uint16_t frequency, uint16_t duration_ms);

#endif
