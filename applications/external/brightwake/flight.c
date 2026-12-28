// The flying: the pilot's ship, guns, asteroids, docking and jumps. One call to game_tick is one picture.
#include "flight.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const uint8_t FPS_CHOICE[3] = {20, 30, 40};

float len(V3 a) {
    return sqrtf(dot(a, a));
}
V3 norm(V3 a) {
    float l = len(a);
    return l > 1e-6f ? mul(a, 1 / l) : v3(0, 0, 1);
}

float rnd(Game* g) {
    g->rng ^= g->rng << 13;
    g->rng ^= g->rng >> 17;
    g->rng ^= g->rng << 5;
    return (float)(g->rng & 0xffffff) / 16777216.0f;
}
float rnds(Game* g) {
    return rnd(g) * 2 - 1;
}
V3 rndv(Game* g) {
    return norm(v3(rnds(g), rnds(g), rnds(g) + 0.01f));
}

void say(Game* g, const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vsnprintf(g->msg, sizeof(g->msg), fmt, a);
    va_end(a);
    g->msg_t = 3;
}

// Turns a basis by small angles about its own up, right and forward axes, and keeps it square.
void basis_turn(Basis* b, float yaw, float pitch, float roll) {
    b->f = norm(add(b->f, add(mul(b->r, yaw), mul(b->u, pitch))));
    V3 u = add(b->u, mul(b->r, roll));
    b->r = norm(cross(u, b->f));
    b->u = cross(b->f, b->r);
}
void basis_face(Basis* b, V3 f) {
    b->f = f;
    b->r = norm(cross(fabsf(f.y) > 0.98f ? v3(0, 0, 1) : v3(0, 1, 0), f));
    b->u = cross(b->f, b->r);
}

static void part_add(Game* g, V3 pos, V3 vel, float life) {
    int at = 0;
    for(int i = 0; i < MAX_PART; i++) {
        if(g->parts[i].life <= 0) {
            at = i;
            break;
        }
        if(g->parts[i].life < g->parts[at].life) at = i;
    }
    g->parts[at] = (Part){pos, vel, life};
}
void sparks(Game* g, V3 pos, V3 vel, int n, float speed, float life) {
    for(int i = 0; i < n; i++)
        part_add(
            g,
            pos,
            mad(vel, rndv(g), speed * (0.4f + 0.6f * rnd(g))),
            life * (0.5f + 0.5f * rnd(g)));
}
void blast(Game* g, V3 pos, float size) {
    int at = 0;
    for(int i = 0; i < MAX_BLAST; i++) {
        if(g->blasts[i].size <= 0) {
            at = i;
            break;
        }
        if(g->blasts[i].t > g->blasts[at].t) at = i;
    }
    g->blasts[at] = (Blast){pos, 0, size};
}

// ---------------------------------------------------------------- the station

int station_parts(int sys) {
    static const uint8_t PARTS[6] = {
        P_RING | P_ARRAYS,
        P_TANKS | P_ARRAYS,
        P_RING | P_TANKS,
        P_TANKS | P_CROWN,
        P_RING | P_CROWN,
        P_RING | P_ARRAYS};
    return PARTS[SYSTEMS[sys].econ];
}

static bool in_box(const float* b, V3 p, float r, float* best, V3* out) {
    const float gap[6] = {
        p.x - b[0] + r,
        b[1] + r - p.x,
        p.y - b[2] + r,
        b[3] + r - p.y,
        p.z - b[4] + r,
        b[5] + r - p.z};
    int k = 0;
    for(int j = 1; j < 6; j++)
        if(gap[j] < gap[k]) k = j;
    if(gap[k] <= *best) return false;
    *best = gap[k];
    float s = k & 1 ? 1 : -1;
    *out = k < 2 ? v3(s, 0, 0) : k < 4 ? v3(0, s, 0) : v3(0, 0, s);
    return true;
}

