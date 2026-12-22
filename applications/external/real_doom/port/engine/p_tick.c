/* Emacs style mode select   -*- C++ -*-
 *-----------------------------------------------------------------------------
 *
 *
 *  PrBoom: a Doom port merged with LxDoom and LSDLDoom
 *  based on BOOM, a modified and improved DOOM engine
 *  Copyright (C) 1999 by
 *  id Software, Chi Hoang, Lee Killough, Jim Flynn, Rand Phares, Ty Halderman
 *  Copyright (C) 1999-2000,2002 by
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
 *      Thinker, Ticker.
 *
 *-----------------------------------------------------------------------------*/

#include "d_player.h"
#include "p_user.h"
#include "p_spec.h"
#include "p_tick.h"
#include "p_map.h"

#include "globdata.h"


int32_t _g_leveltime; // tics in game play for par

#if defined FLIPPER_DOOM
// flipper-doom: a singly linked list of short pointers (d_think.h), the
// functions by number. The order is Doom's: added at the end, run from the
// start, removed by the loop when their turn comes.
static uint16_t thinkers_first, thinkers_last;

void P_MobjThinker();
void P_MobjBrainlessThinker();
void T_VerticalDoor();
void T_MoveFloor();
void T_PlatRaise();
void T_LightFlash();
void T_StrobeFlash();
void T_Glow();
void T_Scroll();

static const actionf_t think_functions[TH_COUNT] =
{
  [TH_P_MobjThinker]          = P_MobjThinker,
  [TH_P_MobjBrainlessThinker] = P_MobjBrainlessThinker,
  [TH_T_VerticalDoor]         = T_VerticalDoor,
  [TH_T_MoveFloor]            = T_MoveFloor,
  [TH_T_PlatRaise]            = T_PlatRaise,
  [TH_T_LightFlash]           = T_LightFlash,
  [TH_T_StrobeFlash]          = T_StrobeFlash,
  [TH_T_Glow]                 = T_Glow,
  [TH_T_Scroll]               = T_Scroll,
};

void P_InitThinkers(void)
{
  thinkers_first = thinkers_last = 0;
}

void P_AddThinker(thinker_t __far* thinker)
{
  const uint16_t s = Z_PointerToShort(thinker);
  thinker->next = 0;
  if (thinkers_last)
    ((thinker_t __far*)Z_ShortToPointer(thinkers_last))->next = s;
  else
    thinkers_first = s;
  thinkers_last = s;
}

void P_RemoveThinker(thinker_t __far* thinker)
{
  P_SetThink(thinker, P_RemoveThinkerDelayed);
}

void P_RemoveThing(mobj_t __far* thing)
{
  P_SetThink(&thing->thinker, P_RemoveThingDelayed);
}

thinker_t __far* P_NextThinker(thinker_t __far* th)
{
  return Z_ShortToPointer(th ? th->next : thinkers_first);
}

// P_RunThinkers' place in the list: the thinker before the one running, the
// one running and the one after it. P_ReplaceThinker keeps them right when a
// mobj is promoted (P_Promote) while the loop holds it.
static thinker_t __far* run_prev;
static thinker_t __far* run_cur;
static uint16_t run_next;

// mobj in old's place in the thinker list (P_Promote; old->next is copied)
void P_ReplaceThinker(thinker_t __far* old, thinker_t __far* mobj)
{
    const uint16_t s_old = Z_PointerToShort(old), s_new = Z_PointerToShort(mobj);
    if (thinkers_first == s_old)
        thinkers_first = s_new;
    else
    {
        thinker_t __far* th = Z_ShortToPointer(thinkers_first);
        while (th->next != s_old)
            th = Z_ShortToPointer(th->next);
        th->next = s_new;
    }
    if (thinkers_last == s_old)
        thinkers_last = s_new;

    if (run_prev == old)
        run_prev = mobj;
    if (run_cur == old)
        run_cur = mobj;
    if (run_next == s_old)
        run_next = s_new;
}

static void P_RunThinkers (void)
{
    uint16_t s = thinkers_first;
    run_prev = NULL;

    while (s)
    {
        thinker_t __far* th = Z_ShortToPointer(s);
        run_next = th->next;
        const uint8_t function = th->function;
        if (function == TH_P_RemoveThinkerDelayed || function == TH_P_RemoveThingDelayed)
        {
            // unlinked; run_prev stays the previous one
            if (run_prev)
                run_prev->next = run_next;
            else
                thinkers_first = run_next;
            if (thinkers_last == s)
                thinkers_last = Z_PointerToShort(run_prev);

            if (function == TH_P_RemoveThingDelayed)
            {
                mobj_t __far* thing = (mobj_t __far*)th;
#if defined FZ_STATIC_ASAN
                if (P_IsStatic(thing))
                {
                    s = run_next;
                    continue; // calloc'ed in P_NewMobj, left to leak
                }
#endif
                if(thing->flags & MF_POOLED)
                    thing->type = MT_NOTHING;
                else
                    Z_Free(th);
            }
            else
                Z_Free(th);
        }
        else
        {
            run_cur = th;
            if (function)
                think_functions[function](th);
            run_prev = run_cur; // the full mobj, if it was promoted
        }
        s = run_next;
    }
    run_prev = run_cur = NULL;
    run_next = 0;
}
#else
// killough 8/29/98: we maintain several separate threads, each containing
// a special class of thinkers, to allow more efficient searches.
thinker_t _g_thinkerclasscap;


