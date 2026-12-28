// Duskwick for Flipper Zero: menus, crafting, trade, keys and saves.
#include "gi.h"

static const uint16_t WPN_COST[4] = {0, 40, 140, 360};
static const uint16_t ARM_COST[4] = {0, 30, 120, 320};
static const uint16_t LAMP_COST[3] = {0, 50, 160};
static const uint8_t LOOT_PRICE[L_COUNT] = {2, 5, 6, 12, 4, 7, 9, 14};
static const uint8_t FISH_PRICE[F_COUNT] = {1, 3, 6, 8, 7, 9, 16};

static int sell_value(const Game* g) {
    int v = 0;
    for(int i = 0; i < L_COUNT; i++)
        v += g->loot[i] * LOOT_PRICE[i];
    for(int i = 0; i < F_COUNT; i++)
        v += g->fish[i] * FISH_PRICE[i];
    return v;
}

static void quest_text(int type, int need, char* out, int n) {
    if(type >= Q_DELVE)
        snprintf(out, n, "clear %s", DUN_NAME[type - Q_DELVE]);
    else if(type == Q_FISH)
        snprintf(out, n, "bring %d fish", need);
    else if(type >= Q_GATHER)
        snprintf(out, n, "bring %d %s", need, MAT_NAME[type - Q_GATHER]);
    else if(type == E_WOLF)
        snprintf(out, n, "hunt %d wolves", need);
    else
        snprintf(out, n, "hunt %d %ss", need, MON_NAME[type]);
}

void quest_brief(const Game* g, char* out, int n) {
    int have = quest_have(g), t = g->q_type;
    if(have >= g->q_need)
        snprintf(out, n, "to a board!");
    else if(t >= Q_DELVE)
        snprintf(out, n, "%s", DUN_NAME[t - Q_DELVE]);
    else
        snprintf(
            out,
            n,
            "%s %d/%d",
            t == Q_FISH   ? "fish" :
            t >= Q_GATHER ? MAT_NAME[t - Q_GATHER] :
                            MON_NAME[t],
            have,
            g->q_need);
}

static const struct {
    const char* name;
    uint16_t bit;
    const char *on, *off;
} SETTING[] = {
    {"Auto-attack", OPT_AUTO, "On", "Off"},
    {"Idle range", OPT_ROAM, "Roam", "Near"},
    {"Sound", OPT_SOUND, "On", "Off"},
    {"Vibration", OPT_VIBRO, "On", "Off"},
    {"LED", OPT_LED, "On", "Off"},
    {"Backlight", OPT_LIGHT, "Always", "Auto"},
    {"Screen shake", OPT_SHAKE, "On", "Off"},
    {"Lightning", OPT_FLASH, "Flash", "No flash"},
    {"Weather", OPT_RAIN, "Shown", "Hidden"},
    {"Story pointer", OPT_GUIDE, "Shown", "Hidden"},
};
#define N_SETTING (int)COUNT(SETTING)

static const char CONTROLS[] =
    "D-pad: walk, hold to keep going. OK: attack, talk, trade, chop, mine, pick, fish, open. "
    "Walk into a door or a chest to use it. Hold OK: eat bread. Back: this menu. Hold Back: save and "
    "quit. Get off the marked ground before a boss strikes. Idle plays by itself; press OK or the "
    "d-pad to take over.";

