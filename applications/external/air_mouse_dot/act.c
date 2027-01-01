/* What the buttons do on each kind of device, and the little command language. */
#include "aim.h"
#include <string.h>

#define CTRL  1
#define SHIFT 2
#define ALT   4
#define GUI   8

static bool apple_touch(int t) {
    return t == DvIphone || t == DvIpad;
}
static bool droid(int t) {
    return t == DvAndroid || t == DvFire || t == DvShield;
}
bool act_combo(int t, int act, AimCombo* c) {
    bool ios = apple_touch(t), an = droid(t), mac = t == DvMac;
    *c = (AimCombo){0, 0, 0};
#define USE(u)    return c->use = (u), true
#define KEY(m, k) return c->mod = (m), c->key = (k), true
    switch(act) {
    case AcVolUp:
        USE(0xE9);
    case AcVolDown:
        USE(0xEA);
    case AcMute:
        USE(0xE2);
    case AcPlay:
        USE(0xCD);
    case AcNext:
        USE(t == DvFire ? 0xB3 : 0xB5); /* Fire TV remotes send fast forward and rewind */
    case AcPrev:
        USE(t == DvFire ? 0xB4 : 0xB6);
    case AcHome:
        if(an) USE(0x223);
        if(ios) KEY(GUI, 0x0B); /* cmd H */
        if(mac) KEY(0, 0x44); /* F11 */
        KEY(GUI, 0);
    case AcBack:
        if(an) USE(0x224);
        if(ios || mac) KEY(GUI, 0x2F); /* cmd [ */
        KEY(ALT, 0x50);
    case AcRecents:
        if(t == DvFire || t == DvShield) USE(0x223);
        if(ios) KEY(GUI, 0x2B);
        if(mac) KEY(CTRL, 0x52);
        KEY(GUI, 0x2B); /* Windows and Android both use this one */
    case AcKeyboard:
        if(ios) USE(0x1AE);
        if(mac) KEY(GUI | ALT, 0x3E);
        if(an) return false; /* handled as a click */
        KEY(CTRL | GUI, 0x12);
    case AcNotif:
        if(t == DvAndroid || t == DvWindows) KEY(GUI, 0x11);
        return false;
    case AcShot:
        if(ios) KEY(GUI | SHIFT, 0x20);
        if(mac) KEY(GUI | SHIFT, 0x21);
        if(an) KEY(0, 0x46);
        KEY(GUI | SHIFT, 0x16);
    case AcSearch:
        if(t == DvAndroid)
            KEY(GUI, 0x09); /* the phone's own search; the search key opens Google */
        if(an) USE(0x221);
        if(ios || mac) KEY(GUI, 0x2C);
        KEY(GUI, 0x16);
    case AcSwitch:
        if(ios || mac) KEY(GUI, 0x2B);
        KEY(ALT, 0x2B);
    case AcDesktop:
        if(an) USE(0x223);
        if(ios) KEY(GUI, 0x0B);
        if(mac) KEY(0, 0x44);
        KEY(GUI, 0x07);
    case AcMenu:
        if(an) USE(0x40);
        KEY(0, 0x65);
    case AcLock:
        if(ios || t == DvFire || t == DvShield) USE(0x30);
        if(mac) KEY(GUI | CTRL, 0x14);
        KEY(GUI, 0x0F);
    case AcEnter:
        KEY(0, 0x28);
    }
    return false;
}
const char* aim_act_name(const Aim* a, uint16_t act) {
    static const char* const n[AcCount] = {"-",     "Click", "R clk",  "Mid",  "x2",   "Scr +",
                                           "Scr -", "Vol +", "Vol -",  "Mute", "Play", "Next",
                                           "Prev",  "Home",  "Back",   "Apps", "KB",   "Notif",
                                           "Shot",  "Find",  "Swap",   "Desk", "Menu", "Lock",
                                           "Enter", "Mode",  "Line up"};
    if(act < AcCount) {
        if(act == AcLock && (a->d->type == DvFire || a->d->type == DvShield)) return "Power";
        return n[act];
    }
    for(int i = 0; i < a->cmds; i++)
        if(aim_hash(a->cmd[i].name) == act) return a->cmd[i].name;
    return "gone";
}
uint16_t aim_hash(const char* s) {
    uint32_t h = 2166136261u;
    while(*s)
        h = (h ^ (uint8_t)*s++) * 16777619u;
    return ACT_CMD + (h ^ h >> 16) % (0xFFFF - ACT_CMD);
}
void aim_defaults(AimDev* d) {
    static const uint8_t t[DvCount][SlCount] = {
        /* up, down, left, right, back, then the same five with Back held */
        [DvIphone] =
            {AcScrollUp,
             AcScrollDown,
             AcKeyboard,
             AcHome,
             AcRight,
             AcVolUp,
             AcVolDown,
             AcSwitch,
             AcShot,
             AcSync},
        [DvIpad] =
            {AcScrollUp,
             AcScrollDown,
             AcKeyboard,
             AcHome,
             AcRight,
             AcVolUp,
             AcVolDown,
             AcSwitch,
             AcShot,
             AcSync},
        [DvAndroid] =
            {AcScrollUp,
             AcScrollDown,
             AcHome,
             AcRecents,
             AcBack,
             AcVolUp,
             AcVolDown,
             AcNotif,
             AcShot,
             AcSync},
        [DvFire] =
            {AcScrollUp,
             AcScrollDown,
             AcHome,
             AcPlay,
             AcBack,
             AcVolUp,
             AcVolDown,
             AcHome,
             AcPlay,
             AcMode},
        [DvShield] =
            {AcScrollUp,
             AcScrollDown,
             AcHome,
             AcPlay,
             AcBack,
             AcVolUp,
             AcVolDown,
             AcHome,
             AcPlay,
             AcMode},
        [DvWindows] =
            {AcScrollUp,
             AcScrollDown,
             AcKeyboard,
             AcDouble,
             AcRight,
             AcVolUp,
             AcVolDown,
             AcSwitch,
             AcDesktop,
             AcPlay},
        [DvMac] =
            {AcScrollUp,
             AcScrollDown,
             AcKeyboard,
             AcDouble,
             AcRight,
             AcVolUp,
             AcVolDown,
             AcSwitch,
             AcDesktop,
             AcPlay},
        [DvOther] =
            {AcScrollUp,
             AcScrollDown,
             AcEnter,
             AcDouble,
             AcRight,
             AcVolUp,
             AcVolDown,
             AcSwitch,
             AcBack,
             AcPlay},
    };
    for(int i = 0; i < SlCount; i++)
        d->slot[i] = t[d->type % DvCount][i];
}

