#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <gui/canvas.h>
#include <gui/view_port.h>

#define PLAYER_MAX_HP 92
#define PLAYER_PIES 4
#define BOSS_MAX_HP 600
#define SB_WAVE_COUNT 6
#define PIE_HEAL 32

#define MAX_BONES 64
#define MAX_BLASTERS 6
#define MAX_PLATFORMS 4
#define MAX_PARTICLES 24

#define HX_MIN 35.0f
#define HX_MAX 89.0f
#define HY_MIN 27.0f
#define FLOOR_Y 49.0f

#define SB_HELD_UP 1u
#define SB_HELD_DOWN 2u
#define SB_HELD_LEFT 4u
#define SB_HELD_RIGHT 8u

#define SB_LEN(a) (sizeof(a) / sizeof((a)[0]))

enum {
    StateMenu = 0,
    StateFight,
    StateWave,
    StateVictory,
    StateGameOver,
};

enum {
    GB_DIR_RIGHT = 0, /* skull on left wall, shoots right */
    GB_DIR_LEFT = 1,  /* skull on right wall, shoots left */
    GB_DIR_DOWN = 2,  /* skull on ceiling, shoots down */
};

enum {
    GB_AIM = 0,
    GB_FIRE,
    GB_FADE,
};

enum {
    BONE_V = 0,
    BONE_H = 1,
};

enum {
    EV_GATE = 0,
    EV_FLOOR_BONE,
    EV_CEIL_BONE,
    EV_BONE_H,
    EV_PLATFORM,
    EV_BLASTER_FIXED,
    EV_BLASTER_TRACK,
    EV_FALL_GROUP,
};

enum {
    MUS_NONE = 0,
    MUS_BATTLE,
    MUS_JINGLE,
};

typedef struct {
    uint16_t freq;
    uint16_t ms;
} Note;

typedef struct {
    float x;
    float y;
    float vx;
    float vy;
    int16_t w;
    int16_t h;
    uint8_t kind;
    bool active;
} Bone;

typedef struct {
    float pos;
    uint16_t timer_ms;
    uint16_t phase_ms;
    uint8_t dir;
    uint8_t state;
    bool track;
    bool active;
} Blaster;

typedef struct {
    float x;
    float y;
    float spring;
    int16_t w;
    int16_t vx;
    bool active;
} Platform;

typedef struct {
    float x;
    float y;
    float vx;
    float vy;
    uint16_t life_ms;
    bool in_arena;
    bool active;
} Particle;

/*
 * Timeline event for bullet waves.
 * time_ms: spawn time relative to wave start.
 * speed: horizontal velocity in px/s (negative spawns on the right moving left),
 *        fall speed for EV_FALL_GROUP, lifetime in ms for blasters, or platform speed.
 * type: EV_* kind.
 * a, b, c: per-type geometry/direction parameters interpreted by spawn_event()
 *          (bone heights/widths/y, gap sizes, platform placement, or a bitmask of
 *          falling columns for EV_FALL_GROUP).
 */
typedef struct {
    uint16_t time_ms;
    int16_t speed;
    int8_t type;
    int8_t a;
    int8_t b;
    int8_t c;
} WaveEvent;

typedef struct {
    const char* name;
    const WaveEvent* ev;
    uint16_t count;
    uint16_t duration_ms;
    bool blue;
} WaveDef;

typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* queue;
    ViewPort* vp;
    Gui* gui;
    bool speaker_ok;
    bool running;
    bool playing;

    uint32_t rng;
    uint32_t anim_tick_ms;
    uint8_t state;
    uint8_t held;

    int32_t player_hp;
    int32_t boss_hp;
    uint8_t pies;
    uint8_t kr;
    uint32_t kr_ms;
    uint8_t wave_index;
    uint8_t menu_sel;
    uint32_t wave_time_ms;
    uint16_t ev_cursor;

    float hx;
    float hy;
    float vy;
    uint32_t invuln_ms;
    uint32_t jump_buf_ms;
    uint32_t jump_hold_ms;
    uint32_t coyote_ms;

    float aim_x;
    float aim_dir;
    uint8_t fight_phase;
    uint32_t fight_timer_ms;
    int32_t fight_dmg;

    uint32_t sans_shake_ms;
    const char* quote;

    uint8_t mus_mode;
    const Note* mus_seq;
    uint16_t mus_len;
    uint16_t mus_idx;
    int32_t mus_timer_ms;
    bool mus_loop;

    const Note* sfx_seq;
    uint16_t sfx_len;
    uint16_t sfx_idx;
    int32_t sfx_timer_ms;
    bool sfx_active;
    uint32_t sfx_cooldown_ms;

    uint16_t playing_freq;
    float playing_vol;

    Bone bones[MAX_BONES];
    Blaster blasters[MAX_BLASTERS];
    Platform platforms[MAX_PLATFORMS];
    Particle particles[MAX_PARTICLES];
} SansBattleApp;


/*
 * Sans sprites adapted 1:1 from original Undertale PNG poses into XBM format
 * (LSB-first, row-major). Alpha < 128 maps to background bit 0 (white on screen);
 * luminance below 140 maps to bit 1 (black ink), which keeps the blue jacket dark
 * while leaving highlights, skull, shirt and slippers white. Drawn with
 * canvas_set_bitmap_mode(c, false) so bit 0 paints opaque white over the HUD.
 */
static const uint8_t k_sans_a_xbm[] = {
    0x80, 0xFF, 0x00, 0x60, 0x00, 0x03, 0x10, 0x00, 0x04, 0x10, 0x00, 0x04,
    0x08, 0x00, 0x08, 0xC8, 0xC1, 0x09, 0xC8, 0xC1, 0x09, 0xC8, 0xC9, 0x09,
    0x10, 0x1C, 0x04, 0x58, 0x00, 0x0D, 0xC8, 0xFF, 0x09, 0x88, 0xAA, 0x08,
    0x30, 0x7F, 0x06, 0xF8, 0x80, 0x0F, 0xFC, 0xFF, 0x1F, 0x9E, 0x88, 0x3C,
    0x3E, 0x77, 0x3E, 0xFF, 0xC9, 0x7F, 0xFF, 0xC1, 0x7F, 0xFF, 0xE3, 0x7F,
    0xFE, 0xC1, 0x3F, 0xFC, 0xFF, 0x1F, 0xF8, 0xFF, 0x0F, 0xF0, 0xFF, 0x07,
    0xF8, 0xFF, 0x0F, 0xF8, 0xF7, 0x0F, 0xF0, 0xE3, 0x07, 0x1C, 0x22, 0x1C,
    0x04, 0x63, 0x10, 0xF8, 0x80, 0x0F
};

static const uint8_t k_sans_b_xbm[] = {
    0x80, 0xFF, 0x00, 0x60, 0x00, 0x03, 0x10, 0x00, 0x04, 0x10, 0x00, 0x04,
    0x08, 0x00, 0x08, 0xC8, 0xC1, 0x09, 0xC8, 0xC1, 0x09, 0x48, 0x49, 0x09,
    0x10, 0x1C, 0x04, 0x58, 0x00, 0x0D, 0xC8, 0xFF, 0x09, 0x88, 0xAA, 0x08,
    0x30, 0x7F, 0x06, 0xF8, 0x80, 0x0F, 0xFC, 0xFF, 0x1F, 0x9E, 0x88, 0x3C,
    0x3E, 0x77, 0x3E, 0xFF, 0xC9, 0x7F, 0xFF, 0xC1, 0x7F, 0xFF, 0xE3, 0x7F,
    0xFE, 0xC1, 0x3F, 0xFC, 0xFF, 0x1F, 0xF8, 0xFF, 0x0F, 0xF0, 0xFF, 0x07,
    0xF8, 0xFF, 0x0F, 0xF8, 0xF7, 0x0F, 0xF0, 0xE3, 0x07, 0x1C, 0x22, 0x1C,
    0x04, 0x63, 0x10, 0xF8, 0x80, 0x0F
};

static const uint8_t k_sans_shrug_xbm[] = {
    0x00, 0xF8, 0x0F, 0x00, 0x00, 0x06, 0x30, 0x00, 0x00, 0x01, 0x40, 0x00,
    0x00, 0x01, 0x40, 0x00, 0x80, 0x00, 0x80, 0x00, 0x80, 0x1C, 0x9C, 0x00,
    0x80, 0x1C, 0x9C, 0x00, 0x80, 0x94, 0x94, 0x00, 0x00, 0xC1, 0x41, 0x00,
    0x80, 0x05, 0xD0, 0x00, 0x80, 0xFC, 0x9F, 0x00, 0x80, 0xA8, 0x8A, 0x00,
    0x80, 0xF3, 0xE7, 0x00, 0xC0, 0x0F, 0xF8, 0x01, 0xDC, 0xF9, 0xCF, 0x1D,
    0xE3, 0x8B, 0xE8, 0x63, 0xF9, 0x77, 0xF7, 0x4F, 0xFF, 0x9F, 0xFC, 0x7F,
    0xFC, 0x1F, 0xFC, 0x1F, 0xF0, 0x3F, 0xFE, 0x07, 0x00, 0x1F, 0x7C, 0x00,
    0x00, 0xFF, 0x7F, 0x00, 0x00, 0xFF, 0x7F, 0x00, 0x00, 0xFF, 0x7F, 0x00,
    0x80, 0xFF, 0xFF, 0x00, 0x80, 0x7F, 0xFF, 0x00, 0x00, 0x3F, 0x7E, 0x00,
    0xC0, 0x21, 0xC2, 0x01, 0x40, 0x30, 0x06, 0x01, 0x80, 0x0F, 0xF8, 0x00
};

