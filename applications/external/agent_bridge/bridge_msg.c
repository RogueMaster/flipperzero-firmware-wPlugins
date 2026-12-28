/* bridge_msg: the firmware-independent part of the Agent Bridge app. See bridge_msg.h. */
#include "bridge_msg.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ---------- small helpers --------------------------------------------------------- */

void copy_field(char* dst, size_t cap, const char* src, size_t len) {
    if(len > cap) len = cap;
    memcpy(dst, src, len);
    dst[len] = 0;
}

bool key_is(const char* k, size_t klen, const char* name) {
    return klen == strlen(name) && !strncmp(k, name, klen);
}

State parse_state(const char* v, size_t len) {
    if(key_is(v, len, "running")) return StateRunning;
    if(key_is(v, len, "ask")) return StateAsk;
    if(key_is(v, len, "done")) return StateDone;
    if(key_is(v, len, "failed")) return StateFailed;
    return StateIdle;
}

void sanitize_ascii(char* s) {
    for(unsigned char* c = (unsigned char*)s; *c; c++) {
        if(*c < 0x20 || *c > 0x7E) *c = '?';
    }
}

void unescape_newlines(char* s) {
    for(char* c = s; *c; c++) {
        if(c[0] == '\\' && c[1] == 'n') {
            c[0] = '\n';
            memmove(c + 1, c + 2, strlen(c + 2) + 1);
        }
    }
}

void copy_unescaped(char* dst, size_t cap, const char* src, size_t len) {
    size_t n = 0;
    for(size_t i = 0; i < len && n < cap && src[i]; i++) {
        if(src[i] == '\\' && i + 1 < len && src[i + 1] == 'n') {
            dst[n++] = '\n';
            i++;
        } else {
            dst[n++] = src[i];
        }
    }
    dst[n] = 0;
}

void copy_printable(char* dst, size_t cap, const char* src, size_t len) {
    if(len > cap) len = cap;
    for(size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)src[i];
        dst[i] = (c < 0x20 || c > 0x7E) ? '?' : (char)c;
    }
    dst[len] = 0;
}

bool parse_uint(const char* v, size_t len, uint16_t max, uint16_t* out) {
    if(len == 0) return false;
    uint32_t n = 0;
    for(size_t i = 0; i < len; i++) {
        if(v[i] < '0' || v[i] > '9') return false;
        n = n * 10 + (uint32_t)(v[i] - '0');
        if(n > max) return false; /* stops before n can overflow */
    }
    *out = (uint16_t)n;
    return true;
}

/* ---------- sessions --------------------------------------------------------------- */

int session_count(const BridgeModel* m) {
    int n = 0;
    for(int i = 0; i < MAX_SESSIONS; i++)
        n += m->sessions[i].used;
    return n;
}

/* Rank of a state for OrderActive: what needs the owner first, what is over last. */
static int state_rank(State state) {
    switch(state) {
    case StateAsk:
        return 0;
    case StateRunning:
        return 1;
    case StateIdle:
        return 2;
    case StateFailed:
        return 3;
    case StateDone:
        return 4;
    default:
        return 5;
    }
}

/* True if used slot a is listed before used slot b. */
static bool session_before(const BridgeModel* m, int a, int b, SessionOrder order) {
    const Session* x = &m->sessions[a];
    const Session* y = &m->sessions[b];
    switch(order) {
    case OrderNewest:
        return x->seq != y->seq ? x->seq > y->seq : a < b;
    case OrderActive:
        if(state_rank(x->state) != state_rank(y->state))
            return state_rank(x->state) < state_rank(y->state);
        return x->seq != y->seq ? x->seq > y->seq : a < b;
    default:
        return a < b;
    }
}

int session_ordinal(const BridgeModel* m, int slot, SessionOrder order) {
    if(slot < 0 || slot >= MAX_SESSIONS || !m->sessions[slot].used) return session_count(m);
    int n = 0;
    for(int i = 0; i < MAX_SESSIONS; i++) {
        if(i != slot && m->sessions[i].used && session_before(m, i, slot, order)) n++;
    }
    return n;
}

int session_nth(const BridgeModel* m, int n, SessionOrder order) {
    for(int i = 0; i < MAX_SESSIONS; i++) {
        if(m->sessions[i].used && session_ordinal(m, i, order) == n) return i;
    }
    return -1;
}

int session_find(const BridgeModel* m, const char* sid) {
    for(int i = 0; i < MAX_SESSIONS; i++) {
        if(m->sessions[i].used && !strcmp(m->sessions[i].sid, sid)) return i;
    }
    return -1;
}

int session_alloc(BridgeModel* m, const char* sid) {
    int slot = -1;
    for(int i = 0; i < MAX_SESSIONS; i++) {
        if(!m->sessions[i].used) {
            slot = i;
            break;
        }
    }
    if(slot < 0) { /* evict the least recently updated */
        uint32_t oldest = UINT32_MAX;
        for(int i = 0; i < MAX_SESSIONS; i++) {
            if(m->sessions[i].seq < oldest && !(m->ask.active && m->ask.sess == i)) {
                oldest = m->sessions[i].seq;
                slot = i;
            }
        }
        if(slot < 0) slot = 0;
        m->last_gone = (int8_t)slot;
    }
    Session* s = &m->sessions[slot];
    memset(s, 0, sizeof(Session));
    s->used = true;
    copy_field(s->sid, SID_LEN, sid, strlen(sid));
    strcpy(s->agent, "agent");
    s->ctx_pct = TAB_NONE;
    s->turns = TAB_NONE;
    s->subn = TAB_NONE;
    s->plan5h = TAB_NONE;
    s->plan7d = TAB_NONE;
    return slot;
}

