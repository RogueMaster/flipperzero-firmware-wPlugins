#include "aim.h"
#include <string.h>

#define PI  3.14159265f
#define DEG (PI / 180.0f)

/* ---- small maths (the Flipper does not lend apps its own) ---- */
static inline float sq(float x) {
#if defined(__arm__)
    float r;
    __asm__("vsqrt.f32 %0, %1" : "=t"(r) : "t"(x));
    return r;
#else
    return __builtin_sqrtf(x);
#endif
}
static float fab(float x) {
    return x < 0 ? -x : x;
}
static float clampf(float x, float a, float b) {
    return x < a ? a : x > b ? b : x;
}
static float at2(float y, float x) {
    float ax = fab(x), ay = fab(y), m = ax > ay ? ax : ay;
    if(m < 1e-9f) return 0;
    float z = (ax < ay ? ax : ay) / m, s = z * z;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * z + z;
    if(ay > ax) r = PI / 2 - r;
    if(x < 0) r = PI - r;
    return y < 0 ? -r : r;
}
static float dot(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
static void cross(float* o, const float* a, const float* b) {
    float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2],
          z = a[0] * b[1] - a[1] * b[0];
    o[0] = x;
    o[1] = y;
    o[2] = z;
}
static float norm(float* v) {
    float n = sq(dot(v, v));
    if(n > 1e-9f)
        for(int i = 0; i < 3; i++)
            v[i] /= n;
    return n;
}
static void to_world(const float* q, const float* v, float* o) {
    float t[3], c[3];
    cross(t, q + 1, v);
    for(int i = 0; i < 3; i++)
        t[i] *= 2;
    cross(c, q + 1, t);
    for(int i = 0; i < 3; i++)
        o[i] = v[i] + q[0] * t[i] + c[i];
}
static void up_in_sensor(const float* q, float* u) {
    float c[4] = {q[0], -q[1], -q[2], -q[3]}, z[3] = {0, 0, 1};
    to_world(c, z, u);
}

