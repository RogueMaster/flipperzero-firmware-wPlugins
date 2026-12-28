// A simple autopilot that flies with the real buttons. For the tests, the previews and timing builds only.
#pragma once
#include "flight.h"

static inline void bot_key(Game* g, int k, bool down) {
    bool is = g->held >> k & 1;
    if(is != down) game_key(g, k, down ? KT_PRESS : KT_RELEASE);
    if(down) g->held_t[k] = 0;
}
static inline void bot_tap(Game* g, int k) {
    game_key(g, k, KT_PRESS), game_key(g, k, KT_SHORT), game_key(g, k, KT_RELEASE);
}

// Flies at a point with the throttle at want, and shoots if told to.
static inline void bot_fly(Game* g, V3 at, float want, bool shoot) {
    if(g->ui != UI_FLY) return;
    V3 rel = sub(at, g->pos);
    float x = dot(rel, g->b.r), y = dot(rel, g->b.u), z = dot(rel, g->b.f), d = len(rel);
    if(g->thr < want - 0.08f ||
       g->thr > want + 0.08f) { // throttle first: Back turns the pad into a lever
        bot_key(g, K_LEFT, false), bot_key(g, K_RIGHT, false), bot_key(g, K_OK, false);
        bot_key(g, K_BACK, true);
        bot_key(g, K_UP, g->thr < want), bot_key(g, K_DOWN, g->thr >= want);
        return;
    }
    if(g->held >> K_BACK & 1) bot_key(g, K_UP, false), bot_key(g, K_DOWN, false);
    bot_key(g, K_BACK, false);
    float near = 0.03f * d, lead = 0.12f * d;
    x -= g->yaw * lead, y -= g->pitch * lead; // let go early, the turn carries on a little
    if(z < 0 && x > -near && x < near) x = d;
    bot_key(g, K_RIGHT, x > near), bot_key(g, K_LEFT, x < -near);
    bot_key(g, K_DOWN, y > near), bot_key(g, K_UP, y < -near);
    bot_key(g, K_OK, shoot && z > 0.97f * d && d < 420);
}

static inline float bot_far(const Game* g, V3 p) {
    return len(sub(p, g->pos));
}
static inline int bot_foe(const Game* g, float within) { // the nearest hostile ship, or -1
    int best = -1;
    for(int i = 0; i < MAX_NPC; i++) {
        float d = bot_far(g, g->npc[i].pos);
        if(npc_hostile(g, &g->npc[i]) && d < within) best = i, within = d;
    }
    return best;
}
static inline bool bot_fight(Game* g, float within) {
    int i = bot_foe(g, within);
    if(i < 0) return false;
    const Npc* e = &g->npc[i];
    g->target = T_NPC, g->target_i = i;
    bot_fly(
        g,
        lead_point(g->pos, g->vel, e->pos, e->vel, BOLT_SPEED),
        bot_far(g, e->pos) > 90 ? 0.9f : 0.3f,
        true);
    return true;
}

// Hunts whatever is about: raiders first, then cargo adrift, then rocks.
static inline void bot_hunt(Game* g) {
    if(g->ui == UI_LOST && g->lost_t > 1.5f) bot_tap(g, K_OK);
    if(bot_fight(g, 1e6f)) return;
    if(cargo_used(&g->p) < cargo_cap(&g->p))
        for(int i = 0; i < MAX_POD; i++)
            if(g->pods[i].life > 0 && bot_far(g, g->pods[i].pos) < 400) {
                bot_fly(g, g->pods[i].pos, bot_far(g, g->pods[i].pos) > 90 ? 0.7f : 0.3f, false);
                return;
            }
    int i = nearest_rock(g);
    if(i >= 0) bot_fly(g, g->rocks[i].pos, bot_far(g, g->rocks[i].pos) > 140 ? 0.8f : 0.2f, true);
}

// Flies to the station and into the bay by hand.
static inline void bot_dock(Game* g) {
    static bool final;
    V3 at = dock_point(g->pos, &final);
    float d = bot_far(g, at), slow = 34.0f / HULLS[g->p.ship].speed;
    bot_fly(g, at, final ? slow : d > 220 ? 1.0f : d > 90 ? 0.55f : slow, false);
}

// One number for every price and contract in 64 systems over four days, to hold the Flipper to the Mac's answer.
static inline uint32_t bot_sum(void) {
    uint32_t h = 2166136261u;
    for(int s = 0; s < SYSTEM_COUNT; s++)
        for(int day = 0; day < 4; day++) {
            Good m[GOODS];
            Job j[OFFERS];
            market_for(s, day, m), offers_for(s, day, j);
            for(int i = 0; i < GOODS; i++)
                h = (h ^ m[i].price) * 16777619u, h = (h ^ m[i].sell) * 16777619u,
                h = (h ^ m[i].stock) * 16777619u;
            for(int i = 0; i < OFFERS; i++)
                h = (h ^ j[i].pay) * 16777619u, h = (h ^ j[i].to) * 16777619u,
                h = (h ^ j[i].count) * 16777619u;
        }
    return h;
}
