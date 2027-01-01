#ifndef ENEMIES_H
#define ENEMIES_H

#include "globals.h"
#include "bitmaps.h"
#include "player.h"

// constants /////////////////////////////////////////////////////////////////

#define ENEMY_FACING_WEST 0
#define ENEMY_FACING_EAST 1

#define ZOMBIE_FRAME_SKIP  2
#define ZOMBIE_FRAME_COUNT 8
#define ZOMBIE_MAX         24
#define ZOMBIE_WIDTH       16
#define ZOMBIE_HEIGHT      16

#define ZOMBIE_SPEED      1
#define ZOMBIE_STEP_DELAY 3

#define ZOMBIE_FLASH_TIME 5

// structures ////////////////////////////////////////////////////////////////

struct Enemy {
public:
    int x;
    int y;
    uint8_t frame;
    uint8_t direction;
    uint8_t health;
    uint8_t active;
    uint8_t flashTime;
    uint8_t type;
};

// globals ///////////////////////////////////////////////////////////////////

extern Enemy zombies[ZOMBIE_MAX];

// method prototypes /////////////////////////////////////////////////////////

void setZombie(Enemy& obj, int x, int y, uint8_t type);
bool spawnZombie();
bool addZombie(int x, int y);
void updateZombie(Enemy& obj);
void updateZombies();
void drawZombie(Enemy& obj);
void drawZombies();
void zombieHealthOffset(Enemy& obj, int8_t amount);
bool zombieCollision(Enemy& obj, int x, int y, int8_t w, int8_t h);
void clearZombies();
void zombieCollide(int& x, int& y, bool horizontal, int8_t& vel, int8_t w, int8_t h);

#endif