/* ---- keys go out one at a time from a queue ---- */
static int room(const Aim* a) {
    return 63 - ((a->oh - a->ot) & 63);
}
void act_op(Aim* a, uint8_t mod, uint8_t key, uint16_t use, uint16_t hold, uint16_t gap) {
    if(room(a) < 1) return;
    a->oq[a->oh] = (AimOp){mod, key, use, hold, gap};
    a->oh = (a->oh + 1) & 63;
}
static bool ascii(char c, uint8_t* mod, uint8_t* key) { /* US layout */
    static const char lo[] = "\n\x1b\b\t -=[]\\\0;'`,./", hi[] = "\0\0\0\0\0_+{}|\0:\"~<>?";
    *mod = 0;
    if(c >= 'a' && c <= 'z') return *key = 4 + c - 'a', true;
    if(c >= 'A' && c <= 'Z') return *mod = SHIFT, *key = 4 + c - 'A', true;
    if(c >= '1' && c <= '9') return *key = 0x1E + c - '1', true;
    if(c == '0') return *key = 0x27, true;
    static const char num[] = "!@#$%^&*()";
    const char* p = c ? strchr(num, c) : NULL;
    if(p) return *mod = SHIFT, *key = 0x1E + (p - num), true;
    for(int i = 0; i < 17; i++) {
        if(c && lo[i] == c) return *key = 0x28 + i, true;
        if(c && hi[i] == c) return *mod = SHIFT, *key = 0x28 + i, true;
    }
    return false;
}
static bool same(const char* p, int n, const char* w) {
    for(int i = 0; i < n; i++) {
        char c = p[i] >= 'A' && p[i] <= 'Z' ? p[i] + 32 : p[i];
        if(!w[i] || w[i] != c) return false;
    }
    return w[n] == 0;
}
static uint8_t key_word(const char* p, int n, uint8_t* mod) {
    static const struct {
        const char* w;
        uint8_t mod, key;
    } t[] = {{"ctrl", CTRL, 0},   {"shift", SHIFT, 0},    {"alt", ALT, 0},   {"opt", ALT, 0},
             {"win", GUI, 0},     {"cmd", GUI, 0},        {"meta", GUI, 0},  {"enter", 0, 0x28},
             {"esc", 0, 0x29},    {"backspace", 0, 0x2A}, {"tab", 0, 0x2B},  {"space", 0, 0x2C},
             {"print", 0, 0x46},  {"insert", 0, 0x49},    {"home", 0, 0x4A}, {"pgup", 0, 0x4B},
             {"delete", 0, 0x4C}, {"end", 0, 0x4D},       {"pgdn", 0, 0x4E}, {"right", 0, 0x4F},
             {"left", 0, 0x50},   {"down", 0, 0x51},      {"up", 0, 0x52}};
    for(unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++)
        if(same(p, n, t[i].w)) {
            *mod |= t[i].mod;
            return t[i].key;
        }
    if((p[0] == 'f' || p[0] == 'F') && n > 1 && n < 4) {
        int f = 0;
        for(int i = 1; i < n; i++)
            f = p[i] >= '0' && p[i] <= '9' ? f * 10 + p[i] - '0' : 99;
        if(f >= 1 && f <= 12) return 0x39 + f;
    }
    uint8_t m = 0, k = 0;
    if(n == 1 && ascii(p[0] >= 'A' && p[0] <= 'Z' ? p[0] + 32 : p[0], &m, &k)) *mod |= m;
    return k;
}
static void put_keys(Aim* a, const char* p, const char* end) {
    uint8_t mod = 0, key = 0;
    while(p < end) {
        const char* q = p;
        while(q < end && (*q != '+' || q == p))
            q++;
        uint8_t k = key_word(p, q - p, &mod);
        if(k) key = k;
        p = q + 1;
    }
    if(mod || key) act_op(a, mod, key, 0, 60, 60);
}
static void put_act(Aim* a, int act, int gap) {
    AimCombo c;
    if(act_combo(a->d->type, act, &c)) act_op(a, c.mod, c.key, c.use, 50, gap);
}
void aim_run(Aim* a, const char* s) {
    strncpy(a->prog, s, sizeof(a->prog) - 1);
    a->prog[sizeof(a->prog) - 1] = 0;
    a->pc = a->prog;
    a->verb = 0;
}
/* turns the next bit of the running command into key presses */
enum {
    VNone,
    VText,
    VLine
};
static void refill(Aim* a) {
    int t = a->d->type;
    while(a->pc && room(a) > 8) {
        const char* p = a->pc;
        if(a->verb) { /* typing */
            if(*p && *p != ';') {
                uint8_t m, k;
                if(ascii(*p, &m, &k)) act_op(a, m, k, 0, 25, 15);
                a->pc++;
                continue;
            }
            if(a->verb == VLine) {
                act_op(a, 0, 0, 0, 0, 900); /* give the search a moment */
                act_op(a, 0, 0x28, 0, 50, 300);
            }
            a->verb = VNone;
        }
        while(*p == ' ' || *p == ';')
            p++;
        if(!*p) {
            a->pc = NULL;
            break;
        }
        const char* w = p;
        while(*p && *p != ' ' && *p != ';')
            p++;
        int n = p - w;
        while(*p == ' ')
            p++;
        const char* e = p;
        while(*e && *e != ';')
            e++;
        const char* e2 = e;
        while(e2 > p && e2[-1] == ' ')
            e2--;
        a->pc = e;
        if(same(w, n, "type"))
            a->pc = p, a->verb = VText;
        else if(same(w, n, "keys"))
            put_keys(a, p, e2);
        else if(same(w, n, "wait")) {
            int ms = 0;
            while(p < e2 && *p >= '0' && *p <= '9' && ms < 10000)
                ms = ms * 10 + *p++ - '0';
            act_op(a, 0, 0, 0, 0, ms > 20000 ? 20000 : ms);
        } else if(same(w, n, "app")) { /* find it by name, open the first hit */
            if(droid(t)) {
                put_act(a, AcHome, 700);
                put_act(a, AcSearch, 1500);
                a->pc = p,
                a->verb =
                    t == DvAndroid ?
                        VText :
                        VLine; /* phone: stop at the results, Enter could turn it into a web search */
                continue;
            }
            if(t == DvMac || apple_touch(t))
                act_op(a, GUI, 0x2C, 0, 50, 700);
            else
                act_op(a, GUI, 0, 0, 60, 900);
            a->pc = p, a->verb = VLine;
        } else if(same(w, n, "run")) {
            act_op(a, GUI, 0x15, 0, 60, 600);
            a->pc = p, a->verb = VLine;
        } else if(same(w, n, "web")) {
            if(droid(t)) {
                act_op(a, GUI, 0x05, 0, 60, 2000); /* browser */
                act_op(a, CTRL, 0x0F, 0, 60, 400); /* address bar */
            } else if(t == DvMac || apple_touch(t))
                act_op(a, GUI, 0x2C, 0, 50, 700);
            else
                act_op(a, GUI, 0x15, 0, 60, 600);
            a->pc = p, a->verb = VLine;
        } else if(same(w, n, "press")) {
            static const struct {
                const char* w;
                uint8_t act;
            } m[] = {
                {"play", AcPlay},
                {"next", AcNext},
                {"prev", AcPrev},
                {"mute", AcMute},
                {"volup", AcVolUp},
                {"voldown", AcVolDown},
                {"home", AcHome},
                {"back", AcBack},
                {"apps", AcRecents},
                {"search", AcSearch},
                {"menu", AcMenu},
                {"lock", AcLock},
                {"power", AcLock},
                {"notifications", AcNotif},
                {"screenshot", AcShot},
                {"desktop", AcDesktop},
                {"switch", AcSwitch},
                {"keyboard", AcKeyboard}};
            for(unsigned i = 0; i < sizeof(m) / sizeof(m[0]); i++)
                if(same(p, e2 - p, m[i].w)) put_act(a, m[i].act, 100);
        }
    }
}
void act_tick(Aim* a, float dt) {
    if(a->pc) refill(a);
    if(a->ot == a->oh) return;
    a->owait -= dt;
    if(a->owait > 0) return;
    const AimOp* o = &a->oq[a->ot];
    if(a->ostage == 0) {
        a->ostage = 1; /* down */
        a->owait = o->hold * 0.001f;
    } else if(a->ostage == 1) {
        a->ostage = 2; /* up, pause */
        a->owait = o->gap * 0.001f;
    } else {
        a->ostage = 0;
        a->owait = 0;
        a->ot = (a->ot + 1) & 63;
    }
}