int game_menu(const Game* g, int i, char* out, int n) {
    char tmp[2];
    if(!out) out = tmp, n = sizeof(tmp);
    switch(g->ui) {
    case UI_TITLE: {
        static const char* const a[] = {"CONTINUE", "NEW JOURNEY"};
        if(!g->has_save) {
            if(i == 0) snprintf(out, n, "BEGIN");
            return 1;
        }
        if(i >= 0 && i < 2) snprintf(out, n, "%s", a[i]);
        return 2;
    }
    case UI_PAUSE: {
        static const char* const a[] = {
            "Resume", "Go idle", "Bag", "Hero", "Journal", "Map", "Settings", "Save & quit"};
        if(i >= 0 && i < 8) snprintf(out, n, "%s", i == 1 && g->idle ? "Stop idle" : a[i]);
        return 8;
    }
    case UI_SETTINGS: {
        // '\t' splits the label from the value; the device right-aligns the value
        if(i >= 0 && i < N_SETTING)
            snprintf(
                out,
                n,
                "%s\t%s",
                SETTING[i].name,
                (g->opt & SETTING[i].bit) ? SETTING[i].on : SETTING[i].off);
        if(i == N_SETTING) snprintf(out, n, "Controls");
        return N_SETTING + 1;
    }
    case UI_BAG: {
        int k = 0;
        if(i == k++) snprintf(out, n, "Bread x%d\t+8 HP", g->bread);
        if(i == k++) snprintf(out, n, "Stew x%d\t+25 HP", g->stew);
        if(i == k++) snprintf(out, n, "Tonic x%d\tfull HP", g->tonic);
        if(i == k++) snprintf(out, n, "Homestone x%d\tgo home", g->stone);
        if(i == k++) snprintf(out, n, "Pet: %s\t%s", PET_NAME[g->pet], g->pet ? "let go" : "");
        if(i == k++) snprintf(out, n, "Rod\t%s", g->rod ? "yes" : "make one");
        for(int l = 0; l < M_COUNT; l++)
            if(i == k++) snprintf(out, n, "%s\t%d", MAT_NAME[l], g->mat[l]);
        for(int l = 0; l < L_COUNT; l++)
            if(i == k++) snprintf(out, n, "%s\t%d", LOOT_NAME[l], g->loot[l]);
        for(int l = 0; l < F_COUNT; l++)
            if(i == k++) {
                if(g->best[l])
                    snprintf(out, n, "%s x%d\tbest %d cm", FISH_NAME[l], g->fish[l], g->best[l]);
                else
                    snprintf(out, n, "?\tnot caught yet");
            }
        return k;
    }
    case UI_HERO: {
        int k = 0;
        uint32_t mins = g->clock * 24 * 60 / DAY_LEN + 6 * 60; // the day starts at dawn
        if(i == k++) snprintf(out, n, "Level %d\tXP %d/%d", g->lvl, g->xp, game_xp_need(g));
        if(i == k++) snprintf(out, n, "HP %d/%d\t%d coins", g->pl.hp, g->pl.maxhp, g->coins);
        if(i == k++) snprintf(out, n, "Attack %d\tDefence %d", game_atk(g), game_def(g));
        if(i == k++) {
            if(g->hone)
                snprintf(out, n, "%s +%d", WPN_NAME[g->wpn], g->hone);
            else
                snprintf(out, n, "%s", WPN_NAME[g->wpn]);
        }
        if(i == k++) {
            if(g->lined)
                snprintf(out, n, "%s +%d", ARM_NAME[g->arm], g->lined);
            else
                snprintf(out, n, "%s", ARM_NAME[g->arm]);
        }
        if(i == k++) snprintf(out, n, "%s", LAMP_NAME[g->lamp]);
        for(int d = 0; d < N_DOOR; d++)
            if(i == k++) {
                static const char* const DOES[N_DOOR] = {
                    "defence +2",
                    "quick step",
                    "fast mend",
                    "crits freeze",
                    "attack +3",
                    "wide light"};
                if(g->relics >> d & 1)
                    snprintf(out, n, "%s\t%s", RELIC_NAME[d], DOES[d]);
                else
                    snprintf(out, n, "Relic %d\tnot found", d + 1);
            }
        for(int e = 1; e < E_COUNT; e++) {
            if(!g->kills[e]) continue;
            if(i == k++) {
                snprintf(out, n, "%s\tx%d", MON_NAME[e], g->kills[e]);
                if(out[0] >= 'a') out[0] -= 32;
            }
        }
        if(i == k++)
            snprintf(
                out,
                n,
                "Day %lu\t%02lu:%02lu",
                (unsigned long)(g->play_ticks / DAY_LEN + 1),
                (unsigned long)(mins / 60 % 24),
                (unsigned long)(mins % 60));
        return k;
    }
    case UI_JOURNAL: {
        static const char* const ST[] = {"", "open", "done"};
        int k = 0;
        for(int t = 0; t < TL_COUNT; t++) {
            int s = tale_done(g, t);
            if(!s && t != TL_MAREN) continue;
            if(i == k++)
                snprintf(
                    out, n, "%s%s\t%s", TALE_NAME[t], g->track == t && s < 2 ? " <" : "", ST[s]);
        }
        return k;
    }
    case UI_CHOICE:
        if(i >= 0 && i < g->opt_n) snprintf(out, n, "%s", g->opt_lbl[i]);
        return g->opt_n;
    case UI_BENCH: {
        // what it makes, then what it takes; menu_select() uses the same order
        if(i == 0) snprintf(out, n, "Stew\tfish, herb");
        if(i == 1) snprintf(out, n, "Tonic\t3 herbs");
        if(i == 2) snprintf(out, n, g->rod ? "Rod\tmade" : "Fishing rod\t4 timber");
        if(i == 3) snprintf(out, n, "Homestone\t5 stone, 2 herb");
        if(i == 4) {
            if(g->hone < 5)
                snprintf(out, n, "Hone blade +%d\t%d iron", g->hone + 1, 2 + g->hone);
            else
                snprintf(out, n, "Blade\tas keen as can be");
        }
        if(i == 5) {
            if(g->lined < 5)
                snprintf(out, n, "Line coat +%d\t%d pelt, 1 iron", g->lined + 1, 2 + g->lined);
            else
                snprintf(out, n, "Coat\tas stout as can be");
        }
        return 6;
    }
    case UI_SHOP: {
        int k = 0, sell = sell_value(g);
        if(i == k++) snprintf(out, n, "Bread, +8 HP\t5c");
        if(i == k++) snprintf(out, n, "Tonic, full HP\t25c");
        if(i == k++) {
            if(g->wpn < 3)
                snprintf(
                    out,
                    n,
                    "%s +%d\t%dc",
                    WPN_NAME[g->wpn + 1],
                    WPN_ATK[g->wpn + 1] - WPN_ATK[g->wpn],
                    WPN_COST[g->wpn + 1]);
            else
                snprintf(out, n, "Weapons: sold out");
        }
        if(i == k++) {
            if(g->arm < 3)
                snprintf(
                    out,
                    n,
                    "%s +%d\t%dc",
                    ARM_NAME[g->arm + 1],
                    ARM_DEF[g->arm + 1] - ARM_DEF[g->arm],
                    ARM_COST[g->arm + 1]);
            else
                snprintf(out, n, "Armour: sold out");
        }
        if(i == k++) {
            if(g->lamp < 2)
                snprintf(out, n, "%s\t%dc", LAMP_NAME[g->lamp + 1], LAMP_COST[g->lamp + 1]);
            else
                snprintf(out, n, "Lamps: sold out");
        }
        if(i == k++) snprintf(out, n, "Sell loot and fish\t+%dc", sell);
        return k;
    }
    case UI_BOARD: {
        uint8_t type, need;
        uint16_t coins, xp;
        if(!g->q_active) {
            quest_offer(g, g->vil_id, &type, &need, &coins, &xp);
            char q[28];
            quest_text(type, need, q, sizeof(q));
            if(i == 0) snprintf(out, n, "Accept: %s", q);
            if(i == 1) snprintf(out, n, "Reward\t%dc, %dxp", coins, xp);
            if(i == 2) snprintf(out, n, "Leave");
            return 3;
        }
        if(quest_have(g) >= g->q_need) {
            if(i == 0) snprintf(out, n, "Claim\t%dc, %dxp", g->q_coins, g->q_xp);
            if(i == 1) snprintf(out, n, "Leave");
            return 2;
        }
        char q[28];
        quest_text(g->q_type, g->q_need, q, sizeof(q));
        if(i == 0) snprintf(out, n, "%s\t%d/%d", q, quest_have(g), g->q_need);
        if(i == 1) snprintf(out, n, "Reward\t%dc, %dxp", g->q_coins, g->q_xp);
        if(i == 2) snprintf(out, n, "Abandon quest");
        if(i == 3) snprintf(out, n, "Leave");
        return 4;
    }
    }
    return 0;
}