static const uint8_t k_gaster_down_xbm[] = {
    0x06, 0x18, 0x0E, 0x1C, 0xFC, 0x0F, 0xFE, 0x1F, 0xE6, 0x19, 0xE6, 0x19, 0xDC, 0x0E,
    0xF8, 0x07, 0x68, 0x0B, 0xF0, 0x03,
};

static const uint8_t k_gaster_right_xbm[] = {
    0x03, 0x00, 0x07, 0x00, 0x0E, 0x00, 0xFC, 0x01, 0xFE, 0x03, 0xCE, 0x03, 0xCE, 0x03,
    0xDC, 0x03, 0xFC, 0x03, 0x6C, 0x03, 0xFC, 0x03, 0x0C, 0x00, 0xFC, 0x03, 0xF8, 0x01,
};

static const uint8_t k_gaster_left_xbm[] = {
    0x00, 0x03, 0x80, 0x03, 0xC0, 0x01, 0xFE, 0x00, 0xFF, 0x01, 0xCF, 0x01, 0xCF, 0x01,
    0xEF, 0x00, 0xFF, 0x00, 0xDB, 0x00, 0xFF, 0x00, 0xC0, 0x00, 0xFF, 0x00, 0x7E, 0x00,
};

static const uint8_t k_heart_xbm[] = {0x1B, 0x1F, 0x1F, 0x0E, 0x04};

static const uint16_t k_big_heart_rows[] = {
    0x38Eu, 0x7DFu, 0x7FFu, 0x7FFu, 0x3FEu, 0x1FCu, 0x0F8u, 0x070u, 0x020u,
};

static const Note k_megalovania[] = {
{294u, 228u}, {0u, 22u}, {294u, 228u}, {0u, 22u},
    {587u, 478u}, {0u, 22u}, {440u, 728u}, {0u, 22u},
    {415u, 478u}, {0u, 22u}, {392u, 478u}, {0u, 22u},
    {349u, 478u}, {0u, 22u}, {294u, 228u}, {0u, 22u},
    {349u, 228u}, {0u, 22u}, {392u, 228u}, {0u, 22u},
    {262u, 228u}, {0u, 22u}, {262u, 228u}, {0u, 22u},
    {587u, 478u}, {0u, 22u}, {440u, 728u}, {0u, 22u},
    {415u, 478u}, {0u, 22u}, {392u, 478u}, {0u, 22u},
    {349u, 478u}, {0u, 22u}, {294u, 228u}, {0u, 22u},
    {349u, 228u}, {0u, 22u}, {392u, 228u}, {0u, 22u},
    {247u, 228u}, {0u, 22u}, {247u, 228u}, {0u, 22u},
    {587u, 478u}, {0u, 22u}, {440u, 728u}, {0u, 22u},
    {415u, 478u}, {0u, 22u}, {392u, 478u}, {0u, 22u},
    {349u, 478u}, {0u, 22u}, {294u, 228u}, {0u, 22u},
    {349u, 228u}, {0u, 22u}, {392u, 228u}, {0u, 22u},
    {233u, 228u}, {0u, 22u}, {233u, 228u}, {0u, 22u},
    {587u, 478u}, {0u, 22u}, {440u, 728u}, {0u, 22u},
    {415u, 478u}, {0u, 22u}, {392u, 478u}, {0u, 22u},
    {349u, 478u}, {0u, 22u}, {294u, 228u}, {0u, 22u},
    {349u, 228u}, {0u, 22u}, {392u, 228u}, {0u, 22u},
};

static const Note k_sfx_hit[] = {
    {880u, 35u}, {0u, 12u}, {1175u, 35u}, {0u, 10u}, {1568u, 70u},
};
static const Note k_sfx_crit[] = {
    {1047u, 40u}, {1319u, 40u}, {1568u, 40u}, {2093u, 120u},
};
static const Note k_sfx_hurt[] = {
    {440u, 40u}, {370u, 40u}, {311u, 50u}, {233u, 65u},
};
static const Note k_sfx_heal[] = {
    {587u, 45u}, {698u, 45u}, {880u, 45u}, {1175u, 90u},
};
static const Note k_sfx_spring[] = {
    {220u, 22u}, {330u, 22u}, {440u, 22u}, {660u, 32u},
};
static const Note k_sfx_menu[] = {
    {880u, 25u},
};
static const Note k_sfx_select[] = {
    {660u, 35u}, {990u, 50u},
};
static const Note k_sfx_deny[] = {
    {220u, 40u}, {180u, 60u},
};
static const Note k_sfx_aim[] = {
    {1480u, 25u},
};
static const Note k_sfx_blast[] = {
    {196u, 40u}, {165u, 40u}, {147u, 45u}, {123u, 55u},
};
static const Note k_sfx_jump[] = {
    {392u, 20u}, {523u, 25u},
};

static const Note k_jingle_win[] = {
    {587u, 100u}, {0u, 20u}, {740u, 100u}, {0u, 20u}, {880u, 100u},
    {0u, 20u}, {1175u, 240u}, {0u, 40u}, {1047u, 100u}, {880u, 100u},
    {1175u, 450u},
};

static const Note k_jingle_lose[] = {
    {0u, 420u}, {587u, 220u}, {0u, 30u}, {554u, 220u}, {0u, 30u},
    {523u, 220u}, {0u, 30u}, {494u, 480u}, {0u, 40u}, {440u, 650u},
};

static const char* const k_wave_quotes[SB_WAVE_COUNT] = {
    "* it's a beautiful day",
    "* don't touch blue...",
    "* bounce! bounce!",
    "* crossfire, kid!",
    "* GASTER time! heh.",
    "* stick to the gaps!",
};

/* Wave 1: BONE HALL (Red) */
static const WaveEvent k_ev_w1[] = {
    {400u, -44, EV_GATE, 3, 10, 0},
    {1250u, -44, EV_GATE, 6, 8, 0},
    {2100u, -44, EV_GATE, 10, 5, 0},
    {2950u, -44, EV_GATE, 12, 3, 0},
    {3800u, -44, EV_GATE, 8, 6, 0},
    {4650u, -44, EV_GATE, 4, 10, 0},
    {5400u, 850, EV_BLASTER_FIXED, GB_DIR_RIGHT, 32, 0},
    {6700u, 850, EV_BLASTER_FIXED, GB_DIR_LEFT, 47, 0},
    {7800u, -48, EV_GATE, 5, 9, 0},
    {8650u, -48, EV_GATE, 9, 5, 0},
    {9500u, 850, EV_BLASTER_FIXED, GB_DIR_LEFT, 31, 0},
    {10300u, -48, EV_GATE, 4, 12, 0},
    {11150u, 48, EV_GATE, 6, 8, 0},
    {12000u, -50, EV_GATE, 10, 4, 0},
    {12800u, 800, EV_BLASTER_FIXED, GB_DIR_RIGHT, 49, 0},
    {13050u, 800, EV_BLASTER_FIXED, GB_DIR_LEFT, 31, 0},
};

/* Wave 2: BLUE BONES (Blue, tap vs hold jumps) */
static const WaveEvent k_ev_w2[] = {
    {500u, -40, EV_FLOOR_BONE, 6, 0, 0},
    {1250u, -40, EV_FLOOR_BONE, 6, 0, 0},
    {2000u, -40, EV_FLOOR_BONE, 6, 0, 0},
    {3000u, -36, EV_GATE, 4, 13, 0},
    {4400u, -40, EV_FLOOR_BONE, 9, 0, 0},
    {5300u, -38, EV_GATE, 5, 12, 0},
    {6700u, -42, EV_FLOOR_BONE, 6, 0, 0},
    {7450u, -42, EV_FLOOR_BONE, 6, 0, 0},
    {8600u, -36, EV_GATE, 4, 13, 0},
    {10300u, -36, EV_GATE, 5, 12, 0},
    {11800u, -40, EV_FLOOR_BONE, 6, 0, 0},
    {12500u, -40, EV_FLOOR_BONE, 6, 0, 0},
    {13200u, -40, EV_FLOOR_BONE, 9, 0, 0},
};

/* Wave 3: BOUNCE (Blue + trampolines) */
static const WaveEvent k_ev_w3[] = {
    {0u, 20, EV_PLATFORM, 38, 15, 45},
    {0u, -22, EV_PLATFORM, 68, 15, 36},
    {1600u, -40, EV_FLOOR_BONE, 11, 0, 0},
    {3000u, -40, EV_FLOOR_BONE, 11, 0, 0},
    {4200u, 52, EV_BONE_H, 28, 3, 0},
    {4400u, -40, EV_FLOOR_BONE, 11, 0, 0},
    {5800u, -40, EV_FLOOR_BONE, 11, 0, 0},
    {6800u, -52, EV_BONE_H, 39, 3, 0},
    {7200u, -40, EV_FLOOR_BONE, 11, 0, 0},
    {8600u, -40, EV_FLOOR_BONE, 11, 0, 0},
    {9400u, -52, EV_BONE_H, 28, 3, 0},
    {10000u, -40, EV_FLOOR_BONE, 11, 0, 0},
    {10500u, 800, EV_BLASTER_FIXED, GB_DIR_RIGHT, 49, 0},
    {11400u, -40, EV_FLOOR_BONE, 11, 0, 0},
    {12000u, 52, EV_BONE_H, 39, 3, 0},
    {12800u, -40, EV_FLOOR_BONE, 11, 0, 0},
};