// Deepest of: the hub with its crown and keel, the rings, the docking arm, the solar arrays, the tanks.
float station_depth(int sys, V3 p, float r, V3* out) {
    float best = 0;
    if(dot(p, p) > (STATION_R + r) * (STATION_R + r)) return 0;
    int parts = station_parts(sys);
    float flat = sqrtf(p.x * p.x + p.z * p.z);
    V3 side = flat > 0.01f ? v3(p.x / flat, 0, p.z / flat) : v3(1, 0, 0);
    float hr = p.y > 92 || p.y < -70 ? 4 : p.y > 48 ? 40 - (p.y - 48) * 0.6f : p.y > -26 ? 40 : 22;
    float d = hr + r - flat;
    if(p.y < 132 + r && p.y > -72 - r && d > best) best = d, *out = side;
    for(int i = 0; i < 2; i++) { // tubes about circles
        if(!(parts & (i ? P_CROWN : P_RING))) continue;
        float k = i ? 0.6f : 1;
        V3 c = v3(side.x * 101 * k, i ? 68 : 30, side.z * 101 * k), rel = sub(p, c);
        float l = len(rel), deep = 11 * k + r - l;
        if(deep > best) best = deep, *out = l > 0.01f ? mul(rel, 1 / l) : v3(0, 1, 0);
    }
    static const float ARM[6] = {-18, 18, -24, 4, 34, 86}, ARRAYS[6] = {-98, 98, 74, 86, -15, 15};
    in_box(ARM, p, r, &best, out);
    if(parts & P_ARRAYS) in_box(ARRAYS, p, r, &best, out);
    if(parts & P_TANKS)
        for(int s = -1; s < 2; s += 2) {
            const float tank[6] = {s < 0 ? -84 : 48, s < 0 ? -48 : 84, -36, 24, -18, 18};
            in_box(tank, p, r, &best, out);
        }
    return best;
}

#define BAY_Y -10.0f

V3 dock_point(V3 p, bool* final) {
    float off = sqrtf(p.x * p.x + (p.y - BAY_Y) * (p.y - BAY_Y));
    if(p.z > 125 && off < 12)
        *final = true;
    else if(p.z < 88 || off > 22)
        *final = false;
    if(*final) return v3(0, BAY_Y, 70);
    if(p.z < 130) return v3(p.x >= 0 ? 230 : -230, BAY_Y, 270); // round the outside first
    return v3(0, BAY_Y, p.z > 290 ? 260 : clampf(p.z - 20, 150, 260));
}

// ---------------------------------------------------------------- setting up

void game_set_fps(Game* g, int fps) {
    g->fps = fps;
    g->dt = 1.0f / fps;
}

void game_init(Game* g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->rng = seed | 1;
    g->opt = OPT_DEFAULT;
    game_set_fps(g, 30);
    pilot_new(&g->p);
    g->market_sys = NONE;
    g->ui = UI_TITLE;
    ship_ready(g);
}

void ship_ready(Game* g) {
    g->hull = g->p.hull;
    g->shield = shield_max(&g->p);
    g->power = POWER_MAX;
}
void ship_store(Game* g) {
    int h = (int)(g->hull + 0.99f), max = HULLS[g->p.ship].hull;
    g->p.hull = h < 1 ? 1 : h > max ? max : h;
}

#define FIELD_X -260.0f
#define FIELD_Z 620.0f

static void rock_place(Game* g, Rock* k, bool far) {
    for(int tries = 0; tries < 20; tries++) {
        k->pos = v3(FIELD_X + rnds(g) * 330, rnds(g) * 110, FIELD_Z + rnds(g) * 330);
        if(!far || len(sub(k->pos, g->pos)) > 260) break;
    }
    k->vel = mul(rndv(g), 3 * rnd(g));
    k->axis = rndv(g);
    k->r = 9 + rnd(g) * rnd(g) * 26;
    k->spin = 0.15f + rnd(g) * 0.5f;
    k->hp = k->r * 1.4f;
    k->kind = rnd(g) < 0.5f;
    k->rich = rnd(g) < 0.15f;
}

static int rocks_wanted(const Game* g) {
    return SYSTEMS[g->p.sys].belt ? 11 : 4;
}

static void space_clear(Game* g) {
    memset(g->npc, 0, sizeof(g->npc));
    memset(g->bolts, 0, sizeof(g->bolts));
    memset(g->pods, 0, sizeof(g->pods));
    memset(g->parts, 0, sizeof(g->parts));
    memset(g->blasts, 0, sizeof(g->blasts));
    memset(g->rocks, 0, sizeof(g->rocks));
    for(int i = 0; i < rocks_wanted(g); i++)
        rock_place(g, &g->rocks[i], false);
    g->yaw = g->pitch = g->bank = g->t = 0;
    g->shield_wait = g->gun_cd = g->missile_cd = g->shake = g->shield_t = g->hull_t = g->lost_t =
        g->charge = 0;
    g->boost = g->wanted = g->autodock = g->autofinal = false;
    g->held = 0, g->target = T_STATION;
    g->ui = UI_FLY;
    g->p.docked = false;
    ship_ready(g);
    traffic_start(g);
}