/* ---------- messages: key=value lines ---------------------------------------------- */

/* A value still in the message buffer: apply_message copies it once the session is known, so the
 * long tab values (subdone, subs) never need a second buffer on the caller's stack. */
typedef struct {
    const char* v;
    size_t len;
    bool seen;
} RawValue;

/* One numeric tab key: the value if it parsed, else TAB_NONE with its bit in *bad. */
static int32_t tab_number(const char* v, size_t len, uint16_t max, uint16_t bit, uint16_t* bad) {
    uint16_t n;
    if(parse_uint(v, len, max, &n)) {
        *bad &= (uint16_t)~bit; /* last value wins */
        return (int32_t)n;
    }
    *bad |= bit;
    return TAB_NONE;
}

/* subs: up to MAX_SUBS names split on '|', each cut to SUB_LEN, trimmed of spaces and made
 * printable; empty names are skipped, so "subs=" and "subs=|" clear the list. */
static void apply_subs(Session* s, const char* v, size_t len) {
    memset(s->subs, 0, sizeof(s->subs));
    s->n_subs = 0;
    size_t i = 0;
    while(i < len && s->n_subs < MAX_SUBS) {
        const char* bar = memchr(v + i, '|', len - i);
        size_t end = bar ? (size_t)(bar - v) : len;
        size_t a = i;
        size_t b = end;
        while(a < b && v[a] == ' ')
            a++;
        if(b - a > SUB_LEN)
            b = a + SUB_LEN; /* cut first, so a cut never leaves a trailing space */
        while(b > a && v[b - 1] == ' ')
            b--;
        if(b > a) copy_printable(s->subs[s->n_subs++], SUB_LEN, v + a, b - a);
        i = end + 1;
    }
}

static bool is_blank(char c) {
    return c == ' ' || c == '\n';
}

/* subdone: up to MAX_SUBDONE entries split on '|' (the host sends the newest first), each cut to
 * SUBDONE_LEN, made printable, its backslash-n escapes turned into line breaks, then trimmed of
 * spaces and line breaks at both ends; empty entries are skipped, so "subdone=" clears the list. */
static void apply_subdone(Session* s, const char* v, size_t len) {
    memset(s->subdone, 0, sizeof(s->subdone));
    s->n_subdone = 0;
    size_t i = 0;
    while(i < len && s->n_subdone < MAX_SUBDONE) {
        const char* bar = memchr(v + i, '|', len - i);
        size_t end = bar ? (size_t)(bar - v) : len;
        char* e = s->subdone[s->n_subdone];
        copy_printable(e, SUBDONE_LEN, v + i, end - i);
        unescape_newlines(e);
        size_t a = 0;
        size_t b = strlen(e);
        while(a < b && is_blank(e[a]))
            a++;
        while(b > a && is_blank(e[b - 1]))
            b--;
        memmove(e, e + a, b - a);
        memset(e + (b - a), 0, SUBDONE_LEN + 1 - (b - a));
        if(b > a) s->n_subdone++;
        i = end + 1;
    }
}

MsgEv parse_msg_ev(const char* v, size_t len) {
    static const char* const names[MsgEvCount] = {
        "", "tool", "task", "subagent", "subagent_done", "session"};
    for(unsigned i = 1; i < MsgEvCount; i++) {
        if(key_is(v, len, names[i])) return (MsgEv)i;
    }
    return MsgEvNone;
}

/* op=list and op=file: a browser page. Keys: sid, path, items (names split on '|', a directory
 * ending with '/'), more, text (a file head). Nothing else in the model changes. */
static void apply_browse(BridgeModel* m, const char* data, size_t size, bool is_file) {
    Browse* b = &m->browse;
    memset(b, 0, sizeof(*b));
    b->active = true;
    b->is_file = is_file;
    const char* p = data;
    const char* end = data + size;
    while(p < end) {
        const char* nl = memchr(p, '\n', end - p);
        size_t line_len = nl ? (size_t)(nl - p) : (size_t)(end - p);
        const char* eq = memchr(p, '=', line_len);
        if(eq) {
            size_t klen = eq - p;
            const char* v = eq + 1;
            size_t vlen = line_len - klen - 1;
            if(key_is(p, klen, "sid")) {
                copy_printable(b->sid, SID_LEN, v, vlen);
            } else if(key_is(p, klen, "path")) {
                copy_printable(b->path, CWD_LEN, v, vlen);
            } else if(key_is(p, klen, "more")) {
                b->more = vlen >= 1 && v[0] != '0';
            } else if(key_is(p, klen, "text")) {
                copy_printable(b->text, BROWSE_TEXT_LEN, v, vlen);
                unescape_newlines(b->text);
            } else if(key_is(p, klen, "items")) {
                size_t i = 0;
                while(i < vlen && b->n < BROWSE_MAX) {
                    size_t j = i;
                    while(j < vlen && v[j] != '|')
                        j++;
                    if(j > i) {
                        copy_printable(b->items[b->n], BROWSE_NAME_LEN, v + i, j - i);
                        b->n++;
                    }
                    i = j + 1;
                }
            }
        }
        p = nl ? nl + 1 : end;
    }
}

/* ---------- Launch answers --------------------------------------------------------- */

/* A value of a message still in its buffer; "" when the key was not there. */
typedef struct {
    const char* v;
    size_t len;
} Span;