/* ---- */
static void say(Aim* a, const char* s) {
    a->note = s;
    a->note_t = 2.5f;
}
const char* aim_type_name(int t) {
    static const char* const n[DvCount] = {
        "iPhone", "iPad", "Android", "Fire TV", "Shield TV", "Windows", "Mac", "Other"};
    return n[t >= 0 && t < DvCount ? t : DvOther];
}
void aim_dev_name(const AimDev* d, char* out, int n) {
    const char* s = aim_type_name(d->type);
    int i = 0, lim = d->num > 1 ? n - 3 : n - 1;
    while(*s && i < lim)
        out[i++] = *s++;
    if(d->num > 1) {
        out[i++] = ' ';
        out[i++] = '0' + d->num % 10;
    }
    out[i] = 0;
}
static void go(Aim* a, int scr) {
    a->scr = scr;
    a->scr_t = 0;
}
static void tick_buzz(Aim* a) {
    a->buzz = 1;
}
static bool sane(const AimSet* s) {
    if(s->magic != AIM_MAGIC || s->count > DEV_MAX) return false;
    for(int i = 0; i < 3; i++)
        if(!(fab(s->bias[i]) < 0.6f) || !(fab(s->fwd[i]) < 1.01f))
            return false; /* also refuses NaN */
    for(int i = 0; i < s->count; i++) {
        const AimDev* d = &s->d[i];
        if(d->type >= DvCount || d->mode >= MdCount || d->way >= WayCount || d->speed < 1 ||
           d->speed > 9 || !(d->span > 0.1f && d->span < 2.0f))
            return false;
    }
    return true;
}
static void home(Aim* a) {
    a->scr = a->s.count ? ScHome : ScAdd;
    if(a->pick > a->s.count) a->pick = a->s.count;
}
void aim_init(Aim* a, const AimSet* s) {
    memset(a, 0, sizeof(*a));
    if(s && sane(s)) {
        a->s = *s;
        for(int i = 0; i < a->s.count; i++) {
            AimDev* d = &a->s.d[i];
            if(d->cal) a->bias_ok = true;
            if(d->known == 1 &&
               d->type <= DvAndroid) { /* saved before Line up existed: give it its button, once */
                if(d->slot[SlCOk] == AcPlay || d->slot[SlCOk] == AcSearch) d->slot[SlCOk] = AcSync;
                d->known = 2;
            }
        }
    } else {
        a->s.magic = AIM_MAGIC;
        a->s.next_id = 32; /* clear of the first version's addresses */
        a->s.buzz = 1;
        a->s.fwd[1] = 1; /* how the user's board sits: its Y arrow points out of the USB end */
    }
    a->q[0] = 1;
    a->d = &a->s.d[0];
    a->pick = a->s.last;
    home(a);
}
static void dev_add(Aim* a, int type) {
    if(a->s.count >= DEV_MAX) return;
    int num = 1;
    for(int i = 0; i < a->s.count; i++) /* lowest number not taken */
        if(a->s.d[i].type == type && a->s.d[i].num == num) {
            num++;
            i = -1;
        }
    AimDev* d = &a->s.d[a->s.count];
    memset(d, 0, sizeof(*d));
    d->type = type;
    d->num = num;
    d->id = a->s.next_id++;
    d->speed = 5;
    d->way = type == DvFire ? WayNone : WayCode;
    d->mode = type == DvFire || type == DvShield ? MdArrows : MdPointer;
    aim_defaults(d);
    d->span = 30 * DEG;
    a->pick = a->s.count++;
}
static void dev_remove(Aim* a, int i) {
    if(i >= a->s.count) return;
    a->dead_id = a->s.d[i].id;
    for(int k = i; k + 1 < a->s.count; k++)
        a->s.d[k] = a->s.d[k + 1];
    a->s.count--;
    if(a->s.last >= a->s.count) a->s.last = 0;
    a->req |= RqClean | RqSave;
}
static void click_push(Aim* a, uint8_t btn, uint16_t gap) {
    uint8_t n = (a->ch + 1) & 15;
    if(n == a->ct) return;
    a->cq[a->ch] = (AimClick){btn, gap};
    a->ch = n;
}
static void let_go(Aim* a) {
    a->ch = a->ct = 0;
    a->cwait = 0;
    if(a->btn) click_push(a, 0, 20);
    a->wheel = 0;
    a->rep = 0;
    a->oh = a->ot = a->ostage = 0;
    a->owait = 0;
    a->pc = NULL;
    a->duty = 0;
    a->grabbed = false;
    a->r0_ok = false;
    a->ax = a->ay = a->vx = a->vy = 0;
    memset(a->held, 0, sizeof(a->held));
}
static void cal_begin(Aim* a) {
    let_go(a);
    a->scr = ScCal;
    a->step = 0;
    a->grab = false;
    a->note = NULL;
}
/* Windows says only once, right after pairing, that it wants to hear the mouse, and counts on it being remembered */
static bool says_once(const Aim* a) {
    return a->d->type == DvWindows || a->d->type == DvOther;
}
static void dev_use(Aim* a) {
    a->d = &a->s.d[a->pick];
    a->save_skip = false;
    if(a->d->known ==
       KNOWN_LOOSE) { /* quit before it was kept: it would join and hear nothing, so pair afresh */
        a->dead_id = a->d->id;
        a->d->id = a->s.next_id++;
        a->d->known = 0;
        a->req |= RqClean | RqSave;
    }
    a->s.last = a->pick;
    a->scr = ScPair;
    a->conn = false;
    a->cmds = 0;
    a->link = LkIdle;
    a->req = (a->req & ~RqDrop) | RqConnect;
}
static void leave(Aim* a) {
    let_go(a);
    a->conn = false;
    a->req = (a->req & ~RqConnect) | RqDrop;
    if(a->pick < a->s.count && !a->s.d[a->pick].known)
        dev_remove(a, a->pick); /* never got paired */
    home(a);
}
static void cal_sample_begin(Aim* a) {
    a->grab = true;
    a->wait = 0.4f; /* let the press itself settle */
    a->cn = 0;
}
void aim_conn(Aim* a, bool on) {
    if(a->scr < ScPair) on = false;
    if(on == a->conn) return;
    a->conn = on;
    let_go(a);
    a->ch = a->ct = 0;
    a->btn = 0;
    a->use_sent = 0;
    memset(&a->sent, 0, sizeof(a->sent));
    if(on && (a->scr == ScPair || a->scr == ScSave)) {
        if(a->d->known != KNOWN_LOOSE)
            a->d->known = a->d->known || !says_once(a) ? 2 : KNOWN_LOOSE;
        a->scr_t = 0;
        a->req |= RqSave;
        a->lock_t = 0.9f;
        a->buzz = 2;
        if(a->d->cal || a->d->mode == MdArrows)
            a->scr = ScLive;
        else
            cal_begin(a);
    } else if(!on && a->scr >= ScCal && a->scr != ScSave)
        a->scr = ScPair;
}
void aim_settled(Aim* a, uint8_t id) {
    for(int i = 0; i < a->s.count; i++)
        if(a->s.d[i].id == id && a->s.d[i].known) a->s.d[i].known = 2;
    a->req |= RqSave;
    if(a->scr == ScSave && a->d->id == id) a->save = SvDone;
}
void aim_sensor(Aim* a, bool ok, uint8_t who) {
    a->who = who;
    if(ok == a->sensor) return;
    a->sensor = ok;
    a->q_ok = false;
    a->n = 0;
    a->cn = 0;
    let_go(a);
    if(a->scr == ScCal) cal_begin(a);
}