void launch(Game* g) {
    g->pos = v3(0, BAY_Y, 150);
    basis_face(&g->b, v3(0, 0, 1));
    g->vel = v3(0, 0, 30);
    g->thr = 0.5f;
    space_clear(g);
    g->flash = 0.5f;
    g->sfx |= SFX_LAUNCH;
    say(g, "%s", g->p.dest != NONE ? "COURSE SET" : "CLEAR OF THE BAY");
}

void arrive(Game* g) {
    float a = rnds(g) * 1.1f, d = 1000 + rnd(g) * 200;
    g->pos = v3(sinf(a) * d, rnds(g) * 200, cosf(a) * d);
    basis_face(&g->b, norm(sub(v3(rnds(g) * 90, 20, 0), g->pos)));
    g->thr = 0.7f;
    g->vel = mul(g->b.f, HULLS[g->p.ship].speed * 0.7f);
    space_clear(g);
    g->raider_t = 3 + rnd(g) * 7; // whoever watches the jump point does not wait long
    g->flash = 1;
    int due = 0;
    for(int i = 0; i < JOBS; i++)
        due += g->p.jobs[i].key && g->p.jobs[i].to == g->p.sys;
    if(due)
        say(g, "A CONTRACT ENDS HERE");
    else
        say(g, "%s: %s", SYSTEMS[g->p.sys].name, SEC_NAME[SYSTEMS[g->p.sys].sec]);
}

void game_begin(Game* g) {
    if(g->p.docked)
        dock(g);
    else
        arrive(g);
}

void dock(Game* g) {
    g->p.docked = true;
    g->p.port = g->p.sys;
    g->held = 0, g->boost = false, g->charge = 0;
    int n;
    int32_t paid = jobs_pay(&g->p, &n);
    if(g->market_sys != g->p.sys ||
       g->market_day != g->p.day) { // what was bought stays bought until the day turns
        market_for(g->p.sys, g->p.day, g->market);
        g->market_sys = g->p.sys, g->market_day = g->p.day;
    }
    offers_for(g->p.sys, g->p.day, g->offers);
    g->news_n = news_for(g->p.day, g->news);
    screen_open(g, UI_STATION);
    g->msg_t = 0;
    if(paid) say(g, "Contract%s paid %ld cr", n > 1 ? "s" : "", (long)paid), g->sfx |= SFX_COIN;
    g->want_save = true;
}

void jump_start(Game* g) {
    if(g->charge > 0) {
        g->charge = 0;
        say(g, "JUMP CALLED OFF");
        return;
    }
    uint8_t next = NONE;
    if(g->p.dest != NONE && route(g->p.sys, g->p.dest, jump_range(&g->p), &next, 1) < 0)
        next = g->p.dest;
    const char* why = jump_block(&g->p, next);
    if(why) {
        say(g, "%s", why);
        g->sfx |= SFX_DENY;
        return;
    }
    g->charge = 3;
    g->autodock = false;
    g->sfx |= SFX_ALERT;
}

static void jump_now(Game* g) {
    uint8_t next = NONE;
    if(g->p.dest != NONE) route(g->p.sys, g->p.dest, jump_range(&g->p), &next, 1);
    ship_store(g);
    if(!jump(&g->p, next)) return;
    arrive(g);
    g->sfx |= SFX_JUMP;
    g->want_save = true;
}

// ---------------------------------------------------------------- targets

int nearest_rock(const Game* g) {
    int best = -1;
    float bd = 1e12f;
    for(int i = 0; i < MAX_ROCK; i++) {
        if(g->rocks[i].r <= 0) continue;
        V3 d = sub(g->rocks[i].pos, g->pos);
        float q = dot(d, d) * (dot(d, g->b.f) > 0 ? 1 : 4); // one ahead beats one behind
        if(q < bd) bd = q, best = i;
    }
    return best;
}