/* The value of the last line "key=..." in data (an empty span when there is none). */
static Span find_value(const char* data, size_t size, const char* key) {
    Span out = {"", 0};
    if(!data) return out;
    const char* p = data;
    const char* end = data + size;
    while(p < end) {
        const char* nl = memchr(p, '\n', (size_t)(end - p));
        size_t line_len = nl ? (size_t)(nl - p) : (size_t)(end - p);
        const char* eq = memchr(p, '=', line_len);
        if(eq && key_is(p, (size_t)(eq - p), key)) {
            out.v = eq + 1;
            out.len = line_len - (size_t)(eq - p) - 1;
        }
        p = nl ? nl + 1 : end;
    }
    return out;
}

/* The next '|' field of list from *pos (an empty field for a list that has run out). */
static Span next_field(Span list, size_t* pos) {
    Span f = {"", 0};
    if(*pos > list.len) return f;
    size_t j = *pos;
    while(j < list.len && list.v[j] != '|')
        j++;
    f.v = list.v + *pos;
    f.len = j - *pos;
    *pos = j + 1;
    return f;
}

void parse_launch_list(const char* data, size_t size, LaunchList* out) {
    if(!out) return;
    memset(out, 0, sizeof(*out));
    Span items = find_value(data, size, "items");
    Span next = find_value(data, size, "next");
    Span run = find_value(data, size, "run");
    Span desc = find_value(data, size, "desc");
    size_t ip = 0, np = 0, rp = 0, dp = 0;
    /* position by position: a dropped name takes its next, run and desc with it */
    for(unsigned i = 0; i < LAUNCH_MAX && ip <= items.len; i++) {
        Span name = next_field(items, &ip);
        Span when = next_field(next, &np);
        Span on = next_field(run, &rp);
        Span what = next_field(desc, &dp);
        if(name.len == 0) continue;
        copy_printable(out->names[out->n], LAUNCH_NAME_LEN, name.v, name.len);
        copy_printable(out->next[out->n], LAUNCH_NEXT_LEN, when.v, when.len);
        out->run[out->n] = on.len == 1 && on.v[0] == '1';
        copy_printable(out->desc[out->n], LAUNCH_DESC_LEN, what.v, what.len);
        out->n++;
    }
}

void parse_launch_result(const char* data, size_t size, LaunchResult* out) {
    if(!out) return;
    memset(out, 0, sizeof(*out));
    Span name = find_value(data, size, "name");
    Span note = find_value(data, size, "note");
    Span ok = find_value(data, size, "ok");
    copy_printable(out->name, LAUNCH_NAME_LEN, name.v, name.len);
    copy_printable(out->note, LAUNCH_NOTE_LEN, note.v, note.len);
    out->ok = ok.len == 1 && ok.v[0] == '1';
}

/* ---------- hardware messages ------------------------------------------------------- */

static bool ir_name_char(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           c == '_' || c == '-';
}

/* 1..IR_PROTO_LEN name characters. */
static bool ir_name_ok(const char* v, size_t len) {
    if(len == 0 || len > IR_PROTO_LEN) return false;
    for(size_t i = 0; i < len; i++) {
        if(!ir_name_char(v[i])) return false;
    }
    return true;
}

/* 1..IR_HEX_MAX hex digits into *out. */
static bool parse_hex32(Span s, uint32_t* out) {
    if(s.len == 0 || s.len > IR_HEX_MAX) return false;
    uint32_t n = 0;
    for(size_t i = 0; i < s.len; i++) {
        char c = s.v[i];
        uint32_t d;
        if(c >= '0' && c <= '9') {
            d = (uint32_t)(c - '0');
        } else if(c >= 'a' && c <= 'f') {
            d = (uint32_t)(c - 'a') + 10;
        } else if(c >= 'A' && c <= 'F') {
            d = (uint32_t)(c - 'A') + 10;
        } else {
            return false;
        }
        n = (n << 4) | d; /* at most 8 digits: never overflows */
    }
    *out = n;
    return true;
}

/* True if data has a line "key=...". */
static bool has_key(const char* data, size_t size, const char* key) {
    if(!data) return false;
    const char* p = data;
    const char* end = data + size;
    while(p < end) {
        const char* nl = memchr(p, '\n', (size_t)(end - p));
        size_t line_len = nl ? (size_t)(nl - p) : (size_t)(end - p);
        const char* eq = memchr(p, '=', line_len);
        if(eq && key_is(p, (size_t)(eq - p), key)) return true;
        p = nl ? nl + 1 : end;
    }
    return false;
}

IrDrop parse_ir(const char* data, size_t size, IrCmd* out) {
    IrCmd c;
    memset(&c, 0, sizeof(c));
    Span proto = find_value(data, size, "proto");
    Span addr = find_value(data, size, "addr");
    Span cmd = find_value(data, size, "cmd");
    Span n = find_value(data, size, "n");
    uint16_t times = 1;
    IrDrop drop = IrDropNone;
    if(proto.len == 0) {
        drop = IrDropNoProto;
    } else if(!ir_name_ok(proto.v, proto.len)) {
        drop = IrDropBadProto;
    } else if(!parse_hex32(addr, &c.addr)) {
        drop = IrDropBadAddr;
    } else if(!parse_hex32(cmd, &c.cmd)) {
        drop = IrDropBadCmd;
    } else if(has_key(data, size, "n") && (!parse_uint(n.v, n.len, IR_N_MAX, &times) || times == 0)) {
        drop = IrDropBadN;
    }
    if(drop != IrDropNone) {
        memset(&c, 0, sizeof(c));
    } else {
        copy_field(c.proto, IR_PROTO_LEN, proto.v, proto.len);
        c.n = (uint8_t)times;
    }
    c.drop = (uint8_t)drop;
    if(out) *out = c;
    return drop;
}

