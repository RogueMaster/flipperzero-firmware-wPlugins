// Duskwick for Flipper Zero: the story. The words are in tales.bin (from tales.txt, by
// tools/gen_tales.py, which describes the layout); only the passage on screen is ever in memory.
#include "gi.h"

const char* const TALE_NAME[TL_COUNT] = {
    "Keep the Light",
    "The Long Thread",
    "The Last Crossing",
    "Bell Under the Ice",
    "The Kept Well",
    "The Letter"};
static const uint8_t LAST[TL_COUNT] = {6, 3, 3, 3, 3, 3};

int (*tale_read)(uint32_t off, void* buf, int n);

int tale_done(const Game* g, int t) {
    return g->stage[t] >= LAST[t] ? 2 : g->stage[t] ? 1 : 0;
}

static int shards(const Game* g) { // the five great ones, not the Flame
    int n = 0;
    for(int i = 0; i < DEEP; i++)
        n += g->relics >> i & 1;
    return n;
}

// ---------------------------------------------------------------- reading

static uint8_t rb[64];
static uint32_t rat; // where in the file rb starts
static int rn, ri;
static bool rbad;

static void seek(uint32_t off) {
    rat = off, rn = ri = 0, rbad = false;
}
static uint8_t byte(void) {
    if(ri >= rn) {
        rat += rn, ri = 0;
        rn = tale_read && !rbad ? tale_read(rat, rb, sizeof(rb)) : 0;
        if(rn <= 0) {
            rn = 0, rbad = true;
            return 0;
        }
    }
    return rb[ri++];
}
static bool at_end(void) { // of a storyteller's list: 255 comes next
    uint8_t b = byte();
    if(!rbad) ri--; // still in rb
    return b == 255;
}
static uint16_t word(void) {
    uint16_t a = byte();
    return a | byte() << 8;
}

static const char* compass(int dx, int dy) {
    static const char* const D[8] = {
        "east", "south-east", "south", "south-west", "west", "north-west", "north", "north-east"};
    int ax = iabs(dx), ay = iabs(dy);
    if(ax + ay < 14) return "a short walk";
    if(ay * 5 < ax * 2) return D[dx > 0 ? 0 : 4];
    if(ax * 5 < ay * 2) return D[dy > 0 ? 2 : 6];
    return D[dy > 0 ? (dx > 0 ? 1 : 3) : (dx > 0 ? 7 : 5)];
}

// A string from the file, with the ways and the names of places filled in.
static void text(const Game* g, char* out, int cap) {
    int o = 0;
    for(uint8_t c; (c = byte());) {
        if(c > 3) {
            if(o < cap - 1) out[o++] = c;
            continue;
        }
        int k = byte() - '0';
        char b[24] = "";
        if(c == 1 && k >= 0 && k < N_DOOR) {
            Door d = world_door(g->seed, k);
            snprintf(b, sizeof(b), "%s", compass(d.x - g->pl.x, d.y - g->pl.y));
        } else if(k >= 0 && k < N_COUNT) {
            Village v;
            tale_village(g->seed, k, &v);
            if(c == 2)
                snprintf(b, sizeof(b), "%s", compass(v.x - g->pl.x, v.y - g->pl.y));
            else
                village_name(&v, b, sizeof(b));
        }
        if((!o || (o > 1 && out[o - 2] == '.')) && b[0] >= 'a') b[0] -= 32; // starts a sentence
        for(char* p = b; *p && o < cap - 1; p++)
            out[o++] = *p;
    }
    out[o] = 0;
}

static bool holds(const Game* g) { // reads a list of conditions
    bool ok = true;
    for(uint8_t op; (op = byte());) {
        uint8_t a = byte();
        switch(op) {
        case 1:
            ok &= (a >> 4) < TL_COUNT && g->stage[(a >> 4) % TL_COUNT] == (a & 15);
            break;
        case 2:
        case 3:
            ok &= (g->flags >> (a & 31) & 1) == (op == 2);
            break;
        case 4:
        case 5:
            ok &= (g->relics >> (a & 7) & 1) == (op == 4);
            break;
        case 6:
        case 7:
            ok &= (shards(g) >= a) == (op == 6);
            break;
        }
    }
    return ok;
}

// ---------------------------------------------------------------- telling

static void show(Game* g, uint32_t at, uint8_t ret) {
    seek(at);
    text(g, g->dlg_text, sizeof(g->dlg_text));
    g->opt_n = 0;
    int n = byte();
    for(int i = 0; i < n && !rbad; i++) {
        bool ok = holds(g);
        char label[sizeof(g->opt_lbl[0])];
        text(g, label, sizeof(label));
        uint8_t eff[sizeof(g->opt_eff[0])] = {0};
        int k = 0;
        for(uint8_t op; (op = byte());) {
            uint8_t a = byte();
            if(k + 2 < (int)sizeof(eff)) eff[k++] = op, eff[k++] = a;
        }
        uint16_t next = word();
        if(!ok || g->opt_n >= 3) continue;
        memcpy(g->opt_lbl[g->opt_n], label, sizeof(label));
        memcpy(g->opt_eff[g->opt_n], eff, sizeof(eff));
        g->opt_next[g->opt_n++] = next;
    }
    g->dlg_page = 0, g->dlg_pages = 1; // the device measures the real page count
    g->dlg_ret = ret;
    g->ui = UI_TALK;
}

// The file is part of the app, so this is only for a damaged SD card.
static void lost(Game* g, uint8_t ret) {
    snprintf(
        g->dlg_text,
        sizeof(g->dlg_text),
        "(The story could not be read from the SD card. Reinstalling the app puts it back.)");
    g->opt_n = 0, g->dlg_page = 0, g->dlg_pages = 1, g->dlg_ret = ret, g->ui = UI_TALK;
}