const char* game_menu_title(const Game* g) {
    switch(g->ui) {
    case UI_PAUSE:
        return "Paused";
    case UI_BAG:
        return "Bag";
    case UI_HERO:
        return "Hero";
    case UI_SHOP:
        return "Merchant";
    case UI_SETTINGS:
        return "Settings";
    case UI_BOARD:
        return "Notice board";
    case UI_BENCH:
        return "Workbench";
    case UI_JOURNAL:
        return "Journal";
    case UI_CHOICE:
        return g->dlg_name;
    }
    return "";
}

void eat(Game* g, int what) {
    uint8_t* n = what == EAT_TONIC ? &g->tonic : what == EAT_STEW ? &g->stew : &g->bread;
    if(!*n || (g->pl.hp >= g->pl.maxhp && !(what == EAT_TONIC && g->pois))) {
        g->sfx |= SFX_DENY;
        return;
    }
    (*n)--;
    g->pl.hp += what == EAT_TONIC ? 999 : what == EAT_STEW ? 25 : 8;
    if(g->pl.hp > g->pl.maxhp) g->pl.hp = g->pl.maxhp;
    if(what != EAT_BREAD) g->pois = 0;
    int hx, hy;
    game_hero_px(g, &hx, &hy);
    part(g, P_HEART, hx + 2, hy - 4, 0, -1, 20, 0);
    g->sfx |= SFX_EAT;
}