const char* ir_drop_name(IrDrop drop) {
    static const char* const names[IrDropCount] = {
        "ok", "no-proto", "bad-proto", "bad-addr", "bad-cmd", "bad-n"};
    return (unsigned)drop < IrDropCount ? names[drop] : "?";
}

void parse_hw_note(const char* data, size_t size, HwNote* out) {
    if(!out) return;
    memset(out, 0, sizeof(*out));
    Span note = find_value(data, size, "note");
    Span ok = find_value(data, size, "ok");
    copy_printable(out->note, HW_NOTE_LEN, note.v, note.len);
    out->ok = ok.len == 1 && ok.v[0] == '1';
}

size_t format_irkey(const char* proto, uint32_t addr, uint32_t cmd, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = 0;
    if(!proto || !ir_name_ok(proto, strlen(proto))) return 0;
    int n = snprintf(
        out,
        cap,
        "op=irkey\nproto=%s\naddr=%lX\ncmd=%lX\n",
        proto,
        (unsigned long)addr,
        (unsigned long)cmd);
    if(n < 0 || (size_t)n >= cap) {
        out[0] = 0;
        return 0;
    }
    return (size_t)n;
}

size_t format_tag(const uint8_t* uid, size_t len, const char* kind, char* out, size_t cap) {
    static const char hex[] = "0123456789ABCDEF";
    if(!out || cap == 0) return 0;
    out[0] = 0;
    if(!uid || len < TAG_UID_MIN || len > TAG_UID_MAX) return 0;
    char uid_hex[2 * TAG_UID_MAX + 1];
    for(size_t i = 0; i < len; i++) {
        uid_hex[2 * i] = hex[uid[i] >> 4];
        uid_hex[2 * i + 1] = hex[uid[i] & 0x0F];
    }
    uid_hex[2 * len] = 0;
    char name[TAG_KIND_LEN + 1];
    if(!kind || !kind[0]) kind = "tag";
    copy_printable(name, TAG_KIND_LEN, kind, strlen(kind));
    int n = snprintf(out, cap, "op=tag\nuid=%s\nkind=%s\n", uid_hex, name);
    if(n < 0 || (size_t)n >= cap) {
        out[0] = 0;
        return 0;
    }
    return (size_t)n;
}

size_t format_age(uint32_t seconds, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    int n;
    if(seconds < 60) {
        n = snprintf(out, cap, "%us", (unsigned)seconds);
    } else if(seconds < 3600) {
        n = snprintf(out, cap, "%um", (unsigned)(seconds / 60));
    } else if(seconds < 86400) {
        n = snprintf(
            out, cap, "%uh %02um", (unsigned)(seconds / 3600), (unsigned)(seconds % 3600 / 60));
    } else {
        n = snprintf(
            out, cap, "%ud %uh", (unsigned)(seconds / 86400), (unsigned)(seconds % 86400 / 3600));
    }
    if(n < 0) {
        out[0] = 0;
        return 0;
    }
    return (size_t)n < cap ? (size_t)n : cap - 1;
}

