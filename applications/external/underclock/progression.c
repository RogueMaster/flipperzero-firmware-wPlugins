#include "game.h"

int uc_floor_count(UcDifficulty difficulty) {
    switch(difficulty) {
    case UcOverclock:
        return 3;
    case UcGauntlet:
        return 1;
    default:
        return UC_FLOORS;
    }
}

UcType uc_cycle_boss(int cycle) {
    static const UcType rotation[] = {UcFurnace, UcSwitchboard, UcBreaker};
    return rotation[cycle > 0 ? (cycle - 1) % 3 : 0];
}

int uc_repair_amount(const UcGame* g) {
    return g->difficulty == UcStandard ? 2 : 1;
}

int uc_reload_turns(const UcGame* g) {
    return g->reload + (uc_workshop_cycle(g) > UC_WIN_CYCLE ? 2 : 0);
}

int uc_workshop_cycle(const UcGame* g) {
    // The Gauntlet workshop opens after picking the next cycle's core.
    return g->cycle + (g->cycle_service ? 1 : 0);
}

int uc_power_cap(int cycle) {
    return 2 + (cycle - 1) / 2;
}

const char* uc_rank(const UcGame* g) {
    // Gauntlet has only six lifts and very few ordinary bots to score on.
    static const uint32_t target[] = {6000, 4600, 2000};
    uint32_t best = target[g->difficulty];
    if(g->score >= best) return "S";
    if(g->score >= best * 3 / 4) return "A";
    if(g->score >= best / 2) return "B";
    if(g->score >= best / 4) return "C";
    return "D";
}

int uc_reach_cap(UcTool tool) {
    switch(tool) {
    case UcBlast:
        return 3;
    case UcBlink:
        return 5;
    default:
        return UC_W - 1;
    }
}

int uc_price(const UcGame* g, UcItem item) {
    switch(item) {
    case UcRepair:
        return 2;
    case UcPower:
        return 2 * g->power + 1;
    case UcShove:
        return 2;
    case UcHull:
        return 4 + 2 * (g->max_hp - 6);
    case UcReach:
        return g->reach < 2 ? 2 : g->reach;
    case UcCoolant:
        return 3 + 2 * (4 - g->reload);
    case UcMod:
        return 3;
    case UcOverkill:
        return 2;
    case UcReactor:
        return 4;
    default:
        return 0;
    }
}

bool uc_item_maxed(const UcGame* g, UcItem item) {
    switch(item) {
    case UcRepair:
        return g->repair_used || g->hp == g->max_hp;
    case UcPower:
        return g->power >= uc_power_cap(uc_workshop_cycle(g));
    case UcShove:
        return g->shove != 0;
    case UcHull:
        return g->max_hp >= UC_MAX_HP;
    case UcReach:
        return g->reach >= uc_reach_cap(g->tool);
    case UcCoolant:
        return g->reload <= 1;
    case UcMod:
        return g->mod;
    case UcOverkill:
        return g->overkill;
    case UcReactor:
        return g->reactor;
    default:
        return true;
    }
}

bool uc_can_buy(const UcGame* g, UcItem item) {
    return g->phase == UcShop && !uc_item_maxed(g, item) && g->scrap >= uc_price(g, item);
}

static void repair_hull(UcGame* g) {
    g->hp += uc_repair_amount(g);
    if(g->hp > g->max_hp) g->hp = g->max_hp;
}

bool uc_buy(UcGame* g, UcItem item) {
    if(!uc_can_buy(g, item)) {
        if(g->phase == UcShop) g->event = UcNoSale;
        return false;
    }
    g->scrap -= uc_price(g, item);
    g->event = item == UcRepair ? UcRepaired : UcUpgraded;
    switch(item) {
    case UcRepair:
        repair_hull(g);
        g->repair_used = true;
        break;
    case UcPower:
        ++g->power;
        break;
    case UcShove:
        g->shove = 1;
        break;
    case UcHull:
        ++g->max_hp;
        break;
    case UcReach:
        ++g->reach;
        break;
    case UcCoolant:
        --g->reload;
        if(g->cooldown > uc_reload_turns(g)) g->cooldown = uc_reload_turns(g);
        break;
    case UcMod:
        g->mod = true;
        break;
    case UcOverkill:
        g->overkill = true;
        break;
    case UcReactor:
        g->reactor = true;
        break;
    default:
        return false;
    }
    return true;
}

static void enter_floor(UcGame* g) {
    g->phase = UcPlaying;
    g->cooldown = 0;
    g->repair_used = false;
    g->cycle_service = false;
    uc_generate(g);
    g->event = UcReady;
}

void uc_descend(UcGame* g) {
    if(g->phase != UcShop) return;
    if(g->cycle_service) {
        ++g->cycle;
        g->floor = 1;
    } else {
        ++g->floor;
    }
    enter_floor(g);
}

bool uc_can_take_core(const UcGame* g, UcCore core) {
    if(g->phase != UcWon) return false;
    switch(core) {
    case UcDrive:
        return g->power < uc_power_cap(g->cycle + 1);
    case UcCounter:
        return true;
    case UcPlating:
        return g->max_hp < UC_MAX_HP || g->hp < g->max_hp;
    default:
        return false;
    }
}

void uc_take_core(UcGame* g, UcCore core) {
    if(!uc_can_take_core(g, core)) return;
    switch(core) {
    case UcDrive:
        ++g->power;
        break;
    case UcPlating:
        if(g->max_hp < UC_MAX_HP) ++g->max_hp;
        repair_hull(g);
        break;
    case UcCounter:
        g->counter += 2;
        break;
    default:
        return;
    }
    if(g->difficulty == UcGauntlet) {
        g->cycle_service = true;
        g->phase = UcShop;
        g->repair_used = false;
    } else {
        ++g->cycle;
        g->floor = 1;
        enter_floor(g);
    }
}