/* Wave 4: CROSSFIRE (Red, pincer corridors) */
static const WaveEvent k_ev_w4[] = {
    {200u, 48, EV_GATE, 4, 9, 0},
    {200u, -48, EV_GATE, 9, 4, 0},
    {2050u, 48, EV_GATE, 12, 3, 0},
    {2050u, -48, EV_GATE, 8, 5, 0},
    {3900u, 50, EV_GATE, 3, 11, 0},
    {3900u, -50, EV_GATE, 7, 7, 0},
    {5750u, 800, EV_BLASTER_FIXED, GB_DIR_RIGHT, 31, 0},
    {6800u, 50, EV_GATE, 4, 9, 0},
    {6800u, -50, EV_GATE, 9, 4, 0},
    {8750u, 52, EV_GATE, 12, 3, 0},
    {8750u, -52, EV_GATE, 8, 5, 0},
    {10600u, 52, EV_GATE, 3, 11, 0},
    {10600u, -52, EV_GATE, 7, 7, 0},
    {12000u, 800, EV_BLASTER_FIXED, GB_DIR_LEFT, 47, 0},
    {13300u, 50, EV_GATE, 11, 3, 0},
    {13300u, -50, EV_GATE, 4, 11, 0},
    {14600u, 52, EV_GATE, 5, 8, 0},
    {14600u, -52, EV_GATE, 8, 6, 0},
};

/* Wave 5: GASTER MIX (Red, blaster showcase) */
static const WaveEvent k_ev_w5[] = {
    {200u, 800, EV_BLASTER_FIXED, GB_DIR_RIGHT, 31, 0},
    {200u, 800, EV_BLASTER_FIXED, GB_DIR_LEFT, 49, 0},
    {2100u, 800, EV_BLASTER_FIXED, GB_DIR_RIGHT, 49, 0},
    {2100u, 800, EV_BLASTER_FIXED, GB_DIR_LEFT, 31, 0},
    {3900u, 850, EV_BLASTER_FIXED, GB_DIR_DOWN, 44, 0},
    {3900u, 850, EV_BLASTER_FIXED, GB_DIR_DOWN, 84, 0},
    {5700u, 950, EV_BLASTER_FIXED, GB_DIR_DOWN, 40, 0},
    {5700u, 950, EV_BLASTER_FIXED, GB_DIR_DOWN, 64, 0},
    {5700u, 950, EV_BLASTER_FIXED, GB_DIR_DOWN, 88, 0},
    {7500u, 1000, EV_BLASTER_TRACK, GB_DIR_RIGHT, 0, 0},
    {9200u, 1000, EV_BLASTER_TRACK, GB_DIR_DOWN, 0, 0},
    {10900u, 1000, EV_BLASTER_TRACK, GB_DIR_DOWN, 0, 0},
    {11200u, 900, EV_BLASTER_FIXED, GB_DIR_RIGHT, 31, 0},
    {13200u, 850, EV_BLASTER_FIXED, GB_DIR_RIGHT, 31, 0},
    {13200u, 850, EV_BLASTER_FIXED, GB_DIR_LEFT, 49, 0},
    {14500u, 850, EV_BLASTER_FIXED, GB_DIR_DOWN, 44, 0},
    {14500u, 850, EV_BLASTER_FIXED, GB_DIR_DOWN, 84, 0},
    {15500u, 950, EV_BLASTER_TRACK, GB_DIR_LEFT, 0, 0},
};

/* Wave 6: PANIC ROOM (Red, falling curtains + blasters) */
static const WaveEvent k_ev_w6[] = {
    {300u, 56, EV_FALL_GROUP, 45, 11, 0},
    {1450u, 56, EV_FALL_GROUP, 54, 11, 0},
    {2600u, 56, EV_FALL_GROUP, 27, 11, 0},
    {3750u, 56, EV_FALL_GROUP, 53, 11, 0},
    {4900u, 56, EV_FALL_GROUP, 46, 11, 0},
    {6050u, 56, EV_FALL_GROUP, 43, 11, 0},
    {7600u, 850, EV_BLASTER_FIXED, GB_DIR_RIGHT, 31, 0},
    {7600u, 850, EV_BLASTER_FIXED, GB_DIR_LEFT, 49, 0},
    {9800u, 62, EV_FALL_GROUP, 61, 11, 0},
    {10750u, 62, EV_FALL_GROUP, 43, 11, 0},
    {11700u, 62, EV_FALL_GROUP, 47, 11, 0},
    {12650u, 62, EV_FALL_GROUP, 59, 11, 0},
    {13600u, 62, EV_FALL_GROUP, 55, 11, 0},
    {14550u, 62, EV_FALL_GROUP, 45, 11, 0},
    {15400u, 62, EV_FALL_GROUP, 53, 11, 0},
    {16100u, 950, EV_BLASTER_TRACK, GB_DIR_RIGHT, 0, 0},
};

static const WaveDef k_waves[SB_WAVE_COUNT] = {
    {"BONE HALL", k_ev_w1, (uint16_t)SB_LEN(k_ev_w1), 15600u, false},
    {"BLUE BONES", k_ev_w2, (uint16_t)SB_LEN(k_ev_w2), 15200u, true},
    {"BOUNCE", k_ev_w3, (uint16_t)SB_LEN(k_ev_w3), 14800u, true},
    {"CROSSFIRE", k_ev_w4, (uint16_t)SB_LEN(k_ev_w4), 16400u, false},
    {"GASTER MIX", k_ev_w5, (uint16_t)SB_LEN(k_ev_w5), 17400u, false},
    {"PANIC ROOM", k_ev_w6, (uint16_t)SB_LEN(k_ev_w6), 18000u, false},
};

