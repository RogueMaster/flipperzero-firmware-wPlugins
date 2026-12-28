/* bridge_msg: the firmware-independent part of the Agent Bridge app.
 *
 * Parses the key=value messages the computer pushes, keeps the session table and the active
 * question, formats the reply that goes back, and word-wraps text through a caller-supplied
 * width function. It has no furi dependency, so the same code is compiled into the FAP and
 * into the host tests (see tests/run.sh).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define MAX_SESSIONS 8
#define SID_LEN      40 /* agent + ':' + project */
#define AGENT_LEN    12
#define PROJECT_LEN  24
#define TITLE_LEN    60
#define BODY_LEN     600 /* the whole answer of a turn; wrapped on the Feed tab */
#define ID_LEN       24
#define MAX_OPTS     4
#define OPT_LEN      24
#define META_LEN     32 /* short stats line, e.g. tokens used; printable ASCII only */

/* Tab keys (Stats and Subs tabs of a session's detail). All optional and sticky per session;
 * numbers outside their range and anything that is not plain digits are dropped. */
#define MODEL_LEN   12 /* model name, printable ASCII */
#define MAX_SUBS    4 /* subagent names kept per session */
#define SUB_LEN     16 /* one subagent name */
#define MAX_SUBDONE 3 /* finished subagents kept per session, newest first */
#define SUBDONE_LEN 120 /* one "<type>: <final text>" entry, backslash-n escapes as in reply */
#define PLAN_PCT_MAX \
    100 /* plan5h / plan7d: the plan's 5-hour and 7-day usage, from the status line */
#define COST_LEN    12 /* cost: the session's cost as text, e.g. "$1.23" */
#define TOK_LEN     8 /* tok: the turn's output tokens as text, e.g. "5.7k" */
#define CWD_LEN     96 /* cwd: the agent's working directory, for the Info tab */
#define RESET_LEN   8 /* reset5h / reset7d: time until a plan window resets, as text */
#define CTX_PCT_MAX 100
#define TURNS_MAX   9999
#define SUBN_MAX    99
#define TAB_NONE    (-1) /* ctx_pct, turns and subn before any message set them */

/* Bits of BridgeModel.last_tab_keys / last_tab_bad, one per tab key. */
#define TAB_KEY_CTX     (1u << 0)
#define TAB_KEY_MODEL   (1u << 1)
#define TAB_KEY_TURNS   (1u << 2)
#define TAB_KEY_SUBS    (1u << 3)
#define TAB_KEY_SUBN    (1u << 4)
#define TAB_KEY_SUBDONE (1u << 5)
#define TAB_KEY_PLAN5H  (1u << 6)
#define TAB_KEY_PLAN7D  (1u << 7)
#define TAB_KEY_COST    (1u << 8)
#define TAB_KEY_TOK     (1u << 9)
#define TAB_KEY_CWD     (1u << 10)
#define TAB_KEY_RESET5H (1u << 11)
#define TAB_KEY_RESET7D (1u << 12)

/* describe_tab_keys needs at most this much (" ctx=100 turns=9999 subn=99 subs=4 subdone=3
 * plan5h=100 plan7d=100 cost=<12> model=<12>" is 103 bytes, plus the NUL) */
#define TAB_DESC_LEN 168

#define WRAP_WORD_MAX 40 /* wrap_text cuts a word longer than this */
#define WRAP_LINE_CAP 64 /* wrap_text builds lines in buffers of this size (incl. NUL) */

typedef enum {
    StateIdle,
    StateRunning,
    StateAsk,
    StateDone,
    StateFailed,
} State;

