/* Emacs style mode select   -*- C++ -*-
 *-----------------------------------------------------------------------------
 *
 *
 *  PrBoom: a Doom port merged with LxDoom and LSDLDoom
 *  based on BOOM, a modified and improved DOOM engine
 *  Copyright (C) 1999 by
 *  id Software, Chi Hoang, Lee Killough, Jim Flynn, Rand Phares, Ty Halderman
 *  Copyright (C) 1999-2000 by
 *  Jess Haas, Nicolas Kalkhof, Colin Phipps, Florian Schulze
 *  Copyright 2005, 2006 by
 *  Florian Schulze, Colin Phipps, Neil Stevens, Andrey Budko
 *  Copyright 2023, 2024 by
 *  Frenkel Smeijers
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License
 *  as published by the Free Software Foundation; either version 2
 *  of the License, or (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA
 *  02111-1307, USA.
 *
 * DESCRIPTION:
 *      Renderer main interface.
 *
 *-----------------------------------------------------------------------------*/

#ifndef __R_MAIN__
#define __R_MAIN__

#include "d_player.h"
#include "r_data.h"


typedef struct {
  int16_t              x;
  int16_t              yl;
  int16_t              yh;
  uint16_t             fracstep;
  fixed_t              texturemid;

  const byte    __far* source; // first pixel in a column

  const uint8_t* colormap;
} draw_column_vars_t;


//Global vars.

extern int16_t numnodes;

// flipper-doom: SEGS and NODES stay in the WAD and are read through fz_pager
#include "fz_pager.h"
extern uint32_t _g_segspos, _g_nodespos;
#if defined FLIPPER_DOOM
extern int16_t _g_rootbox[4]; // the root node's box (p_setup.c)
#endif
#define P_GetSeg(i, s)  PG_Read(_g_segspos + (uint32_t)(i) * sizeof(seg_t), (s), sizeof(seg_t))
#if defined FLIPPER_DOOM
// flipper-doom: the nodes near the root from memory (every walk down the BSP
// passes them: drawing, sight checks, every thing that moves), the rest
// through the page cache
void R_GetNode(uint16_t num, mapnode_t* node);
#else
#define R_GetNode(i, n) PG_Read(_g_nodespos + (uint32_t)(i) * sizeof(mapnode_t), (n), sizeof(mapnode_t))
#endif

#if !defined FLAT_SPAN
extern fixed_t  viewx, viewy, viewz;
extern fixed_t  viewcos, viewsin;
#endif

extern angle_t viewangle;

#if defined FLIPPER_DOOM
// flipper-doom: the light table in two parts (tools/mklum.py): a palette
// index's luminance in full light, and per light level a curve of what each
// luminance becomes. A colormap is a curve (64 bytes), FZ_LIT looks up an
// index through it: 2.4 KB instead of COLORMAP's 34 x 256 luminances.
// It is the WAD's (the FZLUM lump, made by the converter or mklum.py): the
// platform has it in fz_lum (fz_platform.h), so the app holds none of id's
// data.
#define FZ_LUM_SIZE (256 + 34 * 64)
#if defined FZ_LUM_RAM // the simulator reads it into RAM (fz_init_lum)
extern uint8_t fz_lum[FZ_LUM_SIZE];
#else
extern const uint8_t fz_lum[FZ_LUM_SIZE];
#endif
#define fz_lumbase fz_lum
#define fz_lumcurve (fz_lum + 256)
#define fullcolormap fz_lumcurve
#define FZ_COLORMAP_STRIDE 64
#define FZ_LIT(colormap, index) ((colormap)[fz_lumbase[index]])
#else
extern const uint8_t fullcolormap[256 * 34];
#define FZ_COLORMAP_STRIDE 256
#define FZ_LIT(colormap, index) ((colormap)[index])
#endif
extern const uint8_t* fixedcolormap;

extern int16_t   __far* textureheight; //needed for texture pegging (and TFE fix - killough)

extern int16_t       __far* texturetranslation;


//
// Utility functions.
//

angle_t R_PointToAngle3(fixed_t x, fixed_t y);
#define R_PointToAngle2(x1,y1,x2,y2) R_PointToAngle3((x2)-(x1),(y2)-(y1))
subsector_t __far* R_PointInSubsector(fixed_t x, fixed_t y);

void R_InitColormaps(void);
void R_InitWallColumns(void); // flipper-doom: the FZTX lump
const uint8_t* R_LoadColorMap(int16_t lightlevel);

int16_t V_NumPatchWidth(int16_t num);


//
// REFRESH - the actual rendering functions.
//

void R_RenderPlayerView(player_t *player);   // Called by G_Drawer.

void R_DrawColumnSprite(const draw_column_vars_t *dcvars);
void R_DrawColumnWall(const draw_column_vars_t *dcvars);
void R_DrawColumnFlat(uint8_t color, const draw_column_vars_t *dcvars);

void R_DrawPlanes (void);
visplane_t __far* R_FindPlane(fixed_t height, int16_t picnum, int16_t lightlevel);
visplane_t __far* R_DupPlane(const visplane_t __far* pl, int16_t start, int16_t stop);
visplane_t __far* R_CheckPlane(visplane_t __far* pl, int16_t start, int16_t stop);
byte R_GetPlaneColor(int16_t picnum, int16_t lightlevel);
void R_ResetPlanes(void);
void R_ClearPlanes(void);

#if defined FLAT_SPAN
void R_LoadSkyPatch(void);
void R_FreeSkyPatch(void);
void R_DrawSky(draw_column_vars_t *dcvars);
#else
void R_DrawSky(visplane_t __far* pl);
#endif

#endif
