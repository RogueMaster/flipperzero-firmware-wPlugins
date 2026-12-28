// Duskwick for Flipper Zero: the simulation. Pure C, no Furi.
#include "gi.h"

// ---------------------------------------------------------------- tables

const char* const WPN_NAME[4] = {"Stick", "Iron sword", "Steel sword", "Lantern blade"};
const uint8_t WPN_ATK[4] = {0, 2, 5, 9};
const char* const ARM_NAME[4] = {"Tunic", "Leather", "Chain mail", "Warden plate"};
const uint8_t ARM_DEF[4] = {0, 1, 3, 6};
const char* const LAMP_NAME[3] = {"Candle lamp", "Oil lamp", "Storm lantern"};
const uint8_t LAMP_R[3] = {22, 28, 36};
const char* const LOOT_NAME[L_COUNT] = {
    "Slime gel",
    "Wolf pelt",
    "Boar tusk",
    "Shade ember",
    "Old bone",
    "Silk",
    "Venom",
    "Frost horn"};
const char* const MAT_NAME[M_COUNT] = {"Timber", "Stone", "Iron", "Herb"};
const char* const FISH_NAME[F_COUNT] =
    {"Minnow", "Perch", "Pike", "Icefin", "Mud eel", "Sunscale", "Lanternfish"};
const char* const PET_NAME[PET_COUNT] = {"None", "Fox", "Hare", "Frog", "Lizard", "Owl"};
const char* const RELIC_NAME[N_DOOR] =
    {"Warden's bell", "Silk boots", "Slime heart", "Rime edge", "Sun crown", "Lost Flame"};
const char* const DUN_NAME[N_DOOR] =
    {"The Old Barrow", "The Nest", "The Sump", "The Rime", "The Sand Tomb", "The Hollow Deep"};
const char* const MON_NAME[E_COUNT] = {
    "",
    "slime",
    "wolf",
    "boar",
    "shade",
    "villager",
    "animal",
    "bat",
    "skeleton",
    "spider",
    "toad",
    "scorpion",
    "yeti",
    "wisp",
    "Bone Warden",
    "Brood Queen",
    "Mother of Slimes",
    "Frostmaw",
    "Sand King",
    "Lantern Eater"};

typedef struct {
    uint8_t hp, atk, def, mv, xp, cmin, cmax, aggro, wind, loot, lootp;
} MonDef;
static const MonDef MON[E_COUNT] = {
    {0},
    {6, 2, 0, 7, 3, 1, 3, 4, 12, L_GEL, 50}, // slime: slow hop, long wind-up
    {10, 3, 1, 3, 6, 2, 5, 7, 7, L_PELT, 40}, // wolf: fast, hunts in pairs
    {16, 4, 2, 5, 8, 3, 6, 5, 9, L_TUSK, 40}, // boar: charges in a straight line
    {14, 5, 1, 4, 12, 4, 9, 9, 8, L_EMBER, 50}, // shade: night only, drifts through trees
    {1, 0, 0, 8, 0, 0, 0, 0, 0, 0, 0}, // villager
    {1, 0, 0, 7, 0, 0, 0, 0, 0, 0, 0}, // animal
    {6, 2, 0, 3, 4, 1, 3, 8, 5, L_BONE, 10}, // bat: quick and erratic
    {14, 4, 1, 5, 8, 2, 6, 7, 9, L_BONE, 55}, // skeleton
    {12, 3, 0, 3, 8, 1, 5, 7, 8, L_SILK, 50}, // spider: its bite slows you
    {14, 3, 1, 5, 7, 2, 5, 6, 10, L_GEL, 40}, // toad: leaps two tiles
    {16, 4, 3, 5, 11, 3, 8, 6, 9, L_VENOM, 50}, // scorpion: poison
    {26, 6, 2, 6, 16, 4, 10, 6, 13, L_HORN, 50}, // yeti: slow, hits like a wall
    {9, 3, 0, 4, 9, 2, 6, 8, 12, L_EMBER, 25}, // wisp: keeps away and spits cold fire
    {60, 6, 1, 6, 60, 30, 40, 0, 0, L_BONE, 0},
    {72, 6, 1, 5, 70, 40, 50, 0, 0, L_SILK, 0},
    {92, 6, 2, 6, 80, 50, 60, 0, 0, L_GEL, 0},
    {100, 7, 3, 5, 90, 60, 70, 0, 0, L_HORN, 0},
    {112, 8, 3, 5, 100, 70, 80, 0, 0, L_VENOM, 0},
    {130, 8, 2, 5, 120, 80, 99, 0, 0, L_EMBER, 0},
};
static const uint8_t DUN_LVL[N_DOOR] = {2, 4, 6, 8, 10, 13};
static const uint8_t DUN_MOB[N_DOOR][3] = {
    {E_SKEL, E_BAT, E_SKEL},
    {E_SPIDER, E_BAT, E_SPIDER},
    {E_TOAD, E_SLIME, E_WISP},
    {E_WISP, E_YETI, E_BAT},
    {E_SCORP, E_SKEL, E_SCORP},
    {E_SHADE, E_SKEL, E_WISP},
};
static const uint8_t MINION[N_DOOR] = {E_SKEL, E_SPIDER, E_SLIME, E_WISP, E_SCORP, E_SHADE};
static const uint8_t BOSS_ATK[N_DOOR][3] = {
    {A_SLAM, A_SUMMON, A_SLAM},
    {A_CHARGE, A_VOLLEY, A_SUMMON},
    {A_LEAP, A_SUMMON, A_LEAP},
    {A_CHARGE, A_SLAM, A_VOLLEY},
    {A_VOLLEY, A_CHARGE, A_LEAP},
    {A_BLINK, A_VOLLEY, A_SLAM},
};

// Names and dialogue from the web game's lore.js, so the same folk live here.
static const char* const GIVEN[] = {"Mei",   "Oren",    "Tamsin", "Hollis",   "Wren",   "Isolde",
                                    "Bram",  "Juniper", "Kit",    "Ottilie",  "Rowan",  "Sable",
                                    "Edda",  "Fen",     "Lio",    "Marigold", "Corin",  "Ada",
                                    "Teo",   "Nell",    "Pip",    "Yara",     "Ansel",  "Hana",
                                    "Agnes", "Alder",   "Bryony", "Clem",     "Elowen", "Emrys",
                                    "Greer", "Hester",  "Ivo",    "Kestrel",  "Linnet", "Merrin",
                                    "Orla",  "Posy",    "Senna",  "Tobin",    "Verity", "Wynn",
                                    "Briar", "Esme",    "Lark",   "Thea"};
static const char* const TRADE[] = {
    "the baker",
    "the tea master",
    "the weaver",
    "the potter",
    "the miller",
    "the herbalist",
    "the lamplighter",
    "the farmer",
    "the carpenter",
    "the fishmonger",
    "the beekeeper",
    "the cobbler"};
static const char* const HELLO[] = {
    "Welcome to {v}.",
    "Oh, hello there.",
    "Afternoon, traveller.",
    "Good to see a new face in {v}.",
    "Mind the puddles."};
static const char* const VILLAGER[] = {
    "The lanterns round the square keep the shades away after dark. Stay near the light.",
    "Slimes get into the cabbages if you let them. Squash a few on your way past, would you?",
    "They say {v} was built around the well. It has never once run dry.",
    "Wolves hunt in packs in the deep woods. One is a nuisance; three is a problem.",
    "Boars charge when they spot you from a distance. Step aside at the last moment.",
    "If you hear thunder, count until the flash. Storms move fast across these hills.",
    "Walk far enough and you will find another village. There is always another village.",
    "Nobody remembers who lit the first lantern. We just keep them burning.",
    "Rest by the well if you are hurt. Nothing hostile sets foot inside {v}.",
    "The notice board by the well always has work for a steady hand."};
static const char* const NIGHT[] = {
    "Late to be out walking. The shades drift in from the fields after dusk.",
    "Mind the dark past the fences. Things move out there at night."};
static const char* const RAINL[] = {
    "Rain again. Good for the hydrangeas, bad for my knees.",
    "Listen to it on the roof tiles. Best sound there is."};
// what the land is like, by region
static const char* const LOCAL[R_COUNT][2] = {
    {"There is a barrow out past the fields. The old folk say something in it still walks.",
     "Follow the roads and you cannot go far wrong. Leave them and you might find something."},
    {"The trees here are older than the lanterns. Mind the silk between them.",
     "There is a door in the roots of the old forest. We do not knock."},
    {"Keep to the road. The bog takes your boots first and then the rest of you.",
     "Those lights over the pools are not lanterns. Do not follow them."},
    {"We cut holes in the ice to fish. Icefin, mostly. Good with herbs.",
     "The cold ones on the high snow are slow. Be grateful for it."},
    {"Water is worth more than coin out here. Watch the sand for tails.",
     "The kings of this place are still under it. One of them is still a king."}};
// and what they say when the story is over, two for each ending
static const char* const ENDL[] = {
    "Look at it, up there. I had forgotten the night could be warm.",
    "My children sleep with the shutters open now. All of them. Every night.",
    "I walked to the coast after dark. After dark! And all the way there were lights.",
    "They leave the road alone now. You can hear them, far off, but they keep away.",
    "You are bright to look at. Forgive me if I stand back a little.",
    "The nights are as long as ever. But you know that. You could have changed it."};