/* ---- commands.txt ---- */
const char cmd_default_text[] =
    "# Air Mouse commands. One per line:  Name = what to do\n"
    "# app NAME    find an app by name and open it\n"
    "# web ADDRESS open a page\n"
    "# run THING   Windows Run box\n"
    "# type TEXT   type it          keys ctrl+shift+esc   press keys\n"
    "# wait 500    milliseconds     press home            play next prev mute volup voldown\n"
    "#   home back apps search menu lock power notifications screenshot desktop switch keyboard\n"
    "# Join steps with ;   Names up to 15 letters, steps up to 83, 24 commands per device.\n"
    "\n[windows]\n"
    "Bambu Studio = app Bambu Studio\n"
    "Claude = app Claude\n"
    "Steam TV = run steam://open/bigpicture\n"
    "Close window = keys alt+f4\n"
    "Full screen = keys f11\n"
    "Snip = keys win+shift+s\n"
    "Projector = keys win+p\n"
    "Cast to a TV = keys win+k\n"
    "Task manager = keys ctrl+shift+esc\n"
    "Lock PC = keys win+l\n"
    "\n[android]\n"
    "Claude = app Claude\n"
    "Bambu Handy = app Bambu Handy\n"
    "Steam Link = app Steam Link\n"
    "YouTube = web youtube.com\n"
    "Lock = press lock\n"
    "\n[firetv]\n"
    "Home = press home\n"
    "Menu = press menu\n"
    "Search = press search\n"
    "Play or pause = press play\n"
    "Sleep = press power\n"
    "\n[shield]\n"
    "Home = press home\n"
    "Menu = press menu\n"
    "Search = press search\n"
    "Steam Link = app Steam Link\n"
    "Sleep = press power\n"
    "\n[iphone]\n"
    "Claude = app Claude\n"
    "Bambu Handy = app Bambu Handy\n"
    "Steam Link = app Steam Link\n"
    "\n[ipad]\n"
    "Claude = app Claude\n"
    "Bambu Handy = app Bambu Handy\n"
    "Steam Link = app Steam Link\n"
    "\n[mac]\n"
    "Claude = app Claude\n"
    "Bambu Studio = app Bambu Studio\n"
    "Steam TV = web steam://open/bigpicture\n"
    "\n[other]\n"
    "Full screen = keys f11\n";
void cmd_line(Aim* a, CmdRead* r, char* s) {
    static const char* const sec[DvCount] = {
        "iphone", "ipad", "android", "firetv", "shield", "windows", "mac", "other"};
    int n = strlen(s);
    while(n && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = 0;
    while(*s == ' ' || *s == '\t')
        s++, n--;
    if(!*s || *s == '#') return;
    if(*s == '[') {
        char* e = strchr(s, ']');
        r->on = e && same(s + 1, e - s - 1, sec[r->type]);
        return;
    }
    char* q = strchr(s, '=');
    if(!r->on || !q || q == s || a->cmds >= CMD_MAX) return;
    char* e = q;
    while(e > s && e[-1] == ' ')
        e--;
    *e = 0;
    q++;
    while(*q == ' ')
        q++;
    if(!*s || !*q) return;
    AimCmd* c = &a->cmd[a->cmds++];
    strncpy(c->name, s, sizeof(c->name) - 1);
    c->name[sizeof(c->name) - 1] = 0;
    strncpy(c->run, q, sizeof(c->run) - 1);
    c->run[sizeof(c->run) - 1] = 0;
}
