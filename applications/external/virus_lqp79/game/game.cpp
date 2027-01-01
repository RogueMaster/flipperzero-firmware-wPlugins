#include "game.h"
#include "enemies.h"
#include "menu.h"
#include "pickup.h"

uint8_t gameOverAndStageFase;
bool bonusVisible;
bool nextLevelVisible;
bool pressKeyVisible;
int leftX;
uint8_t rightX;

// method implementations ////////////////////////////////////////////////////

// stateGamePlaying
// called each frame the gamestate is set to playing
void stateGamePlaying() {
    // Update Level
    uint8_t spawnTime;
    if(gameType != STATE_GAME_MAYHEM)
        spawnTime = 60;
    else
        spawnTime = 15;
    if(everyXFrames(spawnTime * 3)) {
        spawnZombie();
    }

    // Check for Pause
    checkPause();

    // Update Objects
    updatePlayer(coolGirl);
    updateBullets();
    updateZombies();
    updateSurvivors();

    // Draw
    drawLevel();
    drawDoor();
    drawPickups();
    drawSurvivors();
    drawZombies();
    drawBullets();
    drawPlayer(coolGirl);

    drawNumbers(86, 0, FONT_SMALL, DATA_SCORE);
    drawLife(coolGirl);
    drawAmountSurvivors();
    drawCoolDown();
}

int readSurvivorData(unsigned char index) {
    return survivorLocation[((int)level - 1) * 10 + (int)index] * TILE_WIDTH; //PLAYER_WIDTH
}

int readPlayerAndExitData(unsigned char index) {
    // work
    uint8_t tempLevel;
    if(gameType != STATE_GAME_MAYHEM)
        tempLevel = displayLevel;
    else
        tempLevel = level;
    return playerAndExitLocation[((int)tempLevel - 1) * 4 + (int)index] *
           TILE_WIDTH; //PLAYER_WIDTH
}

// stateGameNextLevel
// called each frame the gamestate is set to next level
void stateGamePrepareLevel() {
    clearSurvivors();
    clearPickups();
    clearZombies();

    level++;

    if(gameType != STATE_GAME_MAYHEM)
        level = (level - 1) % NUM_MAPS + 1;
    else
        level = randomValue(NUM_MAPS) + 1;
    displayLevel++;

    pickupsCounter = 0;
    gameOverAndStageFase = 0;
    globalCounter = 0;

    gameState = STATE_GAME_NEXT_LEVEL;
}

void nextLevelStart() {
    leftX = -50;
    rightX = 154;
    if((displayLevel == 1) || (gameType == STATE_GAME_CONTINUE)) {
        bonusVisible = false;
        nextLevelVisible = true;
        pressKeyVisible = false;
        gameOverAndStageFase = 4;
    } else {
        bonusVisible = true;
        nextLevelVisible = false;
        pressKeyVisible = false;
        gameOverAndStageFase++;
    }
}

void nextLevelBonusCount() {
    if(exitDoor.counter > 0) {
        exitDoor.counter--;
        scorePlayer += 5;
    } else {
        if((displayLevel < 129) || (gameType == STATE_GAME_MAYHEM))
            gameOverAndStageFase++;
        else {
            gameState = STATE_GAME_END;
            gameOverAndStageFase = 0;
        }
    }
}

void nextLevelWait() {
    if(everyXFrames(4)) globalCounter++;
    if(globalCounter > 8) {
        gameOverAndStageFase++;
        globalCounter = 0;
    }
}

void nextLevelSlideToMiddle() {
    bonusVisible = false;
    nextLevelVisible = true;
    if(leftX < 21) {
        leftX += 4;
        rightX -= 4;
    } else
        gameOverAndStageFase++;
}

void nextLevelEnd() {
    uint8_t maxId;
    if(everyXFrames(30)) pressKeyVisible = !pressKeyVisible;
    if(justPressed(BTN_A | BTN_B)) {
        gameState = STATE_GAME_PLAYING;
        gameOverAndStageFase = 0;
        bonusVisible = false;
        nextLevelVisible = false;
        pressKeyVisible = false;
        leftX = -50;
        rightX = 154;

        coolGirl.x = readPlayerAndExitData(0);
        coolGirl.y = readPlayerAndExitData(1);
        setDoorPosition(readPlayerAndExitData(2), readPlayerAndExitData(3));
        swapSurvivorPool();

        if(gameType != STATE_GAME_MAYHEM) {
            saveData.marker = gameID;
            saveData.level = level - 1;
            saveData.score = scorePlayer;
            saveData.health = coolGirl.health;
            saveDirty = true;
            maxId = (((displayLevel % TOTAL_LEVEL_AMOUNT) - 1) / NUM_MAPS) + 2;
        } else
            maxId = 5;

        for(uint8_t id = 0; id < maxId; id++) {
            Element& surv = survivors[id];
            surv.x = readSurvivorData(2 * id);
            surv.y = readSurvivorData((2 * id) + 1);
            surv.active = true;
        }
    }
}