bool target_info(const Game* g, V3* pos, V3* vel, float* radius) {
    *vel = v3(0, 0, 0);
    if(g->target == T_NPC) {
        const Npc* e = &g->npc[g->target_i];
        if(!e->kind) return false;
        *pos = e->pos, *vel = e->vel, *radius = npc_radius(e);
    } else if(g->target == T_ROCK) {
        const Rock* k = &g->rocks[g->target_i];
        if(k->r <= 0) return false;
        *pos = k->pos, *vel = k->vel, *radius = k->r;
    } else if(g->target == T_POD) {
        const Pod* k = &g->pods[g->target_i];
        if(k->life <= 0) return false;
        *pos = k->pos, *vel = k->vel, *radius = 5;
    } else if(len(g->pos) < 420) {
        *pos = v3(0, BAY_Y, 86), *radius = 18; // close in it is the bay that matters
    } else {
        *pos = v3(0, 10, 0), *radius = 110;
    }
    return true;
}

V3 lead_point(V3 from, V3 vel, V3 at, V3 at_vel, float speed) {
    V3 rel = sub(at, from), rv = sub(at_vel, vel), p = rel;
    for(int i = 0; i < 2; i++)
        p = mad(rel, rv, len(p) / speed);
    return add(from, p);
}

// The order is the station, then ships, then anything adrift, then the nearest rock.
static void next_target(Game* g) {
    int kind = g->target, i = kind == T_NPC || kind == T_POD ? g->target_i + 1 : 0;
    if(kind == T_STATION)
        kind = T_NPC, i = 0;
    else if(kind == T_ROCK)
        kind = T_STATION;
    if(kind == T_NPC) {
        while(i < MAX_NPC && !g->npc[i].kind)
            i++;
        if(i >= MAX_NPC) kind = T_POD, i = 0;
    }
    if(kind == T_POD) {
        while(i < MAX_POD && g->pods[i].life <= 0)
            i++;
        if(i >= MAX_POD) kind = T_ROCK;
    }
    if(kind == T_ROCK && (i = nearest_rock(g)) < 0) kind = T_STATION, i = 0;
    g->target = kind, g->target_i = i;
    g->sfx |= SFX_MENU;
}

// ---------------------------------------------------------------- shooting

Bolt* bolt_add(Game* g, V3 pos, V3 vel, int dmg, int owner) {
    for(int i = 0; i < MAX_BOLT; i++)
        if(g->bolts[i].life <= 0) {
            g->bolts[i] = (Bolt){
                pos, vel, 1.2f, dmg, owner, owner == AT_PILOT ? N_NONE : g->npc[owner].kind, 0};
            return &g->bolts[i];
        }
    return NULL;
}

// Does the way from a to b pass within r of c?
static bool seg_hits(V3 a, V3 b, V3 c, float r) {
    V3 d = sub(b, a), m = sub(c, a);
    float dd = dot(d, d), t = dd > 1e-6f ? clampf(dot(m, d) / dd, 0, 1) : 0;
    V3 q = sub(m, mul(d, t));
    return dot(q, q) < r * r;
}

static bool lined_up(const Game* g, V3* at, float slack) {
    V3 p, v;
    float r;
    if(g->target == T_STATION || g->target == T_POD || !target_info(g, &p, &v, &r)) return false;
    float d = len(sub(p, g->pos));
    if(d > 480) return false;
    *at = lead_point(g->pos, g->vel, p, v, BOLT_SPEED);
    V3 to = sub(*at, g->pos);
    float ahead = dot(to, g->b.f), off2 = dot(to, to) - ahead * ahead;
    float reach = ahead * slack + r * 0.5f;
    return ahead > 0 && off2 < reach * reach;
}

// Mark 1 fires its guns in turn. Marks 2 and 3 fire both at once, the third faster.
static void fire(Game* g) {
    if(g->gun_cd > 0 || g->power < 6) return;
    int mark = g->p.up[UP_LASER], dmg = laser_damage(&g->p);
    g->gun_cd = (g->gun_cd > -g->dt ? g->gun_cd : 0) +
                (mark == 3 ? 0.16f : 0.2f); // carried over, so the rate is
    g->power -= 5; // the same at any frame rate
    g->gun_side ^= 1;
    V3 at = mad(g->pos, g->b.f, 300), aimed;
    if((g->opt & OPT_ASSIST) && lined_up(g, &aimed, 0.09f)) at = aimed;
    for(int s = 0; s < 2; s++) {
        if(mark == 1 && s != g->gun_side) continue;
        V3 from = add(g->pos, add(mul(g->b.r, s ? 6 : -6), add(mul(g->b.u, -4), mul(g->b.f, 6))));
        bolt_add(
            g,
            from,
            mad(g->vel, norm(sub(at, from)), BOLT_SPEED),
            mark == 1 ? dmg :
            s         ? dmg - dmg / 2 :
                        dmg / 2,
            AT_PILOT);
    }
    g->sfx |= SFX_FIRE;
}