void apply_message(BridgeModel* m, const char* data, size_t size) {
    char sid[SID_LEN + 1] = "";
    char agent[AGENT_LEN + 1] = "";
    char project[PROJECT_LEN + 1] = "";
    char title[TITLE_LEN + 1] = "";
    char id[ID_LEN + 1] = "";
    char opts_raw[MAX_OPTS * (OPT_LEN + 1) + 1] = "";
    char meta[META_LEN + 1] = "";
    bool got_meta = false;
    RawValue body = {0}, model = {0}, cost = {0}, tok = {0}, cwd = {0}, reset5h = {0},
             reset7d = {0}, subs = {0}, subdone = {0};
    int16_t ctx_pct = TAB_NONE, turns = TAB_NONE, subn = TAB_NONE, plan5h = TAB_NONE,
            plan7d = TAB_NONE;
    uint16_t tab_keys = 0, tab_bad = 0;
    State state = StateRunning;
    bool got_state = false;
    bool remove = false;
    bool badge = false;

    m->last_sess = -1;
    m->last_removed = false;
    m->last_gone = -1;
    m->last_quiet = false;
    m->last_ev = MsgEvNone;
    m->last_browse = false;
    m->last_launch = LaunchMsgNone;
    m->last_hw = HwMsgNone;
    m->last_ignored = 0;
    m->last_tab_keys = 0;
    m->last_tab_bad = 0;

    const char* p = data;
    const char* end = data + size;
    while(p < end) {
        const char* nl = memchr(p, '\n', end - p);
        size_t line_len = nl ? (size_t)(nl - p) : (size_t)(end - p);
        const char* eq = memchr(p, '=', line_len);
        if(eq) {
            size_t klen = eq - p;
            const char* v = eq + 1;
            size_t vlen = line_len - klen - 1;
            if(key_is(p, klen, "op")) {
                remove = key_is(v, vlen, "remove");
                if(key_is(v, vlen, "list") || key_is(v, vlen, "file")) { /* a browser page */
                    m->last_browse = true;
                    apply_browse(m, data, size, key_is(v, vlen, "file"));
                    m->last_sess = -1;
                    return;
                }
                if(key_is(v, vlen, "launchlist")) { /* the Launch screen's templates */
                    m->last_launch = LaunchMsgList;
                    parse_launch_list(data, size, &m->launches);
                    return;
                }
                if(key_is(v, vlen, "launched")) { /* the result of starting one */
                    m->last_launch = LaunchMsgResult;
                    parse_launch_result(data, size, &m->launched);
                    return;
                }
                if(key_is(v, vlen, "ir")) { /* an infrared signal to transmit */
                    m->last_hw = HwMsgIr;
                    parse_ir(data, size, &m->ir);
                    return;
                }
                if(key_is(v, vlen, "irdone")) { /* what a remote key did */
                    m->last_hw = HwMsgIrDone;
                    parse_hw_note(data, size, &m->irdone);
                    return;
                }
                if(key_is(v, vlen, "tagged")) { /* what a tag did */
                    m->last_hw = HwMsgTagged;
                    parse_hw_note(data, size, &m->tagged);
                    return;
                }
            } else if(key_is(p, klen, "sid")) {
                copy_field(sid, SID_LEN, v, vlen);
            } else if(key_is(p, klen, "agent")) {
                copy_field(agent, AGENT_LEN, v, vlen);
            } else if(key_is(p, klen, "project")) {
                copy_field(project, PROJECT_LEN, v, vlen);
            } else if(key_is(p, klen, "state")) {
                state = parse_state(v, vlen);
                got_state = true;
            } else if(key_is(p, klen, "title")) {
                copy_field(title, TITLE_LEN, v, vlen);
            } else if(key_is(p, klen, "body")) {
                body = (RawValue){v, vlen, true};
            } else if(key_is(p, klen, "id")) {
                copy_field(id, ID_LEN, v, vlen);
            } else if(key_is(p, klen, "ev")) {
                m->last_ev = (uint8_t)parse_msg_ev(v, vlen);
            } else if(key_is(p, klen, "quiet")) {
                m->last_quiet = (vlen >= 1 && v[0] != '0');
            } else if(key_is(p, klen, "night")) {
                m->night = (vlen >= 1 && v[0] != '0');
            } else if(key_is(p, klen, "badge")) {
                badge = vlen == 1 && v[0] == '1';
            } else if(key_is(p, klen, "opts")) {
                copy_field(opts_raw, sizeof(opts_raw) - 1, v, vlen);
            } else if(key_is(p, klen, "meta")) {
                copy_field(meta, META_LEN, v, vlen);
                sanitize_ascii(meta);
                got_meta = true;
            } else if(key_is(p, klen, "ctx_pct")) {
                tab_keys |= TAB_KEY_CTX;
                ctx_pct = tab_number(v, vlen, CTX_PCT_MAX, TAB_KEY_CTX, &tab_bad);
            } else if(key_is(p, klen, "turns")) {
                tab_keys |= TAB_KEY_TURNS;
                turns = tab_number(v, vlen, TURNS_MAX, TAB_KEY_TURNS, &tab_bad);
            } else if(key_is(p, klen, "subn")) {
                tab_keys |= TAB_KEY_SUBN;
                subn = tab_number(v, vlen, SUBN_MAX, TAB_KEY_SUBN, &tab_bad);
            } else if(key_is(p, klen, "plan5h")) {
                tab_keys |= TAB_KEY_PLAN5H;
                plan5h = tab_number(v, vlen, PLAN_PCT_MAX, TAB_KEY_PLAN5H, &tab_bad);
            } else if(key_is(p, klen, "plan7d")) {
                tab_keys |= TAB_KEY_PLAN7D;
                plan7d = tab_number(v, vlen, PLAN_PCT_MAX, TAB_KEY_PLAN7D, &tab_bad);
            } else if(key_is(p, klen, "reset5h")) {
                tab_keys |= TAB_KEY_RESET5H;
                reset5h = (RawValue){v, vlen, true};
                if(vlen) {
                    tab_bad &= (uint16_t)~TAB_KEY_RESET5H;
                } else {
                    tab_bad |= TAB_KEY_RESET5H;
                }
            } else if(key_is(p, klen, "reset7d")) {
                tab_keys |= TAB_KEY_RESET7D;
                reset7d = (RawValue){v, vlen, true};
                if(vlen) {
                    tab_bad &= (uint16_t)~TAB_KEY_RESET7D;
                } else {
                    tab_bad |= TAB_KEY_RESET7D;
                }
            } else if(key_is(p, klen, "cwd")) {
                tab_keys |= TAB_KEY_CWD;
                cwd = (RawValue){v, vlen, true};
                if(vlen) {
                    tab_bad &= (uint16_t)~TAB_KEY_CWD;
                } else {
                    tab_bad |= TAB_KEY_CWD;
                }
            } else if(key_is(p, klen, "tok")) {
                tab_keys |= TAB_KEY_TOK;
                tok = (RawValue){v, vlen, true};
                if(vlen) {
                    tab_bad &= (uint16_t)~TAB_KEY_TOK;
                } else {
                    tab_bad |= TAB_KEY_TOK;
                }
            } else if(key_is(p, klen, "cost")) {
                tab_keys |= TAB_KEY_COST;
                cost = (RawValue){v, vlen, true};
                if(vlen) {
                    tab_bad &= (uint16_t)~TAB_KEY_COST;
                } else {
                    tab_bad |= TAB_KEY_COST; /* empty: keep the cost the session had */
                }
            } else if(key_is(p, klen, "model")) {
                tab_keys |= TAB_KEY_MODEL;
                model = (RawValue){v, vlen, true};
                if(vlen) {
                    tab_bad &= (uint16_t)~TAB_KEY_MODEL;
                } else {
                    tab_bad |= TAB_KEY_MODEL; /* empty: keep the model the session had */
                }
            } else if(key_is(p, klen, "subs")) {
                tab_keys |= TAB_KEY_SUBS;
                subs = (RawValue){v, vlen, true};
            } else if(key_is(p, klen, "subdone")) {
                tab_keys |= TAB_KEY_SUBDONE;
                subdone = (RawValue){v, vlen, true};
            } else if(m->last_ignored < UINT8_MAX) {
                m->last_ignored++; /* unknown key */
            }
        } else if(line_len && m->last_ignored < UINT8_MAX) {
            m->last_ignored++; /* no '=' */
        }
        p = nl ? nl + 1 : end;
    }
    if(!sid[0]) {
        snprintf(sid, sizeof(sid), "%s:%s", agent[0] ? agent : "agent", project);
    }

    m->last_sess = -1;
    m->last_removed = false;
    m->last_tab_keys = tab_keys;
    m->last_tab_bad = tab_bad;

    if(remove) {
        int slot = session_find(m, sid);
        if(slot >= 0) {
            if(m->ask.active && m->ask.sess == slot) m->ask.active = false;
            m->sessions[slot].used = false;
            m->last_removed = true;
            m->last_gone = (int8_t)slot;
        }
        return;
    }

    int slot = session_find(m, sid);
    if(slot < 0) slot = session_alloc(m, sid);
    Session* s = &m->sessions[slot];
    s->seq = ++m->seq;
    if(agent[0]) strcpy(s->agent, agent);
    if(project[0]) strcpy(s->project, project);
    strcpy(s->title, title);
    /* no body key: empty. The computer cuts the text to BODY_LEN before escaping, so the cut is
     * made on the unescaped text */
    copy_unescaped(s->body, BODY_LEN, body.seen ? body.v : "", body.len);
    if(got_meta) strcpy(s->meta, meta); /* absent key: keep what the session had */
    /* tab keys: absent or dropped keeps the previous value; see bridge_msg.h */
    if(ctx_pct != TAB_NONE) s->ctx_pct = (int8_t)ctx_pct;
    if(turns != TAB_NONE) s->turns = turns;
    if(subn != TAB_NONE) s->subn = (int8_t)subn;
    if(plan5h != TAB_NONE) s->plan5h = (int8_t)plan5h;
    if(plan7d != TAB_NONE) s->plan7d = (int8_t)plan7d;
    if(cost.seen && cost.len) copy_printable(s->cost, COST_LEN, cost.v, cost.len);
    if(tok.seen && tok.len) copy_printable(s->tok, TOK_LEN, tok.v, tok.len);
    if(cwd.seen && cwd.len) copy_printable(s->cwd, CWD_LEN, cwd.v, cwd.len);
    if(reset5h.seen && reset5h.len) copy_printable(s->reset5h, RESET_LEN, reset5h.v, reset5h.len);
    if(reset7d.seen && reset7d.len) copy_printable(s->reset7d, RESET_LEN, reset7d.v, reset7d.len);
    if(model.seen && model.len) copy_printable(s->model, MODEL_LEN, model.v, model.len);
    if(subs.seen) apply_subs(s, subs.v, subs.len);
    if(subdone.seen) apply_subdone(s, subdone.v, subdone.len);

    if(opts_raw[0] || (got_state && state == StateAsk)) {
        Ask* a = &m->ask;
        memset(a, 0, sizeof(Ask));
        a->active = true;
        a->sess = slot;
        a->badge = badge;
        strcpy(a->id, id);
        const char* v = opts_raw;
        for(uint8_t sent = 0; *v && a->n_opts < MAX_OPTS && sent < UINT8_MAX; sent++) {
            const char* bar = strchr(v, '|');
            size_t l = bar ? (size_t)(bar - v) : strlen(v);
            if(l) { /* an empty option would be a blank button */
                a->opt_index[a->n_opts] = sent;
                copy_field(a->opts[a->n_opts++], OPT_LEN, v, l);
            }
            v += l + (bar ? 1 : 0);
        }
        if(a->n_opts == 0) {
            strcpy(a->opts[0], "OK");
            a->n_opts = 1;
        }
        s->state = StateAsk;
    } else {
        s->state = got_state ? state : StateRunning;
        if(m->ask.active && m->ask.sess == slot) m->ask.active = false;
    }
    m->last_sess = slot;
}

