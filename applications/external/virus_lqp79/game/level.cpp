#include "level.h"

// method implementations ///////////////////////////////////////////////////

int mapPositionX;
int mapPositionY;
int level;
int displayLevel;

// getTileType
// takes x and y in tile coordinates
// returns the tile type
unsigned char getTileType(unsigned int posX, unsigned int posY) {
    // Levels: first index is level, second is map section (upper x/y bits)
    uint8_t section = maps[level - 1][((posX >> 3) + (posY & 0xF8)) >> 1];
    // Levels: each section byte packs two block numbers
    uint8_t block = (posX & 8) ? (section & 0x0F) : (section >> 4);

    // Block: second index is map tiles (lower x/y bits)
    return blocks[block][(posX & 0x07) + ((posY & 0x07) << 3)];
}

void newDraw(unsigned posX, unsigned posY) {
    unsigned int intX = posX >> 3, subX = posX & 0x07;
    unsigned int intY = posY >> 3, subY = posY & 0x07;
    for(uint8_t x = 0; x < (subX ? 17 : 16); x++) {
        for(uint8_t y = 0; y < (subY ? 9 : 8); y++) {
            gfx_sprite_self(
                ((int)x << 3) - subX,
                ((int)y << 3) - subY,
                tileset,
                getTileType(intX + x, intY + y) + (40 * ((level - 1) % 3)));
        }
    }
}

void drawLevel() {
    newDraw(mapPositionX, mapPositionY);
}

static int8_t numberToString(uint32_t value, char* out) {
    char digits[10];
    int8_t count = 0;

    do {
        digits[count++] = (char)('0' + (value % 10));
        value /= 10;
    } while(value && count < (int8_t)sizeof(digits));

    for(int8_t i = 0; i < count; i++)
        out[i] = digits[count - 1 - i];
    out[count] = 0;

    return count;
}

void drawNumbers(uint8_t NumbersX, uint8_t NumbersY, uint8_t fontType, int timerOrScoreOrLevel) {
    char buf[12];
    int8_t charLen = 0;
    int8_t pad = 0;

    switch(timerOrScoreOrLevel) {
    case DATA_TIMER:
        charLen = numberToString(exitDoor.counter, buf);
        pad = 3 - charLen;
        break;
    case DATA_SCORE:
        charLen = numberToString(scorePlayer, buf);
        pad = 6 - charLen;
        break;
    case DATA_LEVEL:
        charLen = numberToString(displayLevel, buf);
        pad = 3 - charLen;
        break;
    }

    if(pad < 0) pad = 0;

    //draw 0 padding
    for(uint8_t i = 0; i < pad; i++) {
        switch(fontType) {
        case FONT_TINY:
            gfx_sprite_self(NumbersX + (4 * i), NumbersY, numbersTiny, 0);
            break;
        case FONT_SMALL:
            gfx_sprite_masked(NumbersX + (7 * i), NumbersY, numbersSmall_plus_mask, 0);
            break;
        case FONT_BIG:
            gfx_sprite_self(NumbersX + (10 * i), NumbersY, numbersBig, 0);
            break;
        }
    }

    for(uint8_t i = 0; i < charLen; i++) {
        char digit = buf[i];
        if(digit <= '0') {
            digit = 0;
        } else {
            digit -= '0';
            if(digit > 9) digit = 0;
        }

        switch(fontType) {
        case FONT_TINY:
            gfx_sprite_self(NumbersX + (pad * 4) + (4 * i), NumbersY, numbersTiny, digit);
            break;
        case FONT_SMALL:
            gfx_sprite_masked(
                NumbersX + (pad * 7) + (7 * i), NumbersY, numbersSmall_plus_mask, digit);
            break;
        case FONT_BIG:
            gfx_sprite_self(NumbersX + (pad * 10) + (10 * i), NumbersY, numbersBig, digit);
            break;
        }
    }
}

void mapCollide(int& x, int& y, bool horizontal, int8_t& vel, int8_t w, int8_t h) {
    short tilex;
    short tiley;
    uint8_t tileXMax = x % TILE_WIDTH != 0;
    uint8_t tileYMax = y % TILE_HEIGHT != 0;
    for(tilex = x / TILE_WIDTH; tilex < x / TILE_WIDTH + 2 + tileXMax; tilex++) {
        for(tiley = y / TILE_HEIGHT; tiley < y / TILE_HEIGHT + 2 + tileYMax; tiley++) {
            if(getTileType(tilex, tiley) > 10) {
                if(horizontal) {
                    if(vel < 0)
                        x = tilex * TILE_WIDTH + TILE_WIDTH;
                    else if(vel > 0)
                        x = tilex * TILE_WIDTH - w;
                } else {
                    if(vel < 0)
                        y = tiley * TILE_HEIGHT + TILE_HEIGHT;
                    else if(vel > 0)
                        y = tiley * TILE_HEIGHT - h;
                }
                vel = 0;
            }
        }
    }
}