static void missile(Game* g) {
    const Npc* e = g->target == T_NPC ? &g->npc[g->target_i] : NULL;
    const char* why = !g->p.missiles ? "NO MISSILES LEFT" :
                      !e || !e->kind ? "MARK A SHIP FIRST" :
                                       NULL;
    if(!why) {
        V3 to = sub(e->pos, g->pos);
        float d = len(to);
        if(d > 600 || dot(to, g->b.f) < d * 0.85f) why = "NO LOCK";
    }
    if(why) {
        say(g, "%s", why), g->sfx |= SFX_DENY;
        return;
    }
    if(g->missile_cd > 0) return;
    Bolt* b = bolt_add(g, add(g->pos, mul(g->b.u, -5)), mad(g->vel, g->b.f, 60), 70, AT_PILOT);
    if(!b) return;
    b->homing = g->target_i + 1, b->life = 5;
    g->missile_cd = 1;
    g->p.missiles--;
    g->sfx |= SFX_MISSILE;
}

void hurt(Game* g, float dmg, V3 from, bool ram) {
    if(g->ui != UI_FLY) return;
    g->shield_wait = 4;
    g->hit_from = norm(sub(from, g->pos));
    float s = dmg < g->shield ? dmg : g->shield;
    g->shield -= s, dmg -= s;
    g->shake = ram ? 0.4f : 0.2f;
    if(s > 0) g->shield_t = 0.35f, g->sfx |= SFX_SHIELD;
    if(dmg <= 0) return;
    if(g->hull > 30 && g->hull - dmg <= 30) say(g, "HULL FAILING");
    g->hull -= dmg;
    g->hull_t = 0.4f;
    g->sfx |= SFX_HULL;
    if(g->hull > 0) return;
    g->hull = 0;
    g->ui = UI_LOST;
    g->held = 0, g->charge = 0;
    g->lost_t = 0;
    g->autodock = g->boost = false;
    blast(g, mad(g->pos, g->b.f, 30), 40);
    sparks(g, mad(g->pos, g->b.f, 25), g->vel, 16, 40, 1.6f);
    pilot_lost(&g->p); // settled now, so switching off changes nothing
    g->want_save = true;
    g->sfx |= SFX_LOST;
}

static void rock_hit(Game* g, int i, float dmg, V3 at) {
    Rock* k = &g->rocks[i];
    sparks(g, at, k->vel, 4, 26, 0.5f);
    g->sfx |= SFX_HIT;
    if((k->hp -= dmg) > 0) return;
    Rock old = *k;
    k->r = 0;
    g->sfx |= SFX_BOOM;
    blast(g, old.pos, old.r * 1.3f);
    sparks(g, old.pos, old.vel, 10, 34, 1.2f);
    int second = -1;
    if(old.r > 17) { // big ones come apart into two
        V3 way = norm(cross(rndv(g), g->b.f));
        for(int s = -1, n = 0; n < MAX_ROCK && s < 2; n++) {
            Rock* q = &g->rocks[n];
            if(q->r > 0) continue;
            *q = old;
            q->r = old.r * 0.58f, q->hp = q->r * 1.2f;
            q->pos = mad(old.pos, way, s * old.r * 0.6f);
            q->vel = mad(old.vel, way, s * 9.0f);
            q->axis = rndv(g), q->spin = 0.8f + rnd(g), q->kind = s > 0;
            second = n;
            s += 2;
        }
    } else { // and small ones give up their ore
        for(int n = old.rich ? 3 : 1; n > 0; n--)
            pod_add(g, old.pos, mad(old.vel, rndv(g), 7), rnd(g) < 0.12f ? ALLOYS : ORE);
        if(old.rich) say(g, "RICH SEAM");
    }
    if(g->target == T_ROCK && g->target_i == i) {
        if(second >= 0)
            g->target_i = second;
        else
            next_target(g), g->target = T_STATION;
        for(int n = 0; second < 0 && n < MAX_POD; n++) // straight on to what fell out
            if(g->pods[n].life > 0) g->target = T_POD, g->target_i = n;
    }
    int left = 0, want = rocks_wanted(g) / 2 + 1;
    for(int n = 0; n < MAX_ROCK; n++)
        left += g->rocks[n].r > 0;
    for(int n = 0; n < MAX_ROCK && left < want; n++)
        if(g->rocks[n].r <= 0) rock_place(g, &g->rocks[n], true), left++;
}