// ---------------------------------------------------------------- helpers

uint32_t rnd(Game* g) {
    g->rng ^= g->rng << 13;
    g->rng ^= g->rng >> 17;
    g->rng ^= g->rng << 5;
    return g->rng;
}
int rndi(Game* g, int n) {
    return n > 0 ? (int)(rnd(g) % (uint32_t)n) : 0;
}

const int8_t FDX[4] = {0, 0, -1, 1}, FDY[4] = {1, -1, 0, 0};
int key_face(uint8_t key) {
    switch(key) {
    case K_UP:
        return F_UP;
    case K_DOWN:
        return F_DOWN;
    case K_LEFT:
        return F_LEFT;
    case K_RIGHT:
        return F_RIGHT;
    }
    return -1;
}
int face_to(int dx, int dy) {
    int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    if(ax >= ay) return dx < 0 ? F_LEFT : F_RIGHT;
    return dy < 0 ? F_UP : F_DOWN;
}
void toast(Game* g, const char* s) {
    snprintf(g->toast, sizeof(g->toast), "%s", s);
    g->toast_t = 45;
}

void ent_px(const Ent* e, int* x, int* y) {
    int off = e->mvlen ? e->mv * TILE / e->mvlen : 0;
    *x = e->x * TILE - e->dx * off;
    *y = e->y * TILE - e->dy * off;
}
void game_hero_px(const Game* g, int* x, int* y) {
    ent_px(&g->pl, x, y);
}

void part(Game* g, uint8_t kind, int wx, int wy, int vx, int vy, uint8_t life, int16_t val) {
    Part* best = &g->parts[0];
    for(int i = 0; i < MAX_PART; i++) {
        if(g->parts[i].kind == P_NONE) {
            best = &g->parts[i];
            break;
        }
        if(g->parts[i].life < best->life) best = &g->parts[i];
    }
    *best = (Part){
        .kind = kind, .life = life, .x = wx * 4, .y = wy * 4, .vx = vx, .vy = vy, .val = val};
}

bool ent_big(const Ent* e) {
    return e->type >= E_BOSS;
}
bool ent_foe(const Ent* e) {
    return e && e->type && e->type != E_VILLAGER && e->type != E_CRITTER && e->state != S_FADE;
}
Ent* ent_at(Game* g, int x, int y) {
    for(int i = 0; i < MAX_ENT; i++) {
        Ent* e = &g->ents[i];
        if(!e->type) continue;
        int dx = x - e->x, dy = y - e->y;
        if((dx == 0 && dy == 0) || (ent_big(e) && dx >= 0 && dy >= 0 && dx <= 1 && dy <= 1))
            return e;
    }
    return NULL;
}
// How far a creature is from the hero, in tiles; for a boss, from the nearest of its four.
int ent_dist(const Game* g, const Ent* e, int* dx, int* dy) {
    int big = ent_big(e), x = g->pl.x - e->x, y = g->pl.y - e->y;
    *dx = x > big ? x - big : x < 0 ? x : 0;
    *dy = y > big ? y - big : y < 0 ? y : 0;
    return iabs(*dx) + iabs(*dy);
}
bool occupied(Game* g, int x, int y) {
    return (g->pl.x == x && g->pl.y == y) || ent_at(g, x, y);
}
static Ent* ent_free(Game* g) {
    for(int i = 0; i < MAX_ENT; i++)
        if(!g->ents[i].type) return &g->ents[i];
    return NULL;
}

static bool has(const Game* g, int relic) {
    return g->relics >> relic & 1;
}
int game_atk(const Game* g) {
    return 2 + g->lvl + WPN_ATK[g->wpn] + g->hone + (has(g, RL_CROWN) ? 3 : 0) +
           ((g->flags & FL_KEPT) ? 4 : 0);
}
int game_def(const Game* g) {
    return (g->lvl - 1) / 2 + ARM_DEF[g->arm] + g->lined + (has(g, RL_BELL) ? 2 : 0);
}
int game_lamp(const Game* g) {
    return LAMP_R[g->lamp] + (has(g, RL_FLAME) ? 14 : 0) + ((g->flags & FL_KEPT) ? 10 : 0);
}

uint8_t game_tile(const Game* g, int x, int y) {
    return g->dun ? dun_tile(x, y) : world_tile(g->seed, x, y);
}
bool blocked(const Game* g, int x, int y) {
    return tile_blocks(game_tile(g, x, y));
}
bool tile_spent(const Game* g, int x, int y) {
    if(!g->dun)
        for(int i = 0; i < MAX_SPENT; i++)
            if(g->spent[i].t && g->spent[i].x == x && g->spent[i].y == y) return true;
    return false;
}
bool spike_up(const Game* g, int x, int y) {
    (void)y;
    return (g->tick / 4 + (x & 1) * 5) % 15 < 5;
}
int game_xp_need(const Game* g) {
    return 8 + g->lvl * g->lvl * 6;
}

uint8_t game_darkness(const Game* g) {
    if(g->dun) return 16;
    if(g->bolt && (g->opt & OPT_FLASH)) return 0;
    int c = (int)((uint32_t)g->clock * 100 / DAY_LEN), d;
    if(c < 55)
        d = 0;
    else if(c < 65)
        d = (c - 55) * 16 / 10;
    else if(c < 90)
        d = 16;
    else
        d = (100 - c) * 16 / 10;
    return (uint8_t)((g->flags & FL_LIT) ? d / 2 : d); // under the Sun Lantern night is only dusk
}
bool game_is_night(const Game* g) {
    int c = (int)((uint32_t)g->clock * 100 / DAY_LEN);
    return c >= 60 && c < 95;
}

static void mark_explored(Game* g) {
    if(g->dun) return;
    for(int y = g->pl.y - 5; y <= g->pl.y + 5; y += 4)
        for(int x = g->pl.x - 9; x <= g->pl.x + 9; x += 4) {
            if(x < 0 || y < 0 || x >= WORLD || y >= WORLD) continue;
            int i = (y / 8) * 32 + x / 8;
            g->explored[i >> 3] |= 1 << (i & 7);
        }
}

// ---------------------------------------------------------------- game

void game_new(Game* g, uint32_t seed) {
    memset(g, 0, sizeof(*g));
    g->seed = seed ? seed : 1;
    g->rng = g->seed * 2654435761u | 1;
    g->lvl = 1;
    g->pl.maxhp = g->pl.hp = 20;
    g->pl.x = g->home_x = WORLD / 2;
    g->pl.y = g->home_y = WORLD / 2 + 2;
    g->pl.face = F_DOWN;
    g->bread = 2;
    g->coins = 10;
    g->clock = DAY_LEN * 8 / 100;
    g->rain_t = FPS * 50;
    g->ui = UI_TITLE;
    g->vil_id = -1;
    g->queued = -1;
    g->dlg_pages = 1;
    g->dlg_ret = UI_PLAY;
    g->opt = OPT_DEFAULT;
    g->boss = -1;
    mark_explored(g);
}

void level_check(Game* g) {
    while(g->xp >= game_xp_need(g) && g->lvl < 30) {
        g->xp -= game_xp_need(g);
        g->lvl++;
        g->pl.maxhp += 5;
        g->pl.hp = g->pl.maxhp;
        toast(g, "LEVEL UP!");
        g->sfx |= SFX_LEVEL;
    }
}

// What a village's board asks for: a hunt (E_*), something gathered (Q_GATHER + M_*, or Q_FISH), or the
// lair of its region cleared (Q_DELVE + door).
void quest_offer(
    const Game* g,
    int vil,
    uint8_t* type,
    uint8_t* need,
    uint16_t* coins,
    uint16_t* xp) {
    static const uint8_t PREY[R_COUNT][4] = {
        {E_SLIME, E_WOLF, E_BOAR, E_SHADE},
        {E_WOLF, E_SPIDER, E_SPIDER, E_SHADE},
        {E_TOAD, E_SLIME, E_WISP, E_SHADE},
        {E_WOLF, E_WISP, E_YETI, E_SHADE},
        {E_SCORP, E_BOAR, E_SCORP, E_SHADE},
    };
    uint32_t h = lf_hash(g->seed, vil, g->q_count, 31);
    int reg = region_at(g->seed, g->pl.x, g->pl.y), kind = h % 10;
    if(kind == 9 && g->lvl >= DUN_LVL[reg]) {
        *type = Q_DELVE + reg, *need = 1;
        *coins = 40 + 12 * DUN_LVL[reg], *xp = 30 + 10 * DUN_LVL[reg];
    } else if(kind >= 6) {
        int m = (h >> 8) % (g->rod ? 5 : 4);
        *type = m == 4 ? Q_FISH : Q_GATHER + m;
        *need = m == M_IRON ? 2 : 3 + (h >> 12) % 3;
        *coins = *need * (4 + 2 * g->lvl), *xp = *need * (2 + 2 * g->lvl);
    } else {
        *type = PREY[reg][h % (g->lvl >= 3 ? 4 : 3)];
        *need = 3 + (h >> 8) % 4;
        *coins = *need * (3 + 2 * g->lvl) + (*type == E_SHADE ? 10 : 0);
        *xp = *need * (2 + 2 * g->lvl);
    }
}

