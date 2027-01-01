#include "menu.h"
#include "player.h"

// globals ///////////////////////////////////////////////////////////////////

uint8_t menuSelection = STATE_MENU_PLAY;
uint8_t slideCounter = 0;

// method implementations ////////////////////////////////////////////////////
void drawTitleScreen() {
    gfx_sprite_self(0, 0, titleScreen00, 0);
    gfx_sprite_self(62, 32, titleScreen01, 0);
    gfx_sprite_self(66, 0, titleScreen02, 0);
}

void drawBadge() {
    gfx_sprite_self(30, 0, titleScreen02, 0);
    gfx_sprite_self(92, 0, titleScreen03, 0);
}

void setSlidersToZero() {
    globalCounter = 0;
    slideCounter = 0;
}

void makeItSlide() {
    slideCounter++;
    if(slideCounter > 22) {
        globalCounter++;
        slideCounter = 22;
    }

    if(globalCounter > 5) {
        globalCounter = 5;
    }
}

void stateMenuIntro() {
    globalCounter++;
    gfx_sprite_self(34, 4, T_arg, 0);
    if(globalCounter > 120) {
        globalCounter = 0;
        gameState = STATE_MENU_MAIN;
    }
}

void stateMenuMain() {
    drawTitleScreen();
    for(uint8_t i = 0; i < 3; i++) {
        gfx_sprite_over(127 - slideCounter + (8 * i), 25, smallMask, 0);
    }
    if(menuSelection == 2) gfx_sprite_over(98, 25, smallMask, 0);
    for(uint8_t i = 0; i < 4; i++) {
        if(((2 + i) - menuSelection) != 0) {
            gfx_sprite_self(128 - slideCounter, 25 + (9 * i), menuText, i);
        }
        if(((2 + i) - menuSelection) == 0)
            gfx_sprite_self(128 - slideCounter - globalCounter, 25 + (9 * i), menuText, i);
    }
    if(justPressed(BTN_DOWN) && (menuSelection < 5)) {
        menuSelection++;
        globalCounter = 0;
    }
    if(justPressed(BTN_UP) && (menuSelection > 2)) {
        menuSelection--;
        globalCounter = 0;
    }
    if(justPressed(BTN_B)) {
        setSlidersToZero();
        gameState = menuSelection;
        menuSelection = STATE_GAME_NEW - 10;
    } else if(justPressed(BTN_A)) {
        exitRequested = true;
    }
    makeItSlide();
}

void stateMenuHelp() {
    if(justPressed(BTN_A | BTN_B)) gameState = STATE_MENU_MAIN;
}

void stateMenuPlay() {
    drawTitleScreen();
    for(uint8_t i = 0; i < 3; i++) {
        gfx_sprite_over(127 - slideCounter + (8 * i), 25, smallMask, 0);
    }
    if(menuSelection == 2) gfx_sprite_over(98, 25, smallMask, 0);
    for(uint8_t i = 0; i < 3; i++) {
        if(((2 + i) - menuSelection) != 0) {
            gfx_sprite_self(128 - slideCounter, 25 + (9 * i), menuText, i + 7);
        }
        if(((2 + i) - menuSelection) == 0)
            gfx_sprite_self(128 - slideCounter - globalCounter, 25 + (9 * i), menuText, i + 7);
    }
    if(justPressed(BTN_DOWN) && (menuSelection < 4)) {
        menuSelection++;
        globalCounter = 0;
    }
    if(justPressed(BTN_UP) && (menuSelection > 2)) {
        menuSelection--;
        globalCounter = 0;
    }
    if(justPressed(BTN_B)) {
        setSlidersToZero();
        gameState = menuSelection + 10;
        gameType = gameState;
    } else if(justPressed(BTN_A)) {
        setSlidersToZero();
        gameState = STATE_MENU_MAIN;
    }
    makeItSlide();
}

void stateMenuInfo() {
    drawBadge();

    gfx_sprite_self(48, 33, madeBy00, 0);
    gfx_sprite_self(22, 33, madeBy01, 0);
    gfx_sprite_self(27, 47, madeBy02, 0);

    if(justPressed(BTN_A | BTN_B)) gameState = STATE_MENU_MAIN;
}

void stateMenuSoundfx() {
    drawTitleScreen();
    for(uint8_t i = 0; i < 3; i++) {
        gfx_sprite_over(127 - slideCounter + (8 * i), 25, smallMask, 0);
    }

    if(justPressed(BTN_DOWN)) {
        soundEnabled = true;
        globalCounter = 0;
    }
    if(justPressed(BTN_UP)) {
        soundEnabled = false;
        globalCounter = 0;
    }
    if(justPressed(BTN_A | BTN_B)) {
        setSlidersToZero();
        gameState = STATE_MENU_MAIN;
    }

    gfx_sprite_self(128 - slideCounter, 25, menuText, 4);
    if(soundEnabled) {
        gfx_sprite_self(128 - slideCounter, 34, menuText, 5);
        gfx_sprite_self(128 - slideCounter - globalCounter, 43, menuText, 6);
    } else {
        gfx_sprite_self(128 - slideCounter, 43, menuText, 6);
        gfx_sprite_self(128 - slideCounter - globalCounter, 34, menuText, 5);
    }
    makeItSlide();
}