static void steer_missile(Game* g, Bolt* b) {
    const Npc* e = &g->npc[b->homing - 1];
    if(!e->kind) {
        b->life = 0;
        blast(g, b->pos, 10);
        return;
    }
    V3 at = lead_point(b->pos, v3(0, 0, 0), e->pos, e->vel, 210);
    V3 want = mul(norm(sub(at, b->pos)), 210);
    b->vel = add(b->vel, mul(sub(want, b->vel), 1 - expf(-3.2f * g->dt)));
    part_add(g, b->pos, mul(rndv(g), 4), 0.5f);
}

static void bolts_tick(Game* g) {
    for(int i = 0; i < MAX_BOLT; i++) {
        Bolt* b = &g->bolts[i];
        if(b->life <= 0) continue;
        b->life -= g->dt;
        if(b->homing) steer_missile(g, b);
        if(b->life <= 0) continue;
        V3 to = mad(b->pos, b->vel, g->dt), out;
        bool mine = b->owner == AT_PILOT;
        for(int k = 0; k < MAX_ROCK && b->life > 0; k++) {
            Rock* r = &g->rocks[k];
            if(r->r > 0 && seg_hits(b->pos, to, r->pos, r->r)) {
                b->life = 0;
                V3 at = mad(r->pos, norm(sub(b->pos, r->pos)), r->r);
                if(mine)
                    rock_hit(g, k, b->dmg, at);
                else
                    sparks(g, at, r->vel, 3, 20, 0.4f);
            }
        }
        // Raiders' shots hurt anyone but raiders. Wardens' go through the pilot unless the pilot is wanted.
        if(b->life > 0 && !mine && (b->side != N_WARDEN || g->wanted) && g->ui == UI_FLY &&
           seg_hits(sub(b->pos, mul(g->vel, -g->dt)), to, g->pos, 9)) {
            b->life = 0;
            hurt(g, b->dmg, b->pos, false);
        }
        for(int k = 0; k < MAX_NPC && b->life > 0; k++) {
            const Npc* e = &g->npc[k];
            if(!e->kind || k == b->owner) continue;
            bool outlaw = e->kind == N_RAIDER || e->kind == N_REAVER;
            if(!mine && outlaw == (b->side != N_WARDEN)) continue;
            float r = npc_radius(e);
            if(!seg_hits(b->pos, to, e->pos, r)) continue;
            b->life = 0;
            if(b->homing) blast(g, e->pos, 22);
            npc_hit(g, k, b->dmg, mad(e->pos, norm(sub(b->pos, e->pos)), r * 0.6f), b->owner);
        }
        if(b->life > 0 && station_depth(g->p.sys, to, 0, &out) > 0) {
            b->life = 0;
            sparks(g, b->pos, v3(0, 0, 0), 3, 20, 0.4f);
        }
        b->pos = to;
    }
}

// ---------------------------------------------------------------- the pilot

#define HELD(k) ((g->held >> (k)) & 1)

static void autopilot(Game* g) {
    V3 at = dock_point(g->pos, &g->autofinal), rel = sub(at, g->pos);
    float d = len(rel), turn = 1.2f * HULLS[g->p.ship].turn * g->dt;
    V3 way = mul(rel, 1 / (d + 0.01f));
    float x = dot(way, g->b.r), y = dot(way, g->b.u), z = dot(way, g->b.f),
          off = sqrtf(x * x + y * y);
    float step = z < 0 || off > turn ? turn : off;
    if(off < 0.001f) x = z < 0, off = 1;
    basis_turn(&g->b, x / off * step, y / off * step, 0);
    float aligned = clampf(dot(g->b.f, way), 0, 1);
    float speed = g->autofinal ? 38 : clampf(d * 0.6f, 24, HULLS[g->p.ship].speed);
    g->thr = clampf(speed * aligned * aligned * aligned / HULLS[g->p.ship].speed, 0, 1);
}

