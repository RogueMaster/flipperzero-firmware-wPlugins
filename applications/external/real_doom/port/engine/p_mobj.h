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
 *  Copyright 2023-2026 by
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
 *      Map Objects, MObj, definition and handling.
 *
 *-----------------------------------------------------------------------------*/

#ifndef __P_MOBJ__
#define __P_MOBJ__

// Basics.
#include "tables.h"
#include "m_fixed.h"

// We need the thinker_t stuff.
#include "d_think.h"

// We need the WAD data structure for Map things,
// from the THINGS lump.
#include "doomdata.h"

// States are tied to finite states are
//  tied to animation frames.
// Needs precompiled tables/data structures.
#include "info.h"
#include <stddef.h>

//
// NOTES: mobj_t
//
// mobj_ts are used to tell the refresh where to draw an image,
// tell the world simulation when objects are contacted,
// and tell the sound driver how to position a sound.
//
// The refresh uses the next and prev links to follow
// lists of things in sectors as they are being drawn.
// The sprite, frame, and angle elements determine which patch_t
// is used to draw the sprite if it is visible.
// The sprite and frame values are allmost allways set
// from state_t structures.
// The statescr.exe utility generates the states.h and states.c
// files that contain the sprite/frame numbers from the
// statescr.txt source file.
// The xyz origin point represents a point at the bottom middle
// of the sprite (between the feet of a biped).
// This is the default origin position for patch_ts grabbed
// with lumpy.exe.
// A walking creature will have its z equal to the floor
// it is standing on.
//
// The sound code uses the x,y, and subsector fields
// to do stereo positioning of any sound effited by the mobj_t.
//
// The play simulation uses the blocklinks, x,y,z, radius, height
// to determine when mobj_ts are touching each other,
// touching lines in the map, or hit by trace lines (gunshots,
// lines of sight, etc).
// The mobj_t->flags element has various bit flags
// used by the simulation.
//
// Every mobj_t is linked into a single sector
// based on its origin coordinates.
// The subsector_t is found with R_PointInSubsector(x,y),
// and the sector_t can be found with subsector->sector.
// The sector links are only used by the rendering code,
// the play simulation does not care about them at all.
//
// Any mobj_t that needs to be acted upon by something else
// in the play world (block movement, be shot, etc) will also
// need to be linked into the blockmap.
// If the thing has the MF_NOBLOCK flag set, it will not use
// the block links. It can still interact with other things,
// but only as the instigator (missiles will run into other
// things, but nothing can run into a missile).
// Each block in the grid is 128*128 units, and knows about
// every line_t that it contains a piece of, and every
// interactable mobj_t that has its origin contained.
//
// A valid mobj_t is a mobj_t that has the proper subsector_t
// filled in for its xy coordinates and is linked into the
// sector from which the subsector was made, or has the
// MF_NOSECTOR flag set (the subsector_t needs to be valid
// even if MF_NOSECTOR is set), and is linked into a blockmap
// block or has the MF_NOBLOCKMAP flag set.
// Links should only be modified by the P_[Un]SetThingPosition()
// functions.
// Do not change the MF_NO? flags while a thing is valid.
//
// Any questions?
//

//
// Misc. mobj flags
//

// Call P_SpecialThing when touched.
#define MF_SPECIAL      0x00000001UL
// Blocks.
#define MF_SOLID        0x00000002UL
// Can be hit.
#define MF_SHOOTABLE    0x00000004UL
// Don't use the sector links (invisible but touchable).
#define MF_NOSECTOR     0x00000008UL
// Don't use the blocklinks (inert but displayable)
#define MF_NOBLOCKMAP   0x00000010UL

// Not to be activated by sound, deaf monster.
#define MF_AMBUSH       0x00000020UL
// Will try to attack right back.
#define MF_JUSTHIT      0x00000040UL
// Will take at least one step before attacking.
#define MF_JUSTATTACKED 0x00000080UL

// Don't apply gravity (every tic),
//  that is, object will float, keeping current height
//  or changing it actively.
#define MF_NOGRAVITY    0x00000200UL