typedef struct {
    bool used;
    uint32_t seq;
    char sid[SID_LEN + 1];
    char agent[AGENT_LEN + 1];
    char project[PROJECT_LEN + 1];
    State state;
    char title[TITLE_LEN + 1];
    char body[BODY_LEN + 1];
    char meta[META_LEN + 1]; /* sticky: kept until a message sets or clears it */

    /* tab keys, sticky: a message without the key (or with a dropped value) keeps them */
    int8_t ctx_pct; /* 0..CTX_PCT_MAX, TAB_NONE = not known */
    int16_t turns; /* 0..TURNS_MAX, TAB_NONE = not known */
    int8_t subn; /* running subagents 0..SUBN_MAX, TAB_NONE = not known */
    int8_t plan5h; /* 0..PLAN_PCT_MAX, TAB_NONE = not known */
    int8_t plan7d; /* 0..PLAN_PCT_MAX, TAB_NONE = not known */
    char cost[COST_LEN + 1]; /* "" = not known */
    char tok[TOK_LEN + 1]; /* "" = not known */
    char cwd[CWD_LEN + 1]; /* "" = not known */
    char reset5h[RESET_LEN + 1]; /* "" = not known */
    char reset7d[RESET_LEN + 1]; /* "" = not known */
    uint8_t n_subs; /* names in subs[0..n_subs), each non-empty */
    char model[MODEL_LEN + 1];
    char subs[MAX_SUBS][SUB_LEN + 1];
    uint8_t n_subdone; /* entries in subdone[0..n_subdone), each non-empty */
    char subdone[MAX_SUBDONE][SUBDONE_LEN + 1]; /* may hold '\n'; every other byte printable ASCII */
} Session;

/* The `ev` key: what kind of update a message is, for the notification policy. */
typedef enum {
    MsgEvNone, /* no ev key, or an unknown value */
    MsgEvTool, /* ev=tool: a tool call */
    MsgEvTask, /* ev=task: a new prompt */
    MsgEvSubagent, /* ev=subagent: a subagent started */
    MsgEvSubagentDone, /* ev=subagent_done: a subagent finished */
    MsgEvSession, /* ev=session: a session opened */
    MsgEvCount,
} MsgEv;

/* Parse an ev value (len bytes); MsgEvNone for anything unknown. */
MsgEv parse_msg_ev(const char* v, size_t len);

/* The file browser's current page (op=list / op=file from the computer): a directory listing of
 * the agent's working folder, or the head of one file. One page at a time. */
#define BROWSE_MAX      16 /* entries per page */
#define BROWSE_NAME_LEN 24 /* one entry; a directory ends with '/' */
#define BROWSE_TEXT_LEN 600 /* the head of a file (backslash-n escapes turned into line breaks) */

typedef struct {
    bool active; /* a page arrived since the last clear */
    bool is_file; /* text holds a file head; else items hold a listing */
    bool more; /* the listing was cut at BROWSE_MAX */
    char sid[SID_LEN + 1];
    char path[CWD_LEN + 1]; /* relative to the session's folder; "" = the folder itself */
    uint8_t n;
    char items[BROWSE_MAX][BROWSE_NAME_LEN + 1];
    char text[BROWSE_TEXT_LEN + 1];
} Browse;

/* The Launch screen's answers from the computer. op=launchlist: the launch templates that live on
 * the computer (items, next, run and desc are four '|' lists read position by position). op=launched:
 * the result of starting one. Neither touches a session. */
#define LAUNCH_MAX      8 /* templates per list */
#define LAUNCH_NAME_LEN 24 /* one template name */
#define LAUNCH_NEXT_LEN 10 /* when it runs next: "09:00", "Mon 09:00", "in 5m", "-" */
#define LAUNCH_NOTE_LEN 40 /* the result's note: "Started", or the error */
#define LAUNCH_DESC_LEN 40 /* what a template does, in the owner's words */

typedef struct {
    uint8_t n; /* templates in names[0..n), each non-empty */
    char names[LAUNCH_MAX][LAUNCH_NAME_LEN + 1];
    char next[LAUNCH_MAX][LAUNCH_NEXT_LEN + 1]; /* "" when the computer sent none */
    bool run[LAUNCH_MAX]; /* running now */
    char desc[LAUNCH_MAX][LAUNCH_DESC_LEN + 1]; /* "" when the computer sent none */
} LaunchList;

typedef struct {
    bool ok;
    char name[LAUNCH_NAME_LEN + 1];
    char note[LAUNCH_NOTE_LEN + 1]; /* "" when the computer sent none */
} LaunchResult;

/* The device's own hardware (NFC reader, infrared port). The device sends facts (a tag's UID, a
 * decoded remote key) and the computer decides what they mean; the computer sends an infrared
 * signal to transmit (op=ir) and short results to show (op=tagged, op=irdone). None touches a
 * session. */