static void helm(Game* g) {
    float dt = g->dt;
    const Hull* h = &HULLS[g->p.ship];
    bool back = HELD(K_BACK), fly = g->ui == UI_FLY;
    float x = 0, y = 0;
    g->boost = false;
    if(fly && !back) {
        x = (float)(HELD(K_RIGHT) - HELD(K_LEFT));
        y = (float)(HELD(K_UP) - HELD(K_DOWN)) * (g->opt & OPT_INVERT ? 1 : -1);
    } else if(fly) {
        g->thr = clampf(g->thr + (float)(HELD(K_UP) - HELD(K_DOWN)) * dt * 0.8f, 0, 1);
        g->boost = HELD(K_UP) && g->thr >= 1 &&
                   g->power > 1; // past full throttle, on the lasers' power
        if(HELD(K_UP) || HELD(K_DOWN)) g->autodock = false;
    }
    if(x != 0 || y != 0) g->autodock = false;
    // The stick is all or nothing, so the rates build over a fifth of a second: a tap nudges, a hold turns.
    float ease = 1 - expf(-dt * 6);
    g->yaw += (x * 1.05f * h->turn - g->yaw) * ease;
    g->pitch += (y * 0.95f * h->turn - g->pitch) * ease;
    g->bank += (g->yaw * 0.5f - g->bank) * (1 - expf(-dt * 5));
    // roll level with the station again unless the pilot is looping
    float roll = 0, flat = 1 - g->b.f.y * g->b.f.y;
    if(y == 0 && flat > 0.02f)
        roll = clampf(atan2f(g->b.r.y, g->b.u.y) * 1.4f, -0.9f, 0.9f) * flat;
    basis_turn(&g->b, g->yaw * dt, g->pitch * dt, roll * dt);
    if(g->autodock) autopilot(g);

    V3 want = mul(g->b.f, (g->boost ? 1.7f : g->thr) * h->speed);
    g->vel = add(g->vel, mul(sub(want, g->vel), 1 - expf(-1.8f * dt)));
    g->pos = mad(g->pos, g->vel, dt);

    g->gun_cd -= dt, g->missile_cd -= dt;
    g->power = clampf(g->power + (g->boost ? -20 : 14) * dt, 0, POWER_MAX);
    if((g->shield_wait -= dt) <= 0) g->shield = clampf(g->shield + 8 * dt, 0, shield_max(&g->p));
    V3 at;
    bool trigger = HELD(K_OK) && !back;
    if(g->opt & OPT_AUTOFIRE) // never at the innocent
        trigger |= lined_up(g, &at, 0.05f) &&
                   (g->target != T_NPC || npc_hostile(g, &g->npc[g->target_i]));
    if(fly && trigger) fire(g);
}

static void bump(Game* g, V3 out, float deep, V3 other) {
    g->pos = mad(g->pos, out, deep);
    float in = -dot(sub(g->vel, other), out);
    if(in <= 0) return;
    g->vel = mad(g->vel, out, in * 1.5f);
    g->sfx |= SFX_BUMP;
    if(in > 12) hurt(g, (in - 8) * 0.5f, sub(g->pos, out), true);
}

// True once the ship is in the bay's mouth and may go in.
static bool bay(Game* g) {
    V3 p = g->pos;
    if(p.x < -13 || p.x > 13 || p.y < -19 || p.y > -1 || p.z < 70 || p.z > 98 || g->b.f.z > -0.3f)
        return false;
    if(g->wanted)
        say(g, "DOCKING REFUSED: WANTED");
    else if(-g->vel.z > DOCK_SPEED)
        say(g, "TOO FAST FOR THE BAY");
    else {
        ship_store(g);
        g->ui = UI_DOCKING;
        g->lost_t = 0, g->held = 0, g->charge = 0;
        g->sfx |= SFX_DOCK;
        return true;
    }
    return false;
}

static void collide(Game* g) {
    V3 out;
    if(bay(g)) return;
    float deep = station_depth(g->p.sys, g->pos, 9, &out);
    if(deep > 0) bump(g, out, deep, v3(0, 0, 0));
    for(int i = 0; i < MAX_ROCK; i++) {
        Rock* k = &g->rocks[i];
        if(k->r <= 0) continue;
        V3 rel = sub(g->pos, k->pos);
        float d = len(rel), room = k->r + 7;
        if(d >= room) continue;
        out = norm(rel);
        float in = -dot(sub(g->vel, k->vel), out);
        if(in > 0) k->vel = mad(k->vel, out, -in * 0.4f);
        bump(g, out, room - d, k->vel);
    }
    for(int i = 0; i < MAX_NPC; i++) {
        const Npc* e = &g->npc[i];
        if(!e->kind) continue;
        V3 rel = sub(g->pos, e->pos);
        float d = len(rel), room = npc_radius(e) + 4;
        if(d < room) bump(g, norm(rel), room - d, e->vel);
    }
}