// Movement flags.
// This allows jumps from high places.
#define MF_DROPOFF      0x00000400UL
// For players, will pick up items.
#define MF_PICKUP       0x00000800UL
// Player cheat. ???
#define MF_NOCLIP       0x00001000UL

// Don't hit same species, explode on block.
// Player missiles as well as fireballs of various kinds.
#define MF_MISSILE      0x00010000UL
// Dropped by a demon, not level spawned.
// E.g. ammo clips dropped by dying former humans.
#define MF_DROPPED      0x00020000UL
// Use fuzzy draw (shadow demons or spectres),
//  temporary player invisibility powerup.
#define MF_SHADOW       0x00040000UL
// Flag: don't bleed when shot (use puff),
//  barrels and shootable furniture shall not bleed.
#define MF_NOBLOOD      0x00080000UL
// Don't stop moving halfway off a step,
//  that is, have dead bodies slide down all the way.
#define MF_CORPSE       0x00100000UL

// On kill, count this enemy object
//  towards intermission kill total.
// Happy gathering.
#define MF_COUNTKILL    0x00400000UL

// On picking up, count this item object
//  towards intermission item total.
#define MF_COUNTITEM    0x00800000UL

#define MF_POOLED       0x10000000UL

#if defined FLIPPER_DOOM
// linked into a block of the blockmap (P_SetThingPosition)
#define MF_INBLOCKMAP   0x20000000UL

// A monster or barrel asleep where the map put it, kept as a static object
// (STATIC_MOBJ_SIZE bytes) until it wakes or is touched (P_Promote): what the
// rest of its mobj_t would hold is known, the spawn values. Its target, set
// by A_Look before it sees anything, can only be the player: MF_TARGETPLAYER.
#define MF_COMPACT      0x40000000UL
#define MF_TARGETPLAYER 0x80000000UL

// its subsector and state are numbers, not pointers
#define MOBJ_SS(mobj)               (&_g_subsectors[(mobj)->subsector])
#define MOBJ_SET_SS(mobj, ss)       ((mobj)->subsector = (ss) - _g_subsectors)
#define MOBJ_STATE(mobj)            (&states[(mobj)->state])
#define MOBJ_STATENUM(mobj)         ((mobj)->state)
#define MOBJ_SET_STATE(mobj, st)    ((mobj)->state = (st) - states)

#define MOBJ_SNEXT(mobj) ((mobj_t __far*)Z_ShortToPointer((mobj)->snext))
#define MOBJ_BNEXT(mobj) ((mobj_t __far*)Z_ShortToPointer((mobj)->bnext))
#define SECTOR_THINGS(sector) ((mobj_t __far*)Z_ShortToPointer((sector)->thinglist))
#else
#define MOBJ_SS(mobj)               ((mobj)->subsector)
#define MOBJ_SET_SS(mobj, ss)       ((mobj)->subsector = (ss))
#define MOBJ_STATE(mobj)            ((mobj)->state)
#define MOBJ_STATENUM(mobj)         ((mobj)->state - states)
#define MOBJ_SET_STATE(mobj, st)    ((mobj)->state = (st))

#define MOBJ_SNEXT(mobj) ((mobj)->snext)
#define MOBJ_BNEXT(mobj) ((mobj)->bnext)
#define SECTOR_THINGS(sector) ((sector)->thinglist)
#endif


// Map Object definition.
//
//
// killough 2/20/98:
//
// WARNING: Special steps must be taken in p_saveg.c if C pointers are added to
// this mobj_s struct, or else savegames will crash when loaded. See p_saveg.c.
// Do not add "struct mobj_s *fooptr" without adding code to p_saveg.c to
// convert the pointers to ordinals and back for savegames. This was the whole
// reason behind monsters going to sleep when loading savegames (the "target"
// pointer was simply nullified after loading, to prevent Doom from crashing),
// and the whole reason behind loadgames crashing on savegames of AV attacks.
//

// killough 9/8/98: changed some fields to shorts,
// for better memory usage (if only for cache).
/* cph 2006/08/28 - move Prev[XYZ] fields to the end of the struct. Add any
 * other new fields to the end, and make sure you don't break savegames! */