static float clampf_sb(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int clampi_sb(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static bool rects_overlap(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    return (ax < bx + bw) && (ax + aw > bx) && (ay < by + bh) && (ay + ah > by);
}

static const WaveDef* current_wave(const SansBattleApp* app) {
    uint8_t idx = app->wave_index;
    if (idx >= SB_WAVE_COUNT) idx = 0;
    return &k_waves[idx];
}

static uint32_t next_rand(SansBattleApp* app) {
    app->rng = app->rng * 1664525u + 1013904223u;
    return app->rng;
}

static void arena_box(Canvas* c, float fx, float fy, int w, int h, Color col) {
    int x0 = (int)fx;
    int y0 = (int)fy;
    int x1 = x0 + w;
    int y1 = y0 + h;
    if (x0 < 35) x0 = 35;
    if (y0 < 27) y0 = 27;
    if (x1 > 93) x1 = 93;
    if (y1 > 53) y1 = 53;
    if (x1 <= x0 || y1 <= y0) return;
    canvas_set_color(c, col);
    canvas_draw_box(c, x0, y0, (size_t)(x1 - x0), (size_t)(y1 - y0));
    canvas_set_color(c, ColorBlack);
}

static void play_sfx(SansBattleApp* app, const Note* seq, uint16_t len) {
    if (seq == NULL || len == 0u) return;
    app->sfx_seq = seq;
    app->sfx_len = len;
    app->sfx_idx = 0;
    app->sfx_timer_ms = (int32_t)seq[0].ms;
    app->sfx_active = true;
}

static void play_sfx_cd(SansBattleApp* app, const Note* seq, uint16_t len, uint32_t cooldown_ms) {
    if (app->sfx_cooldown_ms > 0u) return;
    play_sfx(app, seq, len);
    app->sfx_cooldown_ms = cooldown_ms;
}

static void sfx_stop(SansBattleApp* app) {
    app->sfx_active = false;
    app->sfx_seq = NULL;
    app->sfx_len = 0;
    app->sfx_idx = 0;
    app->sfx_timer_ms = 0;
}

static void music_set(SansBattleApp* app, const Note* seq, uint16_t len, bool loop) {
    app->mus_seq = seq;
    app->mus_len = len;
    app->mus_idx = 0;
    app->mus_timer_ms = (len > 0u) ? (int32_t)seq[0].ms : 0;
    app->mus_loop = loop;
    app->mus_mode = loop ? MUS_BATTLE : MUS_JINGLE;
}

static void music_stop(SansBattleApp* app) {
    app->mus_mode = MUS_NONE;
    app->mus_seq = NULL;
    app->mus_len = 0;
    app->mus_idx = 0;
    app->mus_timer_ms = 0;
}

/*
 * Non-blocking single-channel audio scheduler. Called every main-loop tick:
 * note timers advance by dt_ms (catching up multiple notes if a frame was late),
 * SFX temporarily preempt background music on the shared speaker, and notes with
 * freq == 0 act as rests that silence the speaker for their duration.
 */
static void audio_tick(SansBattleApp* app, uint32_t dt_ms) {
    if (app->sfx_cooldown_ms > dt_ms) {
        app->sfx_cooldown_ms -= dt_ms;
    } else {
        app->sfx_cooldown_ms = 0u;
    }

    if (app->sfx_active && app->sfx_seq != NULL) {
        app->sfx_timer_ms -= (int32_t)dt_ms;
        for (int guard = 0; guard < 8 && app->sfx_timer_ms <= 0; guard++) {
            app->sfx_idx++;
            if (app->sfx_idx >= app->sfx_len) {
                sfx_stop(app);
                break;
            }
            app->sfx_timer_ms += (int32_t)app->sfx_seq[app->sfx_idx].ms;
        }
    }

    if (app->mus_mode != MUS_NONE && app->mus_seq != NULL) {
        app->mus_timer_ms -= (int32_t)dt_ms;
        for (int guard = 0; guard < 8 && app->mus_timer_ms <= 0; guard++) {
            app->mus_idx++;
            if (app->mus_idx >= app->mus_len) {
                if (app->mus_loop) {
                    app->mus_idx = 0;
                    app->mus_timer_ms += (int32_t)app->mus_seq[0].ms;
                } else {
                    music_stop(app);
                    break;
                }
            } else {
                app->mus_timer_ms += (int32_t)app->mus_seq[app->mus_idx].ms;
            }
        }
    }

    if (!app->speaker_ok) return;

    uint16_t want_freq = 0u;
    float want_vol = 0.0f;

    if (app->sfx_active && app->sfx_seq != NULL && app->sfx_idx < app->sfx_len) {
        want_freq = app->sfx_seq[app->sfx_idx].freq;
        want_vol = 0.30f;
    } else if (app->mus_mode != MUS_NONE && app->mus_seq != NULL && app->mus_idx < app->mus_len) {
        want_freq = app->mus_seq[app->mus_idx].freq;
        want_vol = 0.15f;
    }

    if (want_freq == 0u) {
        if (app->playing) {
            furi_hal_speaker_stop();
            app->playing = false;
            app->playing_freq = 0u;
        }
    } else if (!app->playing || app->playing_freq != want_freq || app->playing_vol != want_vol) {
        furi_hal_speaker_start((float)want_freq, want_vol);
        app->playing = true;
        app->playing_freq = want_freq;
        app->playing_vol = want_vol;
    }
}

static void clear_arena_entities(SansBattleApp* app) {
    for (int i = 0; i < MAX_BONES; i++) app->bones[i].active = false;
    for (int i = 0; i < MAX_BLASTERS; i++) app->blasters[i].active = false;
    for (int i = 0; i < MAX_PLATFORMS; i++) app->platforms[i].active = false;
    app->ev_cursor = 0u;
}

static void clear_particles(SansBattleApp* app) {
    for (int i = 0; i < MAX_PARTICLES; i++) app->particles[i].active = false;
}

static void spawn_bone(SansBattleApp* app, float x, float y, int16_t w, int16_t h, float vx, float vy, uint8_t kind) {
    for (int i = 0; i < MAX_BONES; i++) {
        Bone* b = &app->bones[i];
        if (b->active) continue;
        b->x = x;
        b->y = y;
        b->vx = vx;
        b->vy = vy;
        b->w = w;
        b->h = h;
        b->kind = kind;
        b->active = true;
        return;
    }
}

static void spawn_blaster(SansBattleApp* app, uint8_t dir, float pos, uint16_t aim_ms, bool track) {
    for (int i = 0; i < MAX_BLASTERS; i++) {
        Blaster* b = &app->blasters[i];
        if (b->active) continue;
        b->pos = (dir == GB_DIR_DOWN) ? clampf_sb(pos, 40.0f, 89.0f) : clampf_sb(pos, 31.0f, 49.0f);
        b->timer_ms = 0u;
        b->phase_ms = (aim_ms < 400u) ? 400u : aim_ms;
        b->dir = dir;
        b->state = GB_AIM;
        b->track = track;
        b->active = true;
        play_sfx_cd(app, k_sfx_aim, (uint16_t)SB_LEN(k_sfx_aim), 160u);
        return;
    }
}

static void spawn_platform(SansBattleApp* app, float x, int16_t w, float y, int16_t vx) {
    for (int i = 0; i < MAX_PLATFORMS; i++) {
        Platform* p = &app->platforms[i];
        if (p->active) continue;
        p->x = clampf_sb(x, 35.0f, 93.0f - (float)w);
        p->y = y;
        p->spring = 0.0f;
        p->w = w;
        p->vx = vx;
        p->active = true;
        return;
    }
}

static void spawn_particles(SansBattleApp* app, float cx, float cy, int count, float spread, bool in_arena) {
    for (int n = 0; n < count; n++) {
        for (int i = 0; i < MAX_PARTICLES; i++) {
            Particle* p = &app->particles[i];
            if (p->active) continue;
            float rx = ((float)((next_rand(app) >> 8u) & 0xFFFFu) / 32767.5f) - 1.0f;
            float ry = ((float)((next_rand(app) >> 8u) & 0xFFFFu) / 32767.5f) - 1.0f;
            p->x = cx;
            p->y = cy;
            p->vx = rx * spread;
            p->vy = ry * spread - 20.0f;
            p->life_ms = (uint16_t)(320u + (next_rand(app) % 380u));
            p->in_arena = in_arena;
            p->active = true;
            break;
        }
    }
}

static void spawn_event(SansBattleApp* app, const WaveEvent* e) {
    float vx = (float)e->speed;
    switch (e->type) {
        case EV_GATE: {
            float x = (e->speed < 0) ? 91.0f : 35.0f;
            int16_t hb = (int16_t)e->b;
            int16_t ha = (int16_t)e->a;
            if (hb > 0) spawn_bone(app, x, 27.0f, 3, hb, vx, 0.0f, BONE_V);
            if (ha > 0) spawn_bone(app, x, 54.0f - (float)ha, 3, ha, vx, 0.0f, BONE_V);
            break;
        }
        case EV_FLOOR_BONE: {
            int16_t h = (int16_t)((e->a > 0) ? e->a : 6);
            int16_t w = (int16_t)((e->b > 0) ? e->b : 3);
            float x = (e->speed < 0) ? (94.0f - (float)w) : 35.0f;
            spawn_bone(app, x, 54.0f - (float)h, w, h, vx, 0.0f, BONE_V);
            break;
        }
        case EV_CEIL_BONE: {
            int16_t h = (int16_t)((e->a > 0) ? e->a : 6);
            int16_t w = (int16_t)((e->b > 0) ? e->b : 3);
            float x = (e->speed < 0) ? (94.0f - (float)w) : 35.0f;
            spawn_bone(app, x, 27.0f, w, h, vx, 0.0f, BONE_V);
            break;
        }
        case EV_BONE_H: {
            int16_t h = (int16_t)((e->b > 0) ? e->b : 3);
            int16_t w = 12;
            float x = (e->speed < 0) ? (94.0f - (float)w) : 35.0f;
            float y = (float)e->a;
            spawn_bone(app, x, y, w, h, vx, 0.0f, BONE_H);
            break;
        }
        case EV_PLATFORM:
            spawn_platform(app, (float)e->a, (int16_t)e->b, (float)e->c, (int16_t)e->speed);
            break;
        case EV_BLASTER_FIXED:
            spawn_blaster(app, (uint8_t)e->a, (float)e->b, (uint16_t)e->speed, false);
            break;
        case EV_BLASTER_TRACK: {
            float p = (e->a == GB_DIR_DOWN) ? (app->hx + 2.0f) : (app->hy + 2.0f);
            spawn_blaster(app, (uint8_t)e->a, p, (uint16_t)e->speed, true);
            break;
        }
        case EV_FALL_GROUP: {
            int mask = (int)e->a & 0x3F;
            for (int col = 0; col < 6; col++) {
                if (mask & (1 << col)) {
                    float bx = 38.0f + (float)col * 10.0f;
                    spawn_bone(app, bx, 27.0f, 3, (int16_t)e->b, 0.0f, vx, BONE_V);
                }
            }
            break;
        }
        default:
            break;
    }
}

static void game_reset(SansBattleApp* app) {
    clear_arena_entities(app);
    clear_particles(app);
    sfx_stop(app);
    app->player_hp = PLAYER_MAX_HP;
    app->boss_hp = BOSS_MAX_HP;
    app->pies = PLAYER_PIES;
    app->kr = 0u;
    app->kr_ms = 0u;
    app->wave_index = 0u;
    app->menu_sel = 0u;
    app->wave_time_ms = 0u;
    app->held = 0u;
    app->hx = 62.0f;
    app->hy = 38.0f;
    app->vy = 0.0f;
    app->invuln_ms = 0u;
    app->jump_buf_ms = 0u;
    app->jump_hold_ms = 0u;
    app->coyote_ms = 0u;
    app->aim_x = 38.0f;
    app->aim_dir = 1.0f;
    app->fight_phase = 0u;
    app->fight_timer_ms = 0u;
    app->fight_dmg = 0;
    app->sans_shake_ms = 0u;
    app->state = StateMenu;
    app->quote = "* heh. ready yourself.";
    music_set(app, k_megalovania, (uint16_t)SB_LEN(k_megalovania), true);
}

static void start_wave(SansBattleApp* app) {
    const WaveDef* w = current_wave(app);
    clear_arena_entities(app);
    app->wave_time_ms = 0u;
    app->ev_cursor = 0u;
    app->held = 0u;
    app->hx = 62.0f;
    app->hy = w->blue ? FLOOR_Y : 38.0f;
    app->vy = 0.0f;
    app->invuln_ms = 600u;
    app->jump_buf_ms = 0u;
    app->jump_hold_ms = 0u;
    app->coyote_ms = w->blue ? 80u : 0u;
    app->state = StateWave;
    uint8_t idx = (app->wave_index < SB_WAVE_COUNT) ? app->wave_index : 0u;
    app->quote = k_wave_quotes[idx];
    play_sfx(app, k_sfx_select, (uint16_t)SB_LEN(k_sfx_select));
}

static void finish_wave_to_menu(SansBattleApp* app) {
    clear_arena_entities(app);
    app->wave_index = (uint8_t)((app->wave_index + 1u) % SB_WAVE_COUNT);
    app->state = StateMenu;
    app->menu_sel = 0u;
    app->held = 0u;
    app->hx = 62.0f;
    app->hy = 38.0f;
    app->vy = 0.0f;
    app->kr = 0u;
    app->quote = "* Wave cleared!";
}

static void enter_victory(SansBattleApp* app) {
    clear_arena_entities(app);
    clear_particles(app);
    sfx_stop(app);
    app->state = StateVictory;
    app->held = 0u;
    app->quote = "* You earned 0 EXP.";
    music_set(app, k_jingle_win, (uint16_t)SB_LEN(k_jingle_win), false);
    spawn_particles(app, 64.0f, 22.0f, 24, 85.0f, false);
}

static void enter_game_over(SansBattleApp* app) {
    clear_arena_entities(app);
    clear_particles(app);
    sfx_stop(app);
    app->state = StateGameOver;
    app->held = 0u;
    app->player_hp = 0;
    app->quote = "* get dunked on... oof.";
    music_set(app, k_jingle_lose, (uint16_t)SB_LEN(k_jingle_lose), false);
}

static void hurt_player(SansBattleApp* app, int dmg) {
    if (app->state != StateWave || app->invuln_ms > 0u) return;
    app->player_hp -= dmg;
    if (app->player_hp < 0) app->player_hp = 0;
    app->invuln_ms = 550u;
    app->kr_ms = 0u;
    app->kr = (uint8_t)clampi_sb((int)app->kr + 3, 0, 16);
    play_sfx(app, k_sfx_hurt, (uint16_t)SB_LEN(k_sfx_hurt));
    spawn_particles(app, app->hx + 2.5f, app->hy + 2.5f, 10, 55.0f, true);
    if (app->player_hp <= 0) {
        enter_game_over(app);
    }
}

static void handle_input(SansBattleApp* app, const InputEvent* ev) {
    if (ev->type != InputTypePress && ev->type != InputTypeRelease) return;

    uint8_t bit = 0u;
    switch (ev->key) {
        case InputKeyUp:
            bit = SB_HELD_UP;
            break;
        case InputKeyDown:
            bit = SB_HELD_DOWN;
            break;
        case InputKeyLeft:
            bit = SB_HELD_LEFT;
            break;
        case InputKeyRight:
            bit = SB_HELD_RIGHT;
            break;
        default:
            break;
    }
    if (bit != 0u) {
        if (ev->type == InputTypePress) {
            app->held |= bit;
        } else {
            app->held &= (uint8_t)(~bit);
        }
    }

    if (ev->type != InputTypePress) return;

    if (ev->key == InputKeyBack) {
        if (app->state == StateFight && app->fight_phase == 0u) {
            app->state = StateMenu;
            app->held = 0u;
            app->menu_sel = 0u;
            app->quote = "* stay on your toes!";
            play_sfx(app, k_sfx_menu, (uint16_t)SB_LEN(k_sfx_menu));
        } else {
            app->running = false;
        }
        return;
    }

    if (app->state == StateWave && ev->key == InputKeyUp && current_wave(app)->blue) {
        app->jump_buf_ms = 120u;
        return;
    }

    switch (app->state) {
        case StateMenu:
            if (ev->key == InputKeyLeft) {
                if (app->menu_sel != 0u) {
                    app->menu_sel = 0u;
                    play_sfx(app, k_sfx_menu, (uint16_t)SB_LEN(k_sfx_menu));
                }
            } else if (ev->key == InputKeyRight) {
                if (app->menu_sel != 1u) {
                    app->menu_sel = 1u;
                    play_sfx(app, k_sfx_menu, (uint16_t)SB_LEN(k_sfx_menu));
                }
            } else if (ev->key == InputKeyOk) {
                if (app->menu_sel == 0u) {
                    app->state = StateFight;
                    app->fight_phase = 0u;
                    app->fight_timer_ms = 0u;
                    app->aim_x = 37.0f;
                    app->aim_dir = 1.0f;
                    app->held = 0u;
                    app->quote = "* my turn to shine.";
                    play_sfx(app, k_sfx_select, (uint16_t)SB_LEN(k_sfx_select));
                } else {
                    if (app->player_hp >= PLAYER_MAX_HP) {
                        app->quote = "* HP full, kid";
                        play_sfx(app, k_sfx_deny, (uint16_t)SB_LEN(k_sfx_deny));
                    } else if (app->pies == 0u) {
                        app->quote = "* no pie left!";
                        play_sfx(app, k_sfx_deny, (uint16_t)SB_LEN(k_sfx_deny));
                    } else {
                        app->pies--;
                        app->player_hp = clampi_sb(app->player_hp + PIE_HEAL, 0, PLAYER_MAX_HP);
                        app->kr = 0u;
                        app->quote = "* pie +32 HP! tasty.";
                        play_sfx(app, k_sfx_heal, (uint16_t)SB_LEN(k_sfx_heal));
                        spawn_particles(app, 20.0f, 58.0f, 12, 35.0f, false);
                    }
                }
            }
            break;

        case StateFight:
            if (ev->key == InputKeyOk && app->fight_phase == 0u) {
                float dist = fabsf(app->aim_x + 1.5f - 64.0f);
                float acc = clampf_sb(1.0f - dist / 30.0f, 0.05f, 1.0f);
                int dmg = (int)(24.0f + acc * 104.0f);
                if (dist <= 4.0f) {
                    dmg += 12;
                    play_sfx(app, k_sfx_crit, (uint16_t)SB_LEN(k_sfx_crit));
                    app->quote = "* get dunked on!!";
                } else {
                    play_sfx(app, k_sfx_hit, (uint16_t)SB_LEN(k_sfx_hit));
                    app->quote = (dmg >= 95) ? "* heh, good hit..." : "* heheh... nice try.";
                }
                app->boss_hp -= dmg;
                if (app->boss_hp < 0) app->boss_hp = 0;
                app->fight_dmg = dmg;
                app->fight_phase = 1u;
                app->fight_timer_ms = 0u;
                app->sans_shake_ms = 1150u;
                spawn_particles(app, 14.0f, 12.0f, 18, 70.0f, false);
            }
            break;

        case StateVictory:
        case StateGameOver:
            if (ev->key == InputKeyOk) {
                game_reset(app);
                play_sfx(app, k_sfx_select, (uint16_t)SB_LEN(k_sfx_select));
            }
            break;

        default:
            break;
    }
}

static void input_cb(InputEvent* event, void* context) {
    SansBattleApp* app = (SansBattleApp*)context;
    if (app == NULL || app->queue == NULL || event == NULL) return;
    if (event->type != InputTypePress && event->type != InputTypeRelease) return;
    (void)furi_message_queue_put(app->queue, event, 0u);
}

static void update_particles(SansBattleApp* app, uint32_t dt_ms) {
    float dt_s = (float)dt_ms * 0.001f;
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle* p = &app->particles[i];
        if (!p->active) continue;
        if ((uint32_t)p->life_ms <= dt_ms) {
            p->active = false;
            continue;
        }
        p->life_ms = (uint16_t)((uint32_t)p->life_ms - dt_ms);
        p->vy += 110.0f * dt_s;
        p->x += p->vx * dt_s;
        p->y += p->vy * dt_s;
        if (!p->in_arena && p->y > 61.0f) {
            p->y = 61.0f;
            p->vy = -p->vy * 0.4f;
        }
    }
}

static void update_fight(SansBattleApp* app, uint32_t dt_ms) {
    app->fight_timer_ms += dt_ms;
    if (app->fight_phase == 0u) {
        float dt_s = (float)dt_ms * 0.001f;
        app->aim_x += app->aim_dir * 115.0f * dt_s;
        if (app->aim_x >= 89.0f) {
            app->aim_x = 89.0f;
            app->aim_dir = -1.0f;
        } else if (app->aim_x <= 37.0f) {
            app->aim_x = 37.0f;
            app->aim_dir = 1.0f;
        }
        if (app->fight_timer_ms >= 2800u) {
            app->fight_dmg = 0;
            app->fight_phase = 1u;
            app->fight_timer_ms = 0u;
            app->quote = "* that all you got?";
            play_sfx(app, k_sfx_deny, (uint16_t)SB_LEN(k_sfx_deny));
        }
    } else if (app->fight_timer_ms >= 1200u) {
        if (app->boss_hp <= 0) {
            enter_victory(app);
        } else {
            start_wave(app);
        }
    }
}

static void update_blue_soul(SansBattleApp* app, uint32_t dt_ms, float dt_s) {
    float dx = 0.0f;
    if (app->held & SB_HELD_LEFT) dx -= 1.0f;
    if (app->held & SB_HELD_RIGHT) dx += 1.0f;
    app->hx += dx * 50.0f * dt_s;

    if (app->held & SB_HELD_UP) {
        app->jump_hold_ms += dt_ms;
    } else {
        app->jump_hold_ms = 0u;
    }

    if (app->jump_buf_ms > dt_ms) app->jump_buf_ms -= dt_ms;
    else app->jump_buf_ms = 0u;

    if (app->coyote_ms > dt_ms) app->coyote_ms -= dt_ms;
    else app->coyote_ms = 0u;

    if (app->jump_buf_ms > 0u && app->coyote_ms > 0u) {
        app->vy = -82.0f;
        app->jump_buf_ms = 0u;
        app->coyote_ms = 0u;
        app->jump_hold_ms = 0u;
        play_sfx_cd(app, k_sfx_jump, (uint16_t)SB_LEN(k_sfx_jump), 120u);
    }

    /* Variable jump height: holding Up applies low gravity (120 vs 500 px/s^2)
     * for up to 300 ms of ascent; releasing early gives a short hop. */
    float g = 500.0f;
    if (app->vy < 0.0f && (app->held & SB_HELD_UP) && app->jump_hold_ms < 300u) {
        g = 120.0f;
    }
    app->vy += g * dt_s;
    if (app->vy > 150.0f) app->vy = 150.0f;

    float prev_hy = app->hy;
    app->hy += app->vy * dt_s;

    if (app->vy >= 0.0f) {
        for (int i = 0; i < MAX_PLATFORMS; i++) {
            Platform* p = &app->platforms[i];
            if (!p->active) continue;
            if (prev_hy + 5.0f <= p->y + 2.0f && app->hy + 5.0f >= p->y &&
                app->hx + 4.5f > p->x && app->hx + 0.5f < p->x + (float)p->w) {
                app->hy = p->y - 5.0f;
                app->vy = (app->held & SB_HELD_UP) ? -112.0f : -98.0f;
                app->jump_hold_ms = 0u;
                p->spring = 1.0f;
                play_sfx_cd(app, k_sfx_spring, (uint16_t)SB_LEN(k_sfx_spring), 130u);
                break;
            }
        }
    }

    bool grounded = false;
    if (app->hy >= FLOOR_Y) {
        app->hy = FLOOR_Y;
        app->vy = 0.0f;
        grounded = true;
    }
    if (app->hy < HY_MIN) {
        app->hy = HY_MIN;
        if (app->vy < 0.0f) app->vy = 0.0f;
    }
    app->hx = clampf_sb(app->hx, HX_MIN, HX_MAX);
    if (grounded) app->coyote_ms = 80u;
}

static void update_wave(SansBattleApp* app, uint32_t dt_ms) {
    const WaveDef* w = current_wave(app);
    app->wave_time_ms += dt_ms;
    if (app->wave_time_ms >= (uint32_t)w->duration_ms) {
        finish_wave_to_menu(app);
        return;
    }

    while (app->ev_cursor < w->count) {
        const WaveEvent* e = &w->ev[app->ev_cursor];
        if ((uint32_t)e->time_ms > app->wave_time_ms) break;
        spawn_event(app, e);
        app->ev_cursor++;
    }

    float dt_s = (float)dt_ms * 0.001f;

    for (int i = 0; i < MAX_PLATFORMS; i++) {
        Platform* p = &app->platforms[i];
        if (!p->active) continue;
        p->x += (float)p->vx * dt_s;
        if (p->x < 35.0f) {
            p->x = 35.0f;
            p->vx = (int16_t)(-p->vx);
        } else if (p->x + (float)p->w > 93.0f) {
            p->x = 93.0f - (float)p->w;
            p->vx = (int16_t)(-p->vx);
        }
        p->spring -= dt_s * 4.0f;
        if (p->spring < 0.0f) p->spring = 0.0f;
    }

    if (w->blue) {
        update_blue_soul(app, dt_ms, dt_s);
    } else {
        float dx = 0.0f;
        float dy = 0.0f;
        if (app->held & SB_HELD_LEFT) dx -= 1.0f;
        if (app->held & SB_HELD_RIGHT) dx += 1.0f;
        if (app->held & SB_HELD_UP) dy -= 1.0f;
        if (app->held & SB_HELD_DOWN) dy += 1.0f;
        if (dx != 0.0f && dy != 0.0f) {
            dx *= 0.7071f;
            dy *= 0.7071f;
        }
        app->hx = clampf_sb(app->hx + dx * 64.0f * dt_s, HX_MIN, HX_MAX);
        app->hy = clampf_sb(app->hy + dy * 64.0f * dt_s, HY_MIN, FLOOR_Y);
        app->vy = 0.0f;
    }

    int bone_dmg = (app->wave_index == 5u) ? 6 : 5;
    for (int i = 0; i < MAX_BONES; i++) {
        Bone* b = &app->bones[i];
        if (!b->active) continue;
        b->x += b->vx * dt_s;
        b->y += b->vy * dt_s;
        if (b->x + (float)b->w <= 35.0f || b->x >= 94.0f ||
            b->y >= 54.0f || b->y + (float)b->h <= 27.0f) {
            b->active = false;
            continue;
        }
        float bx, by, bw, bh;
        if (b->kind == BONE_H) {
            bx = b->x;
            bw = (float)b->w;
            by = b->y + 0.5f;
            bh = (float)b->h - 1.0f;
        } else {
            float inset = (b->w >= 5) ? 1.0f : 0.5f;
            bx = b->x + inset;
            bw = (float)b->w - 2.0f * inset;
            by = b->y;
            bh = (float)b->h;
        }
        if (rects_overlap(app->hx + 1.0f, app->hy + 1.0f, 3.0f, 3.0f, bx, by, bw, bh)) {
            hurt_player(app, bone_dmg);
            if (app->state != StateWave) return;
        }
    }

    for (int i = 0; i < MAX_BLASTERS; i++) {
        Blaster* b = &app->blasters[i];
        if (!b->active) continue;
        b->timer_ms = (uint16_t)((uint32_t)b->timer_ms + dt_ms);

        if (b->state == GB_AIM) {
            uint16_t lock_ms = (uint16_t)((uint32_t)b->phase_ms * 55u / 100u);
            if (b->track && b->timer_ms < lock_ms) {
                float target = (b->dir == GB_DIR_DOWN) ? (app->hx + 2.0f) : (app->hy + 2.0f);
                float lo = (b->dir == GB_DIR_DOWN) ? 40.0f : 31.0f;
                float hi = (b->dir == GB_DIR_DOWN) ? 89.0f : 49.0f;
                b->pos = clampf_sb(target, lo, hi);
            }
            if (b->timer_ms >= b->phase_ms) {
                b->state = GB_FIRE;
                b->timer_ms = 0u;
                b->phase_ms = 430u;
                play_sfx_cd(app, k_sfx_blast, (uint16_t)SB_LEN(k_sfx_blast), 110u);
            }
        } else if (b->state == GB_FIRE) {
            if (b->timer_ms < 360u) {
                bool hit;
                if (b->dir == GB_DIR_DOWN) {
                    hit = rects_overlap(app->hx + 1.0f, app->hy + 1.0f, 3.0f, 3.0f,
                                        b->pos - 2.5f, 27.0f, 5.0f, 27.0f);
                } else {
                    hit = rects_overlap(app->hx + 1.0f, app->hy + 1.0f, 3.0f, 3.0f,
                                        35.0f, b->pos - 2.5f, 59.0f, 5.0f);
                }
                if (hit) {
                    hurt_player(app, 9);
                    if (app->state != StateWave) return;
                }
            }
            if (b->timer_ms >= b->phase_ms) {
                b->state = GB_FADE;
                b->timer_ms = 0u;
                b->phase_ms = 200u;
            }
        } else if (b->state == GB_FADE) {
            if (b->timer_ms >= b->phase_ms) {
                b->active = false;
            }
        }
    }
}

static void update_game(SansBattleApp* app, uint32_t dt_ms) {
    app->anim_tick_ms += dt_ms;
    if (app->invuln_ms > dt_ms) app->invuln_ms -= dt_ms;
    else app->invuln_ms = 0u;

    if (app->sans_shake_ms > dt_ms) app->sans_shake_ms -= dt_ms;
    else app->sans_shake_ms = 0u;

    if (app->kr > 0u && app->state != StateGameOver && app->state != StateVictory) {
        if (app->kr_ms + dt_ms >= 700u) {
            app->kr_ms = 0u;
            app->kr--;
            if (app->player_hp > 1) app->player_hp -= 1;
        } else {
            app->kr_ms += dt_ms;
        }
    }

    update_particles(app, dt_ms);

    switch (app->state) {
        case StateFight:
            update_fight(app, dt_ms);
            break;
        case StateWave:
            update_wave(app, dt_ms);
            break;
        default:
            break;
    }
}

static void draw_button(Canvas* c, int x, int y, int w, int h, const char* label, bool selected) {
    canvas_set_font(c, FontSecondary);
    int tw = (int)canvas_string_width(c, label);
    int tx = x + (w - tw) / 2;
    int ty = y + 8;
    if (selected) {
        canvas_set_color(c, ColorBlack);
        canvas_draw_rbox(c, x, y, (size_t)w, (size_t)h, 1u);
        canvas_set_color(c, ColorWhite);
        canvas_draw_str(c, tx, ty, label);
        canvas_set_color(c, ColorBlack);
    } else {
        canvas_set_color(c, ColorBlack);
        canvas_draw_frame(c, x, y, (size_t)w, (size_t)h);
        canvas_draw_str(c, tx, ty, label);
    }
}

static void draw_heart(Canvas* c, float hx, float hy, bool blue) {
    arena_box(c, hx - 1.0f, hy - 1.0f, 7, 7, ColorWhite);
    canvas_set_color(c, ColorBlack);
    canvas_draw_xbm(c, (int)hx, (int)hy, 5u, 5u, k_heart_xbm);
    if (blue) {
        arena_box(c, hx + 2.0f, hy + 2.0f, 1, 1, ColorWhite);
    }
}

static void draw_bone(Canvas* c, const Bone* b) {
    if (b->kind == BONE_H) {
        arena_box(c, b->x, b->y, (int)b->w, (int)b->h, ColorBlack);
        if (b->w > 5 && b->h >= 3) {
            arena_box(c, b->x + 2.0f, b->y, (int)b->w - 4, 1, ColorWhite);
            arena_box(c, b->x + 2.0f, b->y + (float)b->h - 1.0f, (int)b->w - 4, 1, ColorWhite);
        }
    } else {
        arena_box(c, b->x, b->y, (int)b->w, (int)b->h, ColorBlack);
        if (b->h > 5 && b->w >= 3) {
            arena_box(c, b->x, b->y + 2.0f, 1, (int)b->h - 4, ColorWhite);
            arena_box(c, b->x + (float)b->w - 1.0f, b->y + 2.0f, 1, (int)b->h - 4, ColorWhite);
        }
    }
}

static void draw_blaster_beam(Canvas* c, const Blaster* b, uint32_t anim_ms) {
    float pos = b->pos;
    if (b->state == GB_AIM) {
        uint16_t lock_ms = (uint16_t)((uint32_t)b->phase_ms * 55u / 100u);
        bool locked = (b->timer_ms >= lock_ms);
        bool vis = true;
        if (locked && ((anim_ms / 80u) % 2u != 0u)) vis = false;

        if (b->dir == GB_DIR_DOWN) {
            if (vis) {
                if (locked) {
                    arena_box(c, pos, 27.0f, 1, 27, ColorBlack);
                    for (int y = 27; y < 53; y += 4) {
                        arena_box(c, pos - 4.0f, (float)y, 1, 2, ColorBlack);
                        arena_box(c, pos + 4.0f, (float)y, 1, 2, ColorBlack);
                    }
                } else {
                    for (int y = 27; y < 53; y += 4) {
                        arena_box(c, pos, (float)y, 1, 2, ColorBlack);
                    }
                }
            }
        } else {
            if (vis) {
                if (locked) {
                    arena_box(c, 35.0f, pos, 59, 1, ColorBlack);
                    for (int x = 35; x < 93; x += 4) {
                        arena_box(c, (float)x, pos - 4.0f, 2, 1, ColorBlack);
                        arena_box(c, (float)x, pos + 4.0f, 2, 1, ColorBlack);
                    }
                } else {
                    for (int x = 35; x < 93; x += 4) {
                        arena_box(c, (float)x, pos, 2, 1, ColorBlack);
                    }
                }
            }
        }
    } else if (b->state == GB_FIRE) {
        float bw = 59.0f;
        float bh = 9.0f;
        float by = pos - 4.0f;
        float bx = 35.0f;
        if (b->dir == GB_DIR_DOWN) {
            bx = pos - 4.0f;
            by = 27.0f;
            bw = 9.0f;
            bh = 27.0f;
        }
        arena_box(c, bx, by, (int)bw, (int)bh, ColorBlack);

        int core_r = ((anim_ms / 50u) % 2u == 0u) ? 2 : 1;
        if (b->dir == GB_DIR_DOWN) {
            arena_box(c, pos - (float)core_r, 27.0f, core_r * 2 + 1, 27, ColorWhite);
        } else {
            arena_box(c, 35.0f, pos - (float)core_r, 59, core_r * 2 + 1, ColorWhite);
        }
    }
}

static void draw_blaster_skull(Canvas* c, const Blaster* b) {
    int recoil = 0;
    if (b->state == GB_FIRE && b->timer_ms < 100u) {
        recoil = (int)(2u - (b->timer_ms / 50u));
        if (recoil < 0) recoil = 0;
    }
    int sy_h = clampi_sb((int)b->pos - 7, 25, 41);

    if (b->dir == GB_DIR_DOWN) {
        int sx = (int)b->pos - 7;
        int sy = 16 - recoil;
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, sx, sy, 14u, 10u);
        canvas_set_color(c, ColorBlack);
        canvas_draw_xbm(c, sx, sy, 14u, 10u, k_gaster_down_xbm);
    } else if (b->dir == GB_DIR_RIGHT) {
        int sx = 24 - recoil;
        int sy = sy_h;
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, sx, sy, 10u, 14u);
        canvas_set_color(c, ColorBlack);
        canvas_draw_xbm(c, sx, sy, 10u, 14u, k_gaster_right_xbm);
    } else {
        int sx = 95 + recoil;
        int sy = sy_h;
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, sx, sy, 10u, 14u);
        canvas_set_color(c, ColorBlack);
        canvas_draw_xbm(c, sx, sy, 10u, 14u, k_gaster_left_xbm);
    }
    canvas_set_color(c, ColorBlack);
}