static void craft(Game* g, int c) {
    uint8_t *mat = g->mat, *pelt = &g->loot[L_PELT];
    bool ok = false;
    switch(c) {
    case 0:
        ok = fish_total(g) && mat[M_HERB] && g->stew < 9;
        if(ok) fish_use(g, 1), mat[M_HERB]--, g->stew++;
        break;
    case 1:
        ok = mat[M_HERB] >= 3 && g->tonic < 9;
        if(ok) mat[M_HERB] -= 3, g->tonic++;
        break;
    case 2:
        ok = !g->rod && mat[M_TIMBER] >= 4;
        if(ok) mat[M_TIMBER] -= 4, g->rod = 1;
        break;
    case 3:
        ok = mat[M_STONE] >= 5 && mat[M_HERB] >= 2 && g->stone < 9;
        if(ok) mat[M_STONE] -= 5, mat[M_HERB] -= 2, g->stone++;
        break;
    case 4:
        ok = g->hone < 5 && mat[M_IRON] >= 2 + g->hone;
        if(ok) mat[M_IRON] -= 2 + g->hone, g->hone++;
        break;
    case 5:
        ok = g->lined < 5 && *pelt >= 2 + g->lined && mat[M_IRON];
        if(ok) *pelt -= 2 + g->lined, mat[M_IRON]--, g->lined++;
        break;
    }
    g->sfx |= ok ? SFX_BUY : SFX_DENY;
    if(ok) g->want_save = true;
}

static bool pay(Game* g, int cost) {
    if(g->coins < cost) {
        g->sfx |= SFX_DENY;
        return false;
    }
    g->coins -= cost;
    g->sfx |= SFX_BUY;
    return true;
}