int quest_have(const Game* g) {
    if(g->q_type >= Q_GATHER && g->q_type < Q_FISH) {
        int n = g->mat[g->q_type - Q_GATHER];
        return n < g->q_need ? n : g->q_need;
    }
    if(g->q_type == Q_FISH) {
        int n = fish_total(g);
        return n < g->q_need ? n : g->q_need;
    }
    return g->q_have;
}

int fish_total(const Game* g) {
    int n = 0;
    for(int i = 0; i < F_COUNT; i++)
        n += g->fish[i];
    return n;
}
void fish_use(Game* g, int n) { // the commonest go first
    for(int i = 0; i < F_COUNT && n; i++)
        while(n && g->fish[i])
            g->fish[i]--, n--;
}

static void quest_step(Game* g, int type) {
    if(!g->q_active || g->q_type != type || g->q_have >= g->q_need) return;
    if(++g->q_have == g->q_need) {
        toast(g, "QUEST DONE!");
        g->sfx |= SFX_QUEST;
    }
}

static void add_mat(Game* g, int m, int n) {
    g->mat[m] = g->mat[m] + n > 99 ? 99 : g->mat[m] + n;
}

static void boss_down(Game* g, Ent* e);

static void kill(Game* g, Ent* e) {
    const MonDef* d = &MON[e->type];
    int ex, ey, type = e->type;
    ent_px(e, &ex, &ey);
    int coins = (d->cmin + rndi(g, d->cmax - d->cmin + 1)) * (2 + e->lvl) / 3;
    if(g->pet == PET_FOX) coins += (coins + 3) / 4;
    g->coins = g->coins + coins > 60000 ? 60000 : g->coins + coins;
    g->xp += d->xp * e->lvl;
    if(rndi(g, 100) < d->lootp && g->loot[d->loot] < 99) g->loot[d->loot]++;
    if(type == E_SLIME && rndi(g, 100) < 12 && g->bread < 9) g->bread++; // found in the cabbages
    g->kills[type]++;
    quest_step(g, type);
    part(g, P_POOF, ex + 4, ey + 4, 0, 0, 10, 0);
    part(g, P_COIN, ex + 2, ey - 2, 0, -2, 22, coins);
    if(ent_big(e))
        boss_down(g, e);
    else
        e->type = E_NONE;
    g->sfx |= SFX_KILL | SFX_COIN;
    level_check(g);
}

// Can a creature stand at (x, y)? Bosses need all four tiles, and never leave their own room.
bool mon_can_walk(Game* g, Ent* e, int x, int y) {
    int big = ent_big(e);
    for(int k = 0; k < (big ? 4 : 1); k++) {
        int tx = x + (k & 1), ty = y + (k >> 1);
        if(g->pl.x == tx && g->pl.y == ty) return false;
        Ent* o = ent_at(g, tx, ty);
        if(o && o != e) return false;
        uint8_t t;
        if(g->dun) {
            t = dun_tile(tx, ty);
            if(big && dun_room_at(tx, ty) != dun_boss) return false;
        } else {
            if(tx < 1 || ty < 1 || tx >= WORLD - 1 || ty >= WORLD - 1) return false;
            // nothing hostile sets foot inside a village, nor do wild animals
            if(village_at(g->seed, tx, ty, NULL)) return false;
            t = world_tile(g->seed, tx, ty);
            if(e->type == E_SHADE && (t == T_TREE || t == T_PINE || t == T_SPINE || t == T_DEAD ||
                                      t == T_BUSH || t == T_ROCK || t == T_CACTUS))
                t = T_GRASS;
        }
        if(tile_blocks(t)) return false;
    }
    return true;
}

void ent_step(Ent* e, int dx, int dy, int frames) {
    e->x += dx, e->y += dy;
    e->dx = dx, e->dy = dy;
    e->mv = e->mvlen = frames;
    e->anim++;
}

static void hit_mon(Game* g, Ent* e) {
    const MonDef* d = &MON[e->type];
    int def = d->def + (e->lvl - 1) / 3, atk = game_atk(g);
    int dmg = atk - def + rndi(g, atk / 3 + 1);
    bool crit = rndi(g, 8) == 0;
    if(crit) dmg *= 2;
    if(e->state == S_STUN) dmg += dmg / 2; // a dazed boar is an easy target
    if(dmg < 1) dmg = 1;
    e->hp -= dmg;
    e->flash = 4;
    int ex, ey;
    ent_px(e, &ex, &ey);
    part(g, crit ? P_CRIT : P_NUM, ex + 2, ey - 2, 0, -3, 18, dmg);
    part(g, P_SPARK, ex + 2, ey + 2, 0, 0, 4, 0);
    g->hitstop = crit ? 4 : 2;
    g->shake = crit ? 4 : 2;
    g->sfx |= crit ? SFX_CRIT : SFX_HIT;
    if(e->hp <= 0) {
        kill(g, e);
        return;
    }
    if(ent_big(e)) { // too heavy to stagger; the Rime edge can still hold one a moment
        if(crit && has(g, RL_RIME) && e->state == S_IDLE) e->state = S_STUN, e->timer = 14;
        return;
    }
    if(crit && has(g, RL_RIME)) {
        e->state = S_STUN, e->timer = 40;
        return;
    }
    if(e->state == S_WIND) e->state = S_IDLE, e->timer = 8; // staggered out of the attack
    if(e->state != S_CHARGE) {
        int dx = FDX[g->pl.face], dy = FDY[g->pl.face];
        if(mon_can_walk(g, e, e->x + dx, e->y + dy)) {
            uint8_t f = e->face;
            ent_step(e, dx, dy, 3);
            e->face = f;
        }
    }
}

static void die(Game* g) {
    int lost = g->coins / 5;
    g->coins -= lost;
    g->ui = UI_DEAD;
    g->idle = false;
    snprintf(g->dlg_text, sizeof(g->dlg_text), "LOST %d COINS", lost);
    g->fish_st = 0;
    g->sfx |= SFX_DIE;
}

static void hurt_hero(Game* g, int atk, int dx, int dy) {
    if(g->inv || g->in_village || g->ui != UI_PLAY) return;
    int dmg = atk - game_def(g) + rndi(g, 2);
    if(dmg < 1) dmg = 1;
    g->pl.hp -= dmg;
    g->calm = 0;
    g->fish_st = 0;
    g->inv = 16;
    g->shake = 4;
    g->sfx |= SFX_HURT;
    int hx, hy;
    game_hero_px(g, &hx, &hy);
    part(g, P_NUM, hx + 2, hy - 2, 0, -3, 18, -dmg);
    if(g->pl.mv == 0 && (dx || dy)) { // knocked back
        int nx = g->pl.x + dx, ny = g->pl.y + dy;
        if(!blocked(g, nx, ny) && !occupied(g, nx, ny)) {
            uint8_t f = g->pl.face;
            ent_step(&g->pl, dx, dy, 3);
            g->pl.face = f;
        }
    }
    if(g->pl.hp <= 0) {
        g->pl.hp = 0;
        die(g);
    }
}

static void clear_field(Game* g) {
    for(int i = 0; i < MAX_ENT; i++)
        g->ents[i].type = E_NONE;
    memset(g->shots, 0, sizeof(g->shots));
    memset(g->foot, 0, sizeof(g->foot));
    memset(g->parts, 0, sizeof(g->parts));
    g->tele.t = 0;
    g->boss = -1;
    g->fish_st = 0;
}

// Puts the hero somewhere else entirely, the pet at their heels.
static void place(Game* g, int x, int y, int face) {
    g->pl.x = x, g->pl.y = y, g->pl.mv = 0, g->pl.face = face;
    g->pt.x = x, g->pt.y = y, g->pt.mv = 0, g->pt.face = face;
    g->queued = -1;
    g->path_n = g->path_i = 0, g->goal = G_NONE;
}

void go_home(Game* g) {
    bool in = g->dun;
    clear_field(g);
    g->dun = 0;
    place(g, g->home_x, g->home_y, F_DOWN);
    if(in) g->region = region_at(g->seed, g->pl.x, g->pl.y);
    g->idle_x = g->pl.x, g->idle_y = g->pl.y;
}

void wake(Game* g) {
    g->pl.hp = g->pl.maxhp;
    go_home(g);
    g->inv = 40, g->pois = g->slow = 0;
    g->ui = UI_PLAY;
    g->want_save = true;
}

// ---------------------------------------------------------------- dungeons

int dun_level(const Game* g, int d) { // the lairs keep up with a hero who comes back
    int l = DUN_LVL[d], top = g->lvl > 1 ? g->lvl - 1 : 1;
    return top > l + 8 ? l + 8 : top > l ? top : l;
}

static Ent* spawn(Game* g, int type, int lvl, int x, int y) {
    Ent* e = ent_free(g);
    if(!e) return NULL;
    *e = (Ent){.type = type, .lvl = lvl, .x = x, .y = y, .face = rndi(g, 4), .timer = 10};
    e->maxhp = e->hp = MON[type].hp * (100 + 35 * (lvl - 1)) / 100;
    return e;
}