/* snprintf at out + used, never past cap; returns the new used length (at most cap - 1). */
static size_t append_fmt(char* out, size_t cap, size_t used, const char* fmt, ...)
    __attribute__((format(printf, 4, 5)));
static size_t append_fmt(char* out, size_t cap, size_t used, const char* fmt, ...) {
    if(used + 1 >= cap) return used;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(out + used, cap - used, fmt, ap);
    va_end(ap);
    if(n < 0) {
        out[used] = 0;
        return used;
    }
    used += (size_t)n;
    return used < cap ? used : cap - 1;
}

size_t describe_tab_keys(const BridgeModel* m, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    out[0] = 0;
    uint16_t keys = m->last_tab_keys;
    uint16_t bad = m->last_tab_bad;
    if(!keys || m->last_sess < 0 || m->last_sess >= MAX_SESSIONS) return 0;
    const Session* s = &m->sessions[m->last_sess];
    size_t used = 0;
    if(keys & TAB_KEY_CTX) {
        used = (bad & TAB_KEY_CTX) ? append_fmt(out, cap, used, " ctx=?") :
                                     append_fmt(out, cap, used, " ctx=%d", s->ctx_pct);
    }
    if(keys & TAB_KEY_TURNS) {
        used = (bad & TAB_KEY_TURNS) ? append_fmt(out, cap, used, " turns=?") :
                                       append_fmt(out, cap, used, " turns=%d", s->turns);
    }
    if(keys & TAB_KEY_SUBN) {
        used = (bad & TAB_KEY_SUBN) ? append_fmt(out, cap, used, " subn=?") :
                                      append_fmt(out, cap, used, " subn=%d", s->subn);
    }
    if(keys & TAB_KEY_SUBS) used = append_fmt(out, cap, used, " subs=%u", (unsigned)s->n_subs);
    if(keys & TAB_KEY_SUBDONE)
        used = append_fmt(out, cap, used, " subdone=%u", (unsigned)s->n_subdone);
    if(keys & TAB_KEY_PLAN5H) {
        used = (bad & TAB_KEY_PLAN5H) ? append_fmt(out, cap, used, " plan5h=?") :
                                        append_fmt(out, cap, used, " plan5h=%d", s->plan5h);
    }
    if(keys & TAB_KEY_PLAN7D) {
        used = (bad & TAB_KEY_PLAN7D) ? append_fmt(out, cap, used, " plan7d=?") :
                                        append_fmt(out, cap, used, " plan7d=%d", s->plan7d);
    }
    if(keys & TAB_KEY_TOK) {
        used = (bad & TAB_KEY_TOK) ? append_fmt(out, cap, used, " tok=?") :
                                     append_fmt(out, cap, used, " tok=%s", s->tok);
    }
    if(keys & TAB_KEY_RESET5H) {
        used = (bad & TAB_KEY_RESET5H) ? append_fmt(out, cap, used, " reset5h=?") :
                                         append_fmt(out, cap, used, " reset5h=%s", s->reset5h);
    }
    if(keys & TAB_KEY_RESET7D) {
        used = (bad & TAB_KEY_RESET7D) ? append_fmt(out, cap, used, " reset7d=?") :
                                         append_fmt(out, cap, used, " reset7d=%s", s->reset7d);
    }
    if(keys & TAB_KEY_CWD) {
        used = (bad & TAB_KEY_CWD) ?
                   append_fmt(out, cap, used, " cwd=?") :
                   append_fmt(out, cap, used, " cwd=%u", (unsigned)strlen(s->cwd));
    }
    if(keys & TAB_KEY_COST) {
        used = (bad & TAB_KEY_COST) ? append_fmt(out, cap, used, " cost=?") :
                                      append_fmt(out, cap, used, " cost=%s", s->cost);
    }
    if(keys & TAB_KEY_MODEL) {
        used = (bad & TAB_KEY_MODEL) ? append_fmt(out, cap, used, " model=?") :
                                       append_fmt(out, cap, used, " model=%s", s->model);
    }
    return used;
}