#define IR_PROTO_LEN 16 /* an infrared protocol name: "NEC", "Samsung32", "Kaseikyo" */
#define IR_HEX_MAX   8 /* hex digits of an address or a command */
#define IR_N_MAX     3 /* transmissions of one signal */
#define HW_NOTE_LEN  40 /* the note of op=tagged / op=irdone */
#define TAG_UID_MIN  4 /* bytes of a tag's UID */
#define TAG_UID_MAX  10
#define TAG_KIND_LEN 16 /* the short type name sent with a UID */
#define IRKEY_MSG_CAP \
    64 /* format_irkey always fits: "op=irkey\nproto=<16>\naddr=<8>\ncmd=<8>\n" */
#define TAG_MSG_CAP 64 /* format_tag always fits: "op=tag\nuid=<20>\nkind=<16>\n" */

/* Why an op=ir message is not transmitted (parse_ir); the app adds its own reasons for what only
 * the firmware knows (an unknown protocol name, a value too wide for the protocol, a busy port). */
typedef enum {
    IrDropNone, /* a valid signal */
    IrDropNoProto, /* no proto key, or an empty one */
    IrDropBadProto, /* longer than IR_PROTO_LEN, or a byte that is not a letter, digit, '_' or '-' */
    IrDropBadAddr, /* missing, empty, longer than IR_HEX_MAX or not hex */
    IrDropBadCmd, /* the same for cmd */
    IrDropBadN, /* n present but not a number in 1..IR_N_MAX */
    IrDropCount,
} IrDrop;

/* One infrared signal to transmit, as op=ir carried it. */
typedef struct {
    uint8_t drop; /* IrDrop: anything but IrDropNone means the other fields are not to be used */
    uint8_t n; /* 1..IR_N_MAX */
    char proto[IR_PROTO_LEN + 1];
    uint32_t addr;
    uint32_t cmd;
} IrCmd;

/* The result the computer sends after a tag (op=tagged) or a remote key (op=irdone). */
typedef struct {
    bool ok;
    char note[HW_NOTE_LEN + 1]; /* "" when the computer sent none */
} HwNote;

/* BridgeModel.last_hw: what kind of hardware message the last message was. */
typedef enum {
    HwMsgNone,
    HwMsgIr, /* op=ir: model.ir was replaced */
    HwMsgIrDone, /* op=irdone: model.irdone was replaced */
    HwMsgTagged, /* op=tagged: model.tagged was replaced */
} HwMsg;

/* BridgeModel.last_launch: what kind of Launch answer the last message was. */
typedef enum {
    LaunchMsgNone,
    LaunchMsgList, /* op=launchlist: model.launches was replaced */
    LaunchMsgResult, /* op=launched: model.launched was replaced */
} LaunchMsg;

typedef struct {
    bool active;
    uint8_t sess;
    char id[ID_LEN + 1];
    char opts[MAX_OPTS][OPT_LEN + 1]; /* the non-empty options, in the order sent */
    /* each shown option's position in the opts list the computer sent ("a||b": b is 2), which
     * is the index the reply carries */
    uint8_t opt_index[MAX_OPTS];
    uint8_t n_opts;
    uint8_t cursor;
    bool badge; /* badge=1: answered by a tap of the owner's NFC badge, not by a button */
} Ask;

typedef struct {
    Session sessions[MAX_SESSIONS];
    Ask ask;
    Browse browse;
    LaunchList launches; /* the last op=launchlist */
    LaunchResult launched; /* the last op=launched */
    IrCmd ir; /* the last op=ir */
    HwNote irdone; /* the last op=irdone */
    HwNote tagged; /* the last op=tagged */
    uint32_t seq;

    /* set by apply_message: the slot it touched (-1 if none) and whether it removed a session */
    int8_t last_sess;
    bool last_removed;
    /* the slot whose session the message removed or evicted (-1 if none): a screen showing that
     * slot must leave it, as a new session may already hold the slot */
    int8_t last_gone;
    bool last_browse; /* the message was a browser page (op=list / op=file): no session touched */
    uint8_t last_launch; /* LaunchMsg: it was a Launch answer: no session touched */
    uint8_t
        last_hw; /* HwMsg: it was a hardware message (op=ir / irdone / tagged): no session touched */
    bool last_quiet; /* update the row silently: no buzz, no screen change */
    bool night; /* night=1 seen last (sticky): the host's night mode is on, so the app plays no sound */
    uint8_t last_ev; /* MsgEv: the message's ev key */
    uint8_t last_ignored; /* non-empty lines it skipped: no '=' or an unknown key (for the log) */
    uint16_t last_tab_keys; /* TAB_KEY_* bits: the tab keys the message carried */
    uint16_t last_tab_bad; /* of those, the ones whose value was dropped (previous value kept) */
} BridgeModel;

