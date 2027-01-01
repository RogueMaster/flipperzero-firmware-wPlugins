#ifndef BULLET_H
#define BULLET_H

#include "enemies.h"
#include "level.h"

// constants /////////////////////////////////////////////////////////////////

#define BULLET_MAX        6
#define BULLET_WIDTH      2
#define BULLET_HEIGHT     2
#define BULLET_DIRECTIONS 8
#define BULLET_TRAIL      3
#define BULLET_TRAIL_STEP (BULLET_TRAIL > 1 ? BULLET_TRAIL - 1 : 1)

extern const int8_t BulletXVelocities[8];

// structures ////////////////////////////////////////////////////////////////

struct Bullet {
    int x;
    int y;
    int8_t vx;
    int8_t vy;
    uint8_t active;
};

// globals ///////////////////////////////////////////////////////////////////

extern Bullet bullets[BULLET_MAX];

// method prototypes /////////////////////////////////////////////////////////

bool setBullet(Bullet& obj, int x, int y, int8_t vx, int8_t vy);
void addBullet(int x, int y, uint8_t direction, int8_t vx, int8_t vy);
void updateBullet(Bullet& obj);
void updateBullets();
void drawBullets();
void clearBullets();

#endif