static void enter(Game* g, int d) {
    if(d == DEEP && g->stage[TL_MAREN] < 4 && !has(g, RL_FLAME)) {
        toast(g, "SEALED WITH LIGHT");
        g->sfx |= SFX_DENY;
        return;
    }
    g->want_save = true;
    g->out_x = g->pl.x, g->out_y = g->pl.y;
    clear_field(g);
    g->dun = d + 1, g->dkey = 0, g->rooms = g->seen = 1, g->chests = 0;
    dun_build(g->seed, d);
    const Room* r = &dun_room[0];
    place(g, r->x0 + r->w - 1, r->y0, F_DOWN);
    snprintf(g->banner, sizeof(g->banner), "%s", DUN_NAME[d]);
    g->banner_t = 60;
    g->sfx |= SFX_THUNDER;
}

static void leave(Game* g) {
    clear_field(g);
    g->dun = 0;
    place(g, g->out_x, g->out_y, F_DOWN);
    g->idle_x = g->pl.x, g->idle_y = g->pl.y;
    g->inv = 20;
    g->want_save = true;
}

static void open_chest(Game* g, int x, int y) {
    int d = g->dun - 1, l = dun_level(g, d);
    dun_set(x, y, D_OPEN);
    // the key is in the first or the second chest opened, never later
    if(g->chests++ == (int)(lf_hash(g->seed, d, g->play_ticks / DAY_LEN, 201) & 1)) {
        g->dkey = 1;
        toast(g, "THE GATE KEY!");
        g->sfx |= SFX_QUEST;
        return;
    }
    int coins = l * (5 + rndi(g, 6)) + 8, r = rndi(g, 4);
    g->coins += coins;
    char b[48];
    if(r == 0 && g->tonic < 9)
        g->tonic++, snprintf(b, sizeof(b), "%d COINS, A TONIC", coins);
    else if(r == 1 && g->stone < 9)
        g->stone++, snprintf(b, sizeof(b), "A HOMESTONE, %d COINS", coins);
    else
        add_mat(g, M_IRON, 2), snprintf(b, sizeof(b), "%d COINS, 2 IRON", coins);
    toast(g, b);
    g->sfx |= SFX_COIN;
}

// Walking into something, or pressing OK at it: doors, stairs, chests, the gate.
static bool use(Game* g, int x, int y) {
    switch(game_tile(g, x, y)) {
    case T_DOOR:
        for(int d = 0; d < N_DOOR; d++) {
            Door o = world_door(g->seed, d);
            if(o.ok && o.x == x && o.y == y) enter(g, d);
        }
        return true;
    case D_STAIRS:
        leave(g);
        return true;
    case D_CHEST:
        open_chest(g, x, y);
        return true;
    case D_GATE:
        if(g->dkey) {
            dun_set(x, y, D_FLOOR);
            g->dkey = 0;
            toast(g, "THE GATE SWINGS OPEN");
            g->sfx |= SFX_BUY;
        } else {
            if(!g->toast_t) toast(g, "LOCKED: FIND THE KEY"), g->sfx |= SFX_DENY;
        }
        return true;
    }
    return false;
}

// Rooms are stocked as the hero comes near, in the dark beyond the lamp, and once only.
static void dun_update(Game* g) {
    int at = dun_room_at(g->pl.x, g->pl.y), d = g->dun - 1;
    if(at >= 0) g->seen |= 1 << at;
    for(int i = 1; i < dun_n; i++) {
        const Room* r = &dun_room[i];
        if(g->rooms >> i & 1) continue;
        if(g->pl.x < r->x0 - 7 || g->pl.y < r->y0 - 7 || g->pl.x > r->x0 + r->w + 6 ||
           g->pl.y > r->y0 + r->h + 6)
            continue;
        int room = 0, lvl = dun_level(g, d);
        for(int k = 0; k < MAX_ENT; k++)
            room += !g->ents[k].type;
        if(room < 5) return; // full: wait until some of the others are dealt with
        g->rooms |= 1 << i;
        if(i == dun_boss) {
            Ent* e = spawn(g, E_BOSS + d, lvl, r->x0 + r->w / 2 - 1, r->y0 + 2);
            if(e) e->timer = 30, g->boss = e - g->ents;
            continue;
        }
        int n = 2 + rndi(g, 2) + (r->w * r->h > 45);
        for(int k = 0; k < n * 6 && n; k++) {
            int x = r->x0 + rndi(g, r->w), y = r->y0 + rndi(g, r->h);
            if(blocked(g, x, y) || occupied(g, x, y)) continue;
            if(iabs(x - g->pl.x) + iabs(y - g->pl.y) < 4) continue;
            int l = lvl - rndi(g, 2);
            spawn(g, DUN_MOB[d][rndi(g, 3)], l < 1 ? 1 : l, x, y);
            n--;
        }
    }
    if(dun_tile(g->pl.x, g->pl.y) == D_SPIKE && !g->pl.mv && spike_up(g, g->pl.x, g->pl.y))
        hurt_hero(g, 3 + dun_level(g, d) + game_def(g) / 2, 0, 0);
}

// ---------------------------------------------------------------- shots and bosses

static void shoot(Game* g, int x, int y, int vx, int vy, int kind, int atk) {
    for(int i = 0; i < MAX_SHOT; i++)
        if(!g->shots[i].life) {
            g->shots[i] = (Shot){40, atk > 255 ? 255 : atk, kind, x, y, vx, vy};
            return;
        }
}

static void shots_update(Game* g) {
    int hx, hy;
    game_hero_px(g, &hx, &hy);
    for(int i = 0; i < MAX_SHOT; i++) {
        Shot* s = &g->shots[i];
        if(!s->life) continue;
        s->life--;
        s->x += s->vx, s->y += s->vy;
        if(blocked(g, s->x >> 3, s->y >> 3) &&
           !(!g->dun && game_tile(g, s->x >> 3, s->y >> 3) == T_WATER)) {
            part(g, P_SPARK, s->x - 2, s->y - 2, 0, 0, 4, 0);
            s->life = 0;
        } else if(iabs(s->x - hx - 4) < 5 && iabs(s->y - hy - 3) < 6) {
            if(!g->inv && s->kind != E_WISP) g->slow = s->kind == E_BROOD ? 50 : 0;
            hurt_hero(g, s->atk, 0, 0);
            s->life = 0;
        }
    }
}

bool tele_hits(const Tele* t, int x, int y) {
    if(!t->t) return false;
    int dx = x < t->x ? t->x - x : x > t->x + 1 ? x - t->x - 1 : 0;
    int dy = y < t->y ? t->y - y : y > t->y + 1 ? y - t->y - 1 : 0;
    if(t->kind == A_SLAM || t->kind == A_LEAP) return (dx > dy ? dx : dy) <= t->r;
    if(t->kind != A_CHARGE) return false;
    return t->dx ? dy == 0 && (x - t->x) * t->dx >= 0 && dx <= t->r :
                   dx == 0 && (y - t->y) * t->dy >= 0 && dy <= t->r;
}

static int boss_atk(const Ent* e) {
    return MON[e->type].atk + e->lvl - 1;
}

static void slam(Game* g, Ent* e) {
    int bx = g->tele.x * TILE + 8, by = g->tele.y * TILE + 8;
    part(g, P_RING, bx, by, 0, 0, 8, (g->tele.r + 1) * TILE);
    g->shake = 7;
    g->sfx |= SFX_THUNDER;
    if(tele_hits(&g->tele, g->pl.x, g->pl.y)) {
        int dx, dy;
        ent_dist(g, e, &dx, &dy);
        hurt_hero(g, boss_atk(e) * 5 / 4, dx ? (dx > 0 ? 1 : -1) : 0, dx ? 0 : dy > 0 ? 1 : -1);
    }
    g->tele.t = 0;
}

static void boss_wind(Game* g, Ent* e, int atk, int x, int y, int dx, int dy, int r) {
    e->state = S_WIND, e->steps = atk;
    e->timer = e->hp * 2 < e->maxhp ? 15 : 21;
    g->tele = (Tele){e->timer, atk, x, y, dx, dy, r};
    g->sfx |= SFX_BITE;
}

