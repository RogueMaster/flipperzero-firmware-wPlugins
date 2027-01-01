/* The look: a targeting display. Corner brackets, slanted tabs, thin grid, everything moves a little. */
#include "aim_ui.h"
#include <stdio.h>
#include <string.h>

static void mid(Canvas* c, int y, const char* s) {
    canvas_draw_str_aligned(c, 32, y, AlignCenter, AlignBottom, s);
}
static void right(Canvas* c, int y, const char* s) {
    canvas_draw_str_aligned(c, 62, y, AlignRight, AlignBottom, s);
}
/* quarter sine table, for the radar and rings */
static int sin64(int i) { /* 64 steps a turn, +-64 */
    static const uint8_t q[17] = {
        0, 6, 12, 19, 24, 30, 36, 41, 45, 49, 53, 56, 59, 61, 63, 64, 64};
    i &= 63;
    return i < 16 ? q[i] : i < 32 ? q[32 - i] : i < 48 ? -q[i - 32] : -q[64 - i];
}
static void brackets(Canvas* c, int x0, int y0, int x1, int y1, int n) {
    canvas_draw_line(c, x0, y0, x0 + n, y0);
    canvas_draw_line(c, x0, y0, x0, y0 + n);
    canvas_draw_line(c, x1 - n, y0, x1, y0);
    canvas_draw_line(c, x1, y0, x1, y0 + n);
    canvas_draw_line(c, x0, y1, x0 + n, y1);
    canvas_draw_line(c, x0, y1 - n, x0, y1);
    canvas_draw_line(c, x1 - n, y1, x1, y1);
    canvas_draw_line(c, x1, y1 - n, x1, y1);
}
static void tab(Canvas* c, int x, int y, int w, int h) { /* solid bar with cut corners */
    canvas_draw_box(c, x, y, w - 3, h);
    for(int i = 0; i < 3; i++)
        canvas_draw_line(c, x + w - 3 + i, y, x + w - 3 + i, y + h - 2 - i * 2 + (i == 0));
}
static void head(Canvas* c, const Aim* a, const char* s) {
    canvas_set_font(c, FontPrimary);
    tab(c, 0, 0, 64, 13);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str(c, 3, 10, s);
    /* a glint runs along the bar */
    int x = (int)(a->t * 70) % 190;
    if(x < 60) canvas_draw_line(c, x, 12, x + 3, 0);
    canvas_set_color(c, ColorBlack);
    int w = a->scr_t < 0.25f ? (int)(a->scr_t * 256) : 63;
    canvas_draw_line(c, 0, 15, w, 15);
    canvas_set_font(c, FontSecondary);
}
static void pill(Canvas* c, int y, const char* s) {
    tab(c, 0, y, 64, 12);
    canvas_set_color(c, ColorWhite);
    mid(c, y + 10, s);
    canvas_set_color(c, ColorBlack);
}
static void bar(Canvas* c, int y, int h, bool on) {
    if(!on) return;
    tab(c, 0, y, 64, h);
    canvas_set_color(c, ColorWhite);
}
static void cross_at(Canvas* c, int x, int y) {
    canvas_draw_line(c, x - 5, y, x - 2, y);
    canvas_draw_line(c, x + 2, y, x + 5, y);
    canvas_draw_line(c, x, y - 5, x, y - 2);
    canvas_draw_line(c, x, y + 2, x, y + 5);
}
static void wires(Canvas* c, const Aim* a) {
    static const char* const w[4][2] = {{"VCC", "9"}, {"GND", "11"}, {"SCL", "16"}, {"SDA", "15"}};
    head(c, a, "No sensor");
    mid(c, 29, "Check wires");
    for(int i = 0; i < 4; i++) {
        int y = 45 + i * 14;
        canvas_draw_str(c, 2, y, w[i][0]);
        canvas_draw_line(c, 22, y - 4, 48, y - 4);
        int x = 23 + ((int)(a->t * 26) + i * 7) % 24;
        canvas_draw_box(c, x, y - 5, 3, 3);
        right(c, y, w[i][1]);
    }
    mid(c, 106, "Keeps trying");
    mid(c, 126, "Back: quit");
}
static void home(Canvas* c, const Aim* a) {
    char b[20];
    head(c, a, "Connect");
    for(int i = 0; i <= a->s.count; i++) {
        if(i < a->s.count) aim_dev_name(&a->s.d[i], b, sizeof(b));
        bar(c, 18 + i * 13, 12, i == a->pick);
        canvas_draw_str(c, i == a->pick ? 6 : 3, 28 + i * 13, i < a->s.count ? b : "+ Add new");
        canvas_set_color(c, ColorBlack);
    }
    if(a->note)
        mid(c, 117, a->note);
    else if(a->pick < a->s.count)
        mid(c, 117, "Hold OK: delete");
    mid(c, 127, "Back: quit");
}
static void add(Canvas* c, const Aim* a) {
    head(c, a, "Add new");
    for(int i = 0; i < DvCount; i++) {
        bar(c, 18 + i * 12, 12, i == a->type);
        canvas_draw_str(c, i == a->type ? 6 : 3, 28 + i * 12, aim_type_name(i));
        canvas_set_color(c, ColorBlack);
    }
    mid(c, 126, a->s.count ? "Back" : "Back: quit");
}
static void radar(Canvas* c, const Aim* a, int x, int y) {
    canvas_draw_circle(c, x, y, 13);
    canvas_draw_circle(c, x, y, 6);
    int s = (int)(a->t * 40);
    for(int i = 0; i < 3; i++) {
        int k = s - i * 2;
        canvas_draw_line(c, x, y, x + sin64(k + 16) * 12 / 64, y + sin64(k) * 12 / 64);
    }
    if((s & 63) < 34)
        canvas_draw_box(c, x + 5, y - 7, 2, 2); /* a blip, fading after the sweep passes */
}
static void pair(Canvas* c, const Aim* a, bool bt_ok) {
    static const char* const way[WayCount] = {"Way 1: code", "Way 2: none", "Way 3: PIN"};
    char b[20] = "Mouse ";
    aim_dev_name(a->d, b + 6, 11);
    head(c, a, a->d->known ? "Linking" : "Pair");
    if(!bt_ok) {
        mid(c, 40, "Bluetooth");
        mid(c, 50, "did not start.");
        mid(c, 66, "Restart the");
        mid(c, 76, "Flipper");
        mid(c, 126, "Back");
        return;
    }
    radar(c, a, 32, 32);
    char st[20];
    const char* say = a->link == LkSeen    ? "It found me" :
                      a->link == LkPairing ? "Pairing..." :
                      a->link == LkLost    ? "It hung up" :
                                             NULL;
    if(a->link == LkRefused) {
        snprintf(st, sizeof(st), "Refused, %u", a->link_code);
        say = st;
    }
    if(a->d->known) {
        pill(c, 49, b + 6);
        mid(c, 72, say ? say : "Joins by itself");
        mid(c, 90, "Not joining?");
        mid(c, 99, "Hold OK: redo");
    } else {
        mid(c, 56, "Bluetooth, tap");
        tab(c, 0, 59, 64, 21);
        canvas_set_color(c, ColorWhite);
        mid(c, 69, "Mouse");
        mid(c, 78, b + 6);
        canvas_set_color(c, ColorBlack);
        mid(c,
            91,
            say                  ? say :
            a->d->way == WayCode ? "OK on both" :
            a->d->way == WayPin  ? "Type my PIN" :
                                   "Just tap it");
        canvas_draw_line(c, 0, 95, 63, 95);
        mid(c, 106, way[a->d->way % WayCount]);
        mid(c, 116, "< try others >");
    }
    mid(c, 127, "Back");
}
static void cal(Canvas* c, const Aim* a) {
    char b[20];
    snprintf(b, sizeof(b), "Aim %u of 3", (unsigned)(a->step + 1) % 10);
    head(c, a, b);
    brackets(c, 2, 22, 61, 62, 8);
    int x = a->step == 0 ? 32 :
            a->step == 1 ? 10 :
                           54,
        y = a->step == 0 ? 42 :
            a->step == 1 ? 30 :
                           54;
    cross_at(c, x, y);
    int r = 9 - (int)(a->t * 12) % 7;
    canvas_draw_circle(c, x, y, r > 6 ? 6 : r);
    mid(c, 75, "Point at the");
    mid(c, 84, a->step == 0 ? "middle of the" : a->step == 1 ? "top left of the" : "bottom right");
    mid(c, 93, a->step == 2 ? "of the screen" : "screen");
    if(a->step == 0 && a->grab) {
        canvas_draw_frame(c, 2, 101, 60, 8);
        canvas_draw_box(c, 4, 103, 56 * a->cn / 100, 4);
        mid(c, 122, a->note ? a->note : "Hold still");
    } else {
        pill(c, 100, "Press OK");
        if(a->note)
            mid(c, 123, a->note);
        else if(a->step == 0)
            mid(c, 123, "and hold still");
    }
}
/* the pad, with what each side does written round it */
static void pad(Canvas* c, const Aim* a, const char* const l[5], int cy) {
    static const int8_t v[4][2] = {{0, -1}, {0, 1}, {1, 0}, {-1, 0}};
    const int cx = 32;
    mid(c, cy - 12, l[0]);
    mid(c, cy + 21, l[1]);
    canvas_draw_str(c, 0, cy + 4, l[3]);
    right(c, cy + 4, l[2]);
    for(int d = 0; d < 4; d++) {
        int on = a->held[d] ? 2 : 0;
        for(int i = 0; i < 3; i++) {
            int o = 6 + i + on, h = 2 - i;
            if(v[d][0])
                canvas_draw_line(c, cx + v[d][0] * o, cy - h, cx + v[d][0] * o, cy + h);
            else
                canvas_draw_line(c, cx - h, cy + v[d][1] * o, cx + h, cy + v[d][1] * o);
        }
    }
    if(a->held[KOk])
        canvas_draw_disc(c, cx, cy, 4);
    else
        canvas_draw_circle(c, cx, cy, 3);
}
static void view(Canvas* c, const Aim* a) { /* the top window */
    int m = a->d->mode;
    int open = a->scr_t < 0.2f ? 6 - (int)(a->scr_t * 30) : 0;
    brackets(c, open, open, 63 - open, 41 - open, 7);
    for(int y = 6; y < 40; y += 10)
        for(int x = 8; x < 62; x += 12)
            canvas_draw_dot(c, x, y);
    if(!a->bias_ok) {
        mid(c, 20, "Put it down");
        mid(c, 30, "a second");
        return;
    }
    if(m == MdArrows) {
        static const int8_t v[4][2] = {{0, -1}, {0, 1}, {1, 0}, {-1, 0}};
        for(int d = 0; d < 4; d++) {
            int o = a->held[d] ? 3 + (int)(a->t * 20) % 4 : 0;
            int x = 32 + v[d][0] * (9 + o), y = 21 + v[d][1] * (9 + o);
            for(int i = 0; i < 5; i++) { /* chevrons */
                int bx = x - v[d][0] * i, by = y - v[d][1] * i;
                if(v[d][0])
                    canvas_draw_dot(c, bx, by - i), canvas_draw_dot(c, bx, by + i),
                        canvas_draw_dot(c, bx - v[d][0], by - i),
                        canvas_draw_dot(c, bx - v[d][0], by + i);
                else
                    canvas_draw_dot(c, bx - i, by), canvas_draw_dot(c, bx + i, by),
                        canvas_draw_dot(c, bx - i, by - v[d][1]),
                        canvas_draw_dot(c, bx + i, by - v[d][1]);
            }
        }
        if(a->held[KOk])
            canvas_draw_disc(c, 32, 21, 4);
        else
            canvas_draw_circle(c, 32, 21, 3);
        return;
    }
    if(m == MdWheel) { /* horizon that turns with the wrist */
        int k = (int)(a->roll * 10.186f), cs = sin64(k + 16), sn = sin64(k);
        canvas_draw_circle(c, 32, 21, 15);
        canvas_draw_line(
            c, 32 - cs * 14 / 64, 21 - sn * 14 / 64, 32 + cs * 14 / 64, 21 + sn * 14 / 64);
        canvas_draw_line(c, 32, 21, 32 - sn * 14 / 64, 21 + cs * 14 / 64);
        canvas_draw_disc(c, 32, 21, 3);
        return;
    }
    if(a->held[KLeft] && a->grabbed == false && m == MdPointer) {
        canvas_draw_box(c, 27, 14, 4, 14);
        canvas_draw_box(c, 34, 14, 4, 14);
        return;
    }
    if(a->held[KLeft] && m == MdPointer) return;
    for(int i = 1; i < TRAIL; i++) { /* comet tail */
        const int8_t* p = a->trail[(a->trail_n + TRAIL - i) % TRAIL];
        int x = 32 + p[0], y = 21 + p[1];
        if(i < 4)
            canvas_draw_box(c, x - 1, y - 1, 2, 2);
        else if(i < 7 || i & 1)
            canvas_draw_dot(c, x, y);
    }
    int x = 32 + (int)(a->px * 26 / 700), y = 21 + (int)(a->py * 16 / 400);
    if(a->ring_t > 0) canvas_draw_circle(c, x, y, 3 + (int)((0.35f - a->ring_t) * 24));
    if(a->btn)
        canvas_draw_disc(c, x, y, 3);
    else if(m == MdSlides)
        canvas_draw_disc(c, x, y, (int)(a->t * 6) & 1 ? 2 : 1);
    else
        cross_at(c, x, y);
}
static void live(Canvas* c, const Aim* a) {
    static const char* const mode[MdCount] = {"POINTER", "ARROWS", "SLIDES", "STEERING"};
    char b[20];
    if(a->lock_t > 0) { /* locked on: brackets close in on the name */
        int r = (int)(a->lock_t * 34), y = 58;
        aim_dev_name(a->d, b, sizeof(b));
        brackets(c, 4 - (r > 4 ? 4 : r), y - 18 - r, 59 + (r > 4 ? 4 : r), y + 18 + r, 8);
        canvas_set_font(c, FontPrimary);
        mid(c, y + 5, b);
        canvas_set_font(c, FontSecondary);
        if((int)(a->lock_t * 10) & 1) mid(c, y + 16, "LINKED");
        return;
    }
    canvas_set_font(c, FontSecondary);
    view(c, a);
    const uint16_t* s = a->d->slot;
    int m = a->d->mode;
    tab(c, 0, 44, 64, 11);
    canvas_set_color(c, ColorWhite);
    if(a->note)
        snprintf(b, sizeof(b), "%s", a->note);
    else
        snprintf(b, sizeof(b), "%s", mode[m % MdCount]);
    canvas_draw_str(c, 3, 53, b);
    canvas_set_color(c, ColorBlack);
    if(m == MdPointer) {
        const char* l[5] = {
            aim_act_name(a, s[SlUp]),
            aim_act_name(a, s[SlDown]),
            aim_act_name(a, s[SlRight]),
            aim_act_name(a, s[SlLeft]),
            ""};
        pad(c, a, l, 81);
    } else if(m == MdArrows)
        pad(c, a, (const char* const[]){"Up", "Down", "", "", ""}, 81);
    else if(m == MdSlides)
        pad(c, a, (const char* const[]){"Start", "Black", "Next", "Prev", ""}, 81);
    else
        pad(c, a, (const char* const[]){"Gas", "Brake", "Enter", "", ""}, 81);
    canvas_draw_line(c, 0, 106, 63, 106);
    snprintf(b, sizeof(b), "Back: %.9s", m == MdWheel ? "Esc" : aim_act_name(a, s[SlBack]));
    mid(c, 116, b);
    mid(c, 126, "Hold it: more");
}
static void wheel(Canvas* c, const Aim* a) {
    const uint16_t* s = a->d->slot;
    const char* l[4] = {
        aim_act_name(a, s[SlCUp]),
        aim_act_name(a, s[SlCDown]),
        aim_act_name(a, s[SlCRight]),
        aim_act_name(a, s[SlCLeft])};
    int g = a->scr_t < 0.15f ? 20 - (int)(a->scr_t * 134) : 0;
    head(c, a, "Quick");
    static const int8_t at[4][2] = {{32, 32}, {32, 82}, {51, 57}, {12, 57}};
    canvas_draw_circle(c, 32, 53, 5 + g / 4);
    for(int i = 0; i < 4; i++) {
        int x = at[i][0] + (32 - at[i][0]) * g / 20, y = at[i][1] + (57 - at[i][1]) * g / 20;
        bool on = a->held[i] || (!a->wh_used && a->wh_pick == i);
        char b[8];
        snprintf(b, sizeof(b), i < 2 ? "%.7s" : "%.5s", l[i]);
        if(on) {
            int w = i < 2 ? 40 : 25;
            canvas_draw_rbox(c, x - w / 2 + (i == 2 ? 0 : 0), y - 10, w, 12, 3);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str_aligned(c, x, y, AlignCenter, AlignBottom, b);
        canvas_set_color(c, ColorBlack);
    }
    /* where it is being tilted */
    int tx = (int)a->wx, ty = (int)a->wy;
    if(tx * tx + ty * ty < 14 && !a->wh_used && !g) canvas_draw_disc(c, 32 + tx, 53 + ty, 1);
    char b[20];
    snprintf(b, sizeof(b), "OK: %.9s", aim_act_name(a, s[SlCOk]));
    mid(c, 98, b);
    canvas_draw_line(c, 0, 101, 63, 101);
    mid(c, 112, "Press or tilt");
    mid(c, 122, "Let go: menu");
}
static void menu(Canvas* c, const Aim* a) {
    static const char* const n[MiCount] = {
        "Commands", "Mode", "Aim again", "Speed", "Buttons", "Buzz", "Devices", "Quit"};
    static const char* const mode[MdCount] = {"Point", "Arrows", "Slides", "Steer"};
    static const char* const bz[3] = {"Off", "Faint", "Light"};
    head(c, a, "Menu");
    for(int i = 0; i < MiCount; i++) {
        int y = 18 + i * 12;
        char b[20];
        bar(c, y, 12, i == a->menu);
        canvas_draw_str(c, 3, y + 10, n[i]);
        if(i == MiSpeed) {
            snprintf(b, sizeof(b), "%u", a->d->speed);
            right(c, y + 10, b);
        }
        if(i == MiMode) right(c, y + 10, mode[a->d->mode % MdCount]);
        if(i == MiBuzz) right(c, y + 10, bz[a->s.buzz % 3]);
        canvas_set_color(c, ColorBlack);
    }
    mid(c,
        126,
        a->menu == MiSpeed || a->menu == MiMode || a->menu == MiBuzz ? "< change >" :
                                                                       "Back: close");
}
static void cmds(Canvas* c, const Aim* a) {
    head(c, a, "Commands");
    if(!a->cmds) {
        mid(c, 45, "None yet.");
        mid(c, 60, "Add them in");
        mid(c, 69, "commands.txt");
        mid(c, 78, "on the SD card");
        mid(c, 126, "Back");
        return;
    }
    int top = a->cmd_pick < 4 ? 0 : a->cmd_pick - 4;
    if(top > a->cmds - 8) top = a->cmds > 8 ? a->cmds - 8 : 0;
    for(int i = 0; i < 8 && top + i < a->cmds; i++) {
        int y = 18 + i * 12;
        char b[16];
        bar(c, y, 12, top + i == a->cmd_pick);
        snprintf(b, sizeof(b), "%.13s", a->cmd[top + i].name);
        canvas_draw_str(c, 2, y + 10, b);
        canvas_set_color(c, ColorBlack);
    }
    mid(c, 126, "OK: run");
}
static void keys(Canvas* c, const Aim* a) {
    static const char* const n[SlCount] = {
        "Up", "Down", "Left", "Right", "Back", "B+Up", "B+Dn", "B+Lt", "B+Rt", "B+OK"};
    head(c, a, a->note ? a->note : "Buttons");
    for(int i = 0; i < SlCount; i++) {
        int y = 17 + i * 11;
        char b[12];
        bar(c, y, 11, i == a->row);
        canvas_draw_str(c, 2, y + 9, n[i]);
        snprintf(b, sizeof(b), "%.6s", aim_act_name(a, a->d->slot[i]));
        right(c, y + 9, b);
        canvas_set_color(c, ColorBlack);
    }
}
static void gone(Canvas* c, const Aim* a) {
    char b[20] = "";
    if(a->pick < a->s.count) aim_dev_name(&a->s.d[a->pick], b, sizeof(b));
    head(c, a, "Delete?");
    mid(c, 32, b);
    mid(c, 52, "Then also");
    mid(c, 61, "forget it in");
    mid(c, 70, "its Bluetooth");
    mid(c, 79, "settings.");
    pill(c, 90, "OK: delete");
    mid(c, 126, "Back: keep");
}
static void save(Canvas* c, const Aim* a) {
    head(c, a, "Last step");
    if(a->save == SvTry) {
        mid(c, 48, "Saving the");
        mid(c, 58, "pairing...");
        mid(c, 84, "Pointer rests");
        mid(c, 94, "for a moment");
        return;
    }
    if(a->save == SvDone) {
        pill(c, 22, "Saved");
        mid(c, 54, "If Bluetooth");
        mid(c, 64, "is off, turn it");
        mid(c, 74, "on again.");
        mid(c, 94, "It joins");
        mid(c, 104, "by itself");
        mid(c, 126, "Back");
        return;
    }
    mid(c, 28, "On the PC,");
    mid(c, 38, "turn off");
    pill(c, 42, "Bluetooth");
    mid(c, 70, "This saves the");
    mid(c, 80, "pairing. Only");
    mid(c, 90, "needed once.");
    mid(c, 126, "Back: skip");
}
void aim_draw(Canvas* c, const Aim* a, bool bt_ok) {
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    if(!a->sensor) {
        wires(c, a);
        return;
    }
    switch(a->scr) {
    case ScHome:
        home(c, a);
        break;
    case ScAdd:
        add(c, a);
        break;
    case ScPair:
        pair(c, a, bt_ok);
        break;
    case ScCal:
        cal(c, a);
        break;
    case ScWheel:
        wheel(c, a);
        break;
    case ScMenu:
        menu(c, a);
        break;
    case ScCmds:
        cmds(c, a);
        break;
    case ScKeys:
        keys(c, a);
        break;
    case ScSave:
        save(c, a);
        break;
    case ScRemove:
        gone(c, a);
        break;
    default:
        live(c, a);
    }
}
