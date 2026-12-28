// The other ships: raiders and reavers who hunt, wardens who hunt them, haulers who only want to dock.
// Also the cargo they and the asteroids leave adrift.
#include "flight.h"
#include <math.h>
#include <string.h>

float npc_radius(const Npc* e) {
    return e->kind == N_REAVER ? 22 : e->kind == N_HAULER ? 18 : 15;
}
const char* npc_name(const Npc* e) {
    static const char* const NAME[] = {"", "RAIDER", "REAVER", "HAULER", "WARDEN"};
    return NAME[e->kind];
}
static bool outlaw(const Npc* e) {
    return e->kind == N_RAIDER || e->kind == N_REAVER;
}
bool npc_hostile(const Game* g, const Npc* e) {
    return outlaw(e) || (e->kind == N_WARDEN && g->wanted);
}

Npc* npc_add(Game* g, int kind, V3 pos) {
    Npc* e = NULL;
    for(int i = 0; i < MAX_NPC && !e; i++)
        if(!g->npc[i].kind) e = &g->npc[i];
    if(!e) return NULL;
    memset(e, 0, sizeof(*e));
    int lvl = 3 - SYSTEMS[g->p.sys].sec;
    e->kind = kind, e->pos = pos, e->prey = AT_PILOT, e->jink = rndv(g);
    e->hull = 45 + lvl * 15, e->shield = 20 + lvl * 12, e->dmg = 4 + lvl;
    e->bounty = 150 + lvl * 100 + (int)(rnd(g) * 100);
    if(kind == N_REAVER)
        e->hull *= 2.2f, e->shield *= 2, e->dmg += 3, e->bounty = e->bounty * 5 / 2;
    if(kind == N_WARDEN) e->hull = 120, e->shield = 80, e->dmg = 9;
    if(kind == N_HAULER) e->hull = 80, e->shield = 30;
    e->hull0 = e->hull, e->shield0 = e->shield;
    basis_face(&e->b, norm(sub(v3(0, 0, 0), pos)));
    return e;
}

static void hauler_in(Game* g) {
    float a = rnds(g) * 1.2f;
    Npc* e = npc_add(g, N_HAULER, v3(sinf(a) * 1100, rnds(g) * 150, cosf(a) * 1100));
    if(e) e->warp_t = 0.6f;
}

void traffic_start(Game* g) {
    int sec = SYSTEMS[g->p.sys].sec;
    hauler_in(g);
    Npc* e = npc_add(g, N_HAULER, v3(70, 40, 290));
    if(e)
        e->leaving = true, e->goal = v3(rnds(g) * 900, rnds(g) * 300, 1500),
        basis_face(&e->b, v3(0.2f, 0, 0.98f));
    for(int i = sec > 1 ? sec - 1 : 0; i > 0; i--)
        npc_add(g, N_WARDEN, v3(rnds(g) * 250, 60 + rnd(g) * 60, i & 1 ? 320 : -300));
    g->raider_t = 20 + rnd(g) * 20;
    g->hauler_t = 25 + rnd(g) * 20;
}

static void raiders_come(Game* g) {
    int sec = SYSTEMS[g->p.sys].sec, about = 0;
    for(int i = 0; i < MAX_NPC; i++)
        about += outlaw(&g->npc[i]);
    static const float ODDS[4] = {0.6f, 0.35f, 0.14f, 0.05f};
    float odds = ODDS[sec];
    for(int i = 0; i < JOBS; i++) // a hunter is hunted
        if(g->p.jobs[i].key && g->p.jobs[i].type == M_HUNT &&
           g->p.jobs[i].got < g->p.jobs[i].count)
            odds = odds * 2 + 0.1f;
    g->raider_t = 18 + rnd(g) * 22;
    if(about >= 2 || (sec >= 2 && len(g->pos) < 400) || rnd(g) > odds) return;
    int hauler = -1;
    for(int i = 0; i < MAX_NPC; i++)
        if(g->npc[i].kind == N_HAULER) hauler = i;
    for(int n = about == 0 && rnd(g) < (3 - sec) * 0.2f ? 2 : 1; n > 0; n--) {
        // in from the front quarter, so the pilot can see them come
        V3 way = norm(add(g->b.f, add(mul(g->b.r, rnds(g) * 0.7f), mul(g->b.u, rnds(g) * 0.3f))));
        V3 pos = mad(g->pos, way, 540), out;
        if(station_depth(g->p.sys, pos, 60, &out) > 0) pos = mad(pos, out, 160);
        Npc* e = npc_add(g, sec <= 1 && rnd(g) < 0.3f ? N_REAVER : N_RAIDER, pos);
        if(!e) return;
        basis_face(&e->b, mul(way, -1));
        e->vel = mul(e->b.f, 70);
        e->warp_t = 0.6f;
        if(hauler >= 0 && rnd(g) < 0.3f) e->prey = hauler;
        g->target = T_NPC, g->target_i = e - g->npc;
        say(g, "%s CLOSING", npc_name(e));
    }
    g->sfx |= SFX_ALERT;
}

