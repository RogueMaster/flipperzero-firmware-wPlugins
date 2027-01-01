/* Air Mouse core: motion maths, buttons, actions and screens. No Flipper code in here, so it can be tested on a PC. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum {
    KUp,
    KDown,
    KRight,
    KLeft,
    KOk,
    KBack,
    KCount
};
enum {
    TPress,
    TRelease,
    TShort,
    TLong
};
enum {
    ScHome,
    ScAdd,
    ScRemove,
    ScPair,
    ScCal,
    ScLive,
    ScWheel,
    ScMenu,
    ScCmds,
    ScKeys,
    ScSave
};
enum {
    SvTry,
    SvAsk,
    SvDone
}; /* keeping a new pairing: by itself, with the user's help, kept */
#define KNOWN_LOOSE 4 /* paired, but what the host asked to hear isn't kept yet; 2: all kept */
enum {
    MiCmds,
    MiMode,
    MiAim,
    MiSpeed,
    MiKeys,
    MiBuzz,
    MiDevices,
    MiQuit,
    MiCount
};
enum {
    MdPointer,
    MdArrows,
    MdSlides,
    MdWheel,
    MdCount
};
enum {
    RqSave = 1,
    RqExit = 2,
    RqConnect = 4,
    RqDrop = 8,
    RqClean = 16,
    RqSettle = 32
};
enum {
    DvIphone,
    DvIpad,
    DvAndroid,
    DvFire,
    DvShield,
    DvWindows,
    DvMac,
    DvOther,
    DvCount
};
enum {
    WayCode,
    WayNone,
    WayPin,
    WayCount
};
enum {
    SlUp,
    SlDown,
    SlLeft,
    SlRight,
    SlBack,
    SlCUp,
    SlCDown,
    SlCLeft,
    SlCRight,
    SlCOk,
    SlCount
};
enum {
    BtnL = 1,
    BtnR = 2,
    BtnM = 4
};
enum {
    LkIdle,
    LkSeen,
    LkPairing,
    LkSecure,
    LkRefused,
    LkLost
};

/* everything a button can be set to */
enum {
    AcNone,
    AcClick,
    AcRight,
    AcMiddle,
    AcDouble,
    AcScrollUp,
    AcScrollDown,
    AcVolUp,
    AcVolDown,
    AcMute,
    AcPlay,
    AcNext,
    AcPrev,
    AcHome,
    AcBack,
    AcRecents,
    AcKeyboard,
    AcNotif,
    AcShot,
    AcSearch,
    AcSwitch,
    AcDesktop,
    AcMenu,
    AcLock,
    AcEnter,
    AcMode,
    AcSync,
    AcCount
};
#define ACT_CMD   0x100 /* at or above: the name hash of a command */
#define DEV_MAX   6
#define CMD_MAX   24
#define AIM_MAGIC 0x334D4941u

typedef struct { /* one device it is paired with; each one sees a remote of its own */
    uint8_t type, num, id, known;
    uint8_t cal, speed, mode, way;
    float span; /* rad covered by the long side of its screen */
    uint16_t slot[SlCount];
} AimDev;
typedef struct {
    uint32_t magic;
    float bias[3]; /* rad/s */
    float fwd[3]; /* which way the front of the Flipper is, in sensor axes */
    uint8_t count, last, next_id, buzz;
    AimDev d[DEV_MAX];
} AimSet;

typedef struct {
    uint8_t btn;
    int8_t wheel;
    int16_t x, y;
} AimMouse;
typedef struct {
    uint8_t mod, zero, key[6];
} AimKeys;
typedef struct {
    uint8_t btn;
    uint16_t gap; /* ms before the next one may go out */
} AimClick;
typedef struct { /* a key or media key, pressed then let go */
    uint8_t mod, key;
    uint16_t use, hold, gap;
} AimOp;
typedef struct {
    char name[16];
    char run[84];
} AimCmd;

#define TRAIL 10
typedef struct {
    AimSet s;
    AimDev* d; /* the device in use */
    uint8_t scr, menu, pick, type, row, req, dead_id;
    uint8_t press_scr[KCount];
    bool sensor, conn;
    uint8_t who, link, link_code;
    uint8_t save; /* SvTry... */
    bool save_skip;
    AimCmd cmd[CMD_MAX]; /* the commands of the device in use */
    uint8_t cmds, cmd_pick;
    /* attitude */
    float q[4], u[3], r[3];
    bool q_ok, bias_ok;
    float lo[3], hi[3], sum[3];
    int n;
    /* calibration */
    int step, cn;
    float wait;
    bool grab;
    float clo[3], chi[3], csum[3];
    float q1[4];
    const char* note;
    float note_t;
    /* pointer */
    float vx, vy, ax, ay;
    float px, py; /* where the little on-screen dot is, in counts */
    float steady, slip;
    int8_t slam, slam_dir;
    float still;
    bool wake; /* picked up after lying still */
    bool held[KCount], grabbed;
    float twist, flick_t, roll, r0[3], u0[3];
    bool r0_ok;
    AimClick cq[16];
    uint8_t ch, ct, btn;
    float cwait;
    int wheel;
    /* repeating action */
    uint16_t rep;
    uint8_t rep_key;
    float rep_t;
    /* the hold-Back wheel */
    bool wh_used, back_down;
    float wx, wy;
    int8_t wh_pick;
    /* keys */
    AimOp oq[64];
    uint8_t oh, ot, ostage;
    float owait;
    AimKeys sent;
    uint16_t use_sent;
    char prog[84];
    const char* pc;
    uint8_t verb;
    float duty;
    /* looks */
    float t, lock_t, ring_t, scr_t, bar_y;
    uint8_t scr_was, buzz;
    int8_t trail[TRAIL][2];
    uint8_t trail_n;
    float trail_t;
} Aim;

const char* aim_type_name(int type);
void aim_dev_name(const AimDev* d, char* out, int n);
const char* aim_act_name(const Aim* a, uint16_t act); /* short enough for a button label */
uint16_t aim_hash(const char* name);
void aim_defaults(AimDev* d);
void aim_init(Aim* a, const AimSet* s);
void aim_conn(Aim* a, bool on);
void aim_settled(Aim* a, uint8_t id); /* its pairing is kept whole now */
void aim_sensor(Aim* a, bool ok, uint8_t who);
void aim_key(Aim* a, int key, int type);
void aim_imu(Aim* a, const float g[3], const float acc[3], float dt); /* rad/s, g */
void aim_tick(Aim* a, float dt);
void aim_run(Aim* a, const char* script);
bool aim_urgent(const Aim* a); /* a click is waiting */
bool aim_take(Aim* a, AimMouse* m); /* true if there is something to send */
bool aim_take_keys(Aim* a, AimKeys* k);
bool aim_take_use(Aim* a, uint16_t* u);
/* act.c */
typedef struct {
    uint8_t mod, key;
    uint16_t use;
} AimCombo;
bool act_combo(int type, int act, AimCombo* c); /* false: this device has nothing like it */
void act_tick(Aim* a, float dt);
void act_op(Aim* a, uint8_t mod, uint8_t key, uint16_t use, uint16_t hold, uint16_t gap);
/* commands.txt: reads one line at a time, keeps those of the given device */
typedef struct {
    int type, on;
} CmdRead;
void cmd_line(Aim* a, CmdRead* r, char* line);
extern const char cmd_default_text[];