void game_tick(Game* g) {
    float dt = g->dt;
    g->msg_t -= dt;
    if(g->ui >= UI_PAGES) {
        if(g->ui == UI_MAP || g->ui == UI_SHIPS) g->t += dt; // these two have something moving
        return;
    }
    g->t += dt;
    g->ring += dt * 0.12f;
    if(g->ring > 6.2831853f) g->ring -= 6.2831853f;
    if(g->ui == UI_TITLE) { // drift round the station
        float a = g->t * 0.16f + 0.5f;
        g->pos = v3(sinf(a) * 330, 62 + sinf(a * 1.7f) * 40, cosf(a) * 330);
        basis_face(&g->b, norm(sub(v3(0, 48, 0), g->pos)));
        g->vel = v3(0, 0, 0);
        return;
    }
    // A press whose release went missing must not hold a button down for ever: the firmware repeats a held
    // one every 150 ms or so.
    for(int k = 0; k < K_COUNT; k++)
        if(HELD(k) && (g->held_t[k] += dt) > 0.8f) g->held &= ~(1 << k);
    g->flash -= dt * 1.4f;

    if(g->ui == UI_LOST) {
        g->lost_t += dt;
        g->vel = mul(g->vel, expf(-dt));
        g->pos = mad(g->pos, g->vel, dt);
        basis_turn(&g->b, 0.25f * dt, 0.1f * dt, 0.5f * dt);
    } else if(g->ui == UI_DOCKING) {
        g->lost_t += dt;
        g->pos = add(g->pos, mul(sub(v3(0, BAY_Y, 88), g->pos), 1 - expf(-2.5f * dt)));
        if(g->lost_t > 0.9f) {
            dock(g);
            return;
        }
    } else {
        helm(g);
        collide(g);
    }
    if(g->charge > 0 && g->ui == UI_FLY && (g->charge -= dt) <= 0) {
        g->charge = 0;
        jump_now(g);
        return;
    }
    traffic_tick(g);
    for(int i = 0; i < MAX_ROCK; i++)
        if(g->rocks[i].r > 0) g->rocks[i].pos = mad(g->rocks[i].pos, g->rocks[i].vel, dt);
    bolts_tick(g);
    pods_tick(g);
    for(int i = 0; i < MAX_PART; i++)
        if(g->parts[i].life > 0)
            g->parts[i].pos = mad(g->parts[i].pos, g->parts[i].vel, dt), g->parts[i].life -= dt;
    for(int i = 0; i < MAX_BLAST; i++)
        if(g->blasts[i].size > 0 && (g->blasts[i].t += dt * 1.6f) >= 1) g->blasts[i].size = 0;
    g->shake -= dt, g->shield_t -= dt, g->hull_t -= dt;
    if(g->target == T_NPC && !g->npc[g->target_i].kind) g->target = T_STATION;
    if(g->target == T_POD && g->pods[g->target_i].life <= 0) g->target = T_STATION;
}

// ---------------------------------------------------------------- buttons

void game_key(Game* g, int key, int type) {
    if(key < 0 || key >= K_COUNT) return;
    uint8_t bit = 1 << key;
    if(type == KT_RELEASE)
        g->held &= ~bit;
    else if(type == KT_PRESS)
        g->held |= bit;
    g->held_t[key] = 0;

    if(g->ui == UI_FLY) {
        // Back is a second set of buttons while it is held, and the pause menu if nothing else was pressed.
        if(key == K_BACK) {
            if(type == KT_PRESS) g->chord = false;
            if(type == KT_SHORT && !g->chord) {
                screen_open(g, UI_PAUSE);
                g->sfx |= SFX_MENU;
            }
        } else if(type == KT_PRESS && HELD(K_BACK)) {
            g->chord = true;
            if(key == K_OK) next_target(g);
            if(key == K_RIGHT) missile(g);
            if(key == K_LEFT) jump_start(g);
        }
        return;
    }
    g->chord = true; // letting go of a Back that closed a page must not open the menu
    if(g->ui == UI_LOST) {
        if(type == KT_PRESS && key == K_OK && g->lost_t > 1.2f) dock(g);
        return;
    }
    if(g->ui == UI_DOCKING) return;
    screen_key(g, key, type);
    g->held = 0; // nothing pressed on a page carries over into flight
}