void npc_hit(Game* g, int i, float dmg, V3 at, int owner) {
    Npc* e = &g->npc[i];
    bool mine = owner == AT_PILOT;
    e->hit_t = 0.15f;
    if(e->evade_t <= 0 && rnd(g) < 0.35f) e->evade_t = 1.2f, e->jink = rndv(g);
    if(e->kind == N_HAULER)
        e->scared = true;
    else if(mine || rnd(g) < 0.4f)
        e->prey = owner;
    float s = dmg < e->shield ? dmg : e->shield;
    e->shield -= s, dmg -= s;
    e->hull -= dmg;
    // One stray shot is forgiven. Marking the ship, or breaking its shield, is not.
    bool meant = (g->target == T_NPC && g->target_i == i) || e->shield <= 0;
    if(mine && meant && !outlaw(e) && !g->wanted) {
        g->wanted = true, g->autodock = false;
        say(g, "LAWFUL SHIP HIT: WANTED");
        g->sfx |= SFX_ALERT;
    }
    sparks(g, at, e->vel, s > 0 ? 2 : 5, 30, 0.45f);
    if(mine) g->sfx |= SFX_HIT;
    if(e->hull > 0) return;
    Npc old = *e;
    e->kind = N_NONE;
    blast(g, old.pos, old.kind == N_RAIDER || old.kind == N_WARDEN ? 34 : 50);
    sparks(g, old.pos, mul(old.vel, 0.6f), 20, 48, 1.5f);
    g->sfx |= SFX_KILL;
    for(int k = 0; k < MAX_NPC; k++) // whoever was after it looks elsewhere
        if(g->npc[k].kind && g->npc[k].prey == i) g->npc[k].prey = AT_PILOT;
    int loot = old.kind == N_HAULER || old.kind == N_REAVER ? 2 :
               outlaw(&old) && rnd(g) < 0.6f                ? 1 :
                                                              0;
    while(loot--)
        pod_add(g, old.pos, mad(mul(old.vel, 0.2f), rndv(g), 8), (int)(rnd(g) * GOODS));
    if(!mine || !outlaw(&old)) return;
    g->p.credits += old.bounty, g->p.profit += old.bounty;
    note_kill(&g->p);
    say(g, "%s DOWN  +%u CR", npc_name(&old), old.bounty);
    g->target = T_STATION;
    for(int k = 0; k < MAX_NPC; k++) // on to the next one, if there is one
        if(npc_hostile(g, &g->npc[k])) g->target = T_NPC, g->target_i = k;
}

