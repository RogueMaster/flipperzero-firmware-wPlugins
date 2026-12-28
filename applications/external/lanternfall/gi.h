// Shared between game.c, idle.c, tale.c and menu.c; not for the shell or the renderer.
#pragma once
#include "game.h"
#include <stdio.h>
#include <string.h>

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define NPC_SEED 0xff00 // villagers from here on are the N_* with tales to tell

// quest kinds past the creatures
enum {
    Q_GATHER = 32,
    Q_FISH = 40,
    Q_DELVE = 64
};

static inline int iabs(int v) {
    return v < 0 ? -v : v;
}

extern const int8_t FDX[4], FDY[4];
extern const uint8_t WPN_ATK[4], ARM_DEF[4];

uint32_t rnd(Game* g);
int rndi(Game* g, int n);
int key_face(uint8_t key);
int face_to(int dx, int dy);
void toast(Game* g, const char* s);
void part(Game* g, uint8_t kind, int wx, int wy, int vx, int vy, uint8_t life, int16_t val);
Ent* ent_at(Game* g, int x, int y);
int ent_dist(const Game* g, const Ent* e, int* dx, int* dy);
bool occupied(Game* g, int x, int y);
bool blocked(const Game* g, int x, int y);
void ent_step(Ent* e, int dx, int dy, int frames);
bool mon_can_walk(Game* g, Ent* e, int x, int y);
void level_check(Game* g);
void swing(Game* g);
void action(Game* g);
void wake(Game* g);
void go_home(Game* g);
int dun_level(const Game* g, int d);
void quest_offer(
    const Game* g,
    int vil,
    uint8_t* type,
    uint8_t* need,
    uint16_t* coins,
    uint16_t* xp);
int fish_total(const Game* g);
void fish_use(Game* g, int n);

// idle.c
bool auto_swing(Game* g);
void idle_tick(Game* g);

// tale.c
void tale_talk(Game* g, int npc);
void tale_boss(Game* g, int d); // the first time a boss falls
void tale_log(Game* g, int tale); // the journal's page for a tale
void tale_answer(Game* g, int i);
int tale_done(const Game* g, int tale); // 0 not begun, 1 under way, 2 over
extern const char* const TALE_NAME[TL_COUNT];

// menu.c
enum {
    EAT_BREAD,
    EAT_TONIC,
    EAT_STEW
};
void eat(Game* g, int what);