typedef struct mobj_s
{
    // flipper-doom: pickups and decorations (type >= MT_MISC0, see P_IsStatic)
    // are "static" objects: only this first part of the struct is allocated
    // for them (STATIC_MOBJ_SIZE), as next-hack did for Doom on the nRF52840.
    // Code that can meet them reads only these fields, or uses P_Radius and
    // P_Height, which take a static object's size from mobjinfo.
    thinker_t           thinker;
    fixed_t             x;
    fixed_t             y;
    fixed_t             z;
#if defined FLIPPER_DOOM
    // flipper-doom: the sector's and the block's things are singly linked
    // lists of short pointers (MOBJ_SNEXT, MOBJ_BNEXT): unlinking walks the
    // list from its head, which Doom found from the position too (the
    // subsector, the block); MF_INBLOCKMAP says the thing is in a block
    uint16_t            snext;
    uint16_t            bnext;
#else
    struct mobj_s __far*      snext;
    struct mobj_s __far*__far*     sprev; // killough 8/10/98: change to ptr-to-ptr
    struct mobj_s __far*      bnext;
    struct mobj_s __far*__far*     bprev; // killough 8/11/98: change to ptr-to-ptr
#endif
#if defined FLIPPER_DOOM
    uint16_t            subsector; // MOBJ_SS
    uint16_t            state;     // MOBJ_STATE, a statenum_t
    angle_t             angle;  // orientation
#else
    struct subsector_s __far* subsector;
    angle_t             angle;  // orientation
    const state_t*      state;
#endif
    uint32_t            flags;
    uint16_t            frame;  // might be ORed with FF_FULLBRIGHT
    int16_t             tics;   // state tic counter
    uint8_t             sprite; // used to find patch_t and flip value
    uint8_t             type;

    // STATIC OBJECTS END HERE: the rest only exists for monsters, the player,
    // barrels and missiles
    fixed_t             floorz;
    fixed_t             ceilingz;
    fixed_t             dropoffz;
#if defined FLIPPER_DOOM
    // flipper-doom: a radius is mobjinfo's (whole map units) or 0, a height
    // mobjinfo's, a quarter of it (a corpse) or 0: exact in 16 bits
    int16_t             radius16; // map units, MOBJ_RADIUS
    int16_t             height16; // quarters of a map unit, MOBJ_HEIGHT
#else
    fixed_t             radius;
    fixed_t             height;
#endif
    fixed_t             momx;
    fixed_t             momy;
    fixed_t             momz;
#if defined FLIPPER_DOOM
    uint16_t            target;    // short pointers, MOBJ_TARGET
    uint16_t            lastenemy; // MOBJ_LASTENEMY
    int16_t             health;
    uint8_t             movedir;
    uint8_t             threshold;
    uint8_t             pursuecount;  // up to BASETHRESHOLD
    uint8_t             reactiontime; // up to 18
    int16_t             movecount;    // when 0, select a new dir (up to 12*35 for respawning)
#else
    struct mobj_s __far*      target;
    struct mobj_s __far*      lastenemy;
    int16_t             health;
    uint8_t            movedir;
    uint8_t            threshold;
    uint16_t            pursuecount;
    int16_t             movecount;      // when 0, select a new dir
    int16_t             reactiontime;
    struct msecnode_s __far* touching_sectorlist;
#endif
} mobj_t;

#define STATIC_MOBJ_SIZE offsetof(mobj_t, floorz)

// a pickup or decoration, or a sleeping monster (MF_COMPACT): only the first
// STATIC_MOBJ_SIZE bytes exist
#if defined FLIPPER_DOOM
#define P_IsStatic(mobj) ((mobj)->type >= MT_MISC0 || ((mobj)->flags & MF_COMPACT))