// Turns a ship towards a direction as fast as it can, leaning into it, and keeps it off the furniture.
static void steer(Game* g, Npc* e, V3 want, float rate, bool docking) {
    float dt = g->dt, sd = len(e->pos);
    if(sd < 230 && !docking) want = norm(mad(want, mul(e->pos, 1 / (sd + 1)), (230 - sd) / 60));
    for(int i = 0; i < MAX_ROCK; i++) {
        const Rock* k = &g->rocks[i];
        if(k->r <= 0) continue;
        V3 away = sub(e->pos, k->pos);
        float q = len(away), room = k->r + 45;
        if(q < room) want = norm(mad(want, away, 2 * (room - q) / (room * (q + 1))));
    }
    float x = dot(want, e->b.r), y = dot(want, e->b.u), z = dot(want, e->b.f);
    float off = sqrtf(x * x + y * y);
    rate *= dt;
    float step = z < 0 || off > rate ? rate : off, lean = clampf(x * 2, -1, 1);
    if(off < 0.001f) x = z < 0, off = 1; // dead astern: either way round will do
    basis_turn(&e->b, x / off * step, y / off * step, lean * 1.6f * dt);
    if(z > 0.95f) basis_turn(&e->b, 0, 0, e->b.r.y * dt); // upright again when flying straight
}
static void drive(Game* g, Npc* e, float speed, bool solid) {
    float dt = g->dt;
    e->vel = add(e->vel, mul(sub(mul(e->b.f, speed), e->vel), 1 - expf(-1.8f * dt)));
    e->pos = mad(e->pos, e->vel, dt);
    V3 out;
    float deep = solid ? station_depth(g->p.sys, e->pos, 14, &out) : 0;
    if(deep > 0) e->pos = mad(e->pos, out, deep);
}

static void fight(Game* g, int i, V3 at, V3 vel, bool live) {
    Npc* e = &g->npc[i];
    float dt = g->dt;
    bool heavy = e->kind == N_REAVER;
    V3 rel = sub(at, e->pos);
    float d = len(rel);
    V3 to = mul(rel, 1 / (d + 0.01f));
    if(!e->breaking && d < (heavy ? 95 : 75)) { // a pass, then away and round again
        e->breaking = true;
        e->turn_t = 2.6f + rnd(g);
        e->jink = norm(add(rndv(g), mul(e->b.r, rnds(g) * 2)));
    } else if(e->breaking && (e->turn_t <= 0 || d > 330))
        e->breaking = false;
    e->turn_t -= dt;
    V3 want = e->breaking ? norm(mad(mul(to, -0.6f), e->jink, 1)) :
                            norm(mad(rel, vel, d / BOLT_SPEED));
    if(e->evade_t > 0) want = norm(mad(want, e->jink, 0.8f));
    steer(
        g,
        e,
        want,
        (e->evade_t > 0 ? 1.15f : 0.85f) * (heavy               ? 0.75f :
                                            e->kind == N_WARDEN ? 1.15f :
                                                                  1),
        false);
    drive(g, e, (e->breaking ? 82 : d > 260 ? 88 : 58) * (heavy ? 0.88f : 1), true);
    // guns: bursts of three, with a scatter that leaves room to dodge
    if(!live || e->breaking || e->cd > 0 || d > 330 || dot(e->b.f, to) < 0.985f) return;
    V3 aim = norm(add(mad(rel, vel, d / BOLT_SPEED * 0.8f), mul(rndv(g), d * 0.035f)));
    bolt_add(
        g, mad(e->pos, e->b.f, npc_radius(e) + 4), mad(e->vel, aim, BOLT_SPEED * 0.75f), e->dmg, i);
    if(++e->burst >= 3)
        e->burst = 0, e->cd = 1.3f + rnd(g) * 0.8f;
    else
        e->cd = 0.22f;
}

static void haul(Game* g, Npc* e) {
    if(e->leaving || e->scared) {
        V3 goal = e->leaving ? e->goal : mul(norm(e->pos), 1700);
        steer(g, e, norm(sub(goal, e->pos)), 0.6f, false);
        drive(g, e, e->scared ? 75 : 45, true);
        if(len(sub(goal, e->pos)) < 60 || len(e->pos) > 1650) { // gone, in a flash
            blast(g, e->pos, 26);
            e->kind = N_NONE;
        }
        return;
    }
    V3 at = dock_point(e->pos, &e->breaking); // breaking stands for "lined up" here
    float d = len(sub(at, e->pos));
    bool lane = e->pos.z > 110 &&
                fabsf(e->pos.x) < 90; // in front of the bay the station is where to go
    steer(g, e, norm(sub(at, e->pos)), 0.9f, e->breaking || lane);
    drive(g, e, e->breaking ? 30 : d < 90 ? 30 : 50, !e->breaking);
    if(e->breaking && e->pos.z < 94) e->kind = N_NONE; // in the bay
}