/* From the two corner poses, work out which side of the sensor faces the screen. The board sits square on the
 * breadboard, so it is one of six directions: the one that dipped the most from the top corner to the bottom. */
static bool cal_solve(Aim* a) {
    float best = 0, w1[3], w2[3], b1[3] = {0}, b2[3] = {0}, f[3] = {0};
    for(int i = 0; i < 6; i++) {
        float c[3] = {0};
        c[i / 2] = i & 1 ? -1 : 1;
        to_world(a->q1, c, w1);
        to_world(a->q, c, w2);
        if(fab(w1[2] + w2[2]) > 1.6f) continue; /* that is up or down, not forward */
        float d = w1[2] - w2[2];
        if(dot(c, a->s.fwd) > 0.9f)
            d *= 1.6f; /* it was this way last time, and boards rarely move */
        if(d > best) {
            best = d;
            memcpy(b1, w1, sizeof(b1));
            memcpy(b2, w2, sizeof(b2));
            memcpy(f, c, sizeof(f));
        }
    }
    float e1 = at2(b1[2], sq(b1[0] * b1[0] + b1[1] * b1[1]));
    float e2 = at2(b2[2], sq(b2[0] * b2[0] + b2[1] * b2[1]));
    float dy = e1 - e2,
          dx = at2(b1[1], b1[0]) - at2(b2[1], b2[0]); /* turning right lowers the angle */
    if(dx > PI) dx -= 2 * PI;
    if(dx < -PI) dx += 2 * PI;
    if(best <= 0 || dy < 3 * DEG || dx < 3 * DEG) return false;
    memcpy(a->s.fwd, f, sizeof(f));
    a->d->span = clampf(dx > dy ? dx : dy, 12 * DEG, 40 * DEG);
    return true;
}