// the full mobj_t of a sleeping monster, which takes its place in every list
// (the compact one stays readable until the end of the tic); a full one as it is
mobj_t __far* P_Promote(mobj_t __far* mobj);
#define P_Wake(mobj) (((mobj)->flags & MF_COMPACT) ? P_Promote(mobj) : (mobj))
void P_FreePromoted(void);
// the target of a mobj that may be compact
#define P_Target(mobj) (((mobj)->flags & MF_COMPACT) ? \
	(((mobj)->flags & MF_TARGETPLAYER) ? _g_player.mo : NULL) : MOBJ_TARGET(mobj))

// P_Promote's helpers: the new mobj in the old one's place in the thinker
// list (p_tick.c), its sector's and block's lists (p_maputl.c) and the sight
// checks' caches (p_sight.c)
void P_ReplaceThinker(thinker_t __far* old, thinker_t __far* mobj);
void P_ReplaceThingLinks(mobj_t __far* old, mobj_t __far* mobj);
void P_SightRelocate(mobj_t __far* old, mobj_t __far* mobj);
#else
#define P_IsStatic(mobj) ((mobj)->type >= MT_MISC0)
#endif

#if defined FLIPPER_DOOM
#define MOBJ_RADIUS(mobj)           ((fixed_t)(mobj)->radius16 << FRACBITS)
#define MOBJ_SET_RADIUS(mobj, r)    ((mobj)->radius16 = (r) >> FRACBITS)
#define MOBJ_HEIGHT(mobj)           ((fixed_t)(mobj)->height16 << (FRACBITS - 2))
#define MOBJ_SET_HEIGHT(mobj, h)    ((mobj)->height16 = (h) >> (FRACBITS - 2))
#define MOBJ_TARGET(mobj)           ((mobj_t __far*)Z_ShortToPointer((mobj)->target))
#define MOBJ_SET_TARGET(mobj, t)    ((mobj)->target = Z_PointerToShort(t))
#define MOBJ_LASTENEMY(mobj)        ((mobj_t __far*)Z_ShortToPointer((mobj)->lastenemy))
#define MOBJ_SET_LASTENEMY(mobj, t) ((mobj)->lastenemy = Z_PointerToShort(t))
#else
#define MOBJ_RADIUS(mobj)           ((mobj)->radius)
#define MOBJ_SET_RADIUS(mobj, r)    ((mobj)->radius = (r))
#define MOBJ_HEIGHT(mobj)           ((mobj)->height)
#define MOBJ_SET_HEIGHT(mobj, h)    ((mobj)->height = (h))
#define MOBJ_TARGET(mobj)           ((mobj)->target)
#define MOBJ_SET_TARGET(mobj, t)    ((mobj)->target = (t))
#define MOBJ_LASTENEMY(mobj)        ((mobj)->lastenemy)
#define MOBJ_SET_LASTENEMY(mobj, t) ((mobj)->lastenemy = (t))
#endif

#define P_Radius(mobj) (P_IsStatic(mobj) ? mobjinfo[(mobj)->type].radius : MOBJ_RADIUS(mobj))
#define P_Height(mobj) (P_IsStatic(mobj) ? mobjinfo[(mobj)->type].height : MOBJ_HEIGHT(mobj))

// External declarations (fomerly in p_local.h) -- killough 5/2/98

#define VIEWHEIGHT      (41*FRACUNIT)


#define ONFLOORZ        INT32_MIN
#define ONCEILINGZ      INT32_MAX


mobj_t __far* P_SpawnMobj(fixed_t x, fixed_t y, fixed_t z, mobjtype_t type);
void    P_RemoveMobj(mobj_t __far* th);
boolean P_SetMobjState(mobj_t __far* mobj, statenum_t state);

void    P_MobjThinker(mobj_t __far* mobj);

void    P_SpawnPuff(fixed_t x, fixed_t y, fixed_t z);
void    P_SpawnBlood(fixed_t x, fixed_t y, fixed_t z, int16_t damage);
mobj_t __far* P_SpawnMissile(mobj_t __far* source, mobj_t __far* dest, mobjtype_t type);
void    P_SpawnPlayerMissile(mobj_t __far* source);
void    P_SpawnMapThing (const mapthing_t __far* mthing);

struct player_s* P_MobjIsPlayer(const mobj_t __far* mobj);

#endif

