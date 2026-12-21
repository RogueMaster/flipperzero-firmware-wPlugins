#pragma once

/*
 * App Grid - the launcher's model, navigation and drawing.
 * Plain C on the Canvas API, so it also builds into the desktop preview.
 */

#include <stdbool.h>
#include <stdint.h>

#include <gui/canvas.h>

#define GRID_NAME     24
#define GRID_FILE     48
#define GRID_MAX      500 /* apps; about what fits in memory */
#define GRID_GROUPS   32
#define GRID_PINS     10
#define GRID_RECENTS  5
#define GRID_SECTIONS (GRID_GROUPS + 2) /* pinned and recent come before the folders */

typedef struct {
    char name[GRID_NAME];
    char file[GRID_FILE]; /* below the apps folder: "Games/snake.fap" */
    uint8_t icon[20]; /* 10x10, one bit per pixel, two bytes per row */
    uint8_t group; /* which folder */
    uint8_t pinned;
    uint32_t size; /* of the .fap, to notice when it is replaced */
} GridItem;

typedef enum {
    GridUp,
    GridDown,
    GridLeft,
    GridRight,
    GridOk,
    GridBack
} GridKey;
typedef enum {
    GridShort,
    GridLong,
    GridRepeat
} GridPress;
/* GridChanged: pins or a setting are different now, and worth saving */
typedef enum {
    GridNothing,
    GridLaunch,
    GridExit,
    GridChanged
} GridResult;

/* Builds the layouts that are not released yet as well. 2.0 ships the first six. */
#ifndef GRID_MORE_LAYOUTS
#define GRID_MORE_LAYOUTS 0
#endif

/* Saved by number, so add new ones at the end. A saved one this build lacks reads as Icons. */
typedef enum {
    GridLayoutIcons, /* 5 x 2 large icons */
    GridLayoutSmall, /* 9 x 4 small icons, folders run together */
    GridLayoutList, /* names, one folder after the other */
    GridLayoutCover, /* one big icon with its neighbours beside it */
    GridLayoutShelf, /* a row for each folder, the current one enlarged */
    GridLayoutFlow, /* the app in front faces you, its neighbours turn away */
#if GRID_MORE_LAYOUTS
    GridLayoutDock, /* one row, magnified around the highlight */
    GridLayoutRing, /* a folder's apps around a ring, the front one large */
    GridLayoutTiles, /* 3 x 2 icons, each with its name */
    GridLayoutPages, /* a page of 4 x 2 icons for each folder */
#endif
    GridLayoutCount,
} GridLayout;

/* how the highlighted app is marked; saved by number */
typedef enum {
    GridMarkFill, /* a black box, the app in white */
    GridMarkOutline,
    GridMarkDots, /* a pattern behind the app */
    GridMarkCorners,
    GridMarkLift, /* raised, with a bar under it */
    GridMarkCount,
} GridMark;

typedef struct {
    GridItem* items;
    uint16_t count, room;
    char groups[GRID_GROUPS][16];
    uint8_t group_count;
    uint16_t recent[GRID_RECENTS]; /* item numbers, newest first */
    uint8_t recent_count;

    /* what is on screen: item numbers, section after section (pinned, recent, then
     * each folder). Section s is cells first[s] up to first[s + 1]. */
    uint16_t* cells;
    uint16_t cell_count;
    uint16_t first[GRID_SECTIONS + 1];
    uint16_t at; /* the highlighted cell */
    uint16_t top; /* first row shown, in the layouts that scroll by rows */

    uint8_t layout;
    uint8_t mark; /* GridMark */
    uint16_t
        scroll; /* steps the highlighted app's name has moved on: the app counts them, and puts it back to 0 on a key */
    bool settings; /* the settings page is open */
    uint8_t setting; /* its highlighted row */
} Grid;

/* where the highlight is, in terms that survive the items being replaced */
typedef struct {
    char file[GRID_FILE];
    char section[16];
    uint8_t below_top;
} GridPlace;

/* empties the grid and makes room for that many apps; 0 frees the memory */
void grid_make_room(Grid* g, uint16_t room);
/* call after items, pins, recents or the layout change */
void grid_layout(Grid* g);
GridResult grid_key(Grid* g, GridKey key, GridPress press);
/* the highlighted app, or NULL when there are none */
GridItem* grid_selected(Grid* g);
void grid_remember(const Grid* g, GridPlace* place);
/* after grid_layout; does nothing if that app is no longer there */
void grid_return(Grid* g, const GridPlace* place);
/* moves an item to the front of the recents */
void grid_touch(Grid* g, uint16_t item);
/* true when the highlighted app's name is too long for its room: draw again a step later to move it on */
bool grid_draw(const Grid* g, Canvas* canvas);

/* A faster way to draw a 10x10 icon at a scale, in white or black. It returns
 * false when it cannot, and the icon is then drawn a box per pixel. */
typedef bool (*GridBlit)(Canvas* canvas, const uint8_t* icon, int x, int y, int scale, bool white);
void grid_set_blit(GridBlit blit);