/* ---------- small helpers --------------------------------------------------------- */

/* Copy at most cap bytes of src (len long) into dst and NUL-terminate; dst holds cap + 1. */
void copy_field(char* dst, size_t cap, const char* src, size_t len);
/* Replace every byte outside printable ASCII (0x20..0x7E) with '?', in place. */
void sanitize_ascii(char* s);
/* True if the klen bytes at k spell name exactly. */
bool key_is(const char* k, size_t klen, const char* name);
/* "running" | "ask" | "done" | "failed"; anything else is StateIdle. */
State parse_state(const char* v, size_t len);
/* Turn every backslash-n pair into a real newline, in place. */
void unescape_newlines(char* s);
/* Copy src (len bytes, not NUL-terminated) into dst with every backslash-n pair turned into a
 * newline, stopping at cap output bytes or at a NUL; dst holds cap + 1. The cut is on the result,
 * so an escaped text of cap characters (up to 2 * cap bytes on the wire) arrives whole. */
void copy_unescaped(char* dst, size_t cap, const char* src, size_t len);
/* Copy at most cap bytes of src (len long) into dst (holds cap + 1), every byte outside printable
 * ASCII, NUL included, becoming '?'; dst is NUL-terminated. */
void copy_printable(char* dst, size_t cap, const char* src, size_t len);
/* Parse len bytes of plain decimal digits (leading zeros allowed) into *out. False, *out
 * untouched, for an empty value, any other byte (sign, space, dot) or a number above max. */
bool parse_uint(const char* v, size_t len, uint16_t max, uint16_t* out);

/* Parse a Launch answer (size bytes of key=value lines, not necessarily NUL-terminated; NULL reads
 * as empty). Both start from an empty result, so a missing key reads as empty / false; the last
 * line for a key wins; unknown keys are skipped.
 *
 * parse_launch_list: items, next, run and desc are split on '|' and read position by position, at
 * most LAUNCH_MAX positions. A name is cut to LAUNCH_NAME_LEN, a next text to LAUNCH_NEXT_LEN and
 * a description to LAUNCH_DESC_LEN, bytes outside printable ASCII become '?'; run is true only for
 * exactly "1". A position with an empty name is dropped with its next, run and desc; a next, run
 * or desc list shorter than items (or not sent: an older computer side has no desc) leaves "" /
 * false, a longer one is ignored past the names.
 * parse_launch_result: name (LAUNCH_NAME_LEN), note (LAUNCH_NOTE_LEN), both made printable; ok is
 * true only for exactly "1". */
void parse_launch_list(const char* data, size_t size, LaunchList* out);
void parse_launch_result(const char* data, size_t size, LaunchResult* out);

/* Parse an op=ir message (size bytes of key=value lines; NULL reads as empty) into *out and return
 * why it must not be transmitted (also stored in out->drop), IrDropNone when it is valid. Nothing
 * is cut or repaired: a value that is not exactly right drops the signal.
 *   proto  1..IR_PROTO_LEN letters, digits, '_' or '-' (the firmware's protocol name, case kept)
 *   addr   1..IR_HEX_MAX hex digits, either case, no prefix
 *   cmd    the same
 *   n      1..IR_N_MAX in plain digits; 1 when the key is missing
 * The last line for a key wins; unknown keys are skipped. On a drop the fields of *out are zero. */
IrDrop parse_ir(const char* data, size_t size, IrCmd* out);
/* "ok", "no-proto", "bad-proto", "bad-addr", "bad-cmd", "bad-n" for the log; "?" out of range. */
const char* ir_drop_name(IrDrop drop);

/* Parse op=tagged / op=irdone: ok is true only for exactly "1"; note is cut to HW_NOTE_LEN and made
 * printable. A missing key reads as false / "". */