/* Runs the pointer into a corner it can't leave, so pointer and aim agree again. Works however the screen is turned. */
static void slam(Aim* a, int dir) {
    a->slam = 5;
    a->slam_dir = dir;
    a->ax = a->ay = a->vx = a->vy = 0;
    a->px = dir * 700;
    a->py = dir * 400;
    a->steady = 0;
}
static bool repeats(uint16_t act) {
    return act == AcScrollUp || act == AcScrollDown || act == AcVolUp || act == AcVolDown;
}
static void set_mode(Aim* a, int m) {
    static const char* const n[MdCount] = {"Pointer", "Arrows", "Slides", "Steering"};
    let_go(a);
    a->d->mode = m;
    a->req |= RqSave;
    if((m == MdPointer || m == MdSlides) && !a->d->cal) {
        cal_begin(a);
        return;
    }
    say(a, n[m]);
}
/* does what a button is set to; hold is true when the button's release will follow */
static void act(Aim* a, uint16_t id, int key, bool hold) {
    if(id == AcNone) return;
    tick_buzz(a);
    if(id >= ACT_CMD) {
        for(int i = 0; i < a->cmds; i++)
            if(aim_hash(a->cmd[i].name) == id) {
                aim_run(a, a->cmd[i].run);
                say(a, a->cmd[i].name);
                return;
            }
        say(a, "Not in list");
        return;
    }
    if(id == AcKeyboard && !act_combo(a->d->type, id, &(AimCombo){0}))
        id = AcClick; /* a click in a text box opens it there */
    uint8_t b = id == AcRight ? BtnR : id == AcMiddle ? BtnM : BtnL;
    switch(id) {
    case AcClick:
    case AcRight:
    case AcMiddle:
        click_push(a, b, 45);
        click_push(a, 0, 20);
        a->steady = 0.2f;
        a->ring_t = 0.35f;
        return;
    case AcDouble:
        for(int i = 0; i < 4; i++)
            click_push(a, i & 1 ? 0 : BtnL, 45);
        a->steady = 0.35f;
        a->ring_t = 0.35f;
        return;
    case AcScrollUp:
    case AcScrollDown:
        a->wheel += id == AcScrollUp ? 1 : -1;
        break;
    case AcSync:
        if(a->d->mode == MdArrows || a->d->mode == MdWheel) return;
        slam(a, -1);
        if(a->scr ==
           ScWheel) { /* follow the aim from this instant, not from when Back is let go */
            memset(a->held, 0, sizeof(a->held));
            a->rep = 0;
            go(a, ScLive);
        }
        say(a, "Lined up");
        return;
    case AcMode:
        set_mode(a, a->d->mode == MdPointer ? MdArrows : MdPointer);
        return;
    default: {
        AimCombo c;
        if(!act_combo(a->d->type, id, &c)) {
            say(a, "Not on this");
            return;
        }
        act_op(a, c.mod, c.key, c.use, 40, 20);
    }
    }
    if(hold && repeats(id)) {
        a->rep = id;
        a->rep_key = key;
        a->rep_t = 0.35f;
    }
}
static uint8_t slides_key(int k) {
    return k == KRight ? 0x4E :
           k == KLeft  ? 0x4B :
           k == KUp    ? 0x3E :
           k == KDown  ? 0x05 :
                         0; /* page down, page up, F5, B */
}
static void live_key(Aim* a, int k, int t) {
    int m = a->d->mode;
    if(k == KBack) {
        if(t == TPress) a->back_down = true;
        if(t == TShort) {
            if(m == MdWheel)
                act_op(a, 0, 0x29, 0, 40, 20), tick_buzz(a); /* Esc */
            else if(!a->held[KOk])
                act(a, a->d->slot[SlBack], k, false);
        }
        if(t == TLong) {
            let_go(a);
            a->wh_used = false;
            a->wx = a->wy = 0;
            a->wh_pick = -1;
            tick_buzz(a);
            go(a, ScWheel);
        }
        return;
    }
    if(t == TPress) a->held[k] = true;
    if(t == TRelease) {
        if(!a->held[k]) return; /* pressed on another screen */
        a->held[k] = false;
        if(a->rep_key == k) a->rep = 0;
    }
    if(m == MdArrows || m == MdWheel) { /* these are held keys: see aim_take_keys */
        if(t == TPress) tick_buzz(a);
        return;
    }
    if(k == KOk && t == TPress) {
        click_push(a, BtnL, 20);
        a->steady = 60; /* hold the pointer still until they clearly mean to drag */
        a->slip = 0;
        a->ring_t = 0.35f;
        tick_buzz(a);
    }
    if(k == KOk && t == TRelease) {
        click_push(a, 0, 20);
        a->steady = 0.12f;
    }
    if(k == KOk) return;
    if(m == MdSlides) {
        if(t == TPress && slides_key(k)) act_op(a, 0, slides_key(k), 0, 40, 20), tick_buzz(a);
        return;
    }
    if(k ==
       KLeft) { /* tap: its action. hold: let go of the pointer, twist for volume, flick for next and previous */
        if(t == TPress) a->grabbed = false, a->twist = 0;
        if(t == TShort && !a->grabbed && !a->held[KOk]) act(a, a->d->slot[SlLeft], k, false);
        return;
    }
    if(t == TPress && !(k == KRight && a->held[KOk]))
        act(a, a->d->slot[k == KUp ? SlUp : k == KDown ? SlDown : SlRight], k, true);
}
static int wheel_slot(int k) {
    return k == KUp    ? SlCUp :
           k == KDown  ? SlCDown :
           k == KLeft  ? SlCLeft :
           k == KRight ? SlCRight :
                         SlCOk;
}
static void wheel_key(Aim* a, int k, int t) {
    if(k == KBack) {
        if(t != TRelease) return;
        a->back_down = false;
        a->rep = 0;
        memset(a->held, 0, sizeof(a->held));
        if(!a->wh_used && a->wh_pick >= 0) {
            go(a, ScLive);
            act(a, a->d->slot[wheel_slot(a->wh_pick)], a->wh_pick, false);
        } else if(a->wh_used)
            go(a, a->scr == ScWheel ? ScLive : a->scr);
        else {
            a->menu = 0;
            go(a, ScMenu);
        }
        return;
    }
    if(t == TPress) {
        a->wh_used = true;
        a->held[k] = true;
        act(a, a->d->slot[wheel_slot(k)], k, true);
    }
    if(t == TRelease) {
        a->held[k] = false;
        if(a->rep_key == k) a->rep = 0;
    }
}
static void keys_key(Aim* a, int k, int t) {
    if(k == KBack && t == TShort) go(a, ScMenu);
    if(k == KOk && t == TLong) {
        AimDev d = *a->d;
        aim_defaults(&d);
        a->d->slot[a->row] = d.slot[a->row];
        a->req |= RqSave;
        say(a, "Default");
    }
    if(t != TPress) return;
    if(k == KUp) a->row = (a->row + SlCount - 1) % SlCount;
    if(k == KDown) a->row = (a->row + 1) % SlCount;
    if(k != KLeft && k != KRight) return;
    /* choices: every action, then every command */
    uint16_t* s = &a->d->slot[a->row];
    int n = AcCount + a->cmds, i = *s < AcCount ? *s : 0;
    for(int c = 0; c < a->cmds; c++)
        if(aim_hash(a->cmd[c].name) == *s) i = AcCount + c;
    i = (i + (k == KRight ? 1 : n - 1)) % n;
    *s = i < AcCount ? i : aim_hash(a->cmd[i - AcCount].name);
    a->req |= RqSave;
}
static void menu_key(Aim* a, int k, int t) {
    if(t != TPress) {
        if(k == KBack && t == TShort) go(a, ScLive);
        return;
    }
    int d = k == KRight || k == KOk ? 1 : k == KLeft ? -1 : 0;
    if(k == KUp) a->menu = (a->menu + MiCount - 1) % MiCount;
    if(k == KDown) a->menu = (a->menu + 1) % MiCount;
    if(!d) return;
    tick_buzz(a);
    switch(a->menu) {
    case MiSpeed:
        a->d->speed = k == KOk ? a->d->speed % 9 + 1 : (uint8_t)clampf(a->d->speed + d, 1, 9);
        a->req |= RqSave;
        return;
    case MiMode:
        set_mode(a, (a->d->mode + MdCount + d) % MdCount);
        return;
    case MiBuzz:
        a->s.buzz = (a->s.buzz + 3 + d) % 3;
        a->req |= RqSave;
        return;
    }
    if(k != KOk) return;
    if(a->menu == MiCmds) a->cmd_pick = 0, go(a, ScCmds);
    if(a->menu == MiKeys) a->row = 0, go(a, ScKeys);
    if(a->menu == MiAim) cal_begin(a);
    if(a->menu == MiDevices) leave(a);
    if(a->menu == MiQuit) a->req |= RqExit;
}
static void new_id(Aim* a) { /* start over as a remote it has never met */
    a->dead_id = a->d->id;
    a->d->id = a->s.next_id++;
    a->d->known = 0;
    a->link = LkIdle;
    a->req |= RqClean | RqSave | RqConnect;
}
void aim_key(Aim* a, int k, int t) {
    if(k < 0 || k >= KCount) return;
    if(!a->sensor) { /* the wiring screen */
        if(k == KBack && t == TShort) a->req |= RqExit;
        return;
    }
    if(t == TPress) a->press_scr[k] = a->scr;
    if((t == TShort || t == TLong) && a->press_scr[k] != a->scr)
        return; /* that press already did its job elsewhere */
    int n = a->s.count + 1;
    switch(a->scr) {
    case ScHome:
        if(k == KUp && t == TPress) a->pick = (a->pick + n - 1) % n;
        if(k == KDown && t == TPress) a->pick = (a->pick + 1) % n;
        if(k == KBack && t == TShort) a->req |= RqExit;
        if(k == KOk && t == TShort) {
            if(a->pick < a->s.count)
                dev_use(a);
            else if(a->s.count < DEV_MAX) {
                a->scr = ScAdd;
                a->type = 0;
            } else
                say(a, "List is full");
        }
        if(k == KOk && t == TLong && a->pick < a->s.count) a->scr = ScRemove;
        break;
    case ScAdd:
        if(k == KUp && t == TPress) a->type = (a->type + DvCount - 1) % DvCount;
        if(k == KDown && t == TPress) a->type = (a->type + 1) % DvCount;
        if(k == KBack && t == TShort) {
            if(a->s.count)
                a->scr = ScHome;
            else
                a->req |= RqExit;
        }
        if(k == KOk && t == TShort) {
            dev_add(a, a->type);
            dev_use(a);
        }
        break;
    case ScPair:
        if(!a->d->known && t == TPress && (k == KLeft || k == KRight)) {
            a->d->way = (a->d->way + (k == KRight ? 1 : WayCount - 1)) % WayCount;
            new_id(a);
        }
        if(k == KBack && t == TShort) leave(a);
        if(k == KOk && t == TLong && a->d->known) new_id(a);
        break;
    case ScRemove:
        if(k == KBack && t == TShort) a->scr = ScHome;
        if(k == KOk && t == TShort) {
            dev_remove(a, a->pick);
            home(a);
        }
        break;
    case ScCal:
        if(k == KBack && t == TShort) {
            if(a->d->cal || a->d->mode == MdArrows)
                a->scr = ScLive;
            else
                leave(a);
        }
        if(k != KOk || t != TPress || a->grab) break;
        if(a->step == 0)
            cal_sample_begin(a);
        else if(a->step == 1) {
            memcpy(a->q1, a->q, sizeof(a->q));
            a->step = 2;
        } else if(cal_solve(a)) {
            a->d->cal = 1;
            a->req |= RqSave;
            slam(a, 1); /* they are aiming at the bottom right corner right now */
            a->buzz = 2;
            go(a, ScLive);
            memset(a->held, 0, sizeof(a->held));
        } else {
            a->step = 1;
            say(a, "Try again");
        }
        break;
    case ScMenu:
        menu_key(a, k, t);
        break;
    case ScKeys:
        keys_key(a, k, t);
        break;
    case ScCmds:
        if(k == KBack && t == TShort) go(a, ScMenu);
        if(!a->cmds) break;
        if(k == KUp && t == TPress) a->cmd_pick = (a->cmd_pick + a->cmds - 1) % a->cmds;
        if(k == KDown && t == TPress) a->cmd_pick = (a->cmd_pick + 1) % a->cmds;
        if(k == KOk && t == TShort) {
            go(a, ScLive);
            act(a, aim_hash(a->cmd[a->cmd_pick].name), k, false);
        }
        break;
    case ScWheel:
        wheel_key(a, k, t);
        break;
    case ScSave:
        if(k == KBack && t == TShort) {
            if(a->save == SvAsk) {
                a->save_skip = true;
                go(a, ScLive);
            } else if(a->save == SvDone)
                go(a, ScPair);
        }
        break;
    default:
        live_key(a, k, t);
    }
}