static void boss_strike(Game* g, Ent* e) {
    int d = e->type - E_BOSS, cx = e->x * TILE + 8, cy = e->y * TILE + 8;
    bool mad = e->hp * 2 < e->maxhp;
    e->state = S_IDLE, e->timer = mad ? 14 : 26;
    switch(e->steps) {
    case A_SLAM:
        slam(g, e);
        break;
    case A_LEAP: {
        // land where the hero stood; if they still are, beside them
        static const int8_t O[9][2] = {
            {0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
        for(int k = 0; k < 9; k++) {
            int x = g->tele.x + O[k][0], y = g->tele.y + O[k][1];
            if(!mon_can_walk(g, e, x, y)) continue;
            e->dx = x - e->x, e->dy = y - e->y;
            e->x = x, e->y = y, e->mv = e->mvlen = 6;
            break;
        }
        slam(g, e);
        break;
    }
    case A_CHARGE:
        e->state = S_CHARGE, e->timer = 0, e->steps = 0;
        e->dx = g->tele.dx, e->dy = g->tele.dy;
        g->tele.t = 0;
        break;
    case A_VOLLEY:
        for(int k = 0; k < 8; k++) {
            if(!mad && (k & 1) != (int)(g->tick & 1)) continue; // four ways, or all eight
            static const int8_t V[8][2] = {
                {3, 0}, {2, 2}, {0, 3}, {-2, 2}, {-3, 0}, {-2, -2}, {0, -3}, {2, -2}};
            shoot(g, cx + V[k][0] * 3, cy + V[k][1] * 3, V[k][0], V[k][1], e->type, boss_atk(e));
        }
        g->sfx |= SFX_CRIT;
        break;
    case A_SUMMON: {
        const Room* r = &dun_room[dun_boss];
        int n = 0, lvl = e->lvl > 3 ? e->lvl - 3 : 1;
        for(int k = 0; k < MAX_ENT; k++)
            n += ent_foe(&g->ents[k]);
        for(int k = 0; k < 12 && n < 5; k++) {
            int x = r->x0 + rndi(g, r->w), y = r->y0 + rndi(g, r->h);
            if(blocked(g, x, y) || occupied(g, x, y)) continue;
            if(!spawn(g, MINION[d], lvl, x, y)) break;
            part(g, P_POOF, x * TILE + 4, y * TILE + 4, 0, 0, 10, 0);
            n += mad ? 1 : 2;
        }
        break;
    }
    case A_BLINK: {
        part(g, P_POOF, cx, cy, 0, 0, 10, 0);
        for(int k = 0; k < 30; k++) {
            int x = g->pl.x + rndi(g, 9) - 4, y = g->pl.y + rndi(g, 9) - 4;
            if(iabs(x - g->pl.x) < 2 && iabs(y - g->pl.y) < 2) continue;
            if(!mon_can_walk(g, e, x, y)) continue;
            e->x = x, e->y = y, e->mv = 0;
            break;
        }
        part(g, P_POOF, e->x * TILE + 8, e->y * TILE + 8, 0, 0, 10, 0);
        boss_wind(g, e, A_SLAM, e->x, e->y, 0, 0, 2);
        break;
    }
    }
}

static void boss_think(Game* g, Ent* e) {
    int pdx, pdy, dist = ent_dist(g, e, &pdx, &pdy);
    bool mad = e->hp * 2 < e->maxhp;
    switch(e->state) {
    case S_STUN:
        if(e->timer == 0 || --e->timer == 0) e->state = S_IDLE, e->timer = 6;
        return;
    case S_WIND:
        if(g->tele.t) g->tele.t = e->timer;
        if(e->timer == 0 || --e->timer == 0) {
            g->tele.t = 1; // still marks where the blow lands
            boss_strike(g, e);
            if(e->state != S_WIND) g->tele.t = 0;
        }
        return;
    case S_CHARGE: {
        int nx = e->x + e->dx, ny = e->y + e->dy, hx = g->pl.x - nx, hy = g->pl.y - ny;
        if(hx >= 0 && hy >= 0 && hx <= 1 && hy <= 1) {
            hurt_hero(g, boss_atk(e) * 5 / 4, e->dx, e->dy);
            e->state = S_STUN, e->timer = 18;
        } else if(e->steps < 12 && mon_can_walk(g, e, nx, ny)) {
            ent_step(e, e->dx, e->dy, 2);
            e->steps++;
        } else { // into the wall: this is the moment to hit it
            part(g, P_SPARK, e->x * TILE + 6 + e->dx * 8, e->y * TILE + 6 + e->dy * 8, 0, 0, 6, 0);
            e->state = S_STUN, e->timer = 34;
            g->shake = 6, g->sfx |= SFX_THUNDER;
        }
        return;
    }
    }
    if(dun_room_at(g->pl.x, g->pl.y) != dun_boss) { // it waits, and gathers its strength
        if(e->hp < e->maxhp && g->tick % 10 == 0) e->hp += 1 + e->maxhp / 40;
        if(e->hp > e->maxhp) e->hp = e->maxhp;
        e->timer = 14;
        return;
    }
    if(e->timer) {
        e->timer--;
        return;
    }
    e->face = pdx < 0 ? F_LEFT : pdx > 0 ? F_RIGHT : e->face;
    int a = BOSS_ATK[e->type - E_BOSS][rndi(g, 3)], sx = pdx ? (pdx > 0 ? 1 : -1) : 0,
        sy = pdy ? (pdy > 0 ? 1 : -1) : 0;
    if(dist <= 1 && a != A_BLINK && rndi(g, 2)) a = A_SLAM; // too close for comfort
    if(rndi(g, 100) < (mad ? 60 : 40) || dist <= 1) switch(a) {
        case A_SLAM:
            if(iabs(pdx) > 2 || iabs(pdy) > 2) break;
            boss_wind(g, e, a, e->x, e->y, 0, 0, 2);
            return;
        case A_LEAP:
            boss_wind(g, e, a, g->pl.x - rndi(g, 2), g->pl.y - rndi(g, 2), 0, 0, 1);
            return;
        case A_CHARGE:
            if(pdx && pdy) break;
            boss_wind(g, e, a, e->x, e->y, sx, sx ? 0 : sy, 12);
            return;
        default:
            boss_wind(g, e, a, e->x, e->y, 0, 0, 0);
            return;
        }
    // otherwise it comes for the hero, lining up as it does
    bool xfirst = iabs(pdx) > iabs(pdy);
    int mv = MON[e->type].mv + (mad ? 0 : 1);
    if(xfirst && sx && mon_can_walk(g, e, e->x + sx, e->y))
        ent_step(e, sx, 0, mv);
    else if(sy && mon_can_walk(g, e, e->x, e->y + sy))
        ent_step(e, 0, sy, mv);
    else if(sx && mon_can_walk(g, e, e->x + sx, e->y))
        ent_step(e, sx, 0, mv);
    else
        e->timer = 4;
}

static void boss_down(Game* g, Ent* e) {
    int d = e->type - E_BOSS;
    const Room* r = &dun_room[dun_boss];
    bool first = !has(g, d);
    e->type = E_NONE;
    g->boss = -1, g->tele.t = 0;
    memset(g->shots, 0, sizeof(g->shots));
    for(int i = 0; i < MAX_ENT; i++) // what it called up goes with it
        if(ent_foe(&g->ents[i]) && dun_room_at(g->ents[i].x, g->ents[i].y) == dun_boss)
            g->ents[i].state = S_FADE, g->ents[i].timer = 12;
    g->relics |= 1 << d;
    g->mat[M_IRON] = g->mat[M_IRON] > 95 ? 99 : g->mat[M_IRON] + 4;
    for(int k = 1; k < r->w; k++) { // a way straight out, in the wall nearest the middle
        int x = r->x0 + r->w / 2 + ((k & 1) ? k / 2 : -(k / 2));
        uint8_t t = dun_tile(x, r->y0 - 1);
        if(t != D_WALL && t != D_TORCH) continue;
        dun_set(x, r->y0 - 1, D_STAIRS);
        break;
    }
    g->shake = 12, g->hitstop = 8;
    g->sfx |= SFX_QUEST;
    quest_step(g, Q_DELVE + d);
    if(first) {
        snprintf(g->banner, sizeof(g->banner), "%s", RELIC_NAME[d]);
        g->banner_t = 90;
        tale_boss(g, d);
    }
    g->want_save = true;
}

// ---------------------------------------------------------------- creatures

static bool clear_line(Game* g, Ent* e, int dx, int dy, int n) {
    for(int i = 1; i < n; i++)
        if(!mon_can_walk(g, e, e->x + dx * i, e->y + dy * i)) return false;
    return true;
}

static void mon_think(Game* g, Ent* e) {
    const MonDef* d = &MON[e->type];
    int pdx = g->pl.x - e->x, pdy = g->pl.y - e->y, dist = iabs(pdx) + iabs(pdy);
    switch(e->state) {
    case S_FADE:
        if(--e->timer == 0) e->type = E_NONE;
        return;
    case S_STUN:
        if(e->timer == 0 || --e->timer == 0) e->state = S_IDLE;
        return;
    case S_WIND:
        e->face = face_to(pdx, pdy);
        if(e->timer == 0 || --e->timer == 0) {
            if(e->type == E_WISP) {
                int m = iabs(pdx) > iabs(pdy) ? iabs(pdx) : iabs(pdy);
                if(m)
                    shoot(
                        g,
                        e->x * 8 + 4,
                        e->y * 8 + 3,
                        pdx * 3 / m,
                        pdy * 3 / m,
                        E_WISP,
                        d->atk + e->lvl - 1);
            } else if(dist == 1) {
                bool open = !g->inv;
                hurt_hero(g, d->atk + e->lvl - 1, pdx, pdy);
                if(open && e->type == E_SPIDER) g->slow = 40;
                if(open && e->type == E_SCORP) g->pois = 5;
            }
            e->state = S_IDLE;
            e->timer = 12;
        }
        return;
    case S_CHARGE:
        if(e->timer) {
            e->timer--;
            return;
        }
        if(e->x + e->dx == g->pl.x && e->y + e->dy == g->pl.y) {
            hurt_hero(g, (d->atk + e->lvl - 1) * 3 / 2, e->dx, e->dy);
            e->state = S_STUN, e->timer = 24;
        } else if(e->steps < 8 && mon_can_walk(g, e, e->x + e->dx, e->y + e->dy)) {
            ent_step(e, e->dx, e->dy, 2);
            e->steps++;
        } else {
            int ex, ey;
            ent_px(e, &ex, &ey);
            part(g, P_SPARK, ex + 2 + e->dx * 4, ey + 2 + e->dy * 4, 0, 0, 5, 0);
            e->state = S_STUN, e->timer = e->steps < 8 ? 30 : 12; // crashed into something
            g->shake = 2;
        }
        return;
    }
    if(e->timer) {
        e->timer--;
        return;
    }
    if(!g->in_village && dist <= d->aggro) {
        e->face = face_to(pdx, pdy);
        if(e->type == E_BAT && rndi(g, 3) == 0) { // flits off somewhere else
            int f = rndi(g, 4);
            if(mon_can_walk(g, e, e->x + FDX[f], e->y + FDY[f]))
                ent_step(e, FDX[f], FDY[f], d->mv);
            return;
        }
        if(e->type == E_WISP) { // backs away, and fires when it has room
            int f = face_to(-pdx, -pdy);
            if(dist >= 3 && dist <= 7 && rndi(g, 3) == 0) {
                e->state = S_WIND, e->timer = d->wind;
                return;
            }
            if(dist < 4) {
                if(!mon_can_walk(g, e, e->x + FDX[f], e->y + FDY[f])) f = rndi(g, 4);
                if(mon_can_walk(g, e, e->x + FDX[f], e->y + FDY[f]))
                    ent_step(e, FDX[f], FDY[f], d->mv);
                e->timer = 3;
                return;
            }
            if(dist < 6) {
                e->timer = 5;
                return;
            }
        }
        if(dist == 1) {
            e->state = S_WIND, e->timer = d->wind;
            return;
        }
        if(e->type == E_BOAR && (pdx == 0 || pdy == 0) && dist >= 2 && dist <= 6) {
            int dx = pdx ? (pdx > 0 ? 1 : -1) : 0, dy = pdy ? (pdy > 0 ? 1 : -1) : 0;
            if(clear_line(g, e, dx, dy, dist)) {
                e->state = S_CHARGE, e->timer = 10, e->steps = 0;
                e->dx = dx, e->dy = dy;
                return;
            }
        }
        int sx = pdx ? (pdx > 0 ? 1 : -1) : 0, sy = pdy ? (pdy > 0 ? 1 : -1) : 0;
        bool xfirst = iabs(pdx) > iabs(pdy) || (iabs(pdx) == iabs(pdy) && (g->tick & 1));
        int ax = xfirst ? sx : 0, ay = xfirst ? 0 : sy;
        int bx = xfirst ? 0 : sx, by = xfirst ? sy : 0;
        if(e->type == E_TOAD && dist > 2 && (ax || ay) &&
           mon_can_walk(g, e, e->x + ax, e->y + ay) &&
           mon_can_walk(g, e, e->x + 2 * ax, e->y + 2 * ay)) {
            ent_step(e, 2 * ax, 2 * ay, d->mv);
            e->timer = 8;
        } else if((ax || ay) && mon_can_walk(g, e, e->x + ax, e->y + ay))
            ent_step(e, ax, ay, d->mv);
        else if((bx || by) && mon_can_walk(g, e, e->x + bx, e->y + by))
            ent_step(e, bx, by, d->mv);
        else
            e->timer = 4;
        if(e->mv) e->face = face_to(e->dx, e->dy);
        return;
    }
    if(rndi(g, 3) == 0) {
        int f = rndi(g, 4);
        if(mon_can_walk(g, e, e->x + FDX[f], e->y + FDY[f])) {
            ent_step(e, FDX[f], FDY[f], d->mv + d->mv / 2);
            e->face = f;
        }
    }
    e->timer = 8 + rndi(g, 30);
}

static void critter_think(Game* g, Ent* e) {
    if(e->timer) {
        e->timer--;
        return;
    }
    int f = rndi(g, 4);
    if(mon_can_walk(g, e, e->x + FDX[f], e->y + FDY[f]))
        ent_step(e, FDX[f], FDY[f], 6), e->face = f;
    e->timer = 14 + rndi(g, 50);
}

static void villager_think(Game* g, Ent* e) {
    if(e->timer) {
        e->timer--;
        return;
    }
    if(e->seed >= NPC_SEED) return; // those with a tale to tell stay where they can be found
    int f = rndi(g, 4), nx = e->x + FDX[f], ny = e->y + FDY[f];
    Village v;
    if(village_at(g->seed, nx, ny, &v) && v.x == e->home_x && v.y == e->home_y &&
       !tile_blocks(world_tile(g->seed, nx, ny)) && !occupied(g, nx, ny)) {
        ent_step(e, FDX[f], FDY[f], 8);
        e->face = f;
    }
    e->timer = 10 + rndi(g, 50);
}

static void spawn_monsters(Game* g) {
    int count = 0, tame = 0;
    for(int i = 0; i < MAX_ENT; i++) {
        count += ent_foe(&g->ents[i]);
        tame += g->ents[i].type == E_CRITTER;
    }
    int c = (int)((uint32_t)g->clock * 100 / DAY_LEN);
    bool night = c >= 63 && c < 93;
    int x = g->pl.x + rndi(g, 29) - 14, y = g->pl.y + rndi(g, 19) - 9;
    if(iabs(x - g->pl.x) <= 9 && iabs(y - g->pl.y) <= 5) return; // never pop in on screen
    if(x < 1 || y < 1 || x >= WORLD - 1 || y >= WORLD - 1) return;
    uint8_t t = world_tile(g->seed, x, y);
    if(tile_blocks(t) || village_at(g->seed, x, y, NULL) || occupied(g, x, y)) return;
    int reg = region_at(g->seed, x, y), r = rndi(g, 100), type;
    if(!tame && r < 9 && g->lvl > 1) { // now and then, something that means no harm
        static const uint8_t WILD[R_COUNT] = {PET_FOX, PET_FOX, PET_FROG, PET_HARE, PET_LIZARD};
        Ent* e = spawn(g, E_CRITTER, 1, x, y);
        if(e)
            e->seed = reg == R_VALE && (r & 1) ? PET_HARE :
                      night && reg != R_MIRE   ? PET_OWL :
                                                 WILD[reg];
        return;
    }
    if(count >= (night ? 8 : 6)) return;
    // with the shards along the roads, the Hollow keep well away from them
    if(night && r < ((g->flags & (FL_ROADS | FL_LIT)) ? 12 : 55))
        type = E_SHADE;
    else if(t == T_SAND)
        type = E_SLIME;
    else {
        r = rndi(g, 100);
        switch(reg) {
        case R_ELDER:
            type = r < 40 ? E_WOLF : r < 80 ? E_SPIDER : E_SLIME;
            break;
        case R_MIRE:
            type = r < 55 ? E_TOAD : r < 80 ? E_SLIME : E_WISP;
            break;
        case R_FROST:
            type = r < 40 ? E_WOLF : r < 72 ? E_WISP : E_YETI;
            break;
        case R_SUN:
            type = r < 65 ? E_SCORP : r < 88 ? E_BOAR : E_SKEL;
            break;
        default:
            type = r < 25 ? E_WOLF : r < 52 ? E_BOAR : E_SLIME;
        }
    }
    int lvl = world_level(g->seed, x, y) - rndi(g, 2);
    if(lvl < 1) lvl = 1;
    if(!spawn(g, type, lvl, x, y)) return;
    if(type != E_WOLF) return;
    Ent mate = {.type = type};
    if(mon_can_walk(g, &mate, x + 1, y)) spawn(g, type, lvl, x + 1, y);
}

static void manage_villagers(Game* g) {
    for(int i = 0; i < MAX_ENT; i++) {
        Ent* e = &g->ents[i];
        if(e->type == E_VILLAGER &&
           (iabs(e->home_x - g->pl.x) > 30 || iabs(e->home_y - g->pl.y) > 30))
            e->type = E_NONE;
    }
    Village v;
    village_in_cell(g->seed, g->pl.x / CELL, g->pl.y / CELL, &v);
    if(!v.ok || iabs(v.x - g->pl.x) > 22 || iabs(v.y - g->pl.y) > 20) return;
    // first whoever has a tale to tell here, by the well
    int stand = 0;
    for(int n = 0; n < N_COUNT; n++) {
        static const int8_t SPOT[6][2] = {{2, 1}, {-1, 2}, {1, 2}, {3, 1}, {-2, 2}, {2, 2}};
        Village h;
        if(!tale_village(g->seed, n, &h) || h.id != v.id) continue;
        int k = stand++ % 6, x = v.x + SPOT[k][0] * ((v.mirror & 1) ? -1 : 1),
            y = v.y + SPOT[k][1] * ((v.mirror & 2) ? -1 : 1);
        bool here = false;
        for(int i = 0; i < MAX_ENT && !here; i++)
            here = g->ents[i].type == E_VILLAGER && g->ents[i].seed == NPC_SEED + n;
        if(here || occupied(g, x, y)) continue;
        Ent* e = ent_free(g);
        if(!e) return;
        *e = (Ent){.type = E_VILLAGER, .x = x, .y = y, .home_x = v.x, .home_y = v.y, .hp = 1};
        e->seed = NPC_SEED + n;
    }
    int have = 0;
    for(int i = 0; i < MAX_ENT; i++)
        if(g->ents[i].type == E_VILLAGER && g->ents[i].home_x == v.x && g->ents[i].home_y == v.y &&
           g->ents[i].seed < NPC_SEED)
            have++;
    if(have >= 4) return;
    int x = v.x + rndi(g, VIL_W) - VIL_W / 2, y = v.y + rndi(g, VIL_H) - VIL_H / 2;
    uint8_t t = world_tile(g->seed, x, y);
    if((t != T_PATH && t != T_PLAZA) || occupied(g, x, y)) return;
    Ent* e = ent_free(g);
    if(!e) return;
    *e = (Ent){
        .type = E_VILLAGER, .x = x, .y = y, .home_x = v.x, .home_y = v.y, .hp = 1, .timer = 20};
    e->seed = (uint16_t)lf_hash(g->seed, v.id, have, 88) % NPC_SEED;
}

static void weather(Game* g) {
    if(g->rain_t) g->rain_t--;
    if(!g->rain_t) {
        if(g->rain) {
            g->rain = 0;
            g->rain_t = FPS * (90 + rndi(g, 120));
        } else {
            g->rain = 1 + rndi(g, 3);
            g->rain_t = FPS * (40 + rndi(g, 60));
        }
    }
    if(g->rain == 3 && !g->dun && g->region != R_FROST && g->region != R_SUN &&
       rndi(g, FPS * 7) == 0) {
        g->bolt = 3;
        g->thunder_in = 6 + rndi(g, 24);
    }
}

static void talk(Game* g, Ent* e) {
    uint16_t s = e->seed;
    e->face = face_to(g->pl.x - e->x, g->pl.y - e->y);
    e->timer = 80;
    if(s >= NPC_SEED) {
        tale_talk(g, s - NPC_SEED);
        return;
    }
    Village v;
    village_in_cell(g->seed, e->home_x / CELL, e->home_y / CELL, &v);
    char vname[24];
    village_name(&v, vname, sizeof(vname));
    snprintf(
        g->dlg_name,
        sizeof(g->dlg_name),
        "%s, %s",
        GIVEN[s % COUNT(GIVEN)],
        TRADE[(s >> 6) % COUNT(TRADE)]);
    const char* parts[3] = {
        HELLO[(s >> 3) % COUNT(HELLO)],
        NULL,
        VILLAGER[(s + g->tick / (FPS * 60)) % COUNT(VILLAGER)]};
    if(game_is_night(g))
        parts[1] = NIGHT[s % COUNT(NIGHT)];
    else if(g->rain && g->region != R_SUN && g->region != R_FROST)
        parts[1] = RAINL[s % COUNT(RAINL)];
    if((s & 3) == 1) // one in four speaks of what the land is like here
        parts[2] = LOCAL[g->region][(s >> 2) % 2];
    if(g->flags & (FL_LIT | FL_ROADS | FL_KEPT))
        parts[(s & 4) ? 2 : 1] = (g->flags & FL_LIT)   ? ENDL[s & 1] :
                                 (g->flags & FL_ROADS) ? ENDL[2 + (s & 1)] :
                                                         ENDL[4 + (s & 1)];
    int o = 0;
    for(int p = 0; p < 3; p++) {
        if(!parts[p]) continue;
        if(o && o < (int)sizeof(g->dlg_text) - 1) g->dlg_text[o++] = ' ';
        for(const char* c = parts[p]; *c && o < (int)sizeof(g->dlg_text) - 1; c++) {
            if(c[0] == '{' && c[1] == 'v' && c[2] == '}') {
                for(const char* n = vname; *n && o < (int)sizeof(g->dlg_text) - 1; n++)
                    g->dlg_text[o++] = *n;
                c += 2;
            } else
                g->dlg_text[o++] = *c;
        }
    }
    g->dlg_text[o] = 0;
    g->dlg_page = 0;
    g->dlg_pages = 1; // the device measures the real page count
    g->dlg_ret = UI_PLAY;
    g->opt_n = 0;
    g->ui = UI_TALK;
    g->sfx |= SFX_MENU;
}

static void drink(Game* g) {
    g->pl.hp = g->pl.maxhp;
    toast(g, "COLD CLEAR WATER");
    g->sfx |= SFX_EAT;
}

void swing(Game* g) {
    g->swing = 6;
    g->atk_cd = 9;
    g->sfx |= SFX_SWING;
}

// ---------------------------------------------------------------- gathering, fishing, pets

// Trees for timber, boulders for stone and iron, flowers, mushrooms, reeds and bushes for herbs. What has
// been taken grows back after a few minutes.
static bool gather(Game* g, int x, int y, uint8_t t) {
    int m, need = 1;
    switch(t) {
    case T_TREE:
    case T_PINE:
    case T_SPINE:
    case T_DEAD:
        m = M_TIMBER, need = 3;
        break;
    case T_ROCK:
        m = M_STONE, need = 3;
        break;
    case T_FLOWER:
    case T_MUSH:
    case T_BUSH:
    case T_CACTUS:
        m = M_HERB;
        break;
    default:
        return false;
    }
    if(g->dun || tile_spent(g, x, y)) return false;
    if(g->hit_x != x || g->hit_y != y) g->hit_x = x, g->hit_y = y, g->hits = 0;
    int px = x * TILE, py = y * TILE;
    part(
        g,
        m == M_STONE ? P_SPARK : P_LEAF,
        px + 2,
        py + 1,
        rndi(g, 3) - 1,
        -2,
        m == M_STONE ? 4 : 12,
        0);
    g->sfx |= SFX_HIT;
    if(++g->hits < need) return true;
    g->hits = 0;
    int n = 1;
    if(m == M_HERB && g->pet == PET_FROG) n = 2;
    if(m == M_STONE &&
       rndi(g, 100) < 34 + (g->region >= R_FROST ? 14 : 0) + (g->pet == PET_LIZARD ? 22 : 0))
        m = M_IRON;
    add_mat(g, m, n);
    part(g, P_WORD, px, py - 2, 0, -2, 24, m | n << 4);
    g->spent[g->spent_i] = (Spent){x, y, 240};
    g->spent_i = (g->spent_i + 1) % MAX_SPENT;
    g->sfx |= SFX_COIN;
    return true;
}

static void cast(Game* g, int x, int y) {
    g->fish_st = 1, g->fish_x = x, g->fish_y = y;
    g->fish_t = FPS * 2 + rndi(g, FPS * (g->pet == PET_FROG ? 3 : 6));
    g->sfx |= SFX_SWING;
}

static void fish_tick(Game* g) {
    if(!g->fish_st || (g->fish_t && --g->fish_t)) return;
    if(g->fish_st == 1) {
        g->fish_st = 2, g->fish_t = 15;
        g->sfx |= SFX_BITE;
    } else {
        g->fish_st = 1, g->fish_t = FPS * 2 + rndi(g, FPS * 5);
        toast(g, "IT GOT AWAY");
    }
}

static void reel(Game* g) {
    static const uint8_t LEN[F_COUNT] = {6, 16, 34, 24, 40, 28, 20};
    bool bite = g->fish_st == 2;
    g->fish_st = 0;
    if(!bite) {
        toast(g, "NOTHING YET");
        return;
    }
    int r = rndi(g, 100), k = F_MINNOW;
    if(game_is_night(g) && r < 14)
        k = F_LANTERN;
    else if(r < 30)
        k = F_MINNOW;
    else if(g->region == R_FROST)
        k = F_ICEFIN;
    else if(g->region == R_MIRE)
        k = F_MUDEEL;
    else if(g->region == R_SUN)
        k = F_SUNSCALE;
    else
        k = r < 72 ? F_PERCH : F_PIKE;
    int len = LEN[k] + rndi(g, LEN[k]) + rndi(g, LEN[k] / 2);
    bool best = len > g->best[k];
    if(best) g->best[k] = len;
    if(g->fish[k] < 99) g->fish[k]++;
    snprintf(g->toast, sizeof(g->toast), "%s, %d CM%s", FISH_NAME[k], len, best ? "!" : "");
    g->toast_t = 45;
    g->xp += 2 + k * 2;
    g->sfx |= best ? SFX_QUEST : SFX_COIN;
    level_check(g);
}

// Wild animals come round to a fish every time and to bread half the time.
static void befriend(Game* g, Ent* e) {
    char b[48];
    if(g->pet) {
        snprintf(b, sizeof(b), "YOUR %s MINDS THAT", PET_NAME[g->pet]);
        toast(g, b);
        return;
    }
    bool fish = fish_total(g);
    if(!fish && !g->bread) {
        toast(g, "IT LOOKS HUNGRY");
        return;
    }
    if(fish)
        fish_use(g, 1);
    else
        g->bread--;
    int ex, ey;
    ent_px(e, &ex, &ey);
    part(g, P_HEART, ex + 2, ey - 4, 0, -1, 20, 0);
    g->sfx |= SFX_EAT;
    if(!fish && rndi(g, 2)) {
        toast(g, "IT EATS, AND WATCHES");
        return;
    }
    g->pet = e->seed;
    g->pt = *e;
    e->type = E_NONE;
    snprintf(b, sizeof(b), "THE %s IS YOURS", PET_NAME[g->pet]);
    toast(g, b);
    g->sfx |= SFX_QUEST;
    g->want_save = true;
}

void action(Game* g) {
    if(g->fish_st) {
        reel(g);
        return;
    }
    int tx = g->pl.x + FDX[g->pl.face], ty = g->pl.y + FDY[g->pl.face];
    Ent* e = ent_at(g, tx, ty);
    if(e && g->pl.mv == 0 && (e->type == E_VILLAGER || e->type == E_CRITTER)) {
        if(e->type == E_VILLAGER)
            talk(g, e);
        else
            befriend(g, e);
        return;
    }
    if(!e && g->pl.mv == 0) {
        uint8_t t = game_tile(g, tx, ty);
        if(t == T_STALL || t == T_BOARD || t == T_BENCH) {
            g->ui = t == T_STALL ? UI_SHOP : t == T_BOARD ? UI_BOARD : UI_BENCH;
            g->cursor = 0;
            g->sfx |= SFX_MENU;
            return;
        }
        if(t == T_WELL) {
            drink(g);
            return;
        }
        if(use(g, tx, ty)) return;
        if(g->atk_cd) return;
        if(gather(g, tx, ty, t)) {
            g->swing = 6, g->atk_cd = 9;
            return;
        }
        if((t == T_WATER || t == T_DEEP || t == T_ICE) && g->rod) {
            bool calm = true; // no time to fish with something coming
            for(int i = 0; i < MAX_ENT && calm; i++)
                calm = !ent_foe(&g->ents[i]) ||
                       iabs(g->ents[i].x - g->pl.x) + iabs(g->ents[i].y - g->pl.y) > 5;
            if(calm) {
                cast(g, tx, ty);
                return;
            }
        }
    }
    if(g->atk_cd) return;
    swing(g);
}

// ---------------------------------------------------------------- the tick

static void hero_update(Game* g) {
    if(g->inv) g->inv--;
    if(g->slow) g->slow--;
    if(g->pois && g->tick % FPS == 0) { // never the thing that finishes you
        g->pois--;
        if(g->pl.hp > 1) g->pl.hp--;
        g->calm = 0;
    }
    if(g->atk_cd) g->atk_cd--;
    if(g->swing) {
        g->swing--;
        if(g->swing == 4) {
            Ent* e = ent_at(g, g->pl.x + FDX[g->pl.face], g->pl.y + FDY[g->pl.face]);
            if(ent_foe(e)) hit_mon(g, e);
        }
    }
    if(g->pl.mv) {
        g->pl.mv--;
        return;
    }
    if(g->swing) return;
    int f = g->queued;
    g->queued = -1;
    if(f < 0) {
        static const uint8_t order[4] = {K_UP, K_DOWN, K_LEFT, K_RIGHT};
        for(int i = 0; i < 4 && f < 0; i++)
            if(g->held & (1 << order[i])) f = key_face(order[i]);
    }
    if(f < 0) return;
    g->fish_st = 0;
    g->pl.face = f;
    int nx = g->pl.x + FDX[f], ny = g->pl.y + FDY[f];
    uint8_t t = game_tile(g, nx, ny);
    if(occupied(g, nx, ny)) return;
    if(tile_blocks(t)) {
        use(g, nx, ny);
        return;
    }
    bool wade = (t == T_BOG || t == T_REED) && !has(g, RL_BOOTS);
    if(g->pet) { // the pet takes the tile just left
        int dx = g->pl.x - g->pt.x, dy = g->pl.y - g->pt.y;
        if(iabs(dx) + iabs(dy) == 1)
            ent_step(&g->pt, dx, dy, 4), g->pt.face = face_to(dx, dy);
        else
            g->pt.x = g->pl.x, g->pt.y = g->pl.y, g->pt.mv = 0;
    }
    ent_step(&g->pl, FDX[f], FDY[f], wade || g->slow ? 7 : has(g, RL_BOOTS) ? 3 : 4);
    g->pl.face = f;
    if(t == T_SAND || t == T_FARM || t == T_SNOW || t == T_DUNE ||
       (g->rain && (t == T_PATH || t == T_GRASS))) {
        g->foot[g->foot_i].x = nx, g->foot[g->foot_i].y = ny;
        g->foot[g->foot_i].age = 0, g->foot[g->foot_i].face = f;
        g->foot_i = (g->foot_i + 1) % MAX_FOOT;
    }
    if(t == T_TALL && rndi(g, 3) == 0)
        part(g, P_LEAF, nx * TILE + 2 + rndi(g, 4), ny * TILE + 2, rndi(g, 3) - 1, -2, 14, 0);
    mark_explored(g);
}

static void village_update(Game* g) {
    Village v;
    bool in = !g->dun && village_at(g->seed, g->pl.x, g->pl.y, &v);
    if(in && !g->in_village) {
        village_name(&v, g->banner, sizeof(g->banner));
        g->banner_t = 60;
        g->home_x = v.x;
        g->home_y = v.y + ((v.mirror & 2) ? -1 : 1);
        g->want_save = true;
    }
    g->in_village = in;
    g->vil_id = in ? v.id : -1;
    if(!g->dun && g->tick % 16 == 0) {
        int r = region_at(g->seed, g->pl.x, g->pl.y);
        if(r != g->region) {
            g->region = r;
            if(!in && !g->banner_t && !g->reg_t) {
                snprintf(g->banner, sizeof(g->banner), "%s", REGION_NAME[r]);
                g->banner_t = 60, g->reg_t = 40; // not again for a while: borders wander
            }
        } else if(g->reg_t)
            g->reg_t--;
    }
    if(g->calm < 255) g->calm++;
    // as in the web game: out of a fight for five seconds, the hero mends slowly anywhere
    int mend = 1 + (g->pet == PET_HARE) + (has(g, RL_HEART) ? 2 : 0);
    if(!in && g->calm >= FPS * 5 && g->pl.hp < g->pl.maxhp && g->tick % FPS == 0) g->pl.hp += mend;
    if(in && g->pl.hp < g->pl.maxhp && g->tick % 15 == 0) {
        g->pl.hp += mend;
        if(g->tick % 60 == 0) {
            int hx, hy;
            game_hero_px(g, &hx, &hy);
            part(g, P_HEART, hx + 2, hy - 4, 0, -1, 20, 0);
        }
    }
    if(g->pl.hp > g->pl.maxhp) g->pl.hp = g->pl.maxhp;
}

static void parts_update(Game* g) {
    for(int i = 0; i < MAX_PART; i++) {
        Part* p = &g->parts[i];
        if(!p->kind) continue;
        p->x += p->vx, p->y += p->vy;
        if((p->kind == P_NUM || p->kind == P_CRIT || p->kind == P_COIN || p->kind == P_WORD) &&
           p->vy < 0 && (g->tick & 3) == 0)
            p->vy++;
        if(p->kind == P_LEAF && (g->tick & 1)) p->vy++;
        if(--p->life == 0) p->kind = P_NONE;
    }
    for(int i = 0; i < MAX_FOOT; i++)
        if(g->foot[i].age < 255) g->foot[i].age++;
}

void game_tick(Game* g) {
    g->tick++;
    if(g->toast_t) g->toast_t--;
    if(g->banner_t) g->banner_t--;
    if(g->bolt) g->bolt--;
    if(g->shake) g->shake--;
    if(g->thunder_in && --g->thunder_in == 0) g->sfx |= SFX_THUNDER;
    if(g->ui != UI_PLAY) return;
    if(g->hitstop) {
        g->hitstop--;
        return;
    }
    g->play_ticks++;
    g->clock = (g->clock + 1) % DAY_LEN;
    weather(g);
    if(g->idle)
        idle_tick(g);
    else if(g->opt & OPT_AUTO)
        auto_swing(g);
    hero_update(g);
    if(g->ui != UI_PLAY) return;
    if(g->pt.mv) g->pt.mv--;
    fish_tick(g);
    village_update(g);
    if(g->dun) dun_update(g);
    shots_update(g);
    if(g->ui != UI_PLAY) return;
    if(g->tick % FPS == 0)
        for(int i = 0; i < MAX_SPENT; i++)
            if(g->spent[i].t) g->spent[i].t--;
    bool day = !g->dun && !game_is_night(g);
    for(int i = 0; i < MAX_ENT; i++) {
        Ent* e = &g->ents[i];
        if(!e->type) continue;
        if(e->flash) e->flash--;
        if(e->mv) {
            e->mv--;
            continue;
        }
        if(e->type == E_VILLAGER) {
            villager_think(g, e);
            continue;
        }
        if(!g->dun && (iabs(e->x - g->pl.x) > 18 || iabs(e->y - g->pl.y) > 13)) {
            e->type = E_NONE;
            continue;
        }
        if(e->type == E_SHADE && day && e->state != S_FADE) e->state = S_FADE, e->timer = 12;
        if(e->type == E_CRITTER)
            critter_think(g, e);
        else if(ent_big(e))
            boss_think(g, e);
        else
            mon_think(g, e);
        if(g->ui != UI_PLAY) return;
    }
    if(!g->dun) {
        if(g->tick % 25 == 0) spawn_monsters(g);
        if(g->tick % 20 == 0) manage_villagers(g);
    }
    parts_update(g);
}