static int reply_index(const Ask* a, int index) {
    return index >= a->n_opts ? -1 : index;
}

int format_reply(const BridgeModel* m, int index, char* out, size_t cap) {
    const Ask* a = &m->ask;
    if(!a->active || cap == 0) return 0;
    const Session* s = &m->sessions[a->sess];
    index = reply_index(a, index);
    const char* label = index >= 0 ? a->opts[index] : "";
    int sent = index >= 0 ? a->opt_index[index] : -1;
    int n = snprintf(out, cap, "id=%s\nsid=%s\nindex=%d\nlabel=%s\n", a->id, s->sid, sent, label);
    if(n < 0) n = 0;
    if(n >= (int)cap) n = cap - 1;
    return n;
}

void apply_reply(BridgeModel* m, int index) {
    Ask* a = &m->ask;
    if(!a->active) return;
    Session* s = &m->sessions[a->sess];
    index = reply_index(a, index);
    s->state = StateRunning;
    snprintf(s->title, TITLE_LEN + 1, "%s", index >= 0 ? "Answered" : "Dismissed");
    snprintf(s->body, BODY_LEN + 1, "%s", index >= 0 ? a->opts[index] : "Back pressed");
    s->seq = ++m->seq;
    a->active = false;
}

/* ---------- text layout ------------------------------------------------------------ */

uint8_t wrap_text(
    const char* text,
    uint16_t w,
    uint8_t max_lines,
    WrapMeasureFn measure,
    WrapLineFn emit,
    void* ctx) {
    char line[WRAP_LINE_CAP];
    char cand[WRAP_LINE_CAP];
    size_t ll = 0;
    uint8_t lines = 0;
    const char* p = text;
    line[0] = 0;

    while(*p && lines < max_lines) {
        const char* ws = p;
        while(*p && *p != ' ' && *p != '\n')
            p++;
        size_t wl = p - ws;
        if(wl > WRAP_WORD_MAX) {
            wl = WRAP_WORD_MAX;
            p = ws + wl;
        }

        if(ll == 0) {
            size_t k = wl;
            memcpy(cand, ws, k);
            cand[k] = 0;
            while(k > 1 && measure(ctx, cand) > w)
                cand[--k] = 0;
            memcpy(line, cand, k + 1);
            ll = k;
            if(k < wl) { /* the word alone is too wide: emit what fits, redo the rest */
                emit(ctx, lines, line);
                lines++;
                ll = 0;
                line[0] = 0;
                p = ws + k;
                continue;
            }
        } else {
            if(ll + 1 + wl + 1 > sizeof(cand)) { /* would overflow: flush, redo the word */
                emit(ctx, lines, line);
                lines++;
                ll = 0;
                line[0] = 0;
                p = ws;
                continue;
            }
            size_t cl = ll;
            memcpy(cand, line, ll);
            cand[cl++] = ' ';
            memcpy(cand + cl, ws, wl);
            cl += wl;
            cand[cl] = 0;
            if(cl >= sizeof(line) - 2 || measure(ctx, cand) > w) {
                emit(ctx, lines, line);
                lines++;
                ll = 0;
                line[0] = 0;
                p = ws;
                continue;
            }
            memcpy(line, cand, cl + 1);
            ll = cl;
        }

        bool newline = (*p == '\n');
        while(*p == ' ' || *p == '\n')
            p++;
        if(newline && lines < max_lines) {
            emit(ctx, lines, line);
            lines++;
            ll = 0;
            line[0] = 0;
        }
    }
    if(ll && lines < max_lines) {
        emit(ctx, lines, line);
        lines++;
    }
    return lines;
}