/* ---- motion ---- */
static void stats(float* lo, float* hi, float* sum, int n, const float* g) {
    for(int i = 0; i < 3; i++) {
        if(!n) {
            lo[i] = hi[i] = g[i];
            sum[i] = 0;
        }
        if(g[i] < lo[i]) lo[i] = g[i];
        if(g[i] > hi[i]) hi[i] = g[i];
        sum[i] += g[i];
    }
}
static float spread(const float* lo, const float* hi) {
    float m = 0;
    for(int i = 0; i < 3; i++)
        if(hi[i] - lo[i] > m) m = hi[i] - lo[i];
    return m;
}
void aim_imu(Aim* a, const float g[3], const float acc[3], float dt) {
    dt = clampf(dt, 0.001f, 0.05f);
    /* lying perfectly still: whatever the gyro says now is its error */
    stats(a->lo, a->hi, a->sum, a->n, g);
    if(++a->n >= 64) {
        if(spread(a->lo, a->hi) < 1.2f * DEG) {
            float m[3], far = 0;
            for(int i = 0; i < 3; i++) {
                m[i] = a->sum[i] / a->n;
                float d = fab(m[i] - (a->bias_ok ? a->s.bias[i] : 0));
                if(d > far) far = d;
            }
            if(far < (a->bias_ok ? 4 * DEG : 30 * DEG)) {
                memcpy(a->s.bias, m, sizeof(m));
                a->bias_ok = true;
            }
        }
        a->n = 0;
    }
    if(a->scr == ScCal && a->step == 0 && a->grab && a->wait <= 0) {
        stats(a->clo, a->chi, a->csum, a->cn, g);
        a->cn++;
        if(spread(a->clo, a->chi) > 9 * DEG) {
            a->cn = 0;
            say(a, "Hold still");
        } else if(a->cn >= 100) {
            float m[3], big = 0;
            for(int i = 0; i < 3; i++) {
                m[i] = a->csum[i] / a->cn;
                if(fab(m[i]) > big) big = fab(m[i]);
            }
            a->cn = 0;
            if(big < 30 * DEG) {
                memcpy(a->s.bias, m, sizeof(m));
                a->bias_ok = true;
                a->grab = false;
                a->note = NULL;
                a->step = 1;
            }
        }
    }

    float w[3], up[3], e[3];
    for(int i = 0; i < 3; i++) {
        w[i] = g[i] - a->s.bias[i];
        up[i] = acc[i];
    }
    float mag = norm(up);
    if(!a->q_ok) {
        if(mag < 0.7f || mag > 1.3f) return;
        /* shortest turn that brings measured up to world up */
        float z[3] = {0, 0, 1}, c[3];
        cross(c, up, z);
        a->q[0] = 1 + up[2];
        if(a->q[0] < 0.001f) {
            a->q[0] = 0;
            c[0] = 1;
            c[1] = c[2] = 0;
        }
        float n = sq(a->q[0] * a->q[0] + dot(c, c));
        a->q[0] /= n;
        for(int i = 0; i < 3; i++)
            a->q[i + 1] = c[i] / n;
        a->q_ok = true;
    }
    up_in_sensor(a->q, a->u);
    float o[3] = {w[0], w[1], w[2]};
    if(mag > 0.85f && mag < 1.15f) { /* lean gently on gravity */
        cross(e, up, a->u);
        for(int i = 0; i < 3; i++)
            o[i] += e[i];
    }
    float h = 0.5f * dt, *q = a->q;
    float q0 = q[0], q1 = q[1], q2 = q[2], q3 = q[3];
    q[0] += h * (-q1 * o[0] - q2 * o[1] - q3 * o[2]);
    q[1] += h * (q0 * o[0] + q2 * o[2] - q3 * o[1]);
    q[2] += h * (q0 * o[1] - q1 * o[2] + q3 * o[0]);
    q[3] += h * (q0 * o[2] + q1 * o[1] - q2 * o[0]);
    float n = sq(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for(int i = 0; i < 4; i++)
        q[i] /= n;

    /* a very slow turn that never stops is drift, not aiming */
    float ws = sq(dot(w, w));
    if(ws > 20 * DEG || mag < .8f || mag > 1.2f) {
        if(a->still > 15) a->wake = true;
        a->still = 0;
    } else if(ws < 4 * DEG)
        a->still += dt;
    if(a->bias_ok && ws < 0.9f * DEG)
        for(int i = 0; i < 3; i++)
            a->s.bias[i] += w[i] * dt * 0.25f;

    /* how far the wrist is turned: right side down is positive */
    if(!a->r0_ok) { /* however it is held when steering starts counts as straight */
        memcpy(a->u0, a->u, sizeof(a->u0));
        cross(a->r0, a->s.fwd, a->u0);
        a->r0_ok = norm(a->r0) > 0.3f;
    }
    a->roll = at2(-dot(a->u, a->r0), dot(a->u, a->u0));
    if((a->scr != ScLive && a->scr != ScMenu && a->scr != ScWheel) || !a->bias_ok) {
        a->vx = a->vy = 0;
        return;
    }
    /* follow where the front points, split into true level and true up: twisting the wrist changes nothing */
    float r[3];
    cross(r, a->s.fwd, a->u);
    if(norm(r) > 0.3f || dot(a->r, a->r) < 0.5f) memcpy(a->r, r, sizeof(r));
    float v[3];
    cross(v, a->r, a->s.fwd);
    norm(v);
    float rx = -dot(w, v), ry = -dot(w, a->r);
    float raw = sq(rx * rx + ry * ry) / DEG;
    /* heavy smoothing when slow (steady hands), almost none when fast (no lag) */
    float k = 2 * PI * (2.2f + 0.35f * raw) * dt;
    k = k / (1 + k);
    a->vx += (rx - a->vx) * k;
    a->vy += (ry - a->vy) * k;
    float s = sq(a->vx * a->vx + a->vy * a->vy) / DEG;
    float dead = s * s / (s * s + 0.36f);
    float z = clampf((s - 4) / 110, 0, 1);
    float acc_g = 0.72f + 0.6f * z * (2 - z);
    if(a->scr == ScWheel) { /* tilt toward a choice */
        if(a->wh_used) return;
        a->wx += a->vx * dt / DEG;
        a->wy += a->vy * dt / DEG;
        float x = fab(a->wx), y = fab(a->wy);
        a->wh_pick = x < 7 && y < 7 ? -1 :
                     x > y          ? (a->wx > 0 ? KRight : KLeft) :
                     a->wy > 0      ? KDown :
                                      KUp;
        return;
    }
    if(a->scr == ScLive && (a->d->mode == MdArrows || a->d->mode == MdWheel)) return;
    if(!a->d->cal) return;
    if(a->held[KLeft] && a->scr == ScLive && a->d->mode == MdPointer) {
        a->twist += dot(w, a->s.fwd) * dt / DEG;
        if(a->flick_t <= 0 && fab(rx) > 260 * DEG && fab(rx) > 1.5f * fab(ry)) {
            act(a, rx > 0 ? AcNext : AcPrev, 0, false);
            say(a, rx > 0 ? "Next" : "Previous");
            a->flick_t = 0.7f;
            a->grabbed = true;
        }
        if(fab(a->twist) > 13 && a->flick_t <= 0) {
            act(a, a->twist > 0 ? AcVolUp : AcVolDown, 0, false);
            a->twist += a->twist > 0 ? -13 : 13;
            a->grabbed = true;
        }
        return;
    }
    if(a->steady > 0) {
        a->slip += s * DEG * dt;
        if(!a->held[KOk] || a->slip < a->d->span * 0.05f) return;
        a->steady = 0;
    }
    static const float sp[9] = {0.4f, 0.52f, 0.66f, 0.82f, 1.0f, 1.25f, 1.55f, 1.95f, 2.5f};
    float gain = 1400 / a->d->span * sp[(a->d->speed - 1) % 9] * acc_g * dead * dt;
    float dx = a->vx * gain, dy = a->vy * gain;
    a->ax += dx;
    a->ay += dy;
    a->px = clampf(a->px + dx, -700, 700);
    a->py = clampf(a->py + dy, -400, 400);
}

void aim_tick(Aim* a, float dt) {
    a->t += dt;
    a->scr_t += dt;
    if(a->scr == ScLive && a->conn && a->d->known == KNOWN_LOOSE && !a->save_skip &&
       a->scr_t > 3) {
        let_go(a);
        a->save = SvTry;
        go(a, ScSave);
        a->req |= RqSettle;
    }
    if(a->note && (a->note_t -= dt) <= 0) a->note = NULL;
    if(a->wait > 0) a->wait -= dt;
    if(a->steady > 0) a->steady -= dt;
    if(a->cwait > 0) a->cwait -= dt;
    if(a->flick_t > 0) a->flick_t -= dt;
    if(a->lock_t > 0) a->lock_t -= dt;
    if(a->ring_t > 0) a->ring_t -= dt;
    if(a->rep && (a->rep_t -= dt) <= 0) {
        uint16_t id = a->rep;
        a->rep_t = id == AcScrollUp || id == AcScrollDown ? 0.055f : 0.13f;
        float keep = a->rep_t;
        uint8_t b = a->buzz;
        act(a, id, a->rep_key, false);
        a->buzz = b; /* no buzzing along while it repeats */
        a->rep_t = keep;
    }
    if((a->trail_t -= dt) <= 0) {
        a->trail_t = 0.03f;
        a->trail_n = (a->trail_n + 1) % TRAIL;
        a->trail[a->trail_n][0] = (int8_t)(a->px * 26 / 700);
        a->trail[a->trail_n][1] = (int8_t)(a->py * 16 / 400);
    }
    a->duty += dt / 0.09f;
    if(a->duty >= 1) a->duty -= (int)a->duty;
    act_tick(a, dt);
}
bool aim_urgent(const Aim* a) {
    return a->ch != a->ct && a->cwait <= 0;
}
static int16_t whole(float* v) {
    float c = clampf(*v, -2000, 2000);
    int i = (int)c;
    *v -= i;
    return (int16_t)i;
}
bool aim_take(Aim* a, AimMouse* m) {
    bool go = false;
    if(aim_urgent(a)) {
        AimClick c = a->cq[a->ct];
        a->ct = (a->ct + 1) & 15;
        a->btn = c.btn;
        a->cwait = c.gap * 0.001f;
        go = true;
    }
    m->btn = a->btn;
    if(a->slam > 0) {
        a->slam--;
        m->x = m->y = a->slam_dir * 2000;
        m->wheel = 0;
        return true;
    }
    m->x = whole(&a->ax);
    m->y = whole(&a->ay);
    m->wheel = (int8_t)clampf(a->wheel, -20, 20);
    a->wheel = 0;
    return go || m->x || m->y || m->wheel;
}
static void add_key(AimKeys* k, uint8_t key) {
    for(int i = 0; i < 6 && key; i++)
        if(k->key[i] == key)
            return;
        else if(!k->key[i]) {
            k->key[i] = key;
            return;
        }
}
bool aim_take_keys(Aim* a, AimKeys* k) {
    memset(k, 0, sizeof(*k));
    if(a->ot != a->oh && a->ostage == 1) {
        k->mod = a->oq[a->ot].mod;
        add_key(k, a->oq[a->ot].key);
    }
    if(a->scr == ScLive && a->d->mode == MdArrows) {
        if(a->held[KUp]) add_key(k, 0x52);
        if(a->held[KDown]) add_key(k, 0x51);
        if(a->held[KLeft]) add_key(k, 0x50);
        if(a->held[KRight]) add_key(k, 0x4F);
        if(a->held[KOk]) add_key(k, 0x28);
    }
    if(a->scr == ScLive && a->d->mode == MdWheel) {
        if(a->held[KUp]) add_key(k, 0x52); /* gas, brake, space */
        if(a->held[KDown]) add_key(k, 0x51);
        if(a->held[KOk]) add_key(k, 0x2C);
        if(a->held[KRight]) add_key(k, 0x28);
        float r = a->roll / DEG, turn = clampf((fab(r) - 7) / 28, 0, 1);
        if(turn > 0.12f && a->duty < turn)
            add_key(k, r > 0 ? 0x4F : 0x50); /* tap faster the further it is turned */
    }
    if(!memcmp(k, &a->sent, sizeof(*k))) return false;
    a->sent = *k;
    return true;
}
bool aim_take_use(Aim* a, uint16_t* u) {
    *u = a->ot != a->oh && a->ostage == 1 ? a->oq[a->ot].use : 0;
    if(*u == a->use_sent) return false;
    a->use_sent = *u;
    return true;
}