void traffic_tick(Game* g) {
    if(g->ui == UI_FLY && g->charge <= 0) {
        if((g->raider_t -= g->dt) <= 0) raiders_come(g);
        if((g->hauler_t -= g->dt) <= 0) {
            g->hauler_t = 25 + rnd(g) * 20;
            int n = 0, used = 0;
            for(int i = 0; i < MAX_NPC; i++)
                n += g->npc[i].kind == N_HAULER, used += g->npc[i].kind != N_NONE;
            if(n < 2 && used < MAX_NPC - 2) hauler_in(g);
        }
    }
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* e = &g->npc[i];
        if(!e->kind) continue;
        e->evade_t -= g->dt, e->hit_t -= g->dt, e->cd -= g->dt, e->warp_t -= g->dt;
        if(e->kind == N_HAULER) {
            haul(g, e);
            continue;
        }
        int prey = NONE;
        if(outlaw(e)) {
            prey = e->prey;
            if(prey != AT_PILOT && !g->npc[prey].kind) prey = e->prey = AT_PILOT;
            if(prey == AT_PILOT && len(sub(g->pos, e->pos)) > 1500) { // lost the scent
                e->kind = N_NONE;
                continue;
            }
        } else {
            float best = 900;
            for(int k = 0; k < MAX_NPC; k++) {
                float d = len(sub(g->npc[k].pos, e->pos));
                if(outlaw(&g->npc[k]) && d < best) best = d, prey = k;
            }
            if(prey == NONE && !g->wanted) { // on the beat
                float a = atan2f(e->pos.x, e->pos.z) + 0.35f;
                steer(g, e, norm(sub(v3(sinf(a) * 320, 70, cosf(a) * 320), e->pos)), 0.7f, false);
                drive(g, e, 42, true);
                continue;
            }
            if(prey == NONE) prey = AT_PILOT;
        }
        if(prey == AT_PILOT)
            fight(g, i, g->pos, g->vel, g->ui == UI_FLY);
        else
            fight(g, i, g->npc[prey].pos, g->npc[prey].vel, true);
    }
}

// ---------------------------------------------------------------- adrift

void pod_add(Game* g, V3 pos, V3 vel, int good) {
    int at = 0;
    for(int i = 0; i < MAX_POD; i++) {
        if(g->pods[i].life <= 0) {
            at = i;
            break;
        }
        if(g->pods[i].life < g->pods[at].life) at = i;
    }
    g->pods[at] = (Pod){pos, vel, 75, good};
}

void pods_tick(Game* g) {
    bool room = cargo_used(&g->p) < cargo_cap(&g->p);
    for(int i = 0; i < MAX_POD; i++) {
        Pod* k = &g->pods[i];
        if(k->life <= 0) continue;
        k->life -= g->dt;
        V3 rel = sub(g->pos, k->pos), out;
        float d = len(rel);
        if(g->ui == UI_FLY && room && d < 80) // the scoop reaches out for it
            k->vel = add(
                k->vel, mul(sub(mad(g->vel, rel, 60 / (d + 1)), k->vel), 1 - expf(-3 * g->dt)));
        else
            k->vel = mul(k->vel, expf(-0.6f * g->dt));
        k->pos = mad(k->pos, k->vel, g->dt);
        if(station_depth(g->p.sys, k->pos, 4, &out) > 0) k->vel = mul(out, 12);
        if(g->ui != UI_FLY || d > 15) continue;
        if(cargo_add(&g->p, k->good, 1)) {
            k->life = 0;
            say(g, "SCOOPED %s", GOOD_NAME[k->good]);
            g->sfx |= SFX_COIN;
        } else if(g->msg_t <= 0)
            say(g, "HOLD FULL");
        room = cargo_used(&g->p) < cargo_cap(&g->p);
    }
}