static void menu_select(Game* g) {
    int c = g->cursor;
    switch(g->ui) {
    case UI_TITLE:
        if(g->has_save && c == 0) {
            g->ui = UI_PLAY;
        } else {
            bool had = g->has_save;
            uint16_t opt = g->opt;
            uint32_t seed = rnd(g) ^ g->tick;
            for(int k = 0; k < 12 && !world_sound(seed); k++)
                seed = rnd(g); // well settled, and every lair in its own region
            game_new(g, seed);
            g->has_save = had;
            g->opt = opt;
            g->ui = UI_PLAY;
            g->want_save = true;
        }
        g->banner_t = 60;
        snprintf(g->banner, sizeof(g->banner), "Duskwick");
        g->in_village = true;
        break;
    case UI_PAUSE:
        if(c == 0)
            g->ui = UI_PLAY;
        else if(c == 1)
            game_set_idle(g, !g->idle, NULL), g->ui = UI_PLAY;
        else if(c == 2)
            g->ui = UI_BAG;
        else if(c == 3)
            g->ui = UI_HERO;
        else if(c == 4)
            g->ui = UI_JOURNAL;
        else if(c == 5)
            g->ui = UI_MAP;
        else if(c == 6)
            g->ui = UI_SETTINGS;
        else {
            g->want_save = true;
            g->quit = true;
        }
        if(c >= 2 && c <= 6) g->cursor = 0;
        break;
    case UI_JOURNAL:
        for(int t = 0, k = 0; t < TL_COUNT; t++) {
            if(!tale_done(g, t) && t != TL_MAREN) continue;
            if(k++ != c) continue;
            if(tale_done(g, t) < 2) g->track = t;
            tale_log(g, t);
            break;
        }
        break;
    case UI_CHOICE:
        tale_answer(g, c);
        break;
    case UI_BENCH:
        craft(g, c);
        break;
    case UI_SETTINGS:
        if(c < N_SETTING) {
            g->opt ^= SETTING[c].bit;
            g->opt_dirty = true;
            g->sfx |= SFX_MENU;
        } else {
            snprintf(g->dlg_name, sizeof(g->dlg_name), "Controls");
            snprintf(g->dlg_text, sizeof(g->dlg_text), "%s", CONTROLS);
            g->dlg_page = 0, g->dlg_pages = 1, g->dlg_ret = UI_SETTINGS, g->opt_n = 0;
            g->ui = UI_TALK;
        }
        break;
    case UI_BAG:
        if(c < 3)
            eat(g, c == 0 ? EAT_BREAD : c == 1 ? EAT_STEW : EAT_TONIC);
        else if(c == 3 && g->stone) {
            g->stone--;
            go_home(g);
            g->ui = UI_PLAY;
            g->want_save = true;
            g->sfx |= SFX_LEVEL;
        } else if(c == 4 && g->pet) {
            char b[48];
            snprintf(b, sizeof(b), "THE %s RUNS FREE", PET_NAME[g->pet]);
            toast(g, b);
            g->pet = PET_NONE;
            g->ui = UI_PLAY;
        } else
            g->sfx |= SFX_DENY;
        break;
    case UI_SHOP:
        if(c == 0 && g->bread < 9 && pay(g, 5))
            g->bread++;
        else if(c == 1 && g->tonic < 9 && pay(g, 25))
            g->tonic++;
        else if(c == 2 && g->wpn < 3 && pay(g, WPN_COST[g->wpn + 1]))
            g->wpn++;
        else if(c == 3 && g->arm < 3 && pay(g, ARM_COST[g->arm + 1]))
            g->arm++;
        else if(c == 4 && g->lamp < 2 && pay(g, LAMP_COST[g->lamp + 1]))
            g->lamp++;
        else if(c == 5) {
            int sell = sell_value(g);
            memset(g->loot, 0, sizeof(g->loot));
            memset(g->fish, 0, sizeof(g->fish));
            if(sell)
                g->coins = g->coins + sell > 60000 ? 60000 : g->coins + sell, g->sfx |= SFX_COIN;
            else
                g->sfx |= SFX_DENY;
        } else if(c <= 4)
            g->sfx |= SFX_DENY;
        if(g->sfx & SFX_BUY) g->want_save = true;
        break;
    case UI_BOARD:
        if(!g->q_active) {
            if(c == 0) {
                quest_offer(g, g->vil_id, &g->q_type, &g->q_need, &g->q_coins, &g->q_xp);
                g->q_active = 1, g->q_have = 0;
                g->sfx |= SFX_QUEST;
                g->ui = UI_PLAY;
            } else if(c == 2)
                g->ui = UI_PLAY;
        } else if(quest_have(g) >= g->q_need) {
            if(c == 0) {
                if(g->q_type == Q_FISH)
                    fish_use(g, g->q_need);
                else if(g->q_type >= Q_GATHER && g->q_type < Q_FISH)
                    g->mat[g->q_type - Q_GATHER] -= g->q_need;
                g->coins += g->q_coins;
                g->xp += g->q_xp;
                g->q_active = 0;
                g->q_count++;
                g->sfx |= SFX_COIN | SFX_QUEST;
                toast(g, "REWARD CLAIMED");
                level_check(g);
                g->want_save = true;
            }
            g->ui = UI_PLAY;
        } else {
            if(c == 2) g->q_active = 0, g->q_count++;
            if(c >= 2) g->ui = UI_PLAY;
        }
        break;
    }
}