//
// THINKERS
// All thinkers should be allocated by Z_Malloc
// so they can be operated on uniformly.
// The actual structures will vary in size,
// but the first element must be thinker_t.
//



//
// P_InitThinkers
//

void P_InitThinkers(void)
{
  _g_thinkerclasscap.prev = _g_thinkerclasscap.next  = &_g_thinkerclasscap;
}

//
// P_AddThinker
// Adds a new thinker at the end of the list.
//

void P_AddThinker(thinker_t __far* thinker)
{
  _g_thinkerclasscap.prev->next = thinker;
  thinker->next = &_g_thinkerclasscap;
  thinker->prev = _g_thinkerclasscap.prev;
  _g_thinkerclasscap.prev = thinker;
}

//
// killough 11/98:
//
// Make currentthinker external, so that P_RemoveThinkerDelayed
// can adjust currentthinker when thinkers self-remove.


//
// P_RemoveThinkerDelayed()
//
// Called automatically as part of the thinker loop in P_RunThinkers(),
// on nodes which are pending deletion.
//
// If this thinker has no more pointers referencing it indirectly,
// remove it, and set currentthinker to one node preceeding it, so
// that the next step in P_RunThinkers() will get its successor.
//

static void P_RemoveThinkerDelayed(thinker_t __far* thinker)
{

    thinker_t __far* next = thinker->next;
    /* Note that currentthinker is guaranteed to point to us,
         * and since we're freeing our memory, we had better change that. So
         * point it to thinker->prev, so the iterator will correctly move on to
         * thinker->prev->next = thinker->next */
    (next->prev = thinker->prev)->next = next;

    Z_Free(thinker);
}

static void P_RemoveThingDelayed(thinker_t __far* thinker)
{

    thinker_t __far* next = thinker->next;
    /* Note that currentthinker is guaranteed to point to us,
         * and since we're freeing our memory, we had better change that. So
         * point it to thinker->prev, so the iterator will correctly move on to
         * thinker->prev->next = thinker->next */
    (next->prev = thinker->prev)->next = next;

    mobj_t __far* thing = (mobj_t __far*)thinker;

#if defined FZ_STATIC_ASAN
    if (P_IsStatic(thing))
        return; // calloc'ed in P_NewMobj, left to leak
#endif
    if(thing->flags & MF_POOLED)
        thing->type = MT_NOTHING;
    else
        Z_Free(thinker);
}

//
// P_RemoveThinker
//
// Deallocation is lazy -- it will not actually be freed
// until its thinking turn comes up.
//
// killough 4/25/98:
//
// Instead of marking the function with -1 value cast to a function pointer,
// set the function to P_RemoveThinkerDelayed(), so that later, it will be
// removed automatically as part of the thinker process.
//

void P_RemoveThinker(thinker_t __far* thinker)
{
  thinker->function = P_RemoveThinkerDelayed;
}

void P_RemoveThing(mobj_t __far* thing)
{
  thing->thinker.function = P_RemoveThingDelayed;
}


/* cph 2002/01/13 - iterator for thinker list
 * WARNING: Do not modify thinkers between calls to this function
 */
thinker_t __far* P_NextThinker(thinker_t __far* th)
{
  thinker_t* top = &_g_thinkerclasscap;
  if (!th) th = top;
  th = th->next;
  return th == top ? NULL : th;
}


//
// P_RunThinkers
//
// killough 4/25/98:
//
// Fix deallocator to stop using "next" pointer after node has been freed
// (a Doom bug).
//
// Process each thinker. For thinkers which are marked deleted, we must
// load the "next" pointer prior to freeing the node. In Doom, the "next"
// pointer was loaded AFTER the thinker was freed, which could have caused
// crashes.
//
// But if we are not deleting the thinker, we should reload the "next"
// pointer after calling the function, in case additional thinkers are
// added at the end of the list.
//
// killough 11/98:
//
// Rewritten to delete nodes implicitly, by making currentthinker
// external and using P_RemoveThinkerDelayed() implicitly.
//

static void P_RunThinkers (void)
{
    thinker_t __far* th = _g_thinkerclasscap.next;
    thinker_t* th_end = &_g_thinkerclasscap;

    while(th != th_end)
    {
        thinker_t __far* th_next = th->next;
        if(th->function)
            th->function(th);

        th = th_next;
    }
}


#endif


void P_Ticker (void)
{
  /* pause if in menu and at least one tic has been run
   *
   * killough 9/29/98: note that this ties in with basetic,
   * since G_Ticker does the pausing during recording or
   * playback, and compenates by incrementing basetic.
   *
   * All of this complicated mess is used to preserve demo sync.
   */

  if (_g_menuactive && !_g_demoplayback && _g_player.viewz != 1)
    return;

               // not if this is an intermission screen
  if(_g_gamestate==GS_LEVEL)
    P_PlayerThink(&_g_player);

  P_RunThinkers();
  P_UpdateSpecials();
  P_MapEnd();
#if defined FLIPPER_DOOM
  P_FreePromoted(); // the compact mobjs promoted this tic
#endif
  _g_leveltime++;                       // for par times
}