typedef void (*FunctionPointer)();
static const FunctionPointer nextLevelFases[] = {
    nextLevelStart,
    nextLevelWait,
    nextLevelBonusCount,
    nextLevelWait,
    nextLevelSlideToMiddle,
    nextLevelWait,
    nextLevelEnd,
};

void stateGameNextLevel() {
    nextLevelFases[gameOverAndStageFase]();
    if(bonusVisible) {
        gfx_sprite_self(32, 16, bonusPoints, 0);
        drawNumbers(78, 16, FONT_SMALL, DATA_TIMER);
        drawNumbers(36, 36, FONT_BIG, DATA_SCORE);
    }
    if(nextLevelVisible) {
        gfx_sprite_self(leftX, 24, nextLevel, 0);
        if(pressKeyVisible) {
            if(gameType == STATE_GAME_MAYHEM)
                gfx_sprite_self(41, 8, textMayhem, 0);
            else
                gfx_sprite_self(43, 8, textNormal, 0);
            gfx_sprite_self(37, 48, pressKey, 0);
        }
        drawNumbers(rightX, 24, FONT_BIG, DATA_LEVEL);
    }
}

// stateGameOver
// called each frame the gamestate is set to game over

void gameOverEnd() {
    if(everyXFrames(30)) pressKeyVisible = !pressKeyVisible;
    if(justPressed(BTN_A | BTN_B)) {
        gameState = STATE_MENU_MAIN;
        gameOverAndStageFase = 0;
        pressKeyVisible = false;
    }
}

static const FunctionPointer gameOverFases[] = {
    nextLevelWait,
    nextLevelWait,
    nextLevelWait,
    nextLevelWait,
    gameOverEnd,
};

void stateGameOver() {
    gameOverFases[gameOverAndStageFase]();
    if(gameType == STATE_GAME_MAYHEM)
        gfx_sprite_self(41, 3, textMayhem, 0);
    else
        gfx_sprite_self(43, 3, textNormal, 0);
    gfx_sprite_self(11, 15, gameOver, 0);
    drawNumbers(35, 34, FONT_BIG, DATA_SCORE);
    if(pressKeyVisible) gfx_sprite_self(37, 53, pressKey, 0);
}

void stateGameEnd() {
    gameOverFases[gameOverAndStageFase]();
    gfx_sprite_self(22, 8, youWon, 0);
    drawNumbers(36, 32, FONT_BIG, DATA_SCORE);
    if(pressKeyVisible) gfx_sprite_self(37, 56, pressKey, 0);
}

void stateGamePause() {
    gfx_sprite_self(30, 0, titleScreen02, 0);
    gfx_sprite_self(92, 0, titleScreen03, 0);
    gfx_sprite_self(37, 40, pause, 0);
    if(justPressed(BTN_B)) {
        gameState = STATE_GAME_PLAYING;
    } else if(justPressed(BTN_A)) {
        gameState = STATE_MENU_MAIN;
    }
}

void stateGameNew() {
    level = LEVEL_TO_START_WITH - 1;
    displayLevel = level;
    initializePlayer(coolGirl);
    gameState = STATE_GAME_PREPARE_LEVEL;
}

void stateGameContinue() {
    if(saveData.marker == gameID) {
        initializePlayer(coolGirl);
        level = saveData.level;
        displayLevel = level;
        scorePlayer = saveData.score;
        coolGirl.health = saveData.health;

        gameState = STATE_GAME_PREPARE_LEVEL;
    } else
        gameState = STATE_GAME_NEW;
}

void stateGameMayhem() {
    displayLevel = 0;
    gameState = STATE_GAME_PREPARE_LEVEL;
    initializePlayer(coolGirl);
}

void checkPause() {
    if(pressed(BTN_A | BTN_B)) gameState = STATE_GAME_PAUSE;
}

static const FunctionPointer mainGameLoop[] = {
    stateMenuIntro,
    stateMenuMain,
    stateMenuHelp,
    stateMenuPlay,
    stateMenuInfo,
    stateMenuSoundfx,
    stateGamePrepareLevel,
    stateGameNextLevel,
    stateGamePlaying,
    stateGameOver,
    stateGamePause,
    stateGameEnd,
    stateGameNew,
    stateGameContinue,
    stateGameMayhem,
};

void runGameState() {
    mainGameLoop[gameState]();
}
