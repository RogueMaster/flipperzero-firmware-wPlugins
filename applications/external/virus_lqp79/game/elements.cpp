#include "elements.h"
#include "player.h"
#include "door.h"
#include "menu.h"

// globals ///////////////////////////////////////////////////////////////////

Element survivors[SURVIVOR_MAX];

// animation frame for all survivors
uint8_t survivorFrame = 0;
bool showHelp = true;
uint8_t amountActiveSurvivors = 0;
uint8_t survivorType[5] = {0, 1, 2, 3, 4};

// method implementations ////////////////////////////////////////////////////

// addSurvivor
// searches the survivor list for an empty slot, adds one if available
void swapSurvivorPool() {
    for(uint8_t i = 0; i < 5; i++) {
        uint8_t k = randomValue(5);
        uint8_t temp = survivorType[i];
        survivorType[i] = survivorType[k];
        survivorType[k] = temp;
    }
}

// updateSurvivors
// updates the survivor states
void updateSurvivors() {
    // advance the frame
    if(everyXFrames(SURVIVOR_FRAME_SKIP)) survivorFrame++;

    // clamp to 4 frames
    if(survivorFrame >= SURVIVOR_FRAME_COUNT) survivorFrame = 0;
}

// drawSurvivors
// draws every active survivor in the list to the display
void drawSurvivors() {
    if(everyXFrames(30)) showHelp = !showHelp;
    // draw the survivor!
    for(uint8_t id = 0; id < SURVIVOR_MAX; id++) {
        Element& surv = survivors[id];
        if(!surv.active) continue;
        gfx_sprite_erase(
            surv.x - mapPositionX, surv.y - mapPositionY, survivorMask, survivorType[id]);
        gfx_sprite_self(
            surv.x - mapPositionX,
            surv.y - mapPositionY,
            survivor,
            survivorFrame + (4 * survivorType[id]));
        if(showHelp)
            gfx_sprite_masked(
                surv.x + 16 - mapPositionX, surv.y - 9 - mapPositionY, help_plus_mask, 0);
    }
}

// survivorCollision
// takes a survivor, collision box to test against
// returns true if collision boxes intersect
bool survivorCollision(Element& obj, int x, int y, int8_t w, int8_t h) {
    return (obj.active) && (obj.x < x + w) && (obj.x + SURVIVOR_WIDTH > x) && (obj.y < y + h) &&
           (obj.y + SURVIVOR_HEIGHT > y);
}

// collectSurvivor
// takes a survivor, sets it inactive.
// returns false if no survivors are left on the map, otherwise true
bool collectSurvivor(Element& obj) {
    uint8_t id;
    obj.active = false;
    platformTone(660, 20);
    rollingScore += 500;

    for(id = 0; id < SURVIVOR_MAX; id++) {
        if(survivors[id].active) return false;
    }

    return true;
}

// clearSurvivors
// clears the entire list of survivors
void clearSurvivors() {
    uint8_t id;

    for(id = 0; id < SURVIVOR_MAX; id++) {
        survivors[id].active = false;
    }
}

void drawAmountSurvivors() {
    for(uint8_t amountSurvivors = 0; amountSurvivors < countAmountActiveSurvivors();
        amountSurvivors++) // needs the amount of active survivors
    {
        gfx_sprite_masked(40 + amountSurvivors * 9, 0, HUD_plus_mask, 2);
    }
    if(!countAmountActiveSurvivors()) {
        if(showHelp) {
            gfx_sprite_masked(45, 0, HUD_plus_mask, 3); //55
            gfx_sprite_masked(54, 0, HUD_plus_mask, 4); //64
        }
        gfx_sprite_masked(65, 0, HUD_plus_mask, 5);
        gfx_sprite_masked(74, 0, HUD_plus_mask, 6);
        drawNumbers(68, 1, FONT_TINY, DATA_TIMER);
    }
}

uint8_t countAmountActiveSurvivors() {
    uint8_t id;
    uint8_t countAmount = 0;
    for(id = 0; id < SURVIVOR_MAX; id++) {
        if(survivors[id].active) countAmount++;
    }
    return countAmount;
}

void survivorCollide(int x, int y) {
    uint8_t id;

    for(id = 0; id < SURVIVOR_MAX; id++) {
        if(survivorCollision(survivors[id], x, y, PLAYER_WIDTH, PLAYER_HEIGHT)) {
            if(collectSurvivor(survivors[id])) {
                exitDoor.active = true;
            }
        }
    }
}