static void draw_platform(Canvas* c, const Platform* p) {
    int leg_h = (p->spring > 0.2f) ? 1 : 2;
    arena_box(c, p->x, p->y, (int)p->w, 2, ColorBlack);
    arena_box(c, p->x + 2.0f, p->y + 2.0f, 2, leg_h, ColorBlack);
    arena_box(c, p->x + (float)p->w - 4.0f, p->y + 2.0f, 2, leg_h, ColorBlack);
}

static void draw_hud(Canvas* c, SansBattleApp* app) {
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);

    int shake = 0;
    if (app->sans_shake_ms > 0u) {
        shake = ((app->anim_tick_ms / 45u) % 2u == 0u) ? 2 : -2;
    }
    int bob = (int)((app->anim_tick_ms / 550u) % 2u);
    bool eyes = (app->sans_shake_ms > 0u) || (app->state == StateWave) ||
                ((app->anim_tick_ms % 2400u) < 280u);
    const uint8_t* spr = eyes ? k_sans_b_xbm : k_sans_a_xbm;
    canvas_set_bitmap_mode(c, false);
    canvas_draw_xbm(c, 3 + shake, bob, 23u, 30u, spr);
    canvas_set_bitmap_mode(c, true);

    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 29, 8, "SANS");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 61, 7, "HP");

    canvas_draw_frame(c, 73, 1, 53u, 7u);
    int fill_w = (app->boss_hp * 51) / BOSS_MAX_HP;
    fill_w = clampi_sb(fill_w, 0, 51);
    if (fill_w > 0) canvas_draw_box(c, 74, 2, (size_t)fill_w, 5u);

    canvas_draw_frame(c, 29, 10, 98u, 15u);
    if (app->quote != NULL) canvas_draw_str(c, 33, 20, app->quote);

    canvas_draw_frame(c, 34, 26, 61u, 29u);

    /* Left panel */
    const WaveDef* w = current_wave(app);
    canvas_draw_xbm(c, 1, 37, 5u, 5u, k_heart_xbm);
    canvas_draw_str(c, 9, 42, w->blue ? "BLUE" : "RED");

    /* Tiny pie icon + count */
    canvas_draw_frame(c, 1, 47, 6u, 5u);
    canvas_draw_dot(c, 3, 49);
    canvas_draw_dot(c, 4, 48);
    char buf[24];
    (void)snprintf(buf, sizeof(buf), "x%d", (int)app->pies);
    canvas_draw_str(c, 9, 51, buf);

    /* Right panel */
    canvas_draw_str(c, 98, 32, "WAVE");
    (void)snprintf(buf, sizeof(buf), "%d/6", (int)(app->wave_index + 1u));
    canvas_draw_str(c, 98, 42, buf);
    canvas_draw_frame(c, 98, 46, 26u, 5u);
    int prog = 0;
    if (app->state == StateWave) {
        prog = (int)(app->wave_time_ms * 24u / (uint32_t)w->duration_ms);
    } else {
        prog = (int)(app->wave_index * 24u / SB_WAVE_COUNT);
    }
    prog = clampi_sb(prog, 0, 24);
    if (prog > 0) canvas_draw_box(c, 99, 47, (size_t)prog, 3u);

    /* Bottom HP + buttons */
    canvas_draw_frame(c, 0, 55, 12u, 8u);
    int hp_fill = (app->player_hp * 10) / PLAYER_MAX_HP;
    hp_fill = clampi_sb(hp_fill, (app->player_hp > 0) ? 1 : 0, 10);
    if (hp_fill > 0) canvas_draw_box(c, 1, 56, (size_t)hp_fill, 6u);

    (void)snprintf(buf, sizeof(buf), "%d/%d HP", (int)app->player_hp, PLAYER_MAX_HP);
    canvas_draw_str(c, 14, 62, buf);

    if (app->kr > 0u && ((app->anim_tick_ms / 200u) % 2u == 0u)) {
        canvas_draw_line(c, 1, 63, 1 + (int)app->kr, 63);
    }

    bool sel_fight = (app->state == StateFight) || (app->state == StateMenu && app->menu_sel == 0u);
    bool sel_heal = (app->state == StateMenu && app->menu_sel == 1u);
    draw_button(c, 61, 54, 32, 10, "FIGHT", sel_fight);
    draw_button(c, 94, 54, 33, 10, "HEAL", sel_heal);
}