uint8_t wrap_chars(
    const char* text,
    uint16_t w,
    uint8_t max_lines,
    WrapMeasureFn measure,
    WrapLineFn emit,
    void* ctx) {
    char line[WRAP_LINE_CAP];
    size_t n = 0;
    uint8_t lines = 0;
    line[0] = 0;
    for(const char* p = text; *p && lines < max_lines; p++) {
        line[n] = *p; /* n <= WRAP_LINE_CAP - 2 here */
        line[n + 1] = 0;
        if(n > 0 && (n + 2 >= sizeof(line) || measure(ctx, line) > w)) {
            line[n] = 0; /* the character did not fit: it opens the next line */
            emit(ctx, lines++, line);
            line[0] = *p;
            line[1] = 0;
            n = 1;
        } else {
            n++;
        }
    }
    if(n && lines < max_lines) emit(ctx, lines++, line);
    return lines;
}

/* ---------- agent marks --------------------------------------------------------------- */

static bool is_alnum(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

AgentKind agent_kind(const char* agent) {
    static const struct {
        const char* prefix;
        AgentKind kind;
    } prefixes[] = {
        {"claude", AgentClaude},
        {"cursor", AgentCursor},
        {"codex", AgentCodex},
        {"openai", AgentCodex},
        {"gemini", AgentGemini},
        {"copilot", AgentCopilot},
        {"windsurf", AgentWindsurf},
    };
    if(!agent) return AgentGeneric;
    for(size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++) {
        if(!strncmp(agent, prefixes[i].prefix, strlen(prefixes[i].prefix)))
            return prefixes[i].kind;
    }
    if(agent[0] == 'p' && agent[1] == 'i' && !is_alnum(agent[2])) return AgentPi;
    return AgentGeneric;
}

/* ---------- lists and scrolling ----------------------------------------------------- */

uint8_t scroll_max(uint8_t lines, uint8_t visible) {
    return lines > visible ? (uint8_t)(lines - visible) : 0;
}

uint8_t scroll_move(uint8_t scroll, uint8_t lines, uint8_t visible, int dir) {
    uint8_t max = scroll_max(lines, visible);
    if(scroll > max) scroll = max;
    if(dir < 0 && scroll > 0) scroll--;
    if(dir > 0 && scroll < max) scroll++;
    return scroll;
}

uint8_t list_window(uint8_t* cursor, uint8_t* top, unsigned rows, unsigned visible) {
    if(*cursor >= rows) *cursor = 0;
    if(*cursor < *top) *top = *cursor;
    if(*cursor >= *top + visible) *top = (uint8_t)(*cursor - visible + 1);
    if(*top + visible > rows) *top = rows > visible ? (uint8_t)(rows - visible) : 0;
    return *top;
}

void path_parent(const char* path, char* out, size_t cap) {
    if(!out || cap == 0) return;
    const char* slash = path ? strrchr(path, '/') : NULL;
    size_t n = slash ? (size_t)(slash - path) : 0;
    if(n >= cap) n = cap - 1;
    if(n) memmove(out, path, n); /* out may be path itself */
    out[n] = 0;
}

size_t path_join(const char* dir, const char* name, char* out, size_t cap) {
    if(!out || cap == 0) return 0;
    size_t have = dir ? strlen(dir) : 0;
    if(have > cap - 1) have = cap - 1;
    if(have) memcpy(out, dir, have);
    if(have && have + 1 < cap - 1) out[have++] = '/';
    size_t keep = name ? strlen(name) : 0;
    if(keep && name[keep - 1] == '/') keep--; /* a folder's mark */
    if(keep > cap - 1 - have) keep = cap - 1 - have;
    if(keep) memcpy(out + have, name, keep);
    out[have + keep] = 0;
    return have + keep;
}

uint8_t browse_pick(const Browse* b, uint8_t cursor, int dir) {
    int n = b->n < BROWSE_MAX ? b->n : BROWSE_MAX;
    if(n == 0) return 0;
    if(cursor >= n) cursor = (uint8_t)(n - 1);
    /* first the way the cursor moves, then the other way; a page of headings only keeps it */
    int step = dir < 0 ? -1 : 1;
    for(int pass = 0; pass < 2; pass++, step = -step) {
        for(int c = cursor; c >= 0 && c < n; c += step) {
            if(b->items[c][0] != '#') return (uint8_t)c;
        }
    }
    return cursor;
}