void game_key(Game* g, uint8_t key, uint8_t type) {
    if(key <= K_LEFT) {
        if(type == KT_PRESS) g->held |= 1 << key;
        if(type == KT_RELEASE) g->held &= ~(1 << key);
    }
    if(key == K_BACK && type == KT_LONG && g->ui != UI_TITLE) {
        g->want_save = true;
        g->quit = true;
        return;
    }
    bool press = type == KT_PRESS, nav = press || type == KT_REPEAT;
    switch(g->ui) {
    case UI_PLAY:
        if(g->idle && (key <= K_LEFT || key == K_OK) && press)
            game_set_idle(g, false, NULL); // you take over
        if(key <= K_LEFT && press)
            g->queued = key_face(key);
        else if(key == K_OK && press)
            action(g);
        else if(key == K_OK && type == KT_LONG)
            eat(g, EAT_BREAD);
        else if(key == K_BACK && press)
            g->ui = UI_PAUSE, g->cursor = 0, g->sfx |= SFX_MENU;
        return;
    case UI_TALK:
        if(key == K_OK && press) {
            if(g->dlg_page + 1 < g->dlg_pages)
                g->dlg_page++;
            else if(g->opt_n)
                g->ui = UI_CHOICE, g->cursor = 0;
            else
                g->ui = g->dlg_ret;
        } else if(key == K_BACK && press && !g->opt_n)
            g->ui = g->dlg_ret;
        return;
    case UI_DEAD:
        if(key == K_OK && press) wake(g);
        return;
    case UI_MAP:
        if((key == K_OK || key == K_BACK) && press) g->ui = UI_PAUSE, g->cursor = 5;
        return;
    }
    int n = game_menu(g, -1, NULL, 0);
    if(n <= 0) return;
    if((key == K_UP || key == K_DOWN) && nav) {
        g->cursor = (g->cursor + (key == K_UP ? n - 1 : 1)) % n;
        g->sfx |= SFX_MENU;
    } else if(key == K_OK && press) {
        menu_select(g);
    } else if(
        g->ui == UI_SETTINGS && (key == K_LEFT || key == K_RIGHT) && press &&
        g->cursor < N_SETTING) {
        menu_select(g);
    } else if(key == K_BACK && press) {
        if(g->ui == UI_BAG || g->ui == UI_HERO || g->ui == UI_JOURNAL || g->ui == UI_SETTINGS) {
            g->cursor = g->ui == UI_BAG ? 2 : g->ui == UI_HERO ? 3 : g->ui == UI_JOURNAL ? 4 : 6;
            g->ui = UI_PAUSE;
        } else if(g->ui == UI_CHOICE) // read it again: a tale wants an answer
            g->ui = UI_TALK, g->dlg_page = 0;
        else if(g->ui != UI_TITLE)
            g->ui = UI_PLAY;
        else
            g->quit = true;
    }
}

// ---------------------------------------------------------------- saves

#define PUT(v, sz)                                \
    do {                                          \
        uint32_t _v = (uint32_t)(v);              \
        for(int _i = 0; _i < (sz); _i++)          \
            buf[o++] = (uint8_t)(_v >> (8 * _i)); \
    } while(0)
#define GET(dst, sz)                              \
    do {                                          \
        uint32_t _v = 0;                          \
        for(int _i = 0; _i < (sz); _i++)          \
            _v |= (uint32_t)buf[o++] << (8 * _i); \
        dst = _v;                                 \
    } while(0)

// The fields 1.1 added, after everything 1.0 saved. One list, walked by both the writer and the reader, so
// the two cannot drift apart. X(field, bytes)
#define SAVE_MORE(X)                         \
    for(int i = L_BONE; i < L_COUNT; i++)    \
        X(loot[i], 1);                       \
    for(int i = E_CRITTER; i < E_COUNT; i++) \
        X(kills[i], 2);                      \
    for(int i = 0; i < M_COUNT; i++)         \
        X(mat[i], 1);                        \
    for(int i = 0; i < F_COUNT; i++)         \
        X(fish[i], 1);                       \
    for(int i = 0; i < F_COUNT; i++)         \
        X(best[i], 1);                       \
    for(int i = 0; i < TL_COUNT; i++)        \
        X(stage[i], 1);                      \
    X(rod, 1);                               \
    X(stew, 1);                              \
    X(stone, 1);                             \
    X(hone, 1);                              \
    X(lined, 1);                             \
    X(relics, 1);                            \
    X(pet, 1);                               \
    X(track, 1);                             \
    X(flags, 4)

#define SAVE_LEN1 196
#define SAVE_LEN2 \
    (SAVE_LEN1 + 4 + 2 * (E_COUNT - E_CRITTER) + M_COUNT + 2 * F_COUNT + TL_COUNT + 8 + 4)