static void draw_menu_arena(Canvas* c, SansBattleApp* app) {
    const WaveDef* w = current_wave(app);
    canvas_set_font(c, FontSecondary);
    int tw = (int)canvas_string_width(c, w->name);
    int tx = 64 - tw / 2;
    canvas_draw_str(c, tx, 37, w->name);

    const char* s = w->blue ? "BLUE soul" : "RED soul";
    int sw = (int)canvas_string_width(c, s);
    canvas_draw_str(c, 64 - sw / 2, 48, s);
}

static void draw_fight_arena(Canvas* c, SansBattleApp* app) {
    canvas_set_font(c, FontSecondary);
    if (app->fight_phase == 0u) {
        const char* s = "Press OK!";
        int tw = (int)canvas_string_width(c, s);
        canvas_draw_str(c, 64 - tw / 2, 35, s);

        /* Target track and center zone */
        arena_box(c, 36.0f, 43.0f, 57, 1, ColorBlack);
        arena_box(c, 62.0f, 38.0f, 1, 11, ColorBlack);
        arena_box(c, 65.0f, 38.0f, 1, 11, ColorBlack);
        arena_box(c, 63.0f, 42.0f, 2, 3, ColorBlack);

        /* Moving cursor 3x13 with white core */
        int ax = (int)app->aim_x;
        arena_box(c, (float)ax, 37.0f, 3, 13, ColorBlack);
        arena_box(c, (float)(ax + 1), 38.0f, 1, 11, ColorWhite);
    } else {
        char buf[24];
        if (app->fight_dmg > 0) {
            (void)snprintf(buf, sizeof(buf), "%d DMG", (int)app->fight_dmg);
        } else {
            (void)snprintf(buf, sizeof(buf), "MISS");
        }
        int tw = (int)canvas_string_width(c, buf);
        canvas_draw_str(c, 64 - tw / 2, 45, buf);
    }
}