void parse_hw_note(const char* data, size_t size, HwNote* out);

/* The app's own hardware messages. Both write nothing and return 0 when the input is not valid or
 * cap is too small (out is "" when cap > 0); else the length written.
 * format_irkey: "op=irkey\nproto=<name>\naddr=<HEX>\ncmd=<HEX>\n", the name under the same rule as
 * parse_ir's proto, the numbers in upper-case hex without leading zeros. IRKEY_MSG_CAP always fits.
 * format_tag: "op=tag\nuid=<HEX>\nkind=<name>\n": len bytes of uid (TAG_UID_MIN..TAG_UID_MAX) as
 * two upper-case hex digits each; kind cut to TAG_KIND_LEN and made printable ("tag" for NULL or
 * ""). TAG_MSG_CAP always fits. */
size_t format_irkey(const char* proto, uint32_t addr, uint32_t cmd, char* out, size_t cap);
size_t format_tag(const uint8_t* uid, size_t len, const char* kind, char* out, size_t cap);

/* A duration for the screen: "45s", "12m", "3h 05m", "2d 4h". Cut to cap - 1; returns the length
 * written. */
size_t format_age(uint32_t seconds, char* out, size_t cap);

/* ---------- sessions --------------------------------------------------------------- */

/* The order the home list shows sessions in. Every order is total (seq is unique per update), so
 * session_nth and session_ordinal are inverses for used slots. */
typedef enum {
    OrderSlot, /* slot index: the order they were first seen in, until a slot is reused */
    OrderNewest, /* the most recently updated first */
    OrderActive, /* ask, running, idle, failed, done; the most recently updated first within a state */
    OrderCount,
} SessionOrder;

int session_count(const BridgeModel* m);
/* Slot of the n-th used session in the given order, or -1. */
int session_nth(const BridgeModel* m, int n, SessionOrder order);
/* Position of slot in the given order (the number of used sessions before it); the count for an
 * unused or bad slot. */
int session_ordinal(const BridgeModel* m, int slot, SessionOrder order);
int session_find(const BridgeModel* m, const char* sid);
/* Take a free slot or evict the least recently updated session (never the one with the active
 * question; m->last_gone is set to an evicted slot). The slot is reset, marked used, given sid and
 * the agent name "agent". */
int session_alloc(BridgeModel* m, const char* sid);

/* ---------- messages --------------------------------------------------------------- */

/* Apply one key=value message (size bytes, not necessarily NUL-terminated). Updates
 * m->last_sess, m->last_removed, m->last_gone, m->last_quiet, m->last_ignored, m->last_tab_keys
 * and m->last_tab_bad for the caller. An op the app does not know (not show, remove or one of
 * the pages and answers below) changes nothing: it counts as an ignored line. A browser page (op=list / op=file) or a Launch answer
 * (op=launchlist / op=launched) replaces m->browse, m->launches or m->launched and touches nothing
 * else: m->last_browse / m->last_launch say so and m->last_sess is -1. The same holds for a
 * hardware message (op=ir, op=irdone, op=tagged): it replaces m->ir, m->irdone or m->tagged and
 * m->last_hw says which. A question carrying badge=1 (exactly "1") sets m->ask.badge.
 *
 * Tab keys: ctx_pct (0..100), turns (0..9999), subn (0..99), plan5h and plan7d (0..100) take
 * plain digits only; model (MODEL_LEN) and cost (COST_LEN) need a non-empty value; subs
 * (up to MAX_SUBS names of SUB_LEN split on '|', spaces trimmed, empty names skipped) and subdone
 * (up to MAX_SUBDONE entries of SUBDONE_LEN split on '|', each cut, made printable, its backslash-n
 * escapes turned into line breaks, then trimmed of spaces and line breaks; empty entries skipped)
 * are cleared by an empty value. Strings are cut and turned into printable ASCII. A dropped value, or a key
 * the message does not carry, leaves the session's previous value in place. */
void apply_message(BridgeModel* m, const char* data, size_t size);

/* The tab keys the last apply_message carried, as the session now holds them, for the log:
 * " ctx=48 turns=12 subn=2 subs=2 subdone=1 plan5h=42 plan7d=17 cost=$1.23 model=opus 4.1", with "?" for a dropped
 * value. Only
 * the keys the message carried appear; "" after a removal or when it carried none. Returns the
 * length written (cut to cap - 1). */