int game_save(const Game* g, uint8_t* buf) {
    int o = 0;
    PUT(SAVE_MAGIC2, 4);
    PUT(g->seed, 4);
    PUT(g->clock, 2);
    PUT(g->play_ticks, 4);
    PUT(g->dun ? g->out_x : g->pl.x, 2); // from inside a dungeon, back to its door
    PUT(g->dun ? g->out_y : g->pl.y, 2);
    PUT(g->pl.face, 1);
    PUT(g->pl.hp, 2);
    PUT(g->pl.maxhp, 2);
    PUT(g->lvl, 1);
    PUT(g->wpn, 1);
    PUT(g->arm, 1);
    PUT(g->lamp, 1);
    PUT(g->bread, 1);
    PUT(g->tonic, 1);
    PUT(g->xp, 2);
    PUT(g->coins, 2);
    for(int i = 0; i < L_BONE; i++)
        PUT(g->loot[i], 1);
    for(int i = 0; i < E_CRITTER; i++)
        PUT(g->kills[i], 2);
    PUT(g->home_x, 2);
    PUT(g->home_y, 2);
    PUT(g->q_active, 1);
    PUT(g->q_type, 1);
    PUT(g->q_need, 1);
    PUT(g->q_have, 1);
    PUT(g->q_coins, 2);
    PUT(g->q_xp, 2);
    PUT(g->q_count, 2);
    PUT(g->rain, 1);
    PUT(g->rain_t, 2);
    for(int i = 0; i < 128; i++)
        PUT(g->explored[i], 1);
#define X(f, sz) PUT(g->f, sz)
    SAVE_MORE(X);
#undef X
    uint16_t sum = 0;
    for(int i = 0; i < o; i++)
        sum = sum * 31 + buf[i];
    PUT(sum, 2);
    return o;
}

bool game_load(Game* g, const uint8_t* buf, int len) {
    int o = 0;
    uint32_t magic;
    if(len < 8) return false;
    GET(magic, 4);
    if(magic != SAVE_MAGIC && magic != SAVE_MAGIC2) return false;
    if(len < (magic == SAVE_MAGIC ? SAVE_LEN1 : SAVE_LEN2)) return false;
    Game* t = g; // fill a fresh game, then copy fields
    uint32_t seed;
    GET(seed, 4);
    game_new(t, seed); // settings are not part of the save: the device sets g->opt after loading
    GET(t->clock, 2);
    GET(t->play_ticks, 4);
    GET(t->pl.x, 2);
    GET(t->pl.y, 2);
    GET(t->pl.face, 1);
    GET(t->pl.hp, 2);
    GET(t->pl.maxhp, 2);
    GET(t->lvl, 1);
    GET(t->wpn, 1);
    GET(t->arm, 1);
    GET(t->lamp, 1);
    GET(t->bread, 1);
    GET(t->tonic, 1);
    GET(t->xp, 2);
    GET(t->coins, 2);
    for(int i = 0; i < L_BONE; i++)
        GET(t->loot[i], 1);
    for(int i = 0; i < E_CRITTER; i++)
        GET(t->kills[i], 2);
    GET(t->home_x, 2);
    GET(t->home_y, 2);
    GET(t->q_active, 1);
    GET(t->q_type, 1);
    GET(t->q_need, 1);
    GET(t->q_have, 1);
    GET(t->q_coins, 2);
    GET(t->q_xp, 2);
    GET(t->q_count, 2);
    GET(t->rain, 1);
    GET(t->rain_t, 2);
    for(int i = 0; i < 128; i++)
        GET(t->explored[i], 1);
#define X(f, sz) GET(t->f, sz)
    if(magic == SAVE_MAGIC2) {
        SAVE_MORE(X);
    }
#undef X
    uint16_t sum = 0, want;
    for(int i = 0; i < o; i++)
        sum = sum * 31 + buf[i];
    GET(want, 2);
    if(sum != want || t->wpn > 3 || t->arm > 3 || t->lamp > 2 || t->lvl < 1 ||
       t->clock >= DAY_LEN || t->pl.x < 1 || t->pl.y < 1 || t->pl.x >= WORLD - 1 ||
       t->pl.y >= WORLD - 1 || t->pl.face > 3 || t->pl.maxhp < 1 || t->pet >= PET_COUNT ||
       t->track >= TL_COUNT || t->q_type >= Q_DELVE + N_DOOR) {
        game_new(g, 1);
        return false;
    }
    if(t->pl.hp < 1) t->pl.hp = 1;
    // the island has changed since 1.0: if something now stands where the hero did, wake at the well
    if(tile_blocks(world_tile(t->seed, t->pl.x, t->pl.y))) {
        if(tile_blocks(world_tile(t->seed, t->home_x, t->home_y))) {
            Village v;
            tale_village(t->seed, N_MAREN, &v);
            t->home_x = v.x, t->home_y = v.y + ((v.mirror & 2) ? -1 : 1);
        }
        go_home(t);
    }
    t->pt.x = t->pl.x, t->pt.y = t->pl.y;
    t->region = region_at(t->seed, t->pl.x, t->pl.y);
    t->has_save = true;
    return true;
}