static void draw_wave_arena(Canvas* c, SansBattleApp* app) {
    for (int i = 0; i < MAX_PLATFORMS; i++) {
        if (app->platforms[i].active) draw_platform(c, &app->platforms[i]);
    }
    for (int i = 0; i < MAX_BLASTERS; i++) {
        const Blaster* b = &app->blasters[i];
        if (b->active && b->state != GB_FADE) draw_blaster_beam(c, b, app->anim_tick_ms);
    }
    for (int i = 0; i < MAX_BONES; i++) {
        if (app->bones[i].active) draw_bone(c, &app->bones[i]);
    }
    for (int i = 0; i < MAX_PARTICLES; i++) {
        const Particle* p = &app->particles[i];
        if (p->active && p->in_arena) {
            arena_box(c, p->x, p->y, 1, 1, ColorBlack);
        }
    }

    const WaveDef* w = current_wave(app);
    bool blink_off = (app->invuln_ms > 0u && (app->invuln_ms / 80u) % 2u == 0u);
    if (!blink_off) {
        draw_heart(c, app->hx, app->hy, w->blue);
    }
}

static void draw_particles_screen(Canvas* c, const SansBattleApp* app) {
    canvas_set_color(c, ColorBlack);
    for (int i = 0; i < MAX_PARTICLES; i++) {
        const Particle* p = &app->particles[i];
        if (!p->active || p->in_arena) continue;
        int x = (int)p->x;
        int y = (int)p->y;
        if (x >= 0 && x < 128 && y >= 0 && y < 64) canvas_draw_dot(c, x, y);
    }
}

