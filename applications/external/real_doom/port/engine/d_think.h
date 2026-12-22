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
 *  Copyright 2023 by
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
 *  MapObj data. Map Objects or mobjs are actors, entities,
 *  thinker, take-your-pick... anything that moves, acts, or
 *  suffers state changes of more or less violent nature.
 *
 *-----------------------------------------------------------------------------*/

#ifndef __D_THINK__
#define __D_THINK__

/*
 * Experimental stuff.
 * To compile this as "ANSI C with classes"
 *  we will need to handle the various
 *  action functions cleanly.
 */
// killough 11/98: convert back to C instead of C++
typedef void (*actionf_t)();
//typedef  void (*actionf_v)();
//typedef  void (*actionf_p1)( void* );
//typedef  void (*actionf_p2)( void*, void* );

/* Note: In d_deh.c you will find references to these
 * wherever code pointers and function handlers exist
 */
/*
typedef union
{
  actionf_p1    acp1;
  actionf_v     acv;
  actionf_p2    acp2;

} actionf_t;
*/

/* Historically, "think_t" is yet another
 *  function pointer to a routine to handle
 *  an actor.
 */
typedef actionf_t think_t;

#if defined FLIPPER_DOOM
/* flipper-doom: a singly linked list (only the thinker loop removes, and it
 * knows the previous one) with a short pointer, and the function a number:
 * 4 bytes, not 12, in every mobj and mover. */
enum {
    TH_NONE,
    TH_P_MobjThinker,
    TH_P_MobjBrainlessThinker,
    TH_T_VerticalDoor,
    TH_T_MoveFloor,
    TH_T_PlatRaise,
    TH_T_LightFlash,
    TH_T_StrobeFlash,
    TH_T_Glow,
    TH_T_Scroll,
    TH_P_RemoveThinkerDelayed,
    TH_P_RemoveThingDelayed,
    TH_COUNT
};

typedef struct thinker_s {
    uint16_t next; // Z_PointerToShort, 0 after the last
    uint8_t function; // TH_...
} thinker_t;

#define P_SetThink(th, f) ((th)->function = TH_##f)
#define P_IsThink(th, f)  ((th)->function == TH_##f)
#else
/* Doubly linked list of actors. */
typedef struct thinker_s {
    struct thinker_s __far* prev;
    struct thinker_s __far* next;
    think_t function;

} thinker_t;

#define P_SetThink(th, f) ((th)->function = (f))
#define P_IsThink(th, f)  ((th)->function == (f))
#endif

#endif