size_t describe_tab_keys(const BridgeModel* m, char* out, size_t cap);

/* Write the reply for shown option index (-1 = dismissed; >= n_opts counts as -1) into out as
 * "id=..\nsid=..\nindex=..\nlabel=..\n", index being the option's place in the list the computer
 * sent (empty options are not shown but keep their place). Returns the length written (clamped to cap - 1), or 0
 * when no question is active. */
int format_reply(const BridgeModel* m, int index, char* out, size_t cap);

/* Record that the active question was answered with option index (same index rule as
 * format_reply): the session goes back to running with an "Answered" / "Dismissed" title and
 * the question is cleared. Does nothing when no question is active. */
void apply_reply(BridgeModel* m, int index);

/* ---------- text layout ------------------------------------------------------------ */

typedef uint16_t (*WrapMeasureFn)(void* ctx, const char* s);
typedef void (*WrapLineFn)(void* ctx, uint8_t index, const char* line);

/* Word-wrap text into at most max_lines lines no wider than w (as measured by measure); words
 * longer than WRAP_WORD_MAX or wider than w are cut. Each finished line is handed to emit with
 * its index. Returns the number of lines emitted. */
uint8_t wrap_text(
    const char* text,
    uint16_t w,
    uint8_t max_lines,
    WrapMeasureFn measure,
    WrapLineFn emit,
    void* ctx);

/* Break text wherever a line is full, character by character (a path has no spaces to break at):
 * lines no wider than w (a single character always makes a line) and shorter than WRAP_LINE_CAP,
 * at most max_lines. Each line goes to emit with its index. Returns the number of lines emitted. */
uint8_t wrap_chars(
    const char* text,
    uint16_t w,
    uint8_t max_lines,
    WrapMeasureFn measure,
    WrapLineFn emit,
    void* ctx);

/* ---------- agent marks --------------------------------------------------------------- */

/* Which mark an agent name gets. */
typedef enum {
    AgentGeneric, /* anything else: the robot */
    AgentClaude,
    AgentCursor,
    AgentCodex,
    AgentGemini,
    AgentCopilot,
    AgentWindsurf,
    AgentPi,
    AgentKindCount,
} AgentKind;

/* By prefix: "claude", "cursor", "codex" or "openai", "gemini", "copilot", "windsurf" (so
 * "claude-code" is Claude). "pi" is too short a prefix to trust: it counts only as a whole word,
 * the name itself or followed by a byte that is not a letter or a digit ("pi", "pi-agent", not
 * "pilot"). NULL or anything else is AgentGeneric. */
AgentKind agent_kind(const char* agent);

/* ---------- lists and scrolling (the screens' arithmetic, without a canvas) --------- */

/* The furthest a window of visible lines can scroll over lines: 0 when everything fits. */
uint8_t scroll_max(uint8_t lines, uint8_t visible);
/* One line up (dir < 0) or down (dir > 0) from scroll, kept inside [0, scroll_max]. */
uint8_t scroll_move(uint8_t scroll, uint8_t lines, uint8_t visible, int dir);
/* Keep *cursor inside [0, rows) (0 when it is past the end) and the window of `visible` rows from
 * *top around it, never past the end of the list. Returns *top. */
uint8_t list_window(uint8_t* cursor, uint8_t* top, unsigned rows, unsigned visible);

/* The folder above path ("a/b" -> "a", "a" -> ""), into out (holds cap; cut to cap - 1); out may
 * be path itself. */
void path_parent(const char* path, char* out, size_t cap);
/* "<dir>/<name>" ("<name>" when dir is "") without the directory mark a name may end with, cut to
 * cap - 1; no '/' is added when only the name's room would be left for it. out must not overlap
 * dir or name. Returns the length written. */
size_t path_join(const char* dir, const char* name, char* out, size_t cap);
/* The listing row the cursor should rest on: cursor kept inside the page, then moved off a
 * heading ("#..." rows of the Diff tab) in direction dir (dir < 0 up, else down), or the other way
 * at the end. 0 for an empty page. */
uint8_t browse_pick(const Browse* b, uint8_t cursor, int dir);