static void draw_victory(Canvas* c, SansBattleApp* app) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_frame(c, 0, 0, 128u, 64u);
    canvas_set_bitmap_mode(c, false);
    canvas_draw_xbm(c, 3, 11, 31u, 30u, k_sans_shrug_xbm);
    canvas_set_bitmap_mode(c, true);

    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 38, 22, "YOU WIN!");

    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 38, 33, "* ...well, kid, heh...");
    canvas_draw_str(c, 38, 43, "* You earned 0 EXP.");

    canvas_draw_line(c, 4, 49, 123, 49);
    const char* hint = "OK: Retry  Back: Exit";
    int hw = (int)canvas_string_width(c, hint);
    canvas_draw_str(c, 64 - hw / 2, 60, hint);

    draw_particles_screen(c, app);
}

static void draw_game_over(Canvas* c, SansBattleApp* app) {
    (void)app;
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 0, 0, 128u, 64u);
    canvas_set_color(c, ColorWhite);
    canvas_draw_frame(c, 2, 2, 124u, 60u);

    /* Broken heart: two halves pulled apart along a jagged crack */
    for (int row = 0; row < 9; row++) {
        uint16_t bits = k_big_heart_rows[row];
        int split = (row < 4) ? 6 : ((row < 6) ? 4 : 5);
        for (int col = 0; col < 11; col++) {
            if (!(bits & (1u << col))) continue;
            if (col < split) {
                canvas_draw_dot(c, 56 + col, 8 + row);
            } else {
                canvas_draw_dot(c, 62 + col, 11 + row);
            }
        }
    }

    canvas_set_font(c, FontPrimary);
    const char* title = "GAME OVER";
    int tw = (int)canvas_string_width(c, title);
    canvas_draw_str(c, 64 - tw / 2, 32, title);

    canvas_set_font(c, FontSecondary);
    const char* quote = "* get dunked on... oof.";
    int qw = (int)canvas_string_width(c, quote);
    canvas_draw_str(c, 64 - qw / 2, 43, quote);

    const char* hint = "OK: Retry  Back: Exit";
    int hw = (int)canvas_string_width(c, hint);
    canvas_draw_str(c, 64 - hw / 2, 58, hint);

    canvas_set_color(c, ColorBlack);
}

static void draw_cb(Canvas* c, void* context) {
    SansBattleApp* app = (SansBattleApp*)context;
    if (app == NULL) return;
    if (app->mutex != NULL) {
        (void)furi_mutex_acquire(app->mutex, FuriWaitForever);
    }

    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    canvas_set_bitmap_mode(c, true);

    if (app->state == StateVictory) {
        draw_victory(c, app);
    } else if (app->state == StateGameOver) {
        draw_game_over(c, app);
    } else {
        draw_hud(c, app);
        if (app->state == StateMenu) {
            draw_menu_arena(c, app);
        } else if (app->state == StateFight) {
            draw_fight_arena(c, app);
        } else {
            draw_wave_arena(c, app);
        }
        draw_particles_screen(c, app);
        if (app->state == StateWave) {
            for (int i = 0; i < MAX_BLASTERS; i++) {
                if (app->blasters[i].active) draw_blaster_skull(c, &app->blasters[i]);
            }
        }
    }

    canvas_set_color(c, ColorBlack);
    if (app->mutex != NULL) {
        (void)furi_mutex_release(app->mutex);
    }
}

int32_t sans_battle_app(void* p) {
    (void)p;

    SansBattleApp* app = (SansBattleApp*)calloc(1u, sizeof(SansBattleApp));
    if (app == NULL) return 1;

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    if (app->mutex == NULL) {
        free(app);
        return 1;
    }

    app->queue = furi_message_queue_alloc(16u, sizeof(InputEvent));
    if (app->queue == NULL) {
        furi_mutex_free(app->mutex);
        free(app);
        return 1;
    }

    app->gui = (Gui*)furi_record_open(RECORD_GUI);
    app->vp = view_port_alloc();
    app->running = true;
    app->rng = 0x13579BDFu;
    app->quote = "* i'm sans.";
    app->speaker_ok = furi_hal_speaker_acquire(1000u);

    game_reset(app);

    view_port_set_width(app->vp, 128u);
    view_port_set_height(app->vp, 64u);
    view_port_draw_callback_set(app->vp, draw_cb, app);
    view_port_input_callback_set(app->vp, input_cb, app);
    gui_add_view_port(app->gui, app->vp, GuiLayerFullscreen);

    uint32_t last_tick = furi_get_tick();
    while (true) {
        (void)furi_mutex_acquire(app->mutex, FuriWaitForever);
        bool running = app->running;
        (void)furi_mutex_release(app->mutex);
        if (!running) break;

        InputEvent ev;
        while (furi_message_queue_get(app->queue, &ev, 0u) == FuriStatusOk) {
            (void)furi_mutex_acquire(app->mutex, FuriWaitForever);
            handle_input(app, &ev);
            (void)furi_mutex_release(app->mutex);
        }

        uint32_t now = furi_get_tick();
        uint32_t dt_ms = now - last_tick;
        last_tick = now;
        if (dt_ms > 50u) dt_ms = 50u;

        (void)furi_mutex_acquire(app->mutex, FuriWaitForever);
        update_game(app, dt_ms);
        (void)furi_mutex_release(app->mutex);

        audio_tick(app, dt_ms);
        view_port_update(app->vp);
        furi_delay_ms(15u);
    }

    gui_remove_view_port(app->gui, app->vp);
    if (app->speaker_ok) {
        furi_hal_speaker_stop();
        furi_hal_speaker_release();
    }
    view_port_free(app->vp);
    furi_message_queue_free(app->queue);
    furi_mutex_free(app->mutex);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