static uint16_t entry(int i) { // from the table at the front of the file
    seek(0);
    if(byte() != 'L' || byte() != 'T' || byte() != '1') return 0;
    seek(4 + 2 * i);
    return word();
}

void tale_talk(Game* g, int npc) {
    uint16_t at = entry(npc);
    snprintf(g->dlg_name, sizeof(g->dlg_name), "?");
    if(!at) {
        lost(g, UI_PLAY);
        return;
    }
    seek(at);
    text(g, g->dlg_name, sizeof(g->dlg_name));
    g->sfx |= SFX_MENU;
    while(!at_end() && !rbad) {
        bool ok = holds(g);
        uint16_t node = word();
        if(!ok) continue;
        show(g, node, UI_PLAY);
        break;
    }
    if(rbad) lost(g, UI_PLAY);
}

void tale_boss(Game* g, int d) {
    uint16_t at = entry(N_COUNT + d);
    if(!at) return;
    snprintf(g->dlg_name, sizeof(g->dlg_name), "%s", DUN_NAME[d]);
    show(g, at, UI_PLAY);
}

void tale_log(Game* g, int t) {
    uint16_t at = entry(N_COUNT + N_DOOR + t * 8 + (g->stage[t] & 7));
    snprintf(g->dlg_name, sizeof(g->dlg_name), "%s", TALE_NAME[t]);
    if(!at) {
        lost(g, UI_JOURNAL);
        return;
    }
    seek(at);
    text(g, g->dlg_text, sizeof(g->dlg_text));
    int x, y;
    if(!g->dun && game_goal(g, t, &x, &y)) {
        int o = strlen(g->dlg_text);
        const char* w = compass(x - g->pl.x, y - g->pl.y);
        snprintf(g->dlg_text + o, sizeof(g->dlg_text) - o, " (Next: %s.)", w);
    }
    g->opt_n = 0, g->dlg_page = 0, g->dlg_pages = 1, g->dlg_ret = UI_JOURNAL, g->ui = UI_TALK;
}

static void give(uint8_t* v, int n, int top) {
    *v = *v + n > top ? top : *v + n;
}

void tale_answer(Game* g, int i) {
    if(i < 0 || i >= g->opt_n) return;
    uint16_t next = g->opt_next[i];
    for(int k = 0; k + 1 < (int)sizeof(g->opt_eff[0]) && g->opt_eff[i][k]; k += 2) {
        uint8_t a = g->opt_eff[i][k + 1];
        switch(g->opt_eff[i][k]) {
        case 1: {
            int t = (a >> 4) % TL_COUNT;
            g->stage[t] = a & 15;
            g->track = tale_done(g, t) == 2 ? TL_MAREN : t;
            g->sfx |= SFX_QUEST;
            g->want_save = true;
            break;
        }
        case 2:
            g->flags |= 1u << (a & 31);
            break;
        case 3:
            g->coins += a * 5;
            g->sfx |= SFX_COIN;
            break;
        case 4:
            g->xp += a * 5;
            break;
        case 5:
            give(&g->mat[(a >> 5) % M_COUNT], a & 31, 99);
            break;
        case 6:
            give(&g->loot[a >> 5], a & 31, 99);
            break;
        case 7: {
            uint8_t* const at[] = {&g->bread, &g->tonic, &g->stew, &g->stone, &g->rod};
            give(at[(a >> 5) % COUNT(at)], a & 31, (a >> 5) == 4 ? 1 : 9);
            break;
        }
        }
    }
    level_check(g);
    if(next)
        show(g, next, UI_PLAY);
    else
        g->ui = UI_PLAY, g->opt_n = 0;
    if(rbad) lost(g, UI_PLAY);
}

// ---------------------------------------------------------------- where next

static bool at_npc(const Game* g, int n, int* x, int* y) {
    Village v;
    if(!tale_village(g->seed, n, &v)) return false;
    *x = v.x, *y = v.y;
    return true;
}
static bool at_door(const Game* g, int d, int* x, int* y) {
    Door o = world_door(g->seed, d);
    *x = o.x, *y = o.y;
    return o.ok;
}

bool tale_wants(const Game* g, int n) {
    int s = g->stage[n < N_TOBIN ? n : TL_LETTER];
    switch(n) {
    case N_MAREN:
        return s == 0 || (s == 1 && (g->relics & 1)) || (s == 2 && shards(g) == DEEP) ||
               (s == 4 && (g->relics >> DEEP & 1));
    case N_TOBIN:
        return s == 0 || s == 2;
    case N_VERITY:
        return s == 1;
    }
    return s == 0 || (s == 1 && (g->relics >> n & 1));
}

bool game_goal(const Game* g, int t, int* x, int* y) {
    int s = g->stage[t];
    if(tale_done(g, t) == 2) return false;
    if(t == TL_LETTER) return at_npc(g, s == 1 ? N_VERITY : N_TOBIN, x, y);
    if(t != TL_MAREN) return tale_wants(g, t) ? at_npc(g, t, x, y) : at_door(g, t, x, y);
    if(tale_wants(g, N_MAREN)) return at_npc(g, N_MAREN, x, y);
    if(s == 1) return at_door(g, 0, x, y);
    if(s == 4) return at_door(g, DEEP, x, y);
    for(int k = TL_LOOM; k <= TL_WELL; k++) // whichever far country still has its shard
        if(!(g->relics >> k & 1)) return game_goal(g, k, x, y);
    return at_npc(g, N_MAREN, x, y);
}
